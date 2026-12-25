#pragma once

#include "reference_metric.hpp"
#include "remeshing_patch.hpp"
#include "dense_linear_algebra.hpp"
#include <set>
#include <utility>

namespace AS::ReferenceMetricChart
{
    struct ChartEvaluation
    {
        DenseVector residuals;  // Notes: vector r, entries r_c = r_ij,F; three per old face.
        DenseMatrix jacobian;   // Notes: M_cp = dr_c/dv_p; columns follow (v0.x, v0.y, ...).
        double objective = 0.0; // Notes: E_chart = sum r_ij,F^2.
    };

    struct ChartSolverOptions
    {
        std::size_t max_iterations = 100;  // Maximum accepted coordinate updates.
        std::size_t max_attempts = 12;     // Maximum damping trials for each update.
        double initial_damping = 1e-3;     // Notes: lambda; here used with diagonal scaling.
        double residual_tolerance = 1e-14; // Residual RMS convergence threshold.
        double gradient_tolerance = 1e-13; // Mean objective's free-coordinate gradient threshold.
        double step_tolerance = 1e-13;     // Relative free-coordinate step convergence threshold.
    };

    // Provides a read only output of the final results
    class ChartResult
    {
    public:
        const RemeshingPatch &patch() const { return _patch; }
        const std::vector<Vec2> &coordinates() const { return _completed_coordinates; }
        double distortion() const { return _distortion; } // Final E_chart; need not be zero.
        std::size_t iterations() const { return _iterations; }
        bool used_exact_construction() const { return _exact; }

    private:
        friend class ChartConstruction;
        ChartResult(RemeshingPatch patch, std::vector<Vec2> coordinates,
                    double distortion, std::size_t iterations, bool exact);

        RemeshingPatch _patch;
        std::vector<Vec2> _completed_coordinates; // Final v_i in original length units.
        double _distortion;
        std::size_t _iterations;
        bool _exact;
    };

    // Constructs a shared 2D planar chart for a local remeshing patch, either by
    // exact reference-triangle unfolding (for compatible splits/flips) or by
    // dimensionless Levenberg-Marquardt optimisation on the free vertex coordinates.
    class ChartConstruction
    {
    public:
        // When use_exact is true on a split or flip patch, unfold the parent reference
        // triangles directly (throwing if incompatible or nonconvex); otherwise prepare
        // an initial tangent-plane projection for nonlinear least-squares optimisation.
        explicit ChartConstruction(
            RemeshingPatch patch,
            bool use_exact = false,
            double compatibility_tolerance = reference_compatibility_tolerance);

        // Run optimisation when not exact, append any split vertex, restore physical
        // length units, and validate the completed chart on old and proposed faces.
        ChartResult build(const ChartSolverOptions &options = {});

        // Parent coordinates used by the solver, before rescaling or insertion.
        const std::vector<Vec2> &normalised_parent_coordinates() const { return _parent_coordinates; }
        bool valid_parent_coordinates(const std::vector<Vec2> &parent_coordinates) const;
        bool valid_completed_coordinates(const std::vector<Vec2> &completed_coordinates) const;

        // Evaluate relative squared-length residuals r, full Jacobian M = dr/dv, and E_chart = r^T r.
        ChartEvaluation evaluate(const std::vector<Vec2> &coordinates) const;

    private:
        using DirectedEdge = std::pair<std::size_t, std::size_t>;
        using Boundary = std::set<DirectedEdge>;
        struct EdgeTerm
        {
            std::size_t from, to;       // Notes: edge endpoints i, j.
            double reference_length_sq; // Notes: normalised s_ij,F = bar(l)_ij,F^2 / l_scale^2.
        };

        RemeshingPatch _patch;
        std::vector<TriangleVertexIndices> _old_triangles;
        Boundary _boundary;
        std::vector<EdgeTerm> _edge_terms;                 // One per old face-edge incidence (3 * N_F,old).
        std::vector<std::size_t> _free_coordinate_indices; // Unfixed parent coordinate indices (populated when optimising).
        std::size_t _parent_vertex_count = 0;              // Splits append their new vertex only after parent construction.
        double _length_scale = 1.0;                        // Notes: l_scale = max_{F, e in F} bar(l)_{e,F}.
        double _compatibility_tolerance = reference_compatibility_tolerance;

        // Normalised parent coordinates; rescaled coordinates are returned in ChartResult.
        std::vector<Vec2> _parent_coordinates;
        ChartEvaluation _evaluation;
        bool _exact = false;

        static bool valid_triangles(const std::vector<Vec2> &coordinates,
                                    const std::vector<TriangleVertexIndices> &faces);
        static Vec2 unfold_triangle_apex(const SquaredEdgeLengths &s, double l_ab, double sign);
        void prepare_patch();
        void validate_split_patch() const;
        Boundary prepare_boundary(const std::vector<TriangleVertexIndices> &faces) const;
        void initialise_coordinates();
        void initialise_exact_flip();
        void initialise_exact_split_parent();
        std::vector<Vec2> unfold_edge(std::size_t a, std::size_t b, std::size_t c, std::size_t d) const;
        SquaredEdgeLengths reference_edge_lengths(const TriangleVertexIndices &vertices) const;
        std::vector<Vec2> displaced_coordinates(const DenseVector &step) const;
        std::size_t optimise(const ChartSolverOptions &options);
    };
}
