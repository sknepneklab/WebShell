#include "reference_metric_transfer.hpp"

namespace AS::ReferenceMetricChart
{
    double polygon_area(const std::vector<Vec2> &polygon)
    {
        // Join vertex 0 to each successive pair of vertices:
        // (0,1,2), (0,2,3), (0,3,4), ... . These triangles fill the polygon.
        double area = 0.0;
        for (std::size_t i = 1; i + 1 < polygon.size(); ++i)
            area += signed_area({polygon[0], polygon[i], polygon[i + 1]});
        return std::abs(area);
    }

    std::vector<Vec2> triangle_overlap_polygon(
        const std::array<Vec2, 3> &first,
        const std::array<Vec2, 3> &second)
    {
        // Signed 2D cross product (clip_end - clip_start) x (point - clip_start).
        // Nonnegative values lie to the left of (or on) the directed clipping half-edge.
        const auto signed_side = [](const Vec2 &point, const Vec2 &clip_start, const Vec2 &clip_end)
        {
            const Vec2 direction = clip_end - clip_start;
            const Vec2 offset = point - clip_start;
            return direction[0] * offset[1] - direction[1] * offset[0];
        };

        // Called only when previous->current crosses the clipping line.
        const auto compute_intersection = [&](
                                              const Vec2 &previous, const Vec2 &current,
                                              const Vec2 &clip_start, const Vec2 &clip_end)
        {
            const double previous_side = signed_side(previous, clip_start, clip_end);
            const double current_side = signed_side(current, clip_start, clip_end);
            const double t = previous_side / (previous_side - current_side);
            return previous + (current - previous) * t;
        };

        std::vector<Vec2> output(first.begin(), first.end());

        // Sutherland-Hodgman clipping: retain the part of the polygon on the
        // left of each half-edge of the counterclockwise second triangle.
        for (int edge = 0; edge < 3; ++edge)
        {
            const Vec2 a = second[edge];
            const Vec2 b = second[(edge + 1) % 3];
            const std::vector<Vec2> input = output;
            output.clear();

            for (std::size_t i = 0; i < input.size(); ++i)
            {
                const Vec2 &current = input[i];
                const Vec2 &previous = input[(i + input.size() - 1) % input.size()];
                const bool current_inside = signed_side(current, a, b) >= 0.0;
                const bool previous_inside = signed_side(previous, a, b) >= 0.0;

                if (current_inside)
                {
                    if (!previous_inside)
                        output.push_back(compute_intersection(previous, current, a, b));
                    output.push_back(current);
                }
                else if (previous_inside)
                {
                    output.push_back(compute_intersection(previous, current, a, b));
                }
            }
        }

        return output;
    }

    // Area A^v(T intersect F) of the convex intersection of two counterclockwise chart triangles.
    double triangle_overlap_area(
        const std::array<Vec2, 3> &first,
        const std::array<Vec2, 3> &second)
    {
        const std::vector<Vec2> overlap = triangle_overlap_polygon(first, second);
        return polygon_area(overlap);
    }

    // Notes: D_T mapping s_T = (s_ij, s_ik, s_jk)^T to (m_11, m_22, m_12)^T.
    Mat3x3 edge_length_metric_map(const Mat2x2 &J)
    {
        const double j11 = J[0][0], j12 = J[0][1];
        const double j21 = J[1][0], j22 = J[1][1];

        const Mat3x3 metric_transform{
            j11 * j11, j21 * j21, 2.0 * j11 * j21,
            j12 * j12, j22 * j22, 2.0 * j12 * j22,
            j11 * j12, j21 * j22, j11 * j22 + j21 * j12};

        const Mat3x3 edge_to_metric{
            1.0, 0.0, 0.0,
            0.0, 1.0, 0.0,
            0.5, 0.5, -0.5};

        return metric_transform * edge_to_metric;
    }

    // Local face contribution (K_T, b_T) to the compatible squared-length fit before applying P_T.
    MetricFitContribution metric_fit_contribution(
        const Mat2x2 &J, double A, const Mat2x2 &average_chart_metric)
    {
        const Mat3x3 D = edge_length_metric_map(J); // Notes: D_T; A is A_T^v.
        const Mat3x3 W{
            3.0, 1.0, 0.0,
            1.0, 3.0, 0.0,
            0.0, 0.0, 4.0};
        // Notes: packed m_T^avg = (m11^avg, m22^avg, m12^avg)^T, with no factor of 2 on m12.
        const Vec3 m{average_chart_metric[0][0], average_chart_metric[1][1], average_chart_metric[0][1]};

        return {A * T(D) * W * D, A * T(D) * W * m};
    }
}
