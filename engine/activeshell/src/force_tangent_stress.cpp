#include "force_tangent_stress.hpp"

namespace AS
{
    // void ForceTangentStress::compute()
    // {
    //     _stress_manager->compute_stresses();
    //     for (auto& f : _system.mesh().mFaces)
    //     {
    //         if (!f.inUse) continue; // skip unused faces

    //         auto& he = _system.mesh().mHalfEdges[f.he]; // one half-edge of the face
    //         auto& hen= _system.mesh().mHalfEdges[he.next];
    //         auto& vi = _system.mesh().mVertices[he.from]; // vertex this half-edge points from
    //         auto& vj = _system.mesh().mVertices[he.to];   // vertex this half-edge points to
    //         auto& vk = _system.mesh().mVertices[hen.to]; // next vertex in the face

    //         const auto& S = f._property.stress; // 2x2 stress tensor in the face
    //         double A0 = f._property.A0; // rest area of the face
    //         // double A0 = 1.0;

    //         Vec3 a1 = vj.r - vi.r; // direction vector from vi to vj
    //         Vec3 a2 = vk.r - vi.r; // direction vector from vj to vk

    //         double P00 = S(0, 0) * a1[0] + S(1, 0) * a2[0];
    //         double P01 = S(0, 1) * a1[0] + S(1, 1) * a2[0];
    //         double P10 = S(0, 0) * a1[1] + S(1, 0) * a2[1];
    //         double P11 = S(0, 1) * a1[1] + S(1, 1) * a2[1];
    //         double P20 = S(0, 0) * a1[2] + S(1, 0) * a2[2];
    //         double P21 = S(0, 1) * a1[2] + S(1, 1) * a2[2];

    //         vi._property.force[0] += A0*(P00  + P01);
    //         vi._property.force[1] += A0*(P10  + P11);
    //         vi._property.force[2] += A0*(P20  + P21);

    //         vj._property.force[0] -= A0*P00;
    //         vj._property.force[1] -= A0*P10;
    //         vj._property.force[2] -= A0*P20;

    //         vk._property.force[0] -= A0*P01;
    //         vk._property.force[1] -= A0*P11;
    //         vk._property.force[2] -= A0*P21;

    //     }
    // }

    // updated by chatgpt to use matrix operations for clarity and correctness and to match notes
    void ForceTangentStress::compute()
    {
        _stress_manager->compute_stresses();

        for (auto &f : _system.mesh().mFaces)
        {
            if (!f.inUse)
                continue;

            auto &he = _system.mesh().mHalfEdges[f.he];
            auto &hen = _system.mesh().mHalfEdges[he.next];

            auto &vi = _system.mesh().mVertices[he.from];
            auto &vj = _system.mesh().mVertices[he.to];
            auto &vk = _system.mesh().mVertices[hen.to];

            const Mat<2, 2> &s = f._property.stress; // stress tensor
            double A0 = f._property.A0;
            // ------------------------------------------------------------------
            // Build R = [ r_i  r_j  r_k ]  (3x3, columns)
            // ------------------------------------------------------------------
            Mat<3, 3> R;
            R.set_col(0, vi.r);
            R.set_col(1, vj.r);
            R.set_col(2, vk.r);

            // ------------------------------------------------------------------
            // gradPhi = [ -1  1  0
            //             -1  0  1 ]   (2x3)
            // ------------------------------------------------------------------
            Mat<2, 3> gradPhi{
                -1.0, 1.0, 0.0,
                -1.0, 0.0, 1.0};

            // ------------------------------------------------------------------
            // h = R * gradPhi^T   (3x2)
            // ------------------------------------------------------------------
            Mat<3, 2> h = R * T(gradPhi);

            // ------------------------------------------------------------------
            // F_all = -A0 * h * s * gradPhi   (3x3)
            // columns = forces on (i, j, k)
            // ------------------------------------------------------------------
            Mat<3, 3> Fall = (-A0) * (h * s * gradPhi);

            // ------------------------------------------------------------------
            // Accumulate forces
            // ------------------------------------------------------------------
            Vec3 Fi{Fall[0][0], Fall[1][0], Fall[2][0]};
            Vec3 Fj{Fall[0][1], Fall[1][1], Fall[2][1]};
            Vec3 Fk{Fall[0][2], Fall[1][2], Fall[2][2]};

            vi._property.force += Fi;
            vj._property.force += Fj;
            vk._property.force += Fk;

            // WebShell: slow, and nobody asks for it here. _system.add_vertex_force_component(vi.id, this->name(), Fi);
            // WebShell: slow, and nobody asks for it here. _system.add_vertex_force_component(vj.id, this->name(), Fj);
            // WebShell: slow, and nobody asks for it here. _system.add_vertex_force_component(vk.id, this->name(), Fk);
        }
    }

    SparseContributionList ForceTangentStress::compute_J()
    {
        SparseContributionList contributions;

        if (!_stress_manager)
            return contributions;

        for (const auto &stress_key : _stress_manager->get_enabled_stresses())
        {
            Stress *stress = _stress_manager->get(stress_key);
            if (!stress)
                continue;

            auto stress_contribs = stress->compute_J();
            contributions.insert(contributions.end(), stress_contribs.begin(), stress_contribs.end());
        }

        return contributions;
    }

    SparseContributionList ForceTangentStress::compute_Jvel()
    {
        SparseContributionList contributions;

        if (!_stress_manager)
            return contributions;

        for (const auto &stress_key : _stress_manager->get_enabled_stresses())
        {
            Stress *stress = _stress_manager->get(stress_key);
            if (!stress)
                continue;

            auto stress_contribs = stress->compute_Jvel();
            contributions.insert(contributions.end(), stress_contribs.begin(), stress_contribs.end());
        }

        return contributions;
    }

    double ForceTangentStress::energy() const
    {
        return _stress_manager->total_energy();
    }

}
