#include "integrator_fire.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

#include "constraint_manager.hpp"
#include "profiler.hpp"

namespace AS
{

FireIntegrator::FireIntegrator(System &system, MechanicsManager *mechanics_manager,
                               ChemistryManager *chemistry_manager,
                               const IntegratorParamTable &params)
    : Integrator(system, mechanics_manager, chemistry_manager)
{
    if (!_MechanicsManager)
        throw std::invalid_argument("FireIntegrator requires a MechanicsManager.");
    set_params(params);
}

void FireIntegrator::set_params(const IntegratorParamTable &params)
{
    const auto parameter = [&](const std::string &key, double fallback)
    {
        const auto it = params.find(key);
        const double value = it == params.end() ? fallback : it->second;
        if (!std::isfinite(value))
            throw std::invalid_argument("FireIntegrator parameter '" + key + "' must be finite.");
        return value;
    };
    const double dt_max = parameter("dt_max", _dt_max);
    const double alpha_start = parameter("alpha_start", _alpha_start);
    const double f_inc = parameter("f_inc", _f_inc);
    const double f_dec = parameter("f_dec", _f_dec);
    const double f_alpha = parameter("f_alpha", _f_alpha);
    const double N_min = parameter("N_min", _N_min);
    if (dt_max <= 0.0)
        throw std::invalid_argument("FireIntegrator requires a positive dt_max.");
    if (alpha_start < 0.0 || alpha_start > 1.0 || f_inc <= 1.0 ||
        f_dec <= 0.0 || f_dec >= 1.0 || f_alpha <= 0.0 || f_alpha >= 1.0 ||
        N_min < 0.0 || N_min >= std::numeric_limits<int>::max() || std::floor(N_min) != N_min)
        throw std::invalid_argument("Invalid FireIntegrator adaptation parameters.");
    _dt_max = dt_max;
    _alpha_start = alpha_start;
    _f_inc = f_inc;
    _f_dec = f_dec;
    _f_alpha = f_alpha;
    _N_min = static_cast<int>(N_min);
    if (!_has_started || params.count("alpha_start"))
        _alpha = _alpha_start;
}

void FireIntegrator::validate_vertices() const
{
    for (const auto &v : _system.mesh().mVertices)
    {
        if (!v.inUse || v.erased || v.fixed)
            continue;
        if (!std::isfinite(v.property().mass) || v.property().mass <= 0.0)
            throw std::invalid_argument("FireIntegrator requires finite, positive mobile vertex masses.");
        for (int c = 0; c < 3; ++c)
            if (!std::isfinite(v.r[c]) || !std::isfinite(v.property().vel[c]))
                throw std::runtime_error("FireIntegrator encountered non-finite positions or velocities.");
    }
}

void FireIntegrator::zero_velocities()
{
    for (auto &v : _system.mesh().mVertices)
        if (v.inUse && !v.erased)
            v.property().vel = Vec3{};
}

void FireIntegrator::project_velocities()
{
    if (_constraintManager)
        _constraintManager->project_velocities();
    for (auto &v : _system.mesh().mVertices)
        if (v.inUse && !v.erased && v.fixed)
            v.property().vel = Vec3{};
}

void FireIntegrator::update_positions()
{
    if (_constraintManager && !_constraintManager->is_empty())
    {
        // Some geometric project_state hooks also clamp fixed vertices. Their
        // prescribed positions must take precedence during relaxation.
        auto &vertices = _system.mesh().mVertices;
        std::vector<std::pair<std::size_t, Vec3>> fixed;
        for (std::size_t i = 0; i < vertices.size(); ++i)
            if (vertices[i].inUse && !vertices[i].erased && vertices[i].fixed)
                fixed.emplace_back(i, vertices[i].r);
        _constraintManager->apply();
        bool restored = false;
        for (const auto &[i, position] : fixed)
            if ((vertices[i].r - position).len() != 0.0)
            {
                vertices[i].r = position;
                restored = true;
            }
        if (restored)
            _system.update_mesh();
    }
    else
        _system.update_mesh();
    _MechanicsManager->on_vertex_positions_changed();
}

void FireIntegrator::compute_forces()
{
    _MechanicsManager->compute_forces();
    if (!_constraintManager || _constraintManager->is_empty())
        return;

    // Reuse the mass-weighted velocity projector on accelerations. Multiplying
    // back by mass removes constraint reaction forces without changing masses.
    // Save/restore velocities, including if a constraint rejects the state.
    auto &vertices = _system.mesh().mVertices;
    std::vector<Vec3> velocities;
    velocities.reserve(vertices.size());
    for (auto &v : vertices)
    {
        velocities.push_back(v.property().vel);
        if (v.inUse && !v.erased && !v.fixed)
            v.property().vel = v.property().force / v.property().mass;
    }
    try
    {
        _constraintManager->project_velocities();
        for (auto &v : vertices)
            if (v.inUse && !v.erased && !v.fixed)
                v.property().force = v.property().mass * v.property().vel;
    }
    catch (...)
    {
        for (std::size_t i = 0; i < vertices.size(); ++i)
            vertices[i].property().vel = velocities[i];
        throw;
    }
    for (std::size_t i = 0; i < vertices.size(); ++i)
        vertices[i].property().vel = velocities[i];
}

double FireIntegrator::max_force()
{
    validate_vertices();
    compute_forces();
    double maximum = 0.0;
    for (const auto &v : _system.mesh().mVertices)
        if (v.inUse && !v.erased && !v.fixed)
            for (int c = 0; c < 3; ++c)
            {
                if (!std::isfinite(v.property().force[c]))
                    throw std::runtime_error("FireIntegrator encountered non-finite forces.");
                maximum = std::max(maximum, std::abs(v.property().force[c]));
            }
    return maximum;
}

void FireIntegrator::apply()
{
    Profiler::ScopedTimer timer("FIRE step");
    if (!std::isfinite(_dt) || _dt <= 0.0 || _dt > _dt_max)
        throw std::invalid_argument("FireIntegrator requires 0 < time step <= dt_max.");
    if (!_has_started)
    {
        zero_velocities();
        _alpha = _alpha_start;
        _n_positive = 0;
        update_positions();
        _has_started = true;
        _reuse_forces = false;
    }
    validate_vertices();
    project_velocities();
    if (!_reuse_forces) // WebShell
        compute_forces();

    // Same kick/drift/kick convention as NoseHooverIntegrator, without its
    // thermostat. Stored force is -grad(E), so the kick has a positive sign.
    const double half_step = 0.5 * _dt;
    for (auto &v : _system.mesh().mVertices)
        if (v.inUse && !v.erased && !v.fixed)
            v.property().vel += (half_step / v.property().mass) * v.property().force;
    project_velocities();
    for (auto &v : _system.mesh().mVertices)
        if (v.inUse && !v.erased && !v.fixed)
            v.r += _dt * v.property().vel;

    update_positions();
    compute_forces();
    for (auto &v : _system.mesh().mVertices)
        if (v.inUse && !v.erased && !v.fixed)
            v.property().vel += (half_step / v.property().mass) * v.property().force;
    project_velocities();

    double power = 0.0, force_squared = 0.0, velocity_squared = 0.0;
    for (const auto &v : _system.mesh().mVertices)
        if (v.inUse && !v.erased && !v.fixed)
        {
            power += v.property().force.dot(v.property().vel);
            force_squared += v.property().force.dot(v.property().force);
            velocity_squared += v.property().vel.dot(v.property().vel);
        }
    if (!std::isfinite(power) || !std::isfinite(force_squared) || !std::isfinite(velocity_squared))
        throw std::runtime_error("FireIntegrator produced non-finite force/velocity norms.");
    if (force_squared > 0.0 && velocity_squared > 0.0)
    {
        const double scale = _alpha * (std::sqrt(velocity_squared) / std::sqrt(force_squared));
        for (auto &v : _system.mesh().mVertices)
            if (v.inUse && !v.erased && !v.fixed)
                v.property().vel = (1.0 - _alpha) * v.property().vel + scale * v.property().force;
        // With unequal masses a projected force need not itself be a tangent
        // velocity. Reproject the mixed velocity using the same constraints.
        project_velocities();
    }
    if (power > 0.0)
    {
        if (_n_positive < std::numeric_limits<int>::max())
            ++_n_positive;
        if (_n_positive > _N_min)
        {
            _dt = std::min(_dt * _f_inc, _dt_max);
            _alpha *= _f_alpha;
        }
    }
    else
    {
        _dt *= _f_dec;
        zero_velocities();
        _alpha = _alpha_start;
        _n_positive = 0;
    }
    if (_compute_energy)
        _MechanicsManager->total_energy();
}

} // namespace AS
