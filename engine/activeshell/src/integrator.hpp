// integrator.hpp
#pragma once
#include <string>
#include <iterator>
#include <map>
#include "system.hpp"            // for System class
#include "mechanics_manager.hpp" // for MechanicsManager class
#include "chemistry_manager.hpp" // for ChemistryManager class

namespace AS
{
    class Hydrodynamics;
    class ConstraintManager;

    using IntegratorParamTable = std::map<std::string, double>;

    class Integrator
    {
    public:
        explicit Integrator(System &sys,
                            MechanicsManager *MechanicsManager,
                            ChemistryManager *chemistryManager,
                            Hydrodynamics *hydrodynamics = nullptr)
            : _system{sys},
              _MechanicsManager{MechanicsManager},
              _chemistryManager{chemistryManager},
              _hydrodynamics{hydrodynamics},
              _constraintManager{nullptr},
              _dt{0.01},
              _compute_energy{false}
        {
        }
        virtual ~Integrator() = default;

        /** Unique short name (e.g. "harmonic") */
        virtual std::string name() const = 0;

        /** Set the time step */
        void set_time_step(double dt) { _dt = dt; }
        /** Get the current time step */
        double time_step() const { return _dt; }
        /** Apply the integrator for one time step */
        virtual void apply() = 0;
        void set_compute_energy(bool flag) { _compute_energy = flag; }
        virtual void set_constraint_manager(ConstraintManager *manager) { _constraintManager = manager; }
        virtual bool handles_constraints() const { return false; }
        /** Optional: update parameters after construction */
        virtual void set_params(const IntegratorParamTable &) {}

    protected:
        System &_system;
        MechanicsManager *_MechanicsManager; // reference to the model manager
        ChemistryManager *_chemistryManager; // reference to the chemistry manager
        Hydrodynamics *_hydrodynamics;
        ConstraintManager *_constraintManager;
        double _dt; // default time step, can be overridden
        bool _compute_energy;
    };

} // namespace AS
