#include "stress_neo_hookean.hpp"

namespace AS
{
    void StressNeoHookean::compute()
    {
        for (auto &f : _system.mesh().mFaces)
        {
            if (!f.inUse || f.erased)
                continue; // skip unused faces
            double mu = _params.at(f._property.face_type_name).mu;
            double kappa = _params.at(f._property.face_type_name).kappa;
            const Mat2x2 g = f.g;
            // const Mat2x2 G = f._property.G;
            const Mat2x2 Ginv = f._property.Ginv;
            const Mat2x2 ginv = inverse(g);
            const double A = 0.5 * sqrt(det(g)); // current area - seems to give better resulrs thn face().area, which is computed from normals
            const double A0 = f._property.A0;    // reference area
            const double J = A / A0;             // area ratio
            // const double J = sqrt(det(g)) / sqrt(det(G));
            // const double J = sqrt(det(g) / det(G));

            const Mat2x2 term1 = mu * (Ginv - ginv);
            const Mat2x2 term2 = kappa * (J - 1) * J * ginv; // volumetric term

            // // print term1 and term2 for debugging
            // std::cout << "Face " << f.id << ": term1 = [[" << term1[0][0] << ", " << term1[0][1] << "], [" << term1[1][0] << ", " << term1[1][1] << "]]\n";
            // std::cout << "Face " << f.id << ": term2 = [[" << term2[0][0] << ", " << term2[0][1] << "], [" << term2[1][0] << ", " << term2[1][1] << "]]\n";

            Mat2x2 S = term1 + term2; // second Piola-Kirchhoff stress tensor

            // S = 0.5 * (S + T(S)); // optional

            f._property.stress += S;
            _system.add_face_stress_component(f.id, this->name(), S);
        }
    }

    double StressNeoHookean::energy() const
    {
        auto &mesh = _system.mesh();
        double total_energy = 0.0;
        for (auto &f : _system.mesh().mFaces)
        {
            if (!f.inUse || f.erased)
                continue; // skip unused faces

            const int vid1 = mesh.mHalfEdges[f.he].from;
            const int vid2 = mesh.mHalfEdges[mesh.mHalfEdges[f.he].next].from;
            const int vid3 = mesh.mHalfEdges[mesh.mHalfEdges[mesh.mHalfEdges[f.he].next].next].from;
            const double mu = _params.at(f._property.face_type_name).mu;
            const double kappa = _params.at(f._property.face_type_name).kappa;
            const Mat2x2 g = f.g;
            // const Mat2x2 G = f._property.G;
            const Mat2x2 Ginv = f._property.Ginv;
            // const Mat2x2 E = 0.5 * (g - G); // lower-index Green-Lagrange strain tensor
            // const Mat2x2 ginv = inverse(g);
            const double A = 0.5 * sqrt(det(g)); // current area
            const double A0 = f._property.A0;
            const double J = A / A0; // area ratio
            const double I1 = 0.5 * (trace(Ginv * g) - 2.0);
            const double I2 = J * J;
            // neo-Hookean energy density
            const double w = mu * I1 - 0.5 * mu * std::log(I2) + 0.5 * kappa * (J - 1.0) * (J - 1.0);
            // total energy
            const double eng = A0 * w;                                          // energy density
            _system.add_vertex_energy_component(vid1, this->name(), eng / 3.0); // distribute energy to one vertex of the face
            _system.add_vertex_energy_component(vid2, this->name(), eng / 3.0); // distribute energy to second vertex of the face
            _system.add_vertex_energy_component(vid3, this->name(), eng / 3.0);
            total_energy += eng; // energy density
        }
        return total_energy;
    }

}
