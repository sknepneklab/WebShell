#pragma once

#include "mesh_structs.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace AS
{
    inline constexpr double reference_compatibility_tolerance = 1e-10;

    // Raised when stored face reference metrics violate shared-edge compatibility
    // (or are invalid) while compatibility enforcement is promised.
    struct ReferenceCompatibilityError : std::invalid_argument
    {
        using std::invalid_argument::invalid_argument;
    };

    struct ReferenceMetric
    {
        Mat2x2 G, Ginv;
        double area;
    };

    // Squared reference edge lengths for an ordered face (i, j, k), ordered as
    // s_T = (s_ij, s_ik, s_jk)^T in basis order or (s_ij, s_jk, s_ik) around i->j->k->i.
    struct SquaredEdgeLengths
    {
        double ij = 0.0; // bar(l)_ij^2 = G_11
        double ik = 0.0; // bar(l)_ik^2 = G_22
        double jk = 0.0; // bar(l)_jk^2 = G_11 + G_22 - 2 G_12

        // Ordered (ij, ik, jk) as in s_T = (s_ij, s_ik, s_jk)^T.
        constexpr std::array<double, 3> in_basis_order() const { return {ij, ik, jk}; }

        // Ordered (ij, jk, ki) along the anticlockwise half-edge cycle i->j->k->i.
        constexpr std::array<double, 3> in_cycle_order() const { return {ij, jk, ik}; }

        constexpr double max() const { return std::max({ij, ik, jk}); }
    };

    inline SquaredEdgeLengths squared_edge_lengths(const Mat2x2 &G)
    {
        return {G[0][0], G[1][1], G[0][0] + G[1][1] - 2.0 * G[0][1]};
    }

    // Reconstruct bar(g)_F from (s_ij, s_ik, s_jk) via the cosine rule.
    inline Mat2x2 metric_from_squared_lengths(double s_ij, double s_ik, double s_jk)
    {
        const double g12 = 0.5 * (s_ij + s_ik - s_jk);
        return Mat2x2{s_ij, g12, g12, s_ik};
    }

    // Realised 2x2 metric tensor g_ab = a_a . a_b computed directly from live face vertices,
    // matching Mesh::get_metric_tensor without depending on cached f->g state.
    template <typename FaceHandleT>
    inline Mat2x2 face_realised_metric(const FaceHandleT &f)
    {
        const auto h0 = f.he();
        const auto h1 = h0.next();
        const Vec3 r0 = h0.from().r();
        const Vec3 a1 = h0.to().r() - r0;
        const Vec3 a2 = h1.to().r() - r0;
        const double g01 = a1.dot(a2);
        return Mat2x2{a1.dot(a1), g01, g01, a2.dot(a2)};
    }

    // Principal stretches (lambda_1 >= lambda_2 >= 0) from eigenvalues of G^{-1} g.
    inline std::pair<double, double> principal_stretches(const Mat2x2 &Ginv, const Mat2x2 &g)
    {
        const Mat2x2 M = Ginv * g;
        const double mean = 0.5 * (M[0][0] + M[1][1]);
        const double det_m = det(M);
        const double rad = std::sqrt(std::max(0.0, mean * mean - det_m));
        return {std::sqrt(std::max(0.0, mean + rad)), std::sqrt(std::max(0.0, mean - rad))};
    }

    inline double area_stretch(double A0, const Mat2x2 &g)
    {
        const double det_g = det(g);
        const double a = (det_g > 0.0) ? 0.5 * std::sqrt(det_g) : 0.0;
        return (A0 > 0.0) ? (a / A0) : 0.0;
    }

    inline double shear_stretch(const Mat2x2 &Ginv, const Mat2x2 &g)
    {
        const auto [l1, l2] = principal_stretches(Ginv, g);
        return (l2 > 0.0) ? (l1 / l2 - 1.0) : 0.0;
    }

    template <typename VertexHandleT>
    inline std::pair<double, double> reference_vertex_curvature(const VertexHandleT &v)
    {
        double angle_sum = 0.0;
        double ref_bary_area = 0.0;
        for (const auto &he : v.ring())
        {
            const auto f = he.face();
            if (!f.valid())
                continue;
            const auto h0 = f.he();
            const auto h1 = h0.next();
            const auto h2 = h1.next();
            const std::array<decltype(h0), 3> f_hes{h0, h1, h2};
            const auto s = squared_edge_lengths(f.property().G).in_cycle_order();
            int k = -1;
            for (int idx = 0; idx < 3; ++idx)
                if (f_hes[idx] == he)
                    k = idx;
            if (k < 0)
                continue;
            const double a2 = s[k];
            const double b2 = s[(k + 2) % 3];
            const double c2 = s[(k + 1) % 3];
            if (a2 <= 0.0 || b2 <= 0.0)
                continue;
            const double cos_theta = std::clamp((a2 + b2 - c2) / (2.0 * std::sqrt(a2 * b2)), -1.0, 1.0);
            angle_sum += std::acos(cos_theta);
            ref_bary_area += f.property().A0 / 3.0;
        }
        const double deficit = (v.boundary() ? M_PI : 2.0 * M_PI) - angle_sum;
        const double k_ref = (ref_bary_area > 0.0) ? (deficit / ref_bary_area) : 0.0;
        return {deficit, k_ref};
    }

    template <typename FaceHandleT>
    inline double face_max_reference_incompatibility(const FaceHandleT &f)
    {
        const auto h0 = f.he();
        const auto h1 = h0.next();
        const auto h2 = h1.next();
        const std::array<decltype(h0), 3> hes{h0, h1, h2};
        const auto lengths_f = squared_edge_lengths(f.property().G);
        const auto s_f = lengths_f.in_cycle_order();
        double max_rel = 0.0;
        for (int k = 0; k < 3; ++k)
        {
            const auto pair = hes[k].pair();
            if (!pair.valid())
                continue;
            const auto nf = pair.face();
            if (!nf.valid())
                continue;
            const auto nh0 = nf.he();
            const auto nh1 = nh0.next();
            const auto nh2 = nh1.next();
            const std::array<decltype(nh0), 3> nhes{nh0, nh1, nh2};
            const auto lengths_nf = squared_edge_lengths(nf.property().G);
            const auto s_nf = lengths_nf.in_cycle_order();
            for (int m = 0; m < 3; ++m)
            {
                if (nhes[m] == pair)
                {
                    const double floor = 64.0 * std::numeric_limits<double>::epsilon() *
                                         std::max(lengths_f.max(), lengths_nf.max());
                    const double denom = std::max({std::abs(s_f[k]), std::abs(s_nf[m]), floor});
                    if (denom > 0.0)
                        max_rel = std::max(max_rel, std::abs(s_f[k] - s_nf[m]) / denom);
                    break;
                }
            }
        }
        return max_rel;
    }

    // Look up a face's three squared reference edge lengths (stored in stored_order)
    // for a permuted vertex ordering requested_order = (q0, q1, q2), returning
    // (s_{q0,q1}, s_{q0,q2}, s_{q1,q2}) directly by undirected vertex pair.
    template <typename Index>
    inline SquaredEdgeLengths squared_edge_lengths_in_order(
        const Mat2x2 &G,
        const std::array<Index, 3> &stored_order,
        const std::array<Index, 3> &requested_order)
    {
        if (!std::is_permutation(stored_order.begin(), stored_order.end(), requested_order.begin()) ||
            stored_order[0] == stored_order[1] || stored_order[0] == stored_order[2] || stored_order[1] == stored_order[2])
            throw std::invalid_argument("squared_edge_lengths_in_order: vertex orders do not refer to the same face");

        const SquaredEdgeLengths stored = squared_edge_lengths(G);
        auto same_edge = [](Index u0, Index v0, Index u1, Index v1)
        {
            return (u0 == u1 && v0 == v1) || (u0 == v1 && v0 == u1);
        };
        auto lookup = [&](Index u, Index v) -> double
        {
            if (same_edge(u, v, stored_order[0], stored_order[1]))
                return stored.ij;
            if (same_edge(u, v, stored_order[0], stored_order[2]))
                return stored.ik;
            if (same_edge(u, v, stored_order[1], stored_order[2]))
                return stored.jk;
            throw std::invalid_argument("squared_edge_lengths_in_order: edge missing from face");
        };

        return {
            lookup(requested_order[0], requested_order[1]),
            lookup(requested_order[0], requested_order[2]),
            lookup(requested_order[1], requested_order[2])};
    }

    // Validate symmetry and positive definiteness once at reference-state boundaries;
    // normalising by max |G_ab| avoids overflow/underflow when computing det(G).
    inline ReferenceMetric checked_reference_metric(const Mat2x2 &input)
    {
        double scale = 0.0;
        for (const auto &row : input.data)
            for (double x : row)
            {
                if (!std::isfinite(x))
                    throw std::invalid_argument("Reference metric must be finite");
                scale = std::max(scale, std::abs(x));
            }
        if (scale <= 0.0)
            throw std::invalid_argument("Reference metric must be positive definite");
        const Mat2x2 n = input / scale;
        if (std::abs(n[0][1] - n[1][0]) > 64.0 * std::numeric_limits<double>::epsilon())
            throw std::invalid_argument("Reference metric must be symmetric");

        const double b = 0.5 * (n[0][1] + n[1][0]);
        const double d = std::fma(n[0][0], n[1][1], -b * b);
        if (n[0][0] <= 0.0 || n[1][1] <= 0.0 || !std::isfinite(d) || d <= 0.0)
            throw std::invalid_argument("Reference metric must be positive definite");

        ReferenceMetric result;
        result.G = input;
        if (input[0][1] != input[1][0])
            result.G[0][1] = result.G[1][0] = b * scale;
        result.Ginv = (Mat2x2{n[1][1], -b, -b, n[0][0]} / d) / scale;

        result.area = (0.5 * std::sqrt(d)) * scale;

        for (const auto &row : result.Ginv.data)
            for (double x : row)
                if (!std::isfinite(x))
                    throw std::invalid_argument("Reference metric inverse is not representable");

        if (!std::isfinite(result.area) || result.area <= 0.0)
            throw std::invalid_argument("Reference metric area is not representable");
        return result;
    }

    template <class FaceProperty>
    void assign_reference_metric(FaceProperty &property, const Mat2x2 &G)
    {
        const auto checked = checked_reference_metric(G); // no writes on failure
        property.G = checked.G;
        property.Ginv = checked.Ginv;
        property.A0 = checked.area;
    }
}
