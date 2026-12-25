#include "force_bending_star_perp.hpp"

#include <unordered_map>

namespace AS
{
    void ForceBendingStarPerp::compute()
    {
        auto &mesh = _system.mesh();
        auto &verts = mesh.mVertices;

        // Bending force on each vertex p
        for (auto &vp : verts)
        {
            if (!vp.inUse)
                continue;

            const int p_id = vp.id;
            const double kappap = _params.at(vp._property.vert_type_name).kappa;
            const double H0p = _params.at(vp._property.vert_type_name).H0;
            const double delHp = vp.H_brakke - H0p;

            Vec3 F = Vec3{}; // total bending force on p

            // --- Self contribution: i = p ---

            const Vec3 &gradVp = vp.gradV;
            const Vec3 &gradAp = vp.gradA;
            const double len2Vp = gradVp.len2();

            if (len2Vp > 0.0 && kappap != 0.0 && !vp.boundary) // WebShell: no curvature at the boundary
            {
                // Global Hessian blocks for area and volume at (p,p)
                const Mat3x3 HessA_PP = mesh.HessA(p_id, p_id);
                const Mat3x3 HessV_PP = mesh.HessV(p_id, p_id);

                // ∇_p H_p
                const Vec3 gradHp =
                    (0.5 / len2Vp) *
                    (T(HessA_PP) * gradVp +
                     T(HessV_PP) * (gradAp - 4.0 * vp.H_brakke * gradVp));

                // Contribution of vertex-p bending energy to force on p
                F += -(0.5 / 3.0) * kappap * delHp * delHp * gradAp // divide by 3 since area per vertex
                     - kappap * delHp * vp.bary_area * gradHp;
            }

            // --- Neighbour contributions: i in N(p) ---

            // Loop over half-edges out of p; each gives a neighbour i
            for (auto he : mesh.vertex_he_ring(p_id))
            {
                const int i_id = mesh.mHalfEdges[he].to;
                if (i_id == p_id)
                    continue; // paranoia, should not happen

                const VertexT &vi = mesh.mVertices[i_id];

                if (!vi.inUse || vi.boundary) // WebShell: no curvature at the boundary
                    continue;

                const double kappai = _params.at(vi._property.vert_type_name).kappa;
                if (kappai == 0.0)
                    continue;

                const double H0i = _params.at(vi._property.vert_type_name).H0;
                const double delHi = vi.H_brakke - H0i;

                const Vec3 &gradVi = vi.gradV;
                const Vec3 &gradAi = vi.gradA;
                const double len2Vi = gradVi.len2();

                if (len2Vi <= 0.0)
                    continue; // skip degenerate cases

                // Global mixed Hessian blocks (p,i)
                const Mat3x3 HessA_Pi = mesh.HessA(p_id, i_id);
                const Mat3x3 HessV_Pi = mesh.HessV(p_id, i_id);

                // ∇_p H_i using mixed Hessians (p,i)
                const Vec3 gradHi_p =
                    (0.5 / len2Vi) *
                    (T(HessA_Pi) * gradVi +
                     T(HessV_Pi) * (gradAi - 4.0 * vi.H_brakke * gradVi));

                Vec3 gradAp_i = mesh.grad_area_verts(p_id, i_id); // ∇_p A_i
                // Contribution of vertex-i bending energy to force on p
                F += -0.5 * kappai * delHi * delHi * gradAp_i - kappai * delHi * vi.bary_area * gradHi_p;
            }

            // WebShell: slow, and nobody asks for it here. _system.add_vertex_force_component(p_id, this->name(), F);
            vp._property.force += F;
        }
    }

    SparseContributionList ForceBendingStarPerp::compute_J() // implemnted by copilot, but esentially just builds the sparse matrix for the bi-Laplacian term in the force
    // works byut computing the rows of of laplace and then multiplying them together to get the bi-laplace rows, which are then added to the sparse contribution list with the appropriate kappa factor
    {
        SparseContributionList contributions;

        if (!this->implicit_mode)
            return contributions;

        auto &mesh = _system.mesh();
        auto &verts = mesh.mVertices;
        const int nv = static_cast<int>(verts.size());
        // constexpr double area_eps = 1e-12;

        // Build one row of the discrete Laplace operator L (row-oriented):
        // returns a map { col -> L_row,col } where
        //   L_row,col = w_row,col / A_row  for col != row
        //   L_row,row = -sum_{col!=row} w_row,col / A_row
        // (w = cotan half-edge weight, A = voronoi area)
        // Note: this returns a ROW, not a column — later we use rows of other
        // vertices to obtain the needed L_jk entries .
        auto build_laplace_row = [&](int vid)
        {
            std::unordered_map<int, double> row;
            if (vid < 0 || vid >= nv)
                throw std::runtime_error("build_laplace_row: invalid vertex index");

            const auto &v = verts[vid];
            if (!v.inUse)
                return row;

            double sum_w = 0.0;
            for (int he : mesh.vertex_he_ring(vid))
            {
                int vj = mesh.mHalfEdges[he].to;
                if (vj < 0 || vj >= nv || !verts[vj].inUse)
                    continue;

                double w = mesh.mHalfEdges[he].laplace_weight;
                if (w == 0.0)
                    continue;

                row[vj] += w / v.voro_area;
                sum_w += w;
            }

            if (sum_w != 0.0)
                row[vid] += -sum_w / v.voro_area;

            return row;
        };

        // Outer loop: build bilaplacian row-by-row. 'i' is the target row index
        // for B = L * L (applied as M^{-1}L M^{-1}L in our frozen-geometry form).
        // We compute B_i* (the i-th row) by summing over intermediate j:
        //   B_{i,k} = sum_j L_{i,j} * L_{j,k}
        // This requires accessing row i (L_i*) and, for each nonzero j in that
        // row, accessing row j (L_j*) — hence the three nested loops below.
        for (int i = 0; i < nv; ++i)
        {
            const auto &vi = verts[i];
            if (!vi.inUse)
                continue;

            const double kappa = _params.at(vi._property.vert_type_name).kappa;
            if (kappa == 0.0)
                continue;

            const auto lap_i = build_laplace_row(i);
            if (lap_i.empty())
                continue;

            std::unordered_map<int, double> bi_row;

            // Inner loops: for each nonzero column j in row i (L_{i,j}), we
            // fetch row j (L_j*) and accumulate lij * L_jk into the temporary
            // bilaplacian row bi_row[k]. Conceptually this implements
            //   B_{i,k} += L_{i,j} * L_{j,k}
            // Note: we intentionally call build_laplace_row(j) to get row j.
            // This is a row·column composition implemented by using rows only
            // (no assumption that L is symmetric).
            for (const auto &ij : lap_i)
            {
                const int j = ij.first;
                const double lij = ij.second;
                if (lij == 0.0)
                    continue;

                // get row j → elements L_{j,k}
                const auto lap_j = build_laplace_row(j);
                for (const auto &jk : lap_j)
                    bi_row[jk.first] += lij * jk.second;
            }

            // Map the scalar bilaplacian entries into the 3D vector DOFs.
            // We use the convention F ~ -kappa * Delta^2 r, so include the
            // -kappa factor here when emitting triplets. Each scalar entry
            // becomes a 3x3 diagonal block (x,y,z components decoupled).
            // (If you plan to reuse these rows extensively, consider caching
            // laplace rows to avoid recomputation of build_laplace_row(j).)
            // F ~ -kappa * Delta^2 r
            for (const auto &ik : bi_row)
            {
                const int k = ik.first;
                const double val = -kappa * ik.second;
                if (val == 0.0)
                    continue;

                for (int comp = 0; comp < 3; ++comp)
                {
                    contributions.push_back(SparseContribution{
                        dof_index(i, comp),
                        dof_index(k, comp),
                        val});
                }
            }
        }

        return contributions;
    }

    double ForceBendingStarPerp::energy() const
    {
        double total_energy = 0.0;
        auto &mesh = _system.mesh();
        auto &verts = mesh.mVertices;

        for (const auto &v : verts)
        {
            if (!v.inUse || v.boundary) // WebShell: no curvature at the boundary
                continue;
            const double kappa = _params.at(v._property.vert_type_name).kappa;
            const double H0 = _params.at(v._property.vert_type_name).H0;
            const double delH = v.H_brakke - H0;
            const double eng = 0.5 * kappa * delH * delH * v.bary_area;
            _system.add_vertex_energy_component(v.id, this->name(), eng);
            total_energy += eng;
        }

        return total_energy;
    }

}