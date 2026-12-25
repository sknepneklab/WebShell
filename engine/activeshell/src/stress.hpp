// stress.hpp
#pragma once
#include <string>
#include <iterator>
#include "system.hpp" // your System class
#include "sparse_contribution.hpp"
#include <iostream>

namespace AS
{

    class Stress
    {
    public:
        using StressParamTable = std::map<std::string, std::map<std::string, double>>;

        explicit Stress(System &sys) : _system{sys} {}
        virtual ~Stress() = default;

        /** Apply stresses; return energy contribution */
        virtual void compute() = 0;

        /** Optional Jacobian contribution used by implicit integrators (displacement-based). */
        virtual SparseContributionList compute_J() { return {}; }

        /** Optional velocity-based Jacobian contribution (velocity → force). */
        virtual SparseContributionList compute_Jvel() { return {}; }

        /** Compute energy contribution **/
        virtual double energy() const = 0;

        /** Unique short name (e.g. "harmonic") */
        virtual std::string name() const = 0;

        virtual void set_params(const StressParamTable &params) = 0;

        virtual void set_field_name(const std::string &) = 0;

        void set_implicit_mode(bool mode)
        {
            std::cout << "Setting implicit mode for stress: " << name() << " to " << (mode ? "true" : "false") << "\n(This only has an effect if used with an implicit integrator and computeJ is implemented for this stress) " << std::endl;
            implicit_mode = mode;
        }

        bool is_implicit_mode() const { return implicit_mode; }

    protected:
        void init_components()
        {
            const auto &nm = name(); // safe now (derived vtable active)
            _system.ensure_stress_component(nm);
            _system.ensure_energy_component(nm);
        }

        System &_system;

        bool implicit_mode = false;
    };

} // namespace AS
