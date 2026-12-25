// constraint_manager.hpp
#pragma once

#include <vector>
#include <string>
#include <unordered_map>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <cmath>

#include "class_factory.hpp"
#include "constraint_registry.hpp"
#include "profiler.hpp"

namespace AS
{

class ConstraintManager
{
public:
    explicit ConstraintManager(System &sys)
        : _system{sys}, _tolerance{1e-6}, _max_iterations{20} {}

    ConstraintManager(ConstraintManager &&) = default;
    ConstraintManager &operator=(ConstraintManager &&) = delete;
    ConstraintManager(const ConstraintManager &) = delete;
    ConstraintManager &operator=(const ConstraintManager &) = delete;

    void add(const std::string &type,
             const ConstraintParamTable &params,
             const std::string &name = "")
    {
        std::string key = name.empty() ? type + std::to_string(_order.size()) : name;
        if (_factory.exists(key))
            throw std::invalid_argument(key + " already exists in the class factory.");
        throw_if_incompatible_with_enabled(key, type);

        auto comp = ConstraintRegistry::instance().create(type, _system, params);
        throw_if_incompatible_with_enabled(key, comp->name());

        _factory.add_ptr(key, std::move(comp));
        _order.push_back(key);
        _enabled[key] = true;
    }

    void apply()
    {
        if (is_empty())
            return;

        Profiler::ScopedTimer timer("Constraints");
        auto project_enabled = [this]()
        {
            for (const auto &key : _order)
            {
                if (!_enabled[key])
                    continue;
                auto *constraint = _factory.get(key);
                if (constraint)
                    constraint->project_state();
            }
        };

        project_enabled(); // allow constraints to clamp before geometry updates
        _system.update_mesh();

        auto max_enabled_violation = [this](double &stop_tol)
        {
            double max_violation = 0.0;
            stop_tol = _tolerance;
            for (const auto &key : _order)
            {
                if (!_enabled[key])
                    continue;

                auto *constraint = _factory.get(key);
                double diff = constraint->value() - constraint->target();
                double tol = std::max(_tolerance, constraint->tolerance());
                stop_tol = std::max(stop_tol, tol);
                max_violation = std::max(max_violation, std::abs(diff));
            }
            return max_violation;
        };

        double stop_tol = _tolerance;
        if (max_enabled_violation(stop_tol) <= stop_tol)
            return;

        for (int iter = 0; iter < _max_iterations; ++iter)
        {
            double max_violation = 0.0;
            bool any_correction = false;
            stop_tol = _tolerance;

            for (const auto &key : _order)
            {
                if (!_enabled[key])
                    continue;

                auto *constraint = _factory.get(key);
                double current = constraint->value();
                double diff = current - constraint->target();
                double tol = std::max(_tolerance, constraint->tolerance());
                stop_tol = std::max(stop_tol, tol);
                max_violation = std::max(max_violation, std::abs(diff));
                if (std::abs(diff) <= tol)
                    continue;

                struct GradEntry
                {
                    int v_idx;
                    double mass;
                    Vec3 grad;
                };
                std::vector<GradEntry> grads;
                double denom = 0.0;

                for (int v_idx : constraint->involved_vertices())
                {
                    if (v_idx < 0 || v_idx >= static_cast<int>(_system.mesh().mVertices.size()))
                        continue;
                    auto &v = _system.mesh().mVertices[v_idx];
                    if (!v.inUse || v.erased || v.fixed)
                        continue;

                    double mass = v.property().mass;
                    if (mass <= 0.0)
                        continue;

                    Vec3 g = constraint->gradient(v_idx);
                    double g_norm2 = g.dot(g);
                    if (g_norm2 == 0.0)
                        continue;

                    denom += g_norm2 / mass;
                    grads.push_back({v_idx, mass, g});
                }

                if (denom == 0.0 || grads.empty())
                    continue; // nothing to correct

                double lambda = -diff / denom;
                for (const auto &entry : grads)
                {
                    _system.mesh().mVertices[entry.v_idx].r += (lambda / entry.mass) * entry.grad;
                }

                any_correction = true;
            }

            if (any_correction)
            {
                project_enabled();
                _system.update_mesh();
                max_violation = max_enabled_violation(stop_tol);
            }

            if (max_violation <= stop_tol)
                break;

            if (iter == _max_iterations - 1 && max_violation > stop_tol)
                std::cerr << "ConstraintManager: constraints not fully satisfied after "
                          << _max_iterations << " iterations (residual " << max_violation << ")\n";
        }
    }

    void set_params(const std::string &key, const ConstraintParamTable &params)
    {
        auto *c = _factory.get(key);
        if (!c)
            throw std::invalid_argument("Cannot set parameters. Constraint not found: " + key);

        if (params.count("target"))
            c->set_target(params.at("target"));
        if (params.count("tolerance"))
            c->set_tolerance(params.at("tolerance"));
        else if (params.count("tol"))
            c->set_tolerance(params.at("tol"));
    }

    void set_enabled(const std::string &key, bool enabled)
    {
        if (_enabled.count(key))
        {
            if (enabled)
            {
                auto *constraint = _factory.get(key);
                throw_if_incompatible_with_enabled(key, constraint->name());
            }
            _enabled[key] = enabled;
        }
        else
            throw std::invalid_argument("Cannot enable/disable constraint. Constraint not found: " + key);
    }

    std::vector<std::string> get_enabled_constraints() const
    {
        std::vector<std::string> enabled_constraints;
        for (const auto &key : _order)
            if (_enabled.at(key))
                enabled_constraints.push_back(key);
        return enabled_constraints;
    }

    bool is_empty() const
    {
        return _order.empty() || std::none_of(_order.begin(), _order.end(),
                                              [this](const std::string &key)
                                              { return _enabled.at(key); });
    }

    Constraint *get(const std::string &key)
    {
        return _factory.get(key);
    }

    void project_velocities()
    {
        if (is_empty())
            return;
        Profiler::ScopedTimer timer("Constraint velocities");
        for (const auto &key : _order)
            if (_enabled.at(key))
                _factory.get(key)->project_velocity();
    }

    int thermostatted_dof_reduction() const
    {
        int reduction = 0;
        for (const auto &key : _order)
            if (_enabled.at(key))
                reduction += _factory.get(key)->thermostatted_dof_reduction();
        return reduction;
    }

    bool has_enabled_constraint_type(const std::string &type) const
    {
        const std::string requested = canonical_constraint_name(type);
        for (const auto &key : _order)
            if (_enabled.at(key) &&
                canonical_constraint_name(_factory.get(key)->name()) == requested)
                return true;
        return false;
    }

    void set_tolerance(double tol) { _tolerance = tol; }
    double tolerance() const { return _tolerance; }

    void set_max_iterations(int n) { _max_iterations = n; }
    int max_iterations() const { return _max_iterations; }

private:
    static std::string canonical_constraint_name(const std::string &name)
    {
        return name == "plane" ? "planar" : name;
    }

    static bool is_mutually_exclusive_constraint(const std::string &name)
    {
        const std::string canonical = canonical_constraint_name(name);
        return canonical == "planar" || canonical == "sphere" || canonical == "volume";
    }

    static bool constraints_are_incompatible(const std::string &a, const std::string &b)
    {
        const std::string ca = canonical_constraint_name(a);
        const std::string cb = canonical_constraint_name(b);
        return ca != cb && is_mutually_exclusive_constraint(ca) && is_mutually_exclusive_constraint(cb);
    }

    void throw_if_incompatible_with_enabled(const std::string &candidate_key,
                                            const std::string &candidate_name) const
    {
        if (!is_mutually_exclusive_constraint(candidate_name))
            return;

        for (const auto &key : _order)
        {
            if (key == candidate_key || !_enabled.at(key))
                continue;

            const auto *constraint = _factory.get(key);
            if (constraints_are_incompatible(candidate_name, constraint->name()))
                throw std::invalid_argument("Incompatible constraints: " +
                                            canonical_constraint_name(candidate_name) +
                                            " constraint '" + candidate_key +
                                            "' cannot be enabled together with " +
                                            canonical_constraint_name(constraint->name()) +
                                            " constraint '" + key + "'.");
        }
    }

    System &_system;
    ClassFactory<Constraint> _factory;
    std::vector<std::string> _order;
    std::unordered_map<std::string, bool> _enabled;
    double _tolerance;
    int _max_iterations;
};

} // namespace AS
