// constraint.hpp
#pragma once

#include <string>
#include <stdexcept>
#include <vector>
#include <cmath>

#include "vec.hpp"
#include "system.hpp"

namespace AS
{

class Constraint
{
public:
    Constraint(System &sys, double target, double tolerance = 1e-8)
        : _system{sys}, _target{target}, _tolerance{tolerance} {}
    virtual ~Constraint() = default;

    virtual std::string name() const = 0;               // short identifier ("volume", "area", …)
    virtual double value() const = 0;                   // current value of the constrained quantity
    virtual std::vector<int> involved_vertices() const = 0; // vertices that influence this constraint
    virtual Vec3 gradient(int v_idx) const = 0;       // dC/d r_v for a vertex
    virtual void project_state() {}                    // optional projection (e.g. clamping)

    /** Project velocities onto the tangent space of one scalar constraint. */
    virtual void project_velocity()
    {
        struct Entry
        {
            int vertex;
            double mass;
            Vec3 gradient;
        };

        std::vector<Entry> entries;
        double numerator = 0.0;
        double denominator = 0.0;
        for (int vertex : involved_vertices())
        {
            if (vertex < 0 || vertex >= static_cast<int>(_system.mesh().mVertices.size()))
                continue;
            const auto &v = _system.mesh().mVertices[vertex];
            if (!v.inUse || v.erased || v.fixed)
                continue;
            const double mass = v.property().mass;
            if (!std::isfinite(mass) || mass <= 0.0)
                throw std::runtime_error("Constraint velocity projection requires finite, positive vertex masses.");
            const Vec3 grad = gradient(vertex);
            const double norm_squared = grad.dot(grad);
            if (norm_squared == 0.0)
                continue;
            numerator += grad.dot(v.property().vel);
            denominator += norm_squared / mass;
            entries.push_back({vertex, mass, grad});
        }

        if (denominator == 0.0)
            return;
        const double multiplier = numerator / denominator;
        for (const auto &entry : entries)
            _system.mesh().mVertices[entry.vertex].property().vel -=
                (multiplier / entry.mass) * entry.gradient;
    }

    /** Number of independent mobile degrees of freedom removed by this constraint. */
    virtual int thermostatted_dof_reduction() const
    {
        for (const auto &v : _system.mesh().mVertices)
            if (v.inUse && !v.erased && !v.fixed)
                return 1;
        return 0;
    }

    double target() const { return _target; }
    void set_target(double t) { _target = t; }

    double tolerance() const { return _tolerance; }
    void set_tolerance(double t) { _tolerance = t; }

    virtual bool is_satisfied(double tol = -1.0) const
    {
        double use_tol = (tol > 0.0) ? tol : _tolerance;
        return std::abs(value() - _target) <= use_tol;
    }

protected:
    System &_system;
    double _target;
    double _tolerance;
};

} // namespace AS
