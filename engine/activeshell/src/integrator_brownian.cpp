#include "integrator_brownian.hpp"
#include "profiler.hpp"

#include <iostream>

namespace AS
{
    void BrownianIntegrator::apply()
    {
        double mu_raw = 1.0 / _params.gamma; // mobility
        double sqrt_dt = sqrt(_dt);

        // Compute forces
        _MechanicsManager->compute_forces();
        if (_compute_energy)
            _MechanicsManager->total_energy();

        // Iterate over all vertices
        Profiler::ScopedTimer update_timer("Update positions");
        for (auto &v : _system.mesh().mVertices)
        {
            if (!v.inUse || v.fixed)
                continue; // skip unused or fixed vertices

            double mu_vert = mu_raw;
            if (_params.normalise_friction)
            {
                double dual_area;
                if (_params.use_voro_dual)
                    dual_area = v.voro_area;
                else
                    dual_area = v.bary_area;
                if (dual_area > 0.0)
                    mu_vert /= dual_area; // normalise mobility by vertex area
                else
                    mu_vert = 0.0; // zero mobility if area is zero
            }
            double B_vert = sqrt(2.0 * mu_vert * _params.T);
            v._property.vel = v._property.force * mu_vert; // Update velocity based on force and mobility

            // Update position based on velocity
            v.r += v._property.vel * _dt; // Move vertex by velocity scaled by time step
            // Add random noise for Brownian motion
            if (_params.T > 0.0)
            {
                // Generate random displacement
                v.r += B_vert * sqrt_dt * Vec3{_rng.gauss_rng(), _rng.gauss_rng(), _rng.gauss_rng()};
            }; // Add random displacement
        }
        _system.update_mesh(); // Update mesh geometry after vertex positions have changed
        _MechanicsManager->on_vertex_positions_changed();
    }

}
