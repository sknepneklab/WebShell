#include "force_harmonic.hpp"

namespace AS 
{
void ForceHarmonic::compute() 
{ 
    for (auto& he : _system.mesh().mHalfEdges) 
    {
        if (!he.inUse) continue; // skip unused half-edges

        auto& vi = _system.mesh().mVertices[he.from]; // vertex this half-edge points from
        auto& vj = _system.mesh().mVertices[he.to];   // vertex this half-edge points to

        if (he.pair != invalid_index && he.id > he.pair) continue; // skip pairs. WebShell: an edge at the boundary has one half-edge only


        const Params& params = params_for_edge(he);
        double k = params.k; // spring constant
        double l0 = rest_length(he, params); // global or per-edge rest length


        Vec3 drij = vj.r - vi.r; // direction vector from vi to vj
        double l = drij.len(); // current length

        if (l == 0.0) continue; // avoid division by zero
        
        drij *= (1.0 / l); // normalize direction vector
        double force_magnitude = k * (l - l0); // Hooke's law: F = k * (l - l0)
        Vec3 force = force_magnitude * drij; // force vector

        // Apply force to both vertices
        vi._property.force += force; // add force to vertex vi
        vj._property.force -= force; // subtract force from vertex vj (action-reaction)

        // WebShell: slow, and nobody asks for it here. _system.add_vertex_force_component(vi.id, this->name(),  force);
        // WebShell: slow, and nobody asks for it here. _system.add_vertex_force_component(vj.id, this->name(), -force);

    }
}

double ForceHarmonic::energy() const 
{
    double total_energy = 0.0;
    for (const auto& he : _system.mesh().mHalfEdges) 
    {
        if (!he.inUse) continue; // skip unused half-edges

        auto& vi = _system.mesh().mVertices[he.from]; // vertex this half-edge points from
        auto& vj = _system.mesh().mVertices[he.to];   // vertex this half-edge points to

        if (he.pair != invalid_index && he.id > he.pair) continue; // skip pairs. WebShell: an edge at the boundary has one half-edge only

        const Params& params = params_for_edge(he);
        double k = params.k; // spring constant
        double l0 = rest_length(he, params); // global or per-edge rest length

        Vec3 drij = vj.r - vi.r; // direction vector from vi to vj
        double l = drij.len(); // current length

        if (l == 0.0) continue; // avoid division by zero

        double dl = l - l0; // displacement from rest length

        double eng = 0.5 * k * dl * dl;

        total_energy += eng; // Hooke's law energy: E = 1/2 * k * (l - l0)^2
        _system.add_vertex_energy_component(vi.id, this->name(), 0.5 * eng);
        _system.add_vertex_energy_component(vj.id, this->name(), 0.5 * eng);
    }
    return total_energy;
}

}
