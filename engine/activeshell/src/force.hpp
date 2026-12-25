// force.hpp
#pragma once
#include <string>
#include <iterator>
#include "system.hpp" // your System class
#include "sparse_contribution.hpp"
#include "stress_manager.hpp"
#include <iostream>

namespace AS
{

    class Force
    {
    public:
        using ParamTable = std::map<std::string, std::map<std::string, double>>;

        explicit Force(System &sys, StressManager *stress_manager) : _system{sys}, _stress_manager{stress_manager} {}

        virtual ~Force() = default;

        /** Apply forces; return energy contribution */
        virtual void compute() = 0;

        /** Optional Jacobian contribution used by implicit integrators (displacement-based). */
        virtual SparseContributionList compute_J() { return {}; }

        /** Optional velocity-based Jacobian contribution (velocity → force). */
        virtual SparseContributionList compute_Jvel() { return {}; }

        /** Optional lifecycle notifications for geometry-dependent caches. */
        virtual void on_vertex_positions_changed(const System::MeshT &) {}
        virtual void on_mesh_topology_changed(const System::MeshT &) {}

        /** Optional field selector used by slot-aware force contributions. */
        virtual void set_field_name(const std::string &field_name)
        {
            if (!field_name.empty())
                throw std::invalid_argument("Force " + name() + " does not use a scalar field.");
        }

        /** Implicit-mode flag: whether this component is requested implicit by an integrator/user. */
        void set_implicit_mode(bool mode)
        {
            implicit_mode = mode;
            std::cout << "Setting implicit mode for force: " << name() << " to " << (mode ? "true" : "false") << "\n(This only has an effect if used with an implicit integrator and computeJ is implemented for this force) " << std::endl;
        }
        bool is_implicit_mode() const { return implicit_mode; }

        /** Compute energy contribution **/
        virtual double energy() const = 0;

        /** Unique short name (e.g. "harmonic") */
        virtual std::string name() const = 0;

        virtual void set_params(const ParamTable &P) = 0;

    protected:
        void init_components()
        {
            const auto &nm = name(); // safe now (derived vtable active)
            _system.ensure_force_component(nm);
            _system.ensure_energy_component(nm);
        }

        System &_system;
        StressManager *_stress_manager;
        bool implicit_mode = false;
    };

    using ForcePtr = std::unique_ptr<Force>;

} // namespace AS
