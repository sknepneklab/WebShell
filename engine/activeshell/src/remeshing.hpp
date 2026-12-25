#pragma once

#include "mesh.hpp"
#include "property.hpp"
#include "reference_metric.hpp"
#include "reference_metric_chart_construction.hpp"
#include "remeshing_patch.hpp"

#include <array>
#include <cstddef>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace AS
{
    class System;

    /**
     * @brief Standalone mesh topology & reference-metric remeshing module.
     *
     * Owns all remeshing settings (sizing, tolerances, compatibility contract,
     * equiangulation, material-type preservation, and chart solver options) and
     * executes splits, flips, collapses, equiangulation, refinement, and scheduled
     * mesh maintenance on an AS::System using the unified chart-based method.
     */
    class Remeshing
    {
    public:
        using MeshT = Mesh<Property>;
        using Edge = std::pair<int, int>;
        using ChartSolverOptions = ReferenceMetricChart::ChartSolverOptions;

        static Edge make_edge(int u, int v)
        {
            return u < v ? Edge{u, v} : Edge{v, u};
        }

        struct FaceMetricUpdate
        {
            int face = invalid_index;
            Mat2x2 G{};
            std::array<int, 3> vertices{invalid_index, invalid_index, invalid_index};
        };

        // Input to the shared chart construction calculation.
        // Faces and vertices are stored separately so chart-local and mesh indices are never confused.
        struct EdgeFlipPatch
        {
            ReferenceMetricChart::RemeshingPatch patch;
            std::array<int, 2> destination_faces{invalid_index, invalid_index};
            std::array<std::array<int, 3>, 2> destination_vertices{}; // Mesh vertex order for the returned G_T.
        };

        struct EdgeCollapsePatch
        {
            ReferenceMetricChart::RemeshingPatch patch;
            int keep = invalid_index;
            int removed = invalid_index;
            std::array<int, 2> deleted_faces{invalid_index, invalid_index};
            std::vector<int> destination_faces;
            std::vector<std::array<int, 3>> destination_vertices; // Mesh vertex order for each surviving G_T.
        };

        struct CollapsePreview
        {
            bool accepted = false;
            int keep = invalid_index;
            int removed = invalid_index;
            std::array<int, 2> deleted_faces{invalid_index, invalid_index};
            std::string reason;
            std::vector<FaceMetricUpdate> provisional;
            std::vector<FaceMetricUpdate> updates;
            std::map<Edge, double> fixed_edges;
            double chart_distortion = 0.0;
        };

        struct Params
        {
            bool preserve_Gbar = true;                                         // Transfer face reference metrics G across splits, flips, and collapses (false skips reference transfer)
            bool enforce_compatibility = true;                                 // Enforce shared reference edge-length compatibility across interior edges (validates mesh when enabled)
            double compatibility_tolerance = reference_compatibility_tolerance; // Max relative squared reference-edge mismatch allowed when enforce_compatibility is true
            bool preserve_material_types = false;                              // Propagate valid vertex/face/edge material types across splits, flips, and collapses

            int fix_mesh_every = 0;                                            // Simulation step interval between automatic fix_mesh() calls (0 disables scheduled remeshing)
            std::optional<std::pair<double, double>> edge_length_ratios;       // (min_ratio, max_ratio) multipliers applied to typical_edge_length (or live mesh mean if unset)
            std::optional<double> typical_edge_length;                         // Fixed physical edge-length scale multiplying edge_length_ratios (if unset, uses live mesh mean)
            double min_edge_length = 0.0;                                      // Explicit physical edge-length floor below which edges are collapsed (0 disables)
            double max_edge_length = 0.0;                                      // Explicit physical edge-length ceiling above which edges are split (0 disables)
            double min_triangle_area = 0.0;                                    // Physical triangle area floor below which faces are collapsed (0 disables)
            double min_triangle_quality = 0.2;                                 // Minimum normalized equilateral quality Q in [0, 1] required for newly formed collapse triangles

            bool equiangulate = true;                                          // Run iterative Delaunay edge flipping at the end of fix_mesh()
            int equiangulate_max_passes = 100;                                 // Maximum sweep passes per equiangulate() call before stopping
            double equiangulate_slack = 0.0;                                   // WebShell: flip only if the sum of the two cotangents is below minus this, so that edges between nearly concyclic points do not flip to and fro

            ChartSolverOptions chart_solver{};                                 // Gauss-Newton / Levenberg-Marquardt tolerances and iteration limits for 2D patch chart construction
            std::optional<double> max_collapse_area_stretch_factor = std::nullopt; // Optional factor beyond the old patch's area-stretch range on collapses (nullopt disables)
        };

        explicit Remeshing(System &system);
        Remeshing(System &system, const Params &params);

        System &system() { return _system; }
        const System &system() const { return _system; }

        const Params &params() const { return _params; }
        void set_params(const Params &params);

        // Individual parameter getters and setters
        bool preserve_Gbar() const { return _params.preserve_Gbar; }
        void set_preserve_Gbar(bool preserve);

        bool enforce_compatibility() const { return _params.enforce_compatibility; }
        void set_enforce_compatibility(bool enforce);

        double compatibility_tolerance() const { return _params.compatibility_tolerance; }
        void set_compatibility_tolerance(double tolerance);

        bool preserve_material_types() const { return _params.preserve_material_types; }
        void set_preserve_material_types(bool preserve);

        int fix_mesh_every() const { return _params.fix_mesh_every; }
        void set_fix_mesh_every(int steps);

        const std::optional<std::pair<double, double>> &edge_length_ratios() const { return _params.edge_length_ratios; }
        const std::optional<double> &typical_edge_length() const { return _params.typical_edge_length; }
        void set_edge_length_ratios(
            std::optional<std::pair<double, double>> ratios,
            std::optional<double> typical_edge_length = std::nullopt);
        void clear_edge_length_ratios();

        double min_edge_length() const { return _params.min_edge_length; }
        double max_edge_length() const { return _params.max_edge_length; }
        std::pair<double, double> edge_length_bounds() const { return {_params.min_edge_length, _params.max_edge_length}; }
        void set_edge_length_bounds(double min_len, double max_len);
        void clear_edge_length_bounds();

        double min_triangle_area() const { return _params.min_triangle_area; }
        void set_min_triangle_area(double min_area);

        double min_triangle_quality() const { return _params.min_triangle_quality; }
        void set_min_triangle_quality(double min_quality);

        std::optional<double> max_collapse_area_stretch_factor() const { return _params.max_collapse_area_stretch_factor; }
        void set_max_collapse_area_stretch_factor(std::optional<double> factor);

        bool equiangulate_enabled() const { return _params.equiangulate; }
        void set_equiangulate(bool enable);

        int equiangulate_max_passes() const { return _params.equiangulate_max_passes; }
        void set_equiangulate_max_passes(int max_passes);

        const ChartSolverOptions &chart_solver_options() const { return _params.chart_solver; }
        void set_chart_solver_options(const ChartSolverOptions &options);

        // Check the current mesh across all shared interior edges without reconciling or changing any metric.
        // Throws ReferenceCompatibilityError (std::invalid_argument) on any violation.
        void validate_compatibility() const;

        // Run one maintenance pass (long-edge split, short-edge collapse, small-face
        // removal, equiangulation, and post-equiangulation short-edge cleanup) according to configured Params.
        bool fix_mesh();

        /** @brief Interior midpoint split with affine reference-metric subdivision.
         * Uses exact two-face unfolding when enforce_compatibility is true, or an
         * optimised parent chart with overlap averaging otherwise. Interpolates
         * vertex concentrations and vectors, resets child stress buffers, and
         * refreshes regular geometry. Conserves scalar amounts with barycentric areas;
         * vertex mass is averaged.
         * @return New raw vertex slot or invalid_index if topology is unsupported.
         */
        int split_edge(int half_edge, std::optional<bool> preserve_Gbar = std::nullopt,
                       std::optional<bool> enforce_compatibility = std::nullopt);

        /** @brief Centroid split with affine reference-metric subdivision.
         * Pulls G into each child basis and updates Ginv/A0 by default. Set
         * preserve_Gbar=false for geometry preparation without metric transfer.
         * Resizes and clears stress component buffers for the changed faces.
         * Vertex fields are interpolated; scalar amounts use barycentric areas.
         */
        int split_face_centroid(int face, std::optional<bool> preserve_Gbar = std::nullopt,
                                std::optional<bool> enforce_compatibility = std::nullopt);

        /** @brief Prepare metrics on the shared chart, then flip an interior edge.
         * With enforce_compatibility=true, unfolds adjacent reference triangles
         * exactly across their shared edge and rejects nonconvex/degenerate patches;
         * with enforce_compatibility=false, optimises a shared chart and uses direct
         * overlap averages. Updates G, Ginv, and A0 together and conserves scalar amounts.
         * @return False when preparation/material checks reject the operation.
         * @note Public entry points refresh geometry; equiangulation refreshes once on completion.
         */
        bool flip_edge(int half_edge, std::optional<bool> enforce_compatibility = std::nullopt,
                       std::optional<bool> preserve_Gbar = std::nullopt);
        void flip_edge_between(int v_from, int v_to,
                               std::optional<bool> enforce_compatibility = std::nullopt,
                               std::optional<bool> preserve_Gbar = std::nullopt);

        /** @brief Endpoint collapse with geometry checks and optional chart metric transfer.
         * With keep == invalid_index, tries the preferred endpoint and then the alternate
         * endpoint if preparation rejects the first; an explicit keep never falls back.
         * Rejects reversed/poor surviving triangles and invalid transferred metrics.
         * Conservatively corrects scalar concentrations in the removed one-ring;
         * other kept vertex properties are unchanged.
         * @return True on success; unsupported/invalid candidates return false.
         */
        bool remove_edge(int half_edge, int keep = invalid_index,
                         std::optional<bool> preserve_Gbar = std::nullopt,
                         std::optional<bool> enforce_compatibility = std::nullopt);
        bool remove_triangle(int face, std::optional<bool> preserve_Gbar = std::nullopt,
                             std::optional<bool> enforce_compatibility = std::nullopt);

        int remove_edges_shorter_than(double min_length,
                                      std::optional<bool> preserve_Gbar = std::nullopt,
                                      std::optional<bool> enforce_compatibility = std::nullopt);
        int split_edges_longer_than(double max_length,
                                    std::optional<bool> preserve_Gbar = std::nullopt,
                                    std::optional<bool> enforce_compatibility = std::nullopt);
        int remove_triangles_smaller_than(double min_area,
                                          std::optional<bool> preserve_Gbar = std::nullopt,
                                          std::optional<bool> enforce_compatibility = std::nullopt);

        /** @brief Improve current angles with reference-metric transfer by default.
         * Set preserve_Gbar=false for raw flips during geometry preparation;
         * enforce_compatibility applies only when transferring reference metrics.
         * Skips rejected candidates; scalar amounts are conserved locally.
         */
        int equiangulate(std::optional<bool> enforce_compatibility = std::nullopt,
                         std::optional<bool> preserve_Gbar = std::nullopt,
                         std::optional<int> max_passes = std::nullopt);

        // Subdivide each reference triangle at its centroid, then transfer metrics through flips.
        void refine(std::optional<bool> preserve_Gbar = std::nullopt,
                    std::optional<bool> enforce_compatibility = std::nullopt);

        // Prepare the notes' old faces F, proposed faces T and prescribed boundary
        // lengths s_e for a chart-based flip calculation. Does not change the mesh.
        EdgeFlipPatch prepare_flip_patch(int half_edge) const;
        // Compatibility with callers of the former geometry_prepared overload.
        EdgeFlipPatch prepare_flip_patch(int half_edge, bool) const { return prepare_flip_patch(half_edge); }

        // Prepare the notes' F, T and boundary s_e for an endpoint collapse.
        // The removed vertex remains in F; only T omits it. No mesh data changes.
        EdgeCollapsePatch prepare_collapse_patch(int half_edge, int keep = invalid_index) const;

        // Read-only preparation of one endpoint, for diagnostics and controlled
        // comparisons. With keep == invalid_index inspect the usual preferred endpoint.
        CollapsePreview preview_edge_collapse(int half_edge, int keep = invalid_index,
                                              std::optional<bool> preserve_Gbar = std::nullopt,
                                              std::optional<bool> enforce_compatibility = std::nullopt) const;

        // Diagnostics
        std::size_t collapse_attempts() const { return _collapse_attempts; }
        std::size_t collapse_accepts() const { return _collapse_accepts; }
        void reset_counters() { _collapse_attempts = 0; _collapse_accepts = 0; }
        const MeshT::EquiangulationReport &equiangulation_report() const;

    private:
        struct ScalarPatch
        {
            std::vector<int> vertices;
            std::array<long double, 3> amounts{};
            std::array<bool, 3> nonnegative{true, true, true};
            int slots = 0;
        };

        System &_system;
        Params _params;
        std::size_t _collapse_attempts = 0;
        std::size_t _collapse_accepts = 0;

        static void validate_params_values(const Params &params);
        void sync_system_registrations();

        void validate_faces_compatibility(const std::vector<int> &faces) const;

        std::array<Mat2x2, 3> prepare_centroid_split_metrics(int face, bool enforce_compatibility) const;
        std::array<Mat2x2, 4> prepare_edge_split_metrics(const MeshT::EdgeSplitInfo &info,
                                                         bool enforce_compatibility) const;

        int split_face_centroid_impl(int face, bool preserve_Gbar, bool enforce_compatibility, bool refresh);
        // Both builders receive candidates whose topology and physical geometry were checked.
        EdgeFlipPatch build_flip_patch(int half_edge) const;
        EdgeCollapsePatch build_collapse_patch(const MeshT::EdgeRemovalInfo &info) const;
        bool flip_input_is_valid(int half_edge, bool check_reference_compatibility) const;
        bool flip_flippable_edge(int half_edge, bool preserve_Gbar, bool enforce_compatibility);
        CollapsePreview prepare_collapse_candidate(const MeshT::EdgeRemovalInfo &info,
                                                   bool preserve_Gbar,
                                                   bool enforce_compatibility) const;

        bool apply_prepared_edge_flip(int half_edge, std::vector<int> vertices,
                                      const std::optional<std::array<FaceMetricUpdate, 2>> &updates);
        bool apply_prepared_edge_collapse(int half_edge, int keep, int removed,
                                          const std::vector<FaceMetricUpdate> &updates);
        void apply_face_metric_update(const FaceMetricUpdate &update);

        bool edge_removal_geometry_is_valid(const MeshT::EdgeRemovalInfo &info) const;
        bool collapse_area_stretches_are_valid(const EdgeCollapsePatch &patch,
                                              const std::vector<ReferenceMetric> &new_metrics, double factor) const;
        bool reference_metric_is_valid_for_collapse(const Mat2x2 &G) const;
        std::vector<int> incident_faces_for_vertex(int vid) const;

        // Scalar conservation & component buffer maintenance.
        // Read live positions, not cached face areas: batches can change several
        // faces before update_mesh is called (equiangulation and refinement).
        double scalar_barycentric_area(int vertex) const;
        ScalarPatch capture_scalar_patch(std::vector<int> vertices) const;
        void restore_scalar_patch(const ScalarPatch &patch);
        MeshT::VertexProperty average_vertex_properties(std::initializer_list<int> vertex_indices) const;
        void interpolate_vertex_component_buffers(int v_new, std::initializer_list<int> source_vertices);
        void clear_removed_vertex_buffers(int removed);
        void reset_stress_buffers();
        void reset_all_component_buffers();

        // Material-type propagation & interface preservation
        std::string vertex_material_name(int vertex_index) const;
        void copy_vertex_material(int target, int source);
        void assign_majority_vertex_material(int target, std::initializer_list<int> sources,
                                             int tie_break_source = invalid_index);
        void restore_face_material_types();
        void restore_edge_material_types();
        void restore_face_and_edge_material_types();
    };
} // namespace AS
