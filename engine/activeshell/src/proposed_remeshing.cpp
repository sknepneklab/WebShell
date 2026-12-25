#include "proposed_remeshing.hpp"
#include "reference_metric_transfer.hpp"
#include "reference_metric_chart_construction.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace AS::ReferenceMetricChart
{
    void validate_transferred_edge_lengths(const RemeshingPatch &patch,
                                           const std::vector<ReferenceMetric> &metrics,
                                           double tolerance)
    {
        using Edge = std::pair<std::size_t, std::size_t>;
        std::map<Edge, double> edge_lengths;
        // Boundary edges must match the unchanged outside face.
        for (const FixedReferenceLength &fixed : patch.fixed_lengths)
        {
            const auto [a, b] = fixed.vertices;
            if (a >= patch.vertices.size() || b >= patch.vertices.size() || a == b ||
                !std::isfinite(fixed.squared_length) || fixed.squared_length <= 0.0)
                throw std::invalid_argument("Invalid boundary reference length");
            edge_lengths[std::minmax(a, b)] = fixed.squared_length;
        }

        // On interior edges the first new face supplies the value to compare against.
        for (std::size_t f = 0; f < patch.new_faces.size(); ++f)
        {
            const TriangleVertexIndices &vertices = patch.new_faces[f];
            const auto lengths = squared_edge_lengths(metrics.at(f).G).in_cycle_order();
            for (std::size_t i = 0; i < 3; ++i)
            {
                const Edge edge = std::minmax(vertices[i], vertices[(i + 1) % 3]);
                const double length = lengths[i];
                if (!std::isfinite(length) || length <= 0.0)
                    throw std::runtime_error("Invalid squared edge length in the transferred metric");
                const auto [entry, inserted] = edge_lengths.emplace(edge, length);
                const double other = entry->second;
                if (!inserted && std::abs(length - other) > tolerance * std::max(length, other))
                    throw std::runtime_error("Transferred metrics disagree on a shared reference edge");
            }
        }
    }

    std::vector<ReferenceMetric> exact_reference_metrics(
        const ChartResult &chart,
        double compatibility_tolerance)
    {
        if (!chart.used_exact_construction())
            throw std::invalid_argument("exact_reference_metrics requires an exact chart");
        if (!std::isfinite(compatibility_tolerance) || compatibility_tolerance < 0.0)
            throw std::invalid_argument("Compatibility tolerance must be finite and non-negative");

        const std::vector<Vec2> &coords = chart.coordinates();
        std::vector<ReferenceMetric> result;
        result.reserve(chart.patch().new_faces.size());
        for (const TriangleVertexIndices &face : chart.patch().new_faces)
        {
            const Vec2 &vp = coords.at(face[0]);
            const Vec2 &vq = coords.at(face[1]);
            const Vec2 &vr = coords.at(face[2]);
            const double s_pq = (vq - vp).len2();
            const double s_pr = (vr - vp).len2();
            const double s_qr = (vr - vq).len2();
            result.push_back(checked_reference_metric(metric_from_squared_lengths(s_pq, s_pr, s_qr)));
        }
        validate_transferred_edge_lengths(chart.patch(), result, compatibility_tolerance);
        return result;
    }

    std::vector<ReferenceMetric> transfer_reference_metrics(
        const ChartResult &chart,
        bool enforce_compatibility,
        double compatibility_tolerance)
    {
        if (chart.used_exact_construction())
            return exact_reference_metrics(chart, compatibility_tolerance);

        const ProposedRemeshing proposal(chart);
        if (!enforce_compatibility)
            return proposal.averaged_reference_metrics();
        const auto metrics = proposal.fit_reference_metrics();
        validate_transferred_edge_lengths(chart.patch(), metrics, compatibility_tolerance);
        return metrics;
    }

    ProposedRemeshing::ProposedRemeshing(const ChartResult &chart)
        : ProposedRemeshing(chart.coordinates(), chart.patch().old_faces, chart.patch().new_faces)
    {
        _fixed_lengths = chart.patch().fixed_lengths;
    }

    // Construct directly from prescribed chart targets (used in unit tests).
    ProposedRemeshing::ProposedRemeshing(std::vector<Vec2> chart_vertices, const std::vector<ProposedFace> &faces)
        : _chart_vertices(std::move(chart_vertices))
    {
        validate_vertices();
        for (const ProposedFace &face : faces)
            _faces.push_back({face.vertices, prepare_geometry(face.vertices), checked_reference_metric(face.target_chart_metric).G, {}});
        prepare_selection_matrices();
    }

    ProposedRemeshing::ProposedRemeshing(
        std::vector<Vec2> chart_vertices,
        const std::vector<OldFace> &old_faces,
        const std::vector<TriangleVertexIndices> &new_faces)
        : _chart_vertices(std::move(chart_vertices))
    {
        validate_vertices();
        for (const OldFace &face : old_faces)
        {
            const FaceGeometry geometry = prepare_geometry(face.vertices);
            const Mat2x2 G = checked_reference_metric(face.reference_metric).G;
            _old_faces.push_back({face.vertices, geometry, metric_to_chart(G, geometry.J)});
        }
        for (const TriangleVertexIndices &vertices : new_faces)
            _faces.push_back({vertices, prepare_geometry(vertices), {}, {}});

        calculate_targets();
        prepare_selection_matrices();
    }

    ReferenceMetricFitSystem ProposedRemeshing::assemble_metric_fit() const
    {
        const std::size_t n = _variable_indices.size(); // number of actual dofs in the problem
        ReferenceMetricFitSystem result{
            DenseMatrix(n, n),
            DenseVector(n)};

        for (const PreparedFace &face : _faces)
        {
            const MetricFitContribution local =
                metric_fit_contribution(face.geometry.J, face.geometry.area, face.target);
            const DenseMatrix &P = face.P;
            // Notes: K += P_T^T K_T P_T, b += P_T^T b_T.
            // applies local contribution to the global system, using the selection matrix to place it in the right location
            result.K += transpose(P) * local.K * P;
            result.b += transpose(P) * local.b;
        }
        return result;
    }

    // Apply fixed reference lengths to the linear system, returning a reduced system for the free lengths only.
    ConstrainedReferenceMetricFitSystem ProposedRemeshing::constrain_metric_fit(
        const std::vector<FixedReferenceLength> &fixed_lengths) const
    {
        ConstrainedReferenceMetricFitSystem result;

        // Validate the supplied constraints once, and translate vertex pairs
        // into the matrix indices retained when the proposal was constructed.
        for (const FixedReferenceLength &fixed : fixed_lengths)
        {
            if (!std::isfinite(fixed.squared_length) || fixed.squared_length <= 0.0)
                throw std::invalid_argument("Fixed squared reference length must be finite and positive");
            const Edge edge{
                std::min(fixed.vertices[0], fixed.vertices[1]),
                std::max(fixed.vertices[0], fixed.vertices[1])};
            const IndexMap::const_iterator variable = _variable_indices.find(edge);
            if (variable == _variable_indices.end())
                throw std::invalid_argument("Fixed edge is not in the proposed patch");
            const auto entry = result.fixed_values.emplace(variable->second, fixed.squared_length);
            if (!entry.second && entry.first->second != fixed.squared_length)
                throw ReferenceCompatibilityError("Conflicting fixed reference lengths for one edge");
        }

        // List the original indices of the variables that remain free after the fixed lengths are removed
        for (std::size_t i = 0; i < _variable_indices.size(); ++i)
            if (result.fixed_values.count(i) == 0)
                result.free_variables.push_back(i);

        const ReferenceMetricFitSystem full = assemble_metric_fit();

        // remove the fixed lengths from the linear system, returning a reduced system for the free lengths only
        const std::size_t n = result.free_variables.size();
        result.reduced.K = DenseMatrix(n, n);
        result.reduced.b = DenseVector(n);
        for (std::size_t row = 0; row < n; ++row)
        {
            const std::size_t i = result.free_variables[row];
            result.reduced.b[row] = full.b[i];
            for (const auto &[j, value] : result.fixed_values)
                result.reduced.b[row] -= full.K(i, j) * value;
            for (std::size_t column = 0; column < n; ++column)
                result.reduced.K(row, column) = full.K(i, result.free_variables[column]);
        }
        return result; // Notes: K_ff and b_f - K_fb s_b.
    }

    DenseVector ProposedRemeshing::solve_metric_fit() const
    {
        return solve_metric_fit(_fixed_lengths);
    }

    // full solve of the linear system K s = b, with optional fixed lengths and mapping back to the full system
    DenseVector ProposedRemeshing::solve_metric_fit(
        const std::vector<FixedReferenceLength> &fixed_lengths) const
    {
        const ConstrainedReferenceMetricFitSystem constrained = constrain_metric_fit(fixed_lengths);
        const DenseVector free_solution = solve_scaled_spd_system(constrained.reduced.K, constrained.reduced.b); // use cholesky decomposition to solve the linear system for the free lengths

        // map back to full system, inserting the fixed lengths in their original positions
        DenseVector s(_variable_indices.size());
        for (const auto &[index, value] : constrained.fixed_values)
            s[index] = value;
        for (std::size_t i = 0; i < constrained.free_variables.size(); ++i)
            s[constrained.free_variables[i]] = free_solution[i];
        return s;
    }

    // Just return the targets without enforcing compatibility
    std::vector<ReferenceMetric> ProposedRemeshing::averaged_reference_metrics() const
    {
        std::vector<ReferenceMetric> result;
        for (const PreparedFace &face : _faces)
            result.push_back(checked_reference_metric(metric_from_chart(face.target, face.geometry.B)));
        return result;
    }

    std::vector<ReferenceMetric> ProposedRemeshing::fit_reference_metrics() const
    {
        return fit_reference_metrics(_fixed_lengths);
    }

    // Solve with compatibility constraints and reconstruct bar(g)_T for each new face.
    std::vector<ReferenceMetric> ProposedRemeshing::fit_reference_metrics(
        const std::vector<FixedReferenceLength> &fixed_lengths) const
    {
        const DenseVector s = solve_metric_fit(fixed_lengths);
        std::vector<ReferenceMetric> result;
        for (const PreparedFace &face : _faces)
        {
            const auto s_T = face.P * s; // Notes: s_T = P_T s, ordered (ij, ik, jk).
            result.push_back(checked_reference_metric(
                metric_from_squared_lengths(s_T[0], s_T[1], s_T[2])));
        }
        return result;
    }

    void ProposedRemeshing::validate_vertices() const
    {
        for (const Vec2 &vertex : _chart_vertices)
            if (!std::isfinite(vertex[0]) || !std::isfinite(vertex[1]))
                throw std::invalid_argument("Chart vertices must be finite");
    }

    // Compute B = dv/du, J = du/dv = B^-1, and chart area A^v for a triangle.
    ProposedRemeshing::FaceGeometry ProposedRemeshing::prepare_geometry(const TriangleVertexIndices &vertices) const
    {
        const Mat2x2 B = edge_matrix(_chart_vertices.at(vertices[0]),
                                     _chart_vertices.at(vertices[1]),
                                     _chart_vertices.at(vertices[2]));

        const double area = 0.5 * det(B);
        if (!std::isfinite(area) || area <= 0.0)
            throw std::invalid_argument("Chart triangle must have finite positive area");
        const Mat2x2 J = inverse(B);
        for (const auto &row : J.data)
            for (double x : row)
                if (!std::isfinite(x))
                    throw std::invalid_argument("Chart inverse is not representable");
        return {B, J, area};
    }

    std::array<Vec2, 3> ProposedRemeshing::triangle_positions(const TriangleVertexIndices &vertices) const
    {
        return {_chart_vertices[vertices[0]], _chart_vertices[vertices[1]], _chart_vertices[vertices[2]]};
    }

    Mat2x2 ProposedRemeshing::average_overlap_metric(const PreparedFace &face, std::vector<double> &old_coverage) const
    {
        const std::array<Vec2, 3> new_triangle = triangle_positions(face.vertices);
        Mat2x2 average;
        double covered_area = 0.0;
        for (std::size_t i = 0; i < _old_faces.size(); ++i)
        {
            const PreparedOldFace &old = _old_faces[i];
            const double overlap = triangle_overlap_area(new_triangle, triangle_positions(old.vertices));
            average += (overlap / face.geometry.area) * old.chart_metric;
            covered_area += overlap;
            old_coverage[i] += overlap;
        }
        check_coverage(covered_area, face.geometry.area);
        return average;
    }

    // Checks that the new faces cover the old faces, within a small tolerance.
    void ProposedRemeshing::check_coverage(double covered_area, double area)
    {
        constexpr double tolerance = 1e-10;
        const double weight = covered_area / area;
        if (!std::isfinite(weight) || std::abs(weight - 1.0) > tolerance)
            throw std::runtime_error("Old and new triangles do not cover the same chart domain");
    }

    // Compute overlap-averaged target chart metrics m_T^avg and verify full domain partition.
    void ProposedRemeshing::calculate_targets()
    {
        std::vector<double> old_coverage(_old_faces.size(), 0.0);
        for (PreparedFace &face : _faces)
            face.target = checked_reference_metric(average_overlap_metric(face, old_coverage)).G;
        for (std::size_t i = 0; i < _old_faces.size(); ++i)
            check_coverage(old_coverage[i], _old_faces[i].geometry.area);
    }

    // Assign a consecutive index to each distinct undirected edge in the proposed patch.
    std::size_t ProposedRemeshing::variable_for(std::size_t a, std::size_t b)
    {
        const Edge edge{std::min(a, b), std::max(a, b)};
        const std::pair<IndexMap::iterator, bool> entry =
            _variable_indices.emplace(edge, _variable_indices.size());
        return entry.first->second;
    }

    // Build the 3 x N_E selection matrices P_T mapping global s to local s_T = (s_pq, s_pr, s_qr)^T.
    void ProposedRemeshing::prepare_selection_matrices()
    {
        std::vector<std::array<std::size_t, 3>> face_edges;
        for (const PreparedFace &face : _faces) // stores faces
        {
            const TriangleVertexIndices &v = face.vertices;
            face_edges.push_back({variable_for(v[0], v[1]),
                                  variable_for(v[0], v[2]),
                                  variable_for(v[1], v[2])});
        }
        const std::size_t n = _variable_indices.size();
        for (std::size_t t = 0; t < _faces.size(); ++t) // iterates over faces, and stores 1 in the relevant edge location
        {
            DenseMatrix &P = _faces[t].P;
            P = DenseMatrix(3, n);
            for (std::size_t edge = 0; edge < 3; ++edge)
                P(edge, face_edges[t][edge]) = 1.0;
        }
    }
}
