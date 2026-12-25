#pragma once

#include "integrator.hpp"
#include "integrator_mechanics_mode.hpp"
#include "integrator_registry.hpp"

namespace AS
{

/** Fast Inertial Relaxation Engine for energy minimisation.
 * Velocity Verlet, global velocity mixing, and an adaptive base-class timestep.
 * Velocities and time are optimisation state, not a physical trajectory.
 * Vertex masses are retained; their choice affects convergence, not the minimum.
 * E. Bitzek et al., Structural Relaxation Made Simple, PRL 97, 170201 (2006),
 * doi:10.1103/PhysRevLett.97.170201.
 */
class FireIntegrator : public Integrator, public MechanicsModeProvider
{
public:
    FireIntegrator(System &system, MechanicsManager *mechanics_manager,
                   ChemistryManager *chemistry_manager, const IntegratorParamTable &params);

    std::string name() const override { return "fire"; }
    Mode mechanics_mode() const override { return Mode::Explicit; }
    bool handles_constraints() const override { return true; }
    void apply() override;
    void set_params(const IntegratorParamTable &params) override;

    double alpha() const { return _alpha; }
    /** WebShell: nothing has changed since the last step, so the forces found at its end are still right. */
    void reuse_forces(bool reuse) { _reuse_forces = reuse; }
    int positive_steps() const { return _n_positive; }
    /** Recompute the maximum absolute free-force component at the current state.
     * Constraint reactions are removed using the existing mass-weighted projector.
     * Does not advance FIRE or change velocities; termination belongs to the caller.
     */
    double max_force();

private:
    void validate_vertices() const;
    void zero_velocities();
    void compute_forces();
    void project_velocities();
    void update_positions();

    double _dt_max{0.0}; // required; initial dt uses Integrator::set_time_step
    double _alpha_start{0.1};
    double _f_inc{1.1};
    double _f_dec{0.5};
    double _f_alpha{0.99};
    int _N_min{5};
    double _alpha{0.1};
    int _n_positive{0};
    bool _has_started{false};
    bool _reuse_forces{false};

    inline static const bool registered_ = []()
    {
        IntegratorRegistry::instance().register_type(
            "fire",
            [](System &system, MechanicsManager *mechanics_manager,
               ChemistryManager *chemistry_manager, const IntegratorParamTable &params,
               Hydrodynamics *hydrodynamics) -> IntegratorPtr
            {
                (void)hydrodynamics;
                return std::make_unique<FireIntegrator>(
                    system, mechanics_manager, chemistry_manager, params);
            });
        return true;
    }();
};

} // namespace AS
