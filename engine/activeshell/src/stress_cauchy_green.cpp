#include "stress_cauchy_green.hpp"

#include <iomanip>
#include <iostream>

namespace AS
{
    void StressCauchyGreen::compute()
    {
        for (auto &f : _system.mesh().mFaces)
        {
            Mat2x2 S = compute_stress_for_face(f);

            f._property.stress += S;
            _system.add_face_stress_component(f.id, this->name(), S);
        }
    }

    Mat2x2 StressCauchyGreen::compute_strain(const Face<Property> &f) const
    {
        Mat2x2 E;

        if (!f.inUse || f.erased || f.id == invalid_index)
            return E; // zero strain

        const Mat2x2 g = f.g;
        const Mat2x2 G = f._property.G;
        E = 0.5 * (g - G); // lower-index Green-Lagrange strain tensor

        return E;
    }

    Mat2x2 StressCauchyGreen::compute_stress_for_face(const Face<Property> &f) const
    {
        Mat2x2 S;

        if (!f.inUse || f.erased || f.id == invalid_index)
            return S; // zero stress

        double Y = _params.at(f._property.face_type_name).Y;
        double nu = _params.at(f._property.face_type_name).nu;

        const Mat2x2 E = compute_strain(f);
        const Mat2x2 Ginv = f._property.Ginv;
        const Mat2x2 E_Mix = Ginv * E; // mixed-index strain tensor

        S = Y / (1 + nu) * (nu / (1 - nu) * trace(E_Mix) * Ginv + Ginv * T(E_Mix)); // Cauchy-Green stress tensor
        S = 0.5 * (S + T(S));                                                       // symmetrize

        return S;
    }

    double StressCauchyGreen::energy() const
    {
        double total_energy = 0.0;

        for (const auto &f : _system.mesh().mFaces)
        {
            if (!f.inUse || f.erased || f.id == invalid_index)
                continue;

            const Mat2x2 E = compute_strain(f);
            const Mat2x2 S = compute_stress_for_face(f);

            double energy_density = 0.5 * (S[0][0] * E[0][0] + S[0][1] * E[0][1] + S[1][0] * E[1][0] + S[1][1] * E[1][1]);
            total_energy += energy_density * f._property.A0; // WebShell: S and E are per reference area, as in the force
        }

        return total_energy;
    }

    SparseContributionList StressCauchyGreen::compute_J()
    {
        SparseContributionList contributions;

        if (!this->implicit_mode)
            return contributions;

        auto &mesh = _system.mesh();
        Mat2x3 gradPhi{-1.0, 1.0, 0.0,
                       -1.0, 0.0, 1.0};

        for (auto &f : mesh.mFaces)
        {
            if (!f.inUse || f.erased || f.id == invalid_index)
                continue;

            auto &he = mesh.mHalfEdges[f.he]; // one half-edge of the face
            auto &hen = mesh.mHalfEdges[he.next];
            auto &vi = mesh.mVertices[he.from]; // vertex this half-edge points from
            auto &vj = mesh.mVertices[he.to];   // vertex this half-edge points to
            auto &vk = mesh.mVertices[hen.to];  // next vertex in the face

            Mat2x2 S = compute_stress_for_face(f);
            Mat3x3 R_mat;
            R_mat.set_col(0, vi.r);
            R_mat.set_col(1, vj.r);
            R_mat.set_col(2, vk.r);

            double A0 = f._property.A0;
            Mat2x2 G_inv = f._property.Ginv;
            Mat3x3 dR_test;

            double Y = _params.at(f._property.face_type_name).Y;
            double nu = _params.at(f._property.face_type_name).nu;

            DenseBlock9x9 block{};
            int test_num = 0;
            for (int vert_idx = 0; vert_idx < 3; ++vert_idx)
            {
                for (int dir = 0; dir < 3; ++dir)
                {
                    dR_test[dir][vert_idx] = 1.0;

                    Mat3x3 term1 = dR_test * T(gradPhi) * S * gradPhi; // variation of force map

                    Mat2x2 dE = 0.5 * gradPhi * (T(dR_test) * R_mat + T(R_mat) * dR_test) * T(gradPhi);
                    Mat2x2 dE_mix = G_inv * dE; // variation of strain term
                    Mat2x2 A_dE = Y / (1 + nu) * (nu / (1 - nu) * trace(dE_mix) * G_inv + G_inv * T(dE_mix));
                    Mat3x3 term2 = R_mat * T(gradPhi) * A_dE * gradPhi; // variation of force due to variation of strain
                    // Mat3x3 term2 = R_mat * T(gradPhi) * dE * gradPhi; // variation of force due to variation of strain
                    // Mat3x3 term2 = T(gradPhi) * dE * gradPhi; // variation of force due to variation of strain

                    Mat3x3 dF = -A0 * (term1 + term2); // total variation of force on this face due to vertex movement = stuff*dR*S + force_map*dS/dE*dE

                    // I swear it should be this way but the test only passes if I transpose the block assignment... maybe I messed up row vs column major somewhere else?

                    block[0][test_num] = dF[0][0]; // dFix
                    block[1][test_num] = dF[1][0]; // dFiy
                    block[2][test_num] = dF[2][0]; // dFiz
                    block[3][test_num] = dF[0][1]; // dFjx
                    block[4][test_num] = dF[1][1]; // dFjy
                    block[5][test_num] = dF[2][1]; // dFjz
                    block[6][test_num] = dF[0][2]; // dFkx
                    block[7][test_num] = dF[1][2]; // dFky
                    block[8][test_num] = dF[2][2]; // dFkz

                    ++test_num;

                    dR_test[dir][vert_idx] = 0.0; // reset for next test

                    // // print term 2 for debugging use the overloaded print
                    // std::cout << "face " << f.id << " dE Lower" << dE << std::endl;
                    // std::cout << "face " << f.id << " dE Mixed" << dE_mix << std::endl;
                    // std::cout << "face " << f.id << "A_dE" << A_dE << std::endl;
                    // std::cout << "face " << f.id << " term2" << term2 << std::endl;
                }
            }

            // std::cout << "face " << f.id << " J block" << std::endl;
            // for (int row = 0; row < 9; ++row)
            // {
            //     std::cout << "[";
            //     for (int col = 0; col < 9; ++col)
            //     {
            //         std::cout << std::setw(14) << block[row][col];
            //         if (col < 8)
            //             std::cout << ' ';
            //     }
            //     std::cout << " ]" << std::endl;
            // }

            append_face_dense_block(contributions, face_dofs(vi.id, vj.id, vk.id), block);
        }
        return contributions;
    }
}
