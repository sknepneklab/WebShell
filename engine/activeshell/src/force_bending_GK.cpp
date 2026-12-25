
#include "force_bending_GK.hpp"

namespace AS
{
    void ForceBendingGK::compute()
    {
        auto &mesh = _system.mesh();
        auto &verts = mesh.mVertices;

        // Bending force on each vertex p
        for (auto &vi : verts)
        {
            if (!vi.inUse)
                continue;

            Vec3 F = Vec3{}; // total bending force on i

            // Loop over neighbors of i (i.e. vertices opposite i in adjacent faces)
            for (int he_id : mesh.vertex_he_ring(vi.id))
            {
                int vp_id = mesh.mHalfEdges[he_id].to;
                VertexT &vp = mesh.mVertices[vp_id];
                if (vp.boundary)
                    continue; // WebShell: no curvature at the boundary
                // f_id = mesh.mHalfEdges[he_id].face;

                double kappa_p = _params.at(vp._property.vert_type_name).kappa;
                double H0_p = _params.at(vp._property.vert_type_name).H0;

                double H_p = vp.H_GK;
                double delH = H_p - H0_p;
                double A_p = vp.voro_area;

                Vec3 grad_A_p = compute_grad_dual_area(vp_id, vi.id);
                Vec3 grad_H_p = compute_grad_H_GK(vp_id, vi.id);

                Vec3 F_contrib = kappa_p * delH * grad_H_p * A_p + 0.5 * kappa_p * delH * delH * grad_A_p;
                F -= F_contrib;
            }

            // self-contribution from vertex
            if (!vi.boundary) // WebShell: no curvature at the boundary
            {

            double kappa_p = _params.at(vi._property.vert_type_name).kappa;
            double H0_p = _params.at(vi._property.vert_type_name).H0;

            double H_p = vi.H_GK;
            double delH = H_p - H0_p;
            double A_p = vi.voro_area;

            Vec3 grad_A_p = compute_grad_dual_area(vi.id, vi.id);
            Vec3 grad_H_p = compute_grad_H_GK(vi.id, vi.id);

            Vec3 F_contrib = kappa_p * delH * grad_H_p * A_p + 0.5 * kappa_p * delH * delH * grad_A_p;
            F -= F_contrib;
            }

            // WebShell: slow, and nobody asks for it here. _system.add_vertex_force_component(vi.id, this->name(), F);
            vi._property.force += F;
        }
    }

    double ForceBendingGK::energy() const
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
            const double delH = v.H_GK - H0;
            const double eng = 0.5 * kappa * delH * delH * v.voro_area;
            _system.add_vertex_energy_component(v.id, this->name(), eng);
            total_energy += eng;
        }

        return total_energy;
    }

    // computes numerator of cotangent weight for edge oppsite vertex vp in face f
    // called S_f in notes
    double ForceBendingGK::compute_S_f(int vp_id, int f_id) const
    {
        auto &mesh = _system.mesh();

        if (!mesh.validVertexIndex(vp_id) || !mesh.validFaceIndex(f_id))
            throw std::runtime_error("compute_S_f: invalid vertex or face index");

        const FaceT &f = mesh.mFaces[f_id];
        const HalfEdgeT &he0 = mesh.mHalfEdges[f.he];
        const HalfEdgeT &he1 = mesh.getHalfEdge(he0.next);
        const HalfEdgeT &he2 = mesh.getHalfEdge(he1.next);

        int v0_id = he0.from;
        int v1_id = he1.from;
        int v2_id = he2.from;

        int vq_id = invalid_index;
        int vr_id = invalid_index;
        if (vp_id == v0_id)
        {
            vq_id = v1_id;
            vr_id = v2_id;
        }
        else if (vp_id == v1_id)
        {
            vq_id = v2_id;
            vr_id = v0_id;
        }
        else if (vp_id == v2_id)
        {
            vq_id = v0_id;
            vr_id = v1_id;
        }
        else
        {
            throw std::runtime_error("S_f: vertex not part of face");
        }

        if (vq_id == invalid_index || vr_id == invalid_index)
            throw std::runtime_error("S_f: invalid vertex in face");

        Vec3 e_pq = mesh.mVertices[vq_id].r - mesh.mVertices[vp_id].r;
        Vec3 e_qr = mesh.mVertices[vr_id].r - mesh.mVertices[vq_id].r;
        Vec3 e_rp = mesh.mVertices[vp_id].r - mesh.mVertices[vr_id].r;

        double epq_len2 = e_pq.len2();
        double erp_len2 = e_rp.len2();
        double dot_qr_rp = e_qr.dot(e_rp);
        double dot_pq_qr = e_pq.dot(e_qr);

        double Sf = -epq_len2 * dot_qr_rp - erp_len2 * dot_pq_qr;

        return Sf;
    }

    Vec3 ForceBendingGK::compute_grad_S_f(int vp_id, int vi_id, int f_id) const
    {
        auto &mesh = _system.mesh();

        if (!mesh.validVertexIndex(vp_id) || !mesh.validVertexIndex(vi_id) || !mesh.validFaceIndex(f_id))
            throw std::runtime_error("grad_S_f: invalid vertex or face index");

        const FaceT &f = mesh.mFaces[f_id];
        const HalfEdgeT &he0 = mesh.mHalfEdges[f.he];
        const HalfEdgeT &he1 = mesh.getHalfEdge(he0.next);
        const HalfEdgeT &he2 = mesh.getHalfEdge(he1.next);

        int v0_id = he0.from;
        int v1_id = he1.from;
        int v2_id = he2.from;

        int vq_id = invalid_index;
        int vr_id = invalid_index;
        if (vp_id == v0_id)
        {
            vq_id = v1_id;
            vr_id = v2_id;
        }
        else if (vp_id == v1_id)
        {
            vq_id = v2_id;
            vr_id = v0_id;
        }
        else if (vp_id == v2_id)
        {
            vq_id = v0_id;
            vr_id = v1_id;
        }
        else
        {
            throw std::runtime_error("grad_S_f: vertex not part of face");
        }

        if (vq_id == invalid_index || vr_id == invalid_index)
            throw std::runtime_error("grad_S_f: invalid vertex in face");

        Vec3 e_pq = mesh.mVertices[vq_id].r - mesh.mVertices[vp_id].r;
        Vec3 e_qr = mesh.mVertices[vr_id].r - mesh.mVertices[vq_id].r;
        Vec3 e_rp = mesh.mVertices[vp_id].r - mesh.mVertices[vr_id].r;

        double e_pq_len2 = e_pq.len2();
        double e_rp_len2 = e_rp.len2();
        double dot_qr_rp = e_qr.dot(e_rp);
        double dot_pq_qr = e_pq.dot(e_qr);

        Vec3 dS;

        if (vi_id == vp_id)
        {
            dS = (2.0 * dot_qr_rp * e_pq - e_pq_len2 * e_qr - 2.0 * dot_pq_qr * e_rp + e_rp_len2 * e_qr);
        }
        else if (vi_id == vq_id)
        {
            dS = (-2.0 * dot_qr_rp * e_pq + e_pq_len2 * e_rp - e_rp_len2 * (e_qr - e_pq));
        }
        else if (vi_id == vr_id)
        {
            dS = (-e_pq_len2 * (e_rp - e_qr) + 2.0 * dot_pq_qr * e_rp - e_rp_len2 * e_pq);
        }
        else
        {
            throw std::runtime_error("grad_S_f: vertex not part of face");
        }

        return dS;
    }

    Vec3 ForceBendingGK::compute_grad_dual_area_contrib(int vp_id, int vi_id, int f_id) const
    {
        auto &mesh = _system.mesh();

        if (!mesh.validVertexIndex(vi_id) || !mesh.validFaceIndex(f_id))
            throw std::runtime_error("voro_area: invalid vertex or face index");

        const FaceT &f = mesh.mFaces[f_id];
        const HalfEdgeT &he0 = mesh.mHalfEdges[f.he];
        const HalfEdgeT &he1 = mesh.getHalfEdge(he0.next);
        const HalfEdgeT &he2 = mesh.getHalfEdge(he1.next);

        int v0_id = he0.from;
        int v1_id = he1.from;
        int v2_id = he2.from;

        int vq_id = invalid_index;
        int vr_id = invalid_index;
        if (vp_id == v0_id)
        {
            vq_id = v1_id;
            vr_id = v2_id;
        }
        else if (vp_id == v1_id)
        {
            vq_id = v2_id;
            vr_id = v0_id;
        }
        else if (vp_id == v2_id)
        {
            vq_id = v0_id;
            vr_id = v1_id;
        }
        else
        {
            throw std::runtime_error("voro_area: vertex not part of face");
        }

        if (vq_id == invalid_index || vr_id == invalid_index)
            throw std::runtime_error("voro_area: invalid vertex in face");

        // Check for obtuse angles and return appropriate area as defined by Meyer et al. 2002 (https://www.cis.upenn.edu/~cis6100/Desbrun-diffGeoOps.pdf)
        if (!mesh.check_vertex_acute(f_id, vp_id))
            return mesh.grad_A_face(f_id, vi_id) / 2;

        if (!mesh.check_vertex_acute(f_id, vq_id) || !mesh.check_vertex_acute(f_id, vr_id))
            return mesh.grad_A_face(f_id, vi_id) / 4;

        // If all angles are acute, use the full Voronoi contribution

        double A_f = f.area;
        Vec3 grad_face = mesh.grad_A_face(f_id, vi_id);
        double Sf = compute_S_f(vp_id, f_id);
        Vec3 grad_Sf = compute_grad_S_f(vp_id, vi_id, f_id);

        Vec3 grad_dual_A = (1.0 / (16.0 * A_f)) * grad_Sf - (Sf / (16.0 * A_f * A_f)) * grad_face;

        return grad_dual_A;
    }

    Vec3 ForceBendingGK::compute_grad_dual_area(int vp_id, int vi_id) const
    {
        auto &mesh = _system.mesh();

        if (!mesh.validVertexIndex(vi_id))
            throw std::runtime_error("grad_dual_area: invalid vertex index");

        Vec3 grad_A = Vec3{0.0, 0.0, 0.0};

        for (int he_id : mesh.vertex_he_ring(vp_id))
        {
            const HalfEdgeT &he = mesh.mHalfEdges[he_id];
            int f_id = he.face;
            // FaceT &f = mesh.mFaces[f_id];
            // skip if vi is not part of this face
            if (!vertex_in_face(vi_id, f_id))
                continue;

            grad_A += compute_grad_dual_area_contrib(vp_id, vi_id, f_id);
        }

        return grad_A;
    }

    Vec3 ForceBendingGK::compute_grad_cotangent(int vr_id, int vi_id, int f_id) const
    {
        auto &mesh = _system.mesh();

        if (!mesh.validVertexIndex(vi_id) || !mesh.validFaceIndex(f_id))
            throw std::runtime_error("grad_cotangent: invalid vertex or face index");

        FaceT &f = mesh.mFaces[f_id];
        int v0_id = mesh.mHalfEdges[f.he].from;
        int v1_id = mesh.mHalfEdges[f.he].to;
        int v2_id = mesh.mHalfEdges[mesh.mHalfEdges[f.he].next].to;

        int vp_id = invalid_index;
        int vq_id = invalid_index;
        if (vr_id == v0_id)
        {
            vp_id = v1_id;
            vq_id = v2_id;
        }
        else if (vr_id == v1_id)
        {
            vp_id = v2_id;
            vq_id = v0_id;
        }
        else if (vr_id == v2_id)
        {
            vp_id = v0_id;
            vq_id = v1_id;
        }
        else
        {
            throw std::runtime_error("grad_cotangent: vertex not part of face");
        }

        Vec3 e_qr = mesh.mVertices[vr_id].r - mesh.mVertices[vq_id].r;
        Vec3 e_rp = mesh.mVertices[vp_id].r - mesh.mVertices[vr_id].r;

        double numerator = -e_qr.dot(e_rp);

        Vec3 grad_numer;
        if (vi_id == vq_id)
            grad_numer = e_rp;
        else if (vi_id == vp_id)
            grad_numer = -e_qr;
        else if (vi_id == vr_id)
            grad_numer = e_qr - e_rp;
        else
            grad_numer = Vec3{0.0, 0.0, 0.0};

        double A_f = f.area;
        Vec3 grad_A_f = mesh.grad_A_face(f_id, vi_id);

        Vec3 grad_cotan = grad_numer / (2.0 * A_f) - (numerator / (2.0 * A_f * A_f)) * grad_A_f;
        return grad_cotan;
    }

    Mat3x3 ForceBendingGK::compute_grad_lap_R(int vp_id, int vi_id) const
    {
        auto &mesh = _system.mesh();

        if (!mesh.validVertexIndex(vi_id))
            throw std::runtime_error("grad_lap_R: invalid vertex index");

        Mat3x3 lap_term;

        for (int he_id : mesh.vertex_he_ring(vp_id))
        {

            HalfEdgeT &he = mesh.mHalfEdges[he_id];
            HalfEdgeT &he_pair = mesh.mHalfEdges[he.pair];
            int f_id = he.face;
            int f_pair_id = he_pair.face;
            double w_pq = he.laplace_weight;
            Vec3 grad_weight;
            int vq_id = he.to;
            int vk_id = mesh.mHalfEdges[he.next].to;
            int vk_pair_id = mesh.mHalfEdges[he_pair.next].to;

            if (vertex_in_face(vi_id, f_id))
            {
                grad_weight += compute_grad_cotangent(vk_id, vi_id, f_id) / 2.0;
            }
            if (vertex_in_face(vi_id, f_pair_id))
            {
                grad_weight += compute_grad_cotangent(vk_pair_id, vi_id, f_pair_id) / 2.0;
            }

            double sign = 0.0;
            if (vi_id == vq_id)
                sign = 1.0;
            else if (vi_id == vp_id)
                sign = -1.0;
            Vec3 dr = mesh.mVertices[vq_id].r - mesh.mVertices[vp_id].r;
            Mat3x3 contrib1 = outer(grad_weight, dr);
            Mat3x3 contrib2 = sign * w_pq * AS::eye<3>();
            lap_term += contrib1 + contrib2;
        }

        double A_p = mesh.mVertices[vp_id].voro_area;
        lap_term = lap_term / A_p;
        Vec3 grad_A_p = compute_grad_dual_area(vp_id, vi_id);
        Vec3 lap_R = mesh.lap_R(vp_id);
        Mat3x3 area_term = -outer(lap_R, grad_A_p) / A_p;
        Mat3x3 grad_lapR = T(lap_term) + area_term;

        return grad_lapR;
    }

    Mat3x3 ForceBendingGK::compute_grad_vertex_normal(int vp_id, int vi_id) const
    {

        auto &mesh = _system.mesh();

        if (!mesh.validVertexIndex(vi_id))
            throw std::runtime_error("grad_vertex_normal: invalid vertex index");

        Vec3 N_p = mesh.mVertices[vp_id].n_mixed;

        // WebShell: n_mixed is the normalised sum S of A_f n_f, so its derivative is (1 - n n^T) dS / |S|.
        Mat3x3 term1;
        Vec3 S;

        for (int he_id : mesh.vertex_he_ring(vp_id))
        {
            HalfEdgeT &he = mesh.mHalfEdges[he_id];
            int f_id = he.face;
            Vec3 N_f = mesh.mFaces[f_id].n;
            double A_p_f = mesh.dual_area_contrib(vp_id, f_id);
            S += A_p_f * N_f;
            if (vertex_in_face(vi_id, f_id))
            {
                Vec3 grad_A_p_f = compute_grad_dual_area_contrib(vp_id, vi_id, f_id);
                Mat3x3 grad_N_f = mesh.grad_face_norm(f_id, vi_id);
                term1 += outer(N_f, grad_A_p_f) + A_p_f * grad_N_f;
            }
        }
        Mat3x3 grad_N_p = (term1 - outer(N_p, T(term1) * N_p)) / S.len();

        return grad_N_p;
    }

    Vec3 ForceBendingGK::compute_grad_H_GK(int vp_id, int vi_id) const
    {
        auto &mesh = _system.mesh();
        if (!mesh.validVertexIndex(vi_id))
            throw std::runtime_error("grad_H_GK: invalid vertex index");
        Vec3 grad_H = Vec3{0.0, 0.0, 0.0};

        Vec3 N_p = mesh.mVertices[vp_id].n_mixed;
        Vec3 LapR_p = mesh.lap_R(vp_id);

        Mat3x3 grad_lapR_p = compute_grad_lap_R(vp_id, vi_id);
        Mat3x3 grad_N_p = compute_grad_vertex_normal(vp_id, vi_id);

        grad_H = (T(grad_lapR_p) * N_p + T(grad_N_p) * LapR_p) / 2.0;

        return grad_H;
    }

}