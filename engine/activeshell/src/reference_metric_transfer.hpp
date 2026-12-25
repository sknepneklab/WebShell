#pragma once

#include "mesh_structs.hpp"
#include <array>
#include <vector>

namespace AS::ReferenceMetricChart
{
    // Chart geometry.

    // Construct the edge vector matrix used to map from barycentric coordinates to Cartesian coordinates.
    inline Mat2x2 edge_matrix(const Vec2 &vi, const Vec2 &vj, const Vec2 &vk)
    {
        const Vec2 e1 = vj - vi;
        const Vec2 e2 = vk - vi;
        return Mat2x2{e1[0], e2[0], e1[1], e2[1]};
    }

    inline double signed_area(const std::array<Vec2, 3> &triangle)
    {
        const Mat2x2 B = edge_matrix(triangle[0], triangle[1], triangle[2]);
        return 0.5 * det(B);
    }

    // Vertices follow the boundary of a convex polygon.
    // Empty, point, and line intersections have zero area.
    double polygon_area(const std::vector<Vec2> &polygon);

    // Inputs are finite, nondegenerate, counterclockwise chart triangles.
    // Callers must establish these conditions before calling this helper.
    // Return the vertices of the intersection, in boundary order.
    std::vector<Vec2> triangle_overlap_polygon(
        const std::array<Vec2, 3> &first,
        const std::array<Vec2, 3> &second);

    double triangle_overlap_area(
        const std::array<Vec2, 3> &first,
        const std::array<Vec2, 3> &second);

    // Reference metric transfer in a prescribed chart.

    // Transforms a symmetric G into local chart coordinates using the Jacobian J,
    // symmetrising floating-point rounding from left-associated (J^T G) J.
    inline Mat2x2 metric_to_chart(const Mat2x2 &G, const Mat2x2 &J)
    {
        Mat2x2 m = T(J) * G * J;
        const double off = 0.5 * (m[0][1] + m[1][0]);
        m[0][1] = m[1][0] = off;
        return m;
    }

    // Reverses above transformation, transforming a symmetric chart metric back into
    // reference metric coordinates without floating-point congruence asymmetry.
    inline Mat2x2 metric_from_chart(const Mat2x2 &m, const Mat2x2 &B)
    {
        Mat2x2 G = T(B) * m * B;
        const double off = 0.5 * (G[0][1] + G[1][0]);
        G[0][1] = G[1][0] = off;
        return G;
    }

    // Contributions to the compatible shared-edge fit.

    // For a prepared Jacobian J, return D such that
    // (m11, m22, m12) = D * (s_ij, s_ik, s_jk), where s denotes squared lengths.
    // Transformation derived in the notes.
    Mat3x3 edge_length_metric_map(const Mat2x2 &J);

    struct MetricFitContribution
    {
        Mat3x3 K; // Notes: K_T = A_T^v D_T^T W D_T, before applying P_T.
        Vec3 b;   // Notes: b_T = A_T^v D_T^T W m_T^avg, before applying P_T^T.
    };

    // One triangle's contribution, using its prepared Jacobian and chart area.
    MetricFitContribution metric_fit_contribution(
        const Mat2x2 &J, double A, const Mat2x2 &average_chart_metric);

}
