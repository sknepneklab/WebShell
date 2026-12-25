#pragma once

#include "reference_metric.hpp"
#include "remeshing_patch.hpp"
#include "dense_linear_algebra.hpp"
#include <map>
#include <utility>

namespace AS::ReferenceMetricChart
{
    class ChartResult;

    struct ProposedFace
    {
        std::array<std::size_t, 3> vertices;
        Mat2x2 target_chart_metric; // Notes: m_T^avg, the averaged reference metric in the chart.
    };

    struct ReferenceMetricFitSystem
    {
        DenseMatrix K; // Notes: assembled K in K s = b.
        DenseVector b; // Notes: assembled b in K s = b.
    };

    struct ConstrainedReferenceMetricFitSystem
    {
        ReferenceMetricFitSystem reduced;           // Notes: K_ff and b_f - K_fb s_b.
        std::vector<std::size_t> free_variables;    // Full-system index for each reduced row/column.
        std::map<std::size_t, double> fixed_values; // Full-system index -> prescribed s_e.
    };

    // Re-read edge lengths from the proposed face metrics in their destination bases.
    void validate_transferred_edge_lengths(const RemeshingPatch &patch,
                                           const std::vector<ReferenceMetric> &metrics,
                                           double tolerance);

    // Directly reconstruct new face reference metrics on an exact (E_chart == 0) chart
    // from its Euclidean squared edge lengths, omitting overlap clipping and the linear solve.
    std::vector<ReferenceMetric> exact_reference_metrics(
        const ChartResult &chart,
        double compatibility_tolerance = reference_compatibility_tolerance);

    // Dispatch between exact_reference_metrics (when chart.used_exact_construction() holds)
    // and the general ProposedRemeshing overlap/fit pipeline.
    std::vector<ReferenceMetric> transfer_reference_metrics(
        const ChartResult &chart,
        bool enforce_compatibility,
        double compatibility_tolerance = reference_compatibility_tolerance);

    // Assembles the overlap-averaged targets and compatible squared-length linear fit
    // for general (non-exact) chart transfers. Does not mutate mesh state.
    class ProposedRemeshing
    {
    public:
        // Use a successfully built chart and its already checked patch snapshot.
        explicit ProposedRemeshing(const ChartResult &chart);

        // Use targets already calculated in the supplied chart.
        ProposedRemeshing(std::vector<Vec2> chart_vertices, const std::vector<ProposedFace> &faces);

        // Calculate target reference metrics from the old faces
        ProposedRemeshing(
            std::vector<Vec2> chart_vertices,
            const std::vector<OldFace> &old_faces,
            const std::vector<TriangleVertexIndices> &new_faces);

        // Provides a view of the target metrics without allowing modification of the underlying data.
        Mat2x2 target_chart_metric(std::size_t face) const
        {
            return _faces.at(face).target;
        }

        ReferenceMetricFitSystem assemble_metric_fit() const;

        // Removes the known fixed lengths from the linear system, returning a reduced system for the free lengths only.
        ConstrainedReferenceMetricFitSystem constrain_metric_fit(
            const std::vector<FixedReferenceLength> &fixed_lengths) const;

        // Solve the linear problem K s = b, with optional fixed lengths.
        // With no argument, use the boundary constraints carried by the chart.
        DenseVector solve_metric_fit() const;
        DenseVector solve_metric_fit(
            const std::vector<FixedReferenceLength> &fixed_lengths) const;

        // Just return the targets without enforcing compatibility
        std::vector<ReferenceMetric> averaged_reference_metrics() const;

        // Return the fitted reference metrics, obtained via solving the linear system in a way that enforces compatibility
        std::vector<ReferenceMetric> fit_reference_metrics() const;
        std::vector<ReferenceMetric> fit_reference_metrics(
            const std::vector<FixedReferenceLength> &fixed_lengths) const;

    private:
        using Edge = std::pair<std::size_t, std::size_t>;
        using IndexMap = std::map<Edge, std::size_t>;

        struct FaceGeometry
        {
            Mat2x2 B;    // Notes: B_F = dv/du, with chart edge vectors as columns.
            Mat2x2 J;    // Notes: J_F = du/dv = inverse(B_F).
            double area; // Notes: A_F^v, the triangle's chart area.
        };

        struct PreparedOldFace
        {
            TriangleVertexIndices vertices;
            FaceGeometry geometry;
            Mat2x2 chart_metric; // Notes: m_F = J_F^T G_F J_F, an old reference metric in the chart.
        };

        struct PreparedFace
        {
            TriangleVertexIndices vertices;
            FaceGeometry geometry;
            Mat2x2 target; // Notes: m_T^avg, the target for a proposed face T.
            DenseMatrix P; // Notes: 3-by-n selection matrix, s_T = P_T s; rows are (ij, ik, jk).
        };

        std::vector<Vec2> _chart_vertices; // Notes: v_i, the common chart coordinates of each vertex.
        std::vector<PreparedOldFace> _old_faces;
        std::vector<PreparedFace> _faces;
        std::vector<FixedReferenceLength> _fixed_lengths; // Boundary data from the completed chart.
        IndexMap _variable_indices; // Sorted vertex pair -> consecutive matrix index.

        // Checks that all chart vertices are finite.
        void validate_vertices() const;

        // Compute B, J and chart area for one triangle.
        FaceGeometry prepare_geometry(const TriangleVertexIndices &vertices) const;

        // Look up the three chart positions v_i, v_j, v_k from their vertex indices.
        std::array<Vec2, 3> triangle_positions(const TriangleVertexIndices &vertices) const;

        // Calculate m_T^avg for one new face: weight each old metric m_F by the
        // fraction A(T intersect F) / A_T^v that it covers. See notes
        Mat2x2 average_overlap_metric(const PreparedFace &face, std::vector<double> &old_coverage) const;

        // Validate the overlaps
        static void check_coverage(double covered_area, double area);

        // Calculate and store m_T^avg for every new face, plus do some checks
        void calculate_targets();

        // Sort (a,b) so either direction uses the same map key. If that key is new,
        // assign the next index (the map's current size). Return its stored index.
        std::size_t variable_for(std::size_t a, std::size_t b);

        // Number all shared edges before allocating P_T: every face needs the
        // final patch width n. Build these matrices once and reuse them in the fit.
        void prepare_selection_matrices();
    };
}
