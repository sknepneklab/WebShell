#include "remeshing.hpp"

#include "field_registry.hpp"
#include "proposed_remeshing.hpp"
#include "remeshing_patch_builder.hpp"
#include "scalar_conservation.hpp"
#include "system.hpp"
#include "topology_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

namespace AS
{
    namespace
    {
        void check_compatibility_on_faces(
            const System::MeshT &mesh,
            const std::vector<int> &faces_to_check_edges,
            const std::vector<int> &faces_to_validate_metrics,
            double tolerance,
            bool deduplicate_interior_pairs)
        {
            // Store each face's own measurement in its half-edge cycle order.
            std::map<int, double> squared_lengths;
            for (int fid : faces_to_validate_metrics)
            {
                if (!mesh.validFaceIndex(fid))
                    continue;
                const auto &face = mesh.getFace(fid);
                if (!face.inUse || face.erased)
                    continue;
                try
                {
                    const Mat2x2 G = checked_reference_metric(face._property.G).G;
                    const auto lengths = squared_edge_lengths(G).in_cycle_order();
                    const auto half_edges = mesh.face_half_edges(fid);
                    for (std::size_t i = 0; i < lengths.size(); ++i)
                    {
                        if (!std::isfinite(lengths[i]) || lengths[i] <= 0.0)
                            throw std::invalid_argument("Reference edge length squared must be finite and positive");
                        squared_lengths[half_edges[i]] = lengths[i];
                    }
                }
                catch (const std::invalid_argument &error)
                {
                    throw ReferenceCompatibilityError(
                        "Invalid reference metric on face " + std::to_string(fid) + ": " + error.what());
                }
            }

            // Compare the two sides of each interior edge. Physical boundaries
            // have no second face and therefore impose no compatibility check.
            for (int fid : faces_to_check_edges)
            {
                if (!mesh.validFaceIndex(fid))
                    continue;
                const auto &face = mesh.getFace(fid);
                if (!face.inUse || face.erased)
                    continue;
                for (int half_edge : mesh.face_half_edges(fid))
                {
                    const auto &edge = mesh.getHalfEdge(half_edge);
                    if (!mesh.validHalfEdgeIndex(edge.pair))
                        continue;
                    if (deduplicate_interior_pairs && half_edge > edge.pair)
                        continue;
                    const auto it_self = squared_lengths.find(half_edge);
                    const auto it_pair = squared_lengths.find(edge.pair);
                    if (it_self == squared_lengths.end() || it_pair == squared_lengths.end())
                        continue;
                    const double length = it_self->second;
                    const double other_length = it_pair->second;
                    if (std::abs(length - other_length) <= tolerance * std::max(length, other_length))
                        continue;

                    std::ostringstream message;
                    message << std::setprecision(17) << "Incompatible reference edge ("
                            << edge.from << ", " << edge.to << "), faces "
                            << edge.face << " and " << mesh.getHalfEdge(edge.pair).face
                            << ": squared lengths " << length << " and " << other_length;
                    throw ReferenceCompatibilityError(message.str());
                }
            }
        }
    } // namespace

    Remeshing::Remeshing(System &system)
        : Remeshing(system, Params{})
    {
    }

    Remeshing::Remeshing(System &system, const Params &params)
        : _system(system), _params(params)
    {
        validate_params_values(_params);
        if (_params.preserve_Gbar && _params.enforce_compatibility)
            validate_compatibility();
        sync_system_registrations();
    }

    void Remeshing::validate_params_values(const Params &params)
    {
        if (!std::isfinite(params.compatibility_tolerance) || params.compatibility_tolerance < 0.0)
            throw std::invalid_argument("Remeshing: compatibility_tolerance must be finite and non-negative");
        if (params.fix_mesh_every < 0)
            throw std::invalid_argument("Remeshing: fix_mesh_every must be non-negative");
        if (params.edge_length_ratios.has_value())
        {
            const auto &[min_ratio, max_ratio] = *params.edge_length_ratios;
            if (!std::isfinite(min_ratio) || min_ratio < 0.0)
                throw std::invalid_argument("Remeshing: edge_length_ratios min ratio must be finite and non-negative");
            if (!std::isfinite(max_ratio) || max_ratio <= 0.0)
                throw std::invalid_argument("Remeshing: edge_length_ratios max ratio must be finite and positive");
            if (min_ratio >= max_ratio)
                throw std::invalid_argument("Remeshing: edge_length_ratios min ratio must be smaller than max ratio");
        }
        if (params.typical_edge_length.has_value() && !params.edge_length_ratios.has_value())
            throw std::invalid_argument("Remeshing: typical_edge_length cannot be set without edge_length_ratios");
        if (params.typical_edge_length.has_value() &&
            (!std::isfinite(*params.typical_edge_length) || *params.typical_edge_length <= 0.0))
            throw std::invalid_argument("Remeshing: typical_edge_length must be finite and positive");
        if (!std::isfinite(params.min_edge_length) || params.min_edge_length < 0.0)
            throw std::invalid_argument("Remeshing: min_edge_length must be finite and non-negative");
        if (!std::isfinite(params.max_edge_length) || params.max_edge_length < 0.0)
            throw std::invalid_argument("Remeshing: max_edge_length must be finite and non-negative");
        if (params.min_edge_length > 0.0 && params.max_edge_length > 0.0 &&
            params.min_edge_length >= params.max_edge_length)
            throw std::invalid_argument("Remeshing: min_edge_length must be smaller than max_edge_length");
        if (params.edge_length_ratios.has_value() && params.typical_edge_length.has_value())
        {
            const auto &[min_ratio, max_ratio] = *params.edge_length_ratios;
            const double eff_min = std::max(params.min_edge_length, min_ratio * (*params.typical_edge_length));
            const double ratio_max = max_ratio * (*params.typical_edge_length);
            const double eff_max = (params.max_edge_length > 0.0) ? std::min(params.max_edge_length, ratio_max) : ratio_max;
            if (eff_min > 0.0 && eff_max > 0.0 && eff_min >= eff_max)
                throw std::invalid_argument("Remeshing: effective min edge length must be smaller than effective max edge length");
        }
        if (!std::isfinite(params.min_triangle_area) || params.min_triangle_area < 0.0)
            throw std::invalid_argument("Remeshing: min_triangle_area must be finite and non-negative");
        if (!std::isfinite(params.min_triangle_quality) ||
            params.min_triangle_quality < 0.0 || params.min_triangle_quality > 1.0)
            throw std::invalid_argument("Remeshing: min_triangle_quality must lie in [0, 1]");
        if (params.max_collapse_area_stretch_factor &&
            (!std::isfinite(*params.max_collapse_area_stretch_factor) || *params.max_collapse_area_stretch_factor <= 1.0))
            throw std::invalid_argument("Remeshing: max_collapse_area_stretch_factor must be finite and greater than one");
        if (params.equiangulate_max_passes <= 0)
            throw std::invalid_argument("Remeshing: equiangulate_max_passes must be positive");

        const auto &s = params.chart_solver;
        if (s.max_iterations == 0 || s.max_attempts == 0 ||
            !std::isfinite(s.initial_damping) || s.initial_damping <= 0.0 ||
            !std::isfinite(s.residual_tolerance) || s.residual_tolerance <= 0.0 ||
            !std::isfinite(s.gradient_tolerance) || s.gradient_tolerance <= 0.0 ||
            !std::isfinite(s.step_tolerance) || s.step_tolerance <= 0.0)
            throw std::invalid_argument("Remeshing: chart solver limits and tolerances must be finite and positive");
    }

    void Remeshing::sync_system_registrations()
    {
        if (_params.edge_length_ratios.has_value() && !_params.typical_edge_length.has_value())
        {
            _system.register_regular_updates({"mean_edge_length"});
            if (!_system.mesh().mVertices.empty())
            {
                _system.needs_update({"mean_edge_length"});
                _system.update_mesh(false, false);
            }
        }
        if (_params.min_triangle_area > 0.0)
        {
            _system.register_regular_updates({"normals"});
            if (!_system.mesh().mFaces.empty())
            {
                _system.needs_update({"normals"});
                _system.update_mesh(false, false);
            }
        }
        if (_params.preserve_material_types)
            restore_face_and_edge_material_types();
    }

    void Remeshing::set_params(const Params &params)
    {
        validate_params_values(params);
        const bool was_enforcing = _params.preserve_Gbar && _params.enforce_compatibility;
        const bool will_enforce = params.preserve_Gbar && params.enforce_compatibility;
        if (will_enforce && (!was_enforcing || params.compatibility_tolerance < _params.compatibility_tolerance))
        {
            std::vector<int> all_faces;
            all_faces.reserve(_system.mesh().mFaces.size());
            for (const auto &face : _system.mesh().mFaces)
                if (face.inUse && !face.erased)
                    all_faces.push_back(face.id);
            check_compatibility_on_faces(
                _system.mesh(), all_faces, all_faces, params.compatibility_tolerance, true);
        }
        _params = params;
        sync_system_registrations();
    }

    void Remeshing::set_preserve_Gbar(bool preserve)
    {
        Params next = _params;
        next.preserve_Gbar = preserve;
        set_params(next);
    }

    void Remeshing::set_enforce_compatibility(bool enforce)
    {
        Params next = _params;
        next.enforce_compatibility = enforce;
        set_params(next);
    }

    void Remeshing::set_compatibility_tolerance(double tolerance)
    {
        Params next = _params;
        next.compatibility_tolerance = tolerance;
        set_params(next);
    }

    void Remeshing::set_preserve_material_types(bool preserve)
    {
        Params next = _params;
        next.preserve_material_types = preserve;
        set_params(next);
    }

    void Remeshing::set_fix_mesh_every(int steps)
    {
        Params next = _params;
        next.fix_mesh_every = steps;
        set_params(next);
    }

    void Remeshing::set_edge_length_ratios(
        std::optional<std::pair<double, double>> ratios,
        std::optional<double> typical_edge_length)
    {
        Params next = _params;
        next.edge_length_ratios = ratios;
        next.typical_edge_length = ratios.has_value() ? typical_edge_length : std::nullopt;
        if (!ratios.has_value() && typical_edge_length.has_value())
            throw std::invalid_argument("Remeshing: typical_edge_length cannot be set without edge_length_ratios");
        set_params(next);
    }

    void Remeshing::clear_edge_length_ratios()
    {
        set_edge_length_ratios(std::nullopt, std::nullopt);
    }

    void Remeshing::set_edge_length_bounds(double min_len, double max_len)
    {
        Params next = _params;
        next.min_edge_length = min_len;
        next.max_edge_length = max_len;
        set_params(next);
    }

    void Remeshing::clear_edge_length_bounds()
    {
        set_edge_length_bounds(0.0, 0.0);
    }

    void Remeshing::set_min_triangle_area(double min_area)
    {
        Params next = _params;
        next.min_triangle_area = min_area;
        set_params(next);
    }

    void Remeshing::set_min_triangle_quality(double min_quality)
    {
        Params next = _params;
        next.min_triangle_quality = min_quality;
        set_params(next);
    }

    void Remeshing::set_max_collapse_area_stretch_factor(std::optional<double> factor)
    {
        Params next = _params;
        next.max_collapse_area_stretch_factor = factor;
        set_params(next);
    }

    void Remeshing::set_equiangulate(bool enable)
    {
        Params next = _params;
        next.equiangulate = enable;
        set_params(next);
    }

    void Remeshing::set_equiangulate_max_passes(int max_passes)
    {
        Params next = _params;
        next.equiangulate_max_passes = max_passes;
        set_params(next);
    }

    void Remeshing::set_chart_solver_options(const ChartSolverOptions &options)
    {
        Params next = _params;
        next.chart_solver = options;
        set_params(next);
    }

    void Remeshing::validate_compatibility() const
    {
        std::vector<int> all_faces;
        all_faces.reserve(_system.mesh().mFaces.size());
        for (const auto &face : _system.mesh().mFaces)
            if (face.inUse && !face.erased)
                all_faces.push_back(face.id);
        check_compatibility_on_faces(
            _system.mesh(), all_faces, all_faces, _params.compatibility_tolerance, true);
    }

    void Remeshing::validate_faces_compatibility(const std::vector<int> &faces) const
    {
        const auto &mesh = _system.mesh();
        std::set<int> unique_metrics;
        for (int fid : faces)
        {
            if (!mesh.validFaceIndex(fid))
                continue;
            unique_metrics.insert(fid);
            for (int he : mesh.face_half_edges(fid))
            {
                const auto &edge = mesh.getHalfEdge(he);
                if (mesh.validHalfEdgeIndex(edge.pair))
                {
                    const int neighbour = mesh.getHalfEdge(edge.pair).face;
                    if (mesh.validFaceIndex(neighbour))
                        unique_metrics.insert(neighbour);
                }
            }
        }
        const std::vector<int> metrics_vec(unique_metrics.begin(), unique_metrics.end());
        check_compatibility_on_faces(
            mesh, faces, metrics_vec, _params.compatibility_tolerance, false);
    }

    const Remeshing::MeshT::EquiangulationReport &Remeshing::equiangulation_report() const
    {
        return _system.mesh().equiangulation_report();
    }

    bool Remeshing::fix_mesh()
    {
        bool changed = false;

        // Combine explicit bounds and ratio-based bounds by taking the stricter threshold on each side.
        double effective_min_len = _params.min_edge_length;
        double effective_max_len = _params.max_edge_length;
        if (_params.edge_length_ratios.has_value())
        {
            const auto &[min_ratio, max_ratio] = *_params.edge_length_ratios;
            double base_len = 0.0;
            if (_params.typical_edge_length.has_value())
            {
                base_len = *_params.typical_edge_length;
            }
            else
            {
                base_len = _system.mean_edge_length();
                if (base_len <= 0.0 && !_system.mesh().mVertices.empty())
                {
                    _system.needs_update({"mean_edge_length"});
                    _system.update_mesh(false, false);
                    base_len = _system.mean_edge_length();
                }
            }

            effective_min_len = std::max(effective_min_len, min_ratio * base_len);
            const double ratio_max_len = max_ratio * base_len;
            effective_max_len = (effective_max_len > 0.0)
                                    ? std::min(effective_max_len, ratio_max_len)
                                    : ratio_max_len;
        }

        if (effective_min_len > 0.0 && effective_max_len > 0.0 && effective_min_len >= effective_max_len)
            throw std::invalid_argument("Remeshing::fix_mesh: effective min edge length must be smaller than effective max edge length");

        // Split long edges before collapsing short ones so splits never bisect a
        // freshly collapsed obtuse cap and short transverse edges created by splits
        // are cleaned up in the same maintenance pass.
        if (effective_max_len > 0.0)
            changed |= split_edges_longer_than(effective_max_len) > 0;

        if (effective_min_len > 0.0)
            changed |= remove_edges_shorter_than(effective_min_len) > 0;

        if (_params.min_triangle_area > 0.0)
            changed |= remove_triangles_smaller_than(_params.min_triangle_area) > 0;

        if (_params.equiangulate)
        {
            const bool equiangulated = equiangulate() > 0;
            changed |= equiangulated;
            if (equiangulated && effective_min_len > 0.0)
                changed |= remove_edges_shorter_than(effective_min_len) > 0;
        }

        return changed;
    }

    std::array<Mat2x2, 3> Remeshing::prepare_centroid_split_metrics(int face, bool enforce_compatibility) const
    {
        using namespace ReferenceMetricChart;
        if (enforce_compatibility)
            validate_faces_compatibility({face});

        const auto &mesh = _system.mesh();
        const auto vertices = mesh.face_vertices(face);
        RemeshingPatchBuilder builder(mesh);
        const auto a = builder.get_or_add_vertex(vertices[0]);
        const auto b = builder.get_or_add_vertex(vertices[1]);
        const auto c = builder.get_or_add_vertex(vertices[2]);
        const auto m = builder.add_inserted_vertex(
            (mesh.getVertex(vertices[0]).r + mesh.getVertex(vertices[1]).r + mesh.getVertex(vertices[2]).r) / 3.0);

        // Keep the children in the same order used when applying the mesh update.
        builder.set_anchors(a, b);
        builder.add_old_face(face);
        builder.add_proposed_face({a, b, m});
        builder.add_proposed_face({b, c, m});
        builder.add_proposed_face({c, a, m});
        RemeshingPatch patch = builder.build();
        patch.centroid_split = CentroidSplitVertices{a, b, c, m};

        // Finish the parent chart, insert the centroid vertex, and transfer directly
        // from chart edge lengths when exact (or via ProposedRemeshing otherwise).
        const ChartResult chart = ChartConstruction(
            std::move(patch), enforce_compatibility, _params.compatibility_tolerance).build(_params.chart_solver);
        const auto metrics = transfer_reference_metrics(
            chart, enforce_compatibility, _params.compatibility_tolerance);
        return {metrics[0].G, metrics[1].G, metrics[2].G};
    }

    std::array<Mat2x2, 4> Remeshing::prepare_edge_split_metrics(
        const MeshT::EdgeSplitInfo &info, bool enforce_compatibility) const
    {
        using namespace ReferenceMetricChart;
        if (enforce_compatibility)
            validate_faces_compatibility({info.face0, info.face1});

        const auto &mesh = _system.mesh();
        RemeshingPatchBuilder builder(mesh);
        // These labels come from the half-edge and its pair, as for a flip.
        const auto a = builder.get_or_add_vertex(info.v0);
        const auto b = builder.get_or_add_vertex(info.v1);
        const auto c = builder.get_or_add_vertex(info.v_left);
        const auto d = builder.get_or_add_vertex(info.v_right);
        const auto m = builder.add_inserted_vertex(
            (mesh.getVertex(info.v0).r + mesh.getVertex(info.v1).r) * 0.5);

        builder.set_anchors(a, b);
        builder.add_old_face(info.face0);
        builder.add_old_face(info.face1);
        builder.add_proposed_face({a, m, c});
        builder.add_proposed_face({m, b, c});
        builder.add_proposed_face({b, m, d});
        builder.add_proposed_face({m, a, d});
        RemeshingPatch patch = builder.build();
        patch.midpoint_split = MidpointSplitVertices{a, b, c, d, m};

        const ChartResult chart = ChartConstruction(
            std::move(patch), enforce_compatibility, _params.compatibility_tolerance).build(_params.chart_solver);
        const auto metrics = transfer_reference_metrics(
            chart, enforce_compatibility, _params.compatibility_tolerance);
        return {metrics[0].G, metrics[1].G, metrics[2].G, metrics[3].G};
    }

    Remeshing::EdgeFlipPatch Remeshing::prepare_flip_patch(int half_edge) const
    {
        std::string reason;
        if (!_system.mesh().check_if_edge_flippable(half_edge, reason))
            throw std::invalid_argument("Cannot prepare a remeshing patch for this flip: " + reason);
        return build_flip_patch(half_edge);
    }

    Remeshing::EdgeFlipPatch Remeshing::build_flip_patch(int half_edge) const
    {
        using namespace ReferenceMetricChart;
        const auto &mesh = _system.mesh();
        const auto &he = mesh.getHalfEdge(half_edge);
        const auto &hep = mesh.getHalfEdge(he.pair);
        const int f0 = he.face, f1 = hep.face;
        const int he1 = he.next, hep1 = hep.next;
        const int v_a = he.from;
        const int v_b = he.to;
        const int v_c = mesh.mHalfEdges[he1].to;
        const int v_d = mesh.mHalfEdges[hep1].to;

        RemeshingPatchBuilder builder(mesh);
        // Register a, b, c, d in half-edge order; these are local patch indices.
        const auto a = builder.get_or_add_vertex(v_a);
        const auto b = builder.get_or_add_vertex(v_b);
        const auto c = builder.get_or_add_vertex(v_c);
        const auto d = builder.get_or_add_vertex(v_d);
        builder.set_anchors(a, b);
        builder.add_old_face(f0);
        builder.add_old_face(f1);

        // Match Mesh::flip_edge_prepared: f0 becomes (c, d, b), f1 becomes (d, c, a).
        builder.add_proposed_face({c, d, b});
        builder.add_proposed_face({d, c, a});

        EdgeFlipPatch result;
        result.patch = builder.build();
        result.patch.flip = FlipVertices{a, b, c, d};
        result.destination_faces = {f0, f1};
        result.destination_vertices = {{{v_c, v_d, v_b}, {v_d, v_c, v_a}}};
        return result;
    }

    Remeshing::EdgeCollapsePatch Remeshing::prepare_collapse_patch(int half_edge, int keep) const
    {
        const auto &mesh = _system.mesh();
        MeshT::EdgeRemovalInfo info;
        if (!mesh.edge_removal_info(half_edge, info, keep))
            throw std::invalid_argument("Cannot prepare a remeshing patch for this collapse");
        if (!edge_removal_geometry_is_valid(info))
            throw std::invalid_argument("Collapse would produce invalid physical geometry");

        return build_collapse_patch(info);
    }

    Remeshing::EdgeCollapsePatch Remeshing::build_collapse_patch(const MeshT::EdgeRemovalInfo &info) const
    {
        using namespace ReferenceMetricChart;
        const auto &mesh = _system.mesh();
        RemeshingPatchBuilder builder(mesh);
        const std::size_t a = builder.get_or_add_vertex(info.v_keep);
        const std::size_t b = builder.get_or_add_vertex(info.v_remove);
        builder.set_anchors(a, b);

        EdgeCollapsePatch result;
        result.keep = info.v_keep;
        result.removed = info.v_remove;
        result.deleted_faces = {info.face0, info.face1};
        for (int face : incident_faces_for_vertex(info.v_remove))
        {
            builder.add_old_face(face);
            if (face == info.face0 || face == info.face1)
                continue;

            // Collapse preserves the surviving face slots and vertex order.
            std::array<int, 3> vertices = mesh.face_vertices(face);
            for (int &vertex : vertices)
                if (vertex == info.v_remove)
                    vertex = info.v_keep;
            builder.add_proposed_face({builder.get_or_add_vertex(vertices[0]),
                                       builder.get_or_add_vertex(vertices[1]),
                                       builder.get_or_add_vertex(vertices[2])});
            result.destination_faces.push_back(face);
            result.destination_vertices.push_back(vertices);
        }
        result.patch = builder.build();
        return result;
    }

    int Remeshing::split_face_centroid(
        int face,
        std::optional<bool> preserve_Gbar,
        std::optional<bool> enforce_compatibility)
    {
        const bool preserve = preserve_Gbar.value_or(_params.preserve_Gbar);
        const bool enforce = enforce_compatibility.value_or(_params.enforce_compatibility);
        return split_face_centroid_impl(face, preserve, enforce, true);
    }

    int Remeshing::split_face_centroid_impl(
        int face, bool preserve_Gbar, bool enforce_compatibility, bool refresh)
    {
        auto &mesh = _system.mesh();
        const auto source_vertices = mesh.face_vertices(face);

        std::optional<std::array<Mat2x2, 3>> reference_metrics;
        if (preserve_Gbar)
        {
            if (!enforce_compatibility)
                checked_reference_metric(mesh.getFace(face)._property.G);
            try
            {
                reference_metrics = prepare_centroid_split_metrics(face, enforce_compatibility);
            }
            catch (const ReferenceCompatibilityError &)
            {
                if (enforce_compatibility)
                    throw;
                return invalid_index;
            }
            catch (const std::invalid_argument &)
            {
                return invalid_index;
            }
            catch (const std::runtime_error &)
            {
                return invalid_index;
            }
        }

        auto scalar_patch = capture_scalar_patch(
            {source_vertices[0], source_vertices[1], source_vertices[2]});
        const int v_new = mesh.split_face_centroid(face);
        if (v_new == invalid_index)
            return invalid_index;
        if (reference_metrics.has_value())
        {
            for (int i = 0; i < 3; ++i)
            {
                const int a = source_vertices[i];
                const int b = source_vertices[(i + 1) % 3];
                const int child_face = mesh.getHalfEdge(mesh.getHE_from_vertices(a, b)).face;
                apply_face_metric_update({child_face, (*reference_metrics)[i], {a, b, v_new}});
            }
        }

        auto &new_v = mesh.getVertex(v_new);
        new_v.property() = average_vertex_properties(
            {source_vertices[0], source_vertices[1], source_vertices[2]});
        if (_params.preserve_material_types)
            assign_majority_vertex_material(
                v_new, {source_vertices[0], source_vertices[1], source_vertices[2]});
        new_v.fixed = mesh.getVertex(source_vertices[0]).fixed &&
                      mesh.getVertex(source_vertices[1]).fixed &&
                      mesh.getVertex(source_vertices[2]).fixed;
        interpolate_vertex_component_buffers(
            v_new, {source_vertices[0], source_vertices[1], source_vertices[2]});
        scalar_patch.vertices.push_back(v_new);
        restore_scalar_patch(scalar_patch);

        if (refresh)
        {
            reset_stress_buffers();
            if (_params.preserve_material_types)
                restore_face_and_edge_material_types();
            _system.update_mesh();
        }
        return v_new;
    }

    int Remeshing::split_edge(
        int half_edge,
        std::optional<bool> preserve_Gbar,
        std::optional<bool> enforce_compatibility)
    {
        auto &mesh = _system.mesh();
        MeshT::EdgeSplitInfo info;
        if (!mesh.edge_split_info(half_edge, info))
            return invalid_index;

        const bool preserve = preserve_Gbar.value_or(_params.preserve_Gbar);
        const bool enforce = enforce_compatibility.value_or(_params.enforce_compatibility);

        const bool fixed_new = mesh.getVertex(info.v0).fixed && mesh.getVertex(info.v1).fixed;
        std::optional<std::array<Mat2x2, 4>> reference_metrics;
        if (preserve)
        {
            if (!enforce)
            {
                checked_reference_metric(mesh.getFace(info.face0)._property.G);
                checked_reference_metric(mesh.getFace(info.face1)._property.G);
            }
            try
            {
                reference_metrics = prepare_edge_split_metrics(info, enforce);
            }
            catch (const ReferenceCompatibilityError &)
            {
                if (enforce)
                    throw;
                return invalid_index;
            }
            catch (const std::invalid_argument &)
            {
                return invalid_index;
            }
            catch (const std::runtime_error &)
            {
                return invalid_index;
            }
        }

        auto scalars = capture_scalar_patch({info.v0, info.v1, info.v_left, info.v_right});
        const int v_new = mesh.split_edge(half_edge);
        if (v_new == invalid_index)
            return invalid_index;

        auto &new_v = mesh.getVertex(v_new);
        new_v.property() = average_vertex_properties({info.v0, info.v1});
        if (_params.preserve_material_types)
        {
            const int tie_break = ((info.v0 + info.v1) & 1)
                                      ? std::max(info.v0, info.v1)
                                      : std::min(info.v0, info.v1);
            assign_majority_vertex_material(
                v_new, {info.v0, info.v1, info.v_left, info.v_right}, tie_break);
        }
        new_v.fixed = fixed_new;
        interpolate_vertex_component_buffers(v_new, {info.v0, info.v1});
        scalars.vertices.push_back(v_new);
        restore_scalar_patch(scalars);

        reset_stress_buffers();

        if (reference_metrics.has_value())
        {
            const int a = info.v0;
            const int b = info.v1;
            const int c = info.v_left;
            const int d = info.v_right;
            auto face_from_edge = [&](int from, int to) -> int
            {
                const int he = mesh.getHE_from_vertices(from, to);
                if (he == invalid_index || !mesh.validHalfEdgeIndex(he))
                    throw std::logic_error("Remeshing::split_edge: missing expected half-edge");
                const int fid = mesh.mHalfEdges[he].face;
                if (!mesh.validFaceIndex(fid))
                    throw std::logic_error("Remeshing::split_edge: missing expected face");
                return fid;
            };
            apply_face_metric_update({face_from_edge(a, v_new), (*reference_metrics)[0], {a, v_new, c}});
            apply_face_metric_update({face_from_edge(v_new, b), (*reference_metrics)[1], {v_new, b, c}});
            apply_face_metric_update({face_from_edge(b, v_new), (*reference_metrics)[2], {b, v_new, d}});
            apply_face_metric_update({face_from_edge(v_new, a), (*reference_metrics)[3], {v_new, a, d}});
        }

        if (_params.preserve_material_types)
            restore_face_and_edge_material_types();
        _system.update_mesh();
        return v_new;
    }

    bool Remeshing::flip_edge(
        int half_edge,
        std::optional<bool> enforce_compatibility,
        std::optional<bool> preserve_Gbar)
    {
        const bool preserve = preserve_Gbar.value_or(_params.preserve_Gbar);
        const bool enforce = enforce_compatibility.value_or(_params.enforce_compatibility);
        if (!flip_input_is_valid(half_edge, preserve && enforce) ||
            !_system.mesh().check_if_edge_flippable(half_edge))
            return false;
        const bool changed = flip_flippable_edge(half_edge, preserve, enforce);
        if (changed)
            _system.update_mesh();
        return changed;
    }

    void Remeshing::flip_edge_between(
        int v_from,
        int v_to,
        std::optional<bool> enforce_compatibility,
        std::optional<bool> preserve_Gbar)
    {
        const int he_idx = _system.mesh().getHE_from_vertices(v_from, v_to);
        if (he_idx == invalid_index)
            throw std::runtime_error("Remeshing::flip_edge_between: vertices are not connected");
        if (!flip_edge(he_idx, enforce_compatibility, preserve_Gbar))
            throw std::runtime_error("Remeshing::flip_edge_between: edge flip was rejected");
    }

    bool Remeshing::flip_input_is_valid(int half_edge, bool check_reference_compatibility) const
    {
        const auto &mesh = _system.mesh();
        if (!mesh.validHalfEdgeIndex(half_edge))
            return false;
        const auto &he = mesh.mHalfEdges[half_edge];
        if (!mesh.validHalfEdgeIndex(he.pair))
            return false;
        const auto &hep = mesh.mHalfEdges[he.pair];
        if (!mesh.validFaceIndex(he.face) || !mesh.validFaceIndex(hep.face))
            return false;

        // If compatibility is promised, verify the two parent faces and their outside
        // neighbours BEFORE physical/material candidate filters so broken compatibility
        // raises deterministically rather than being hidden behind a candidate skip.
        if (check_reference_compatibility)
            validate_faces_compatibility({he.face, hep.face});

        return true;
    }

    bool Remeshing::flip_flippable_edge(int half_edge, bool preserve_Gbar, bool enforce_compatibility)
    {
        using namespace ReferenceMetricChart;
        const auto &mesh = _system.mesh();
        if (!preserve_Gbar)
        {
            const auto &he = mesh.getHalfEdge(half_edge);
            const auto &hep = mesh.getHalfEdge(he.pair);
            const auto ids0 = mesh.face_vertices(he.face);
            const auto ids1 = mesh.face_vertices(hep.face);
            std::vector<int> vertices(ids0.begin(), ids0.end());
            vertices.insert(vertices.end(), ids1.begin(), ids1.end());
            return apply_prepared_edge_flip(half_edge, std::move(vertices), std::nullopt);
        }

        std::array<FaceMetricUpdate, 2> updates;
        std::vector<int> vertices;
        try
        {
            EdgeFlipPatch prepared = build_flip_patch(half_edge);
            // With compatibility enforced, construct the exact unfolded chart (rejecting
            // nonconvex or incompatible patches); otherwise optimise a general chart.
            const ChartResult chart = ChartConstruction(
                std::move(prepared.patch), enforce_compatibility, _params.compatibility_tolerance)
                .build(_params.chart_solver);
            const std::vector<ReferenceMetric> metrics = transfer_reference_metrics(
                chart, enforce_compatibility, _params.compatibility_tolerance);

            for (std::size_t T = 0; T < updates.size(); ++T)
            {
                updates[T].face = prepared.destination_faces[T];
                updates[T].G = metrics[T].G;
                updates[T].vertices = prepared.destination_vertices[T];
            }
            for (const PatchVertex &vertex : chart.patch().vertices)
                vertices.push_back(vertex.mesh_vertex);
        }
        catch (const ReferenceCompatibilityError &)
        {
            if (enforce_compatibility)
                throw;
            return false;
        }
        catch (const std::invalid_argument &)
        {
            return false;
        }
        catch (const std::runtime_error &)
        {
            return false;
        }

        // Rejection above leaves the mesh unchanged. Do not swallow errors after
        // mutation: they must not be reported as a rejected, unchanged operation.
        return apply_prepared_edge_flip(half_edge, std::move(vertices), updates);
    }

    bool Remeshing::apply_prepared_edge_flip(
        int half_edge,
        std::vector<int> vertices,
        const std::optional<std::array<FaceMetricUpdate, 2>> &updates)
    {
        const auto scalars = capture_scalar_patch(std::move(vertices));
        _system.flip_edge_prepared(half_edge);

        if (updates.has_value())
        {
            apply_face_metric_update((*updates)[0]);
            apply_face_metric_update((*updates)[1]);
        }
        restore_scalar_patch(scalars);
        if (_params.preserve_material_types)
            restore_face_and_edge_material_types();
        return true;
    }

    Remeshing::CollapsePreview Remeshing::preview_edge_collapse(
        int half_edge,
        int keep,
        std::optional<bool> preserve_Gbar,
        std::optional<bool> enforce_compatibility) const
    {
        const bool preserve = preserve_Gbar.value_or(_params.preserve_Gbar);
        const bool enforce = enforce_compatibility.value_or(_params.enforce_compatibility);

        const auto &mesh = _system.mesh();
        if (preserve && enforce && mesh.validHalfEdgeIndex(half_edge))
        {
            const auto &he = mesh.mHalfEdges[half_edge];
            std::vector<int> local_faces;
            if (mesh.validVertexIndex(he.from))
            {
                const auto f0 = incident_faces_for_vertex(he.from);
                local_faces.insert(local_faces.end(), f0.begin(), f0.end());
            }
            if (mesh.validVertexIndex(he.to))
            {
                const auto f1 = incident_faces_for_vertex(he.to);
                local_faces.insert(local_faces.end(), f1.begin(), f1.end());
            }
            validate_faces_compatibility(local_faces);
        }

        CollapsePreview result;
        MeshT::EdgeRemovalInfo info;
        if (!mesh.edge_removal_info(half_edge, info, keep))
        {
            result.reason = "topology_or_fixed_vertex";
            return result;
        }
        return prepare_collapse_candidate(info, preserve, enforce);
    }

    Remeshing::CollapsePreview Remeshing::prepare_collapse_candidate(
        const MeshT::EdgeRemovalInfo &info,
        bool preserve_Gbar,
        bool enforce_compatibility) const
    {
        using namespace ReferenceMetricChart;
        CollapsePreview result;
        result.keep = info.v_keep;
        result.removed = info.v_remove;
        result.deleted_faces = {info.face0, info.face1};

        if (!edge_removal_geometry_is_valid(info))
        {
            result.reason = "physical_geometry";
            return result;
        }
        if (!preserve_Gbar)
        {
            result.accepted = true;
            return result;
        }

        try
        {
            // Prepare the topological information and boundary lengths for the patch.
            const EdgeCollapsePatch prepared = build_collapse_patch(info);
            // Build the shared chart for the patch.
            const ChartResult chart = ChartConstruction(
                prepared.patch, false, _params.compatibility_tolerance)
                .build(_params.chart_solver);
            result.chart_distortion = chart.distortion();

            // Build the proposal for the new reference metrics.
            const ProposedRemeshing proposal(chart);
            const std::vector<ReferenceMetric> targets = proposal.averaged_reference_metrics();
            const std::vector<ReferenceMetric> metrics = enforce_compatibility
                ? proposal.fit_reference_metrics()
                : targets;

            if (enforce_compatibility)
                validate_transferred_edge_lengths(prepared.patch, metrics, _params.compatibility_tolerance);

            // Build the update structures, retaining the unfitted targets for comparison.
            for (std::size_t T = 0; T < metrics.size(); ++T)
            {
                FaceMetricUpdate update;
                update.face = prepared.destination_faces[T];
                update.vertices = prepared.destination_vertices[T];
                update.G = targets[T].G;
                result.provisional.push_back(update);
                update.G = metrics[T].G;
                result.updates.push_back(update);
                if (!reference_metric_is_valid_for_collapse(update.G))
                {
                    result.reason = "invalid_reference_triangle";
                    return result;
                }
            }

            if (_params.max_collapse_area_stretch_factor &&
                !collapse_area_stretches_are_valid(prepared, metrics, *_params.max_collapse_area_stretch_factor))
            {
                result.reason = "area_stretch_change";
                return result;
            }

            // Record the prescribed boundary lengths when compatibility is enforced.
            if (enforce_compatibility)
            {
                for (const FixedReferenceLength &fixed : prepared.patch.fixed_lengths)
                {
                    const int a = prepared.patch.vertices[fixed.vertices[0]].mesh_vertex;
                    const int b = prepared.patch.vertices[fixed.vertices[1]].mesh_vertex;
                    result.fixed_edges[make_edge(a, b)] = fixed.squared_length;
                }
            }
        }
        catch (const ReferenceCompatibilityError &)
        {
            if (enforce_compatibility)
                throw;
            result.reason = "incompatible_reference_metric";
            return result;
        }
        catch (const std::invalid_argument &error)
        {
            result.reason = error.what();
            return result;
        }
        catch (const std::runtime_error &error)
        {
            result.reason = error.what();
            return result;
        }

        result.accepted = true;
        return result;
    }

    bool Remeshing::remove_edge(
        int half_edge,
        int keep,
        std::optional<bool> preserve_Gbar,
        std::optional<bool> enforce_compatibility)
    {
        ++_collapse_attempts;
        const bool preserve = preserve_Gbar.value_or(_params.preserve_Gbar);
        const bool enforce = enforce_compatibility.value_or(_params.enforce_compatibility);

        const auto &mesh = _system.mesh();
        if (preserve && enforce && mesh.validHalfEdgeIndex(half_edge))
        {
            const auto &he = mesh.mHalfEdges[half_edge];
            std::vector<int> local_faces;
            if (mesh.validVertexIndex(he.from))
            {
                const auto f0 = incident_faces_for_vertex(he.from);
                local_faces.insert(local_faces.end(), f0.begin(), f0.end());
            }
            if (mesh.validVertexIndex(he.to))
            {
                const auto f1 = incident_faces_for_vertex(he.to);
                local_faces.insert(local_faces.end(), f1.begin(), f1.end());
            }
            validate_faces_compatibility(local_faces);
        }

        // Perform basic checks on whether the proposed collapse is allowed.
        MeshT::EdgeRemovalInfo preferred;
        if (!mesh.edge_removal_info(half_edge, preferred, keep))
            return false;

        // Try both vertices if no vertex was specified to keep.
        // For automatic mixed-material collapses, alternate the preferred survivor by
        // vertex-ID parity so neither material drifts systematically.
        int first_keep = preferred.v_keep;
        int second_keep = preferred.v_remove;
        if (keep == invalid_index && _params.preserve_material_types &&
            vertex_material_name(first_keep) != vertex_material_name(second_keep) &&
            !mesh.getVertex(first_keep).fixed && !mesh.getVertex(second_keep).fixed &&
            ((first_keep + second_keep) & 1))
        {
            std::swap(first_keep, second_keep);
        }
        for (int retained : {first_keep, second_keep})
        {
            if (retained != first_keep && keep != invalid_index)
                break;

            // Prepare the topology and reference metrics for this choice of vertex.
            MeshT::EdgeRemovalInfo candidate;
            if (!mesh.edge_removal_info(half_edge, candidate, retained))
                continue;
            const CollapsePreview preview = prepare_collapse_candidate(candidate, preserve, enforce);
            if (!preview.accepted)
                continue;

            // Only try another endpoint after read-only preparation rejects it.
            if (!apply_prepared_edge_collapse(half_edge, preview.keep, preview.removed, preview.updates))
                return false;
            ++_collapse_accepts;
            return true;
        }
        return false;
    }

    bool Remeshing::apply_prepared_edge_collapse(
        int half_edge,
        int keep,
        int removed,
        const std::vector<FaceMetricUpdate> &updates)
    {
        auto &mesh = _system.mesh();
        auto scalar_vertices = mesh.vertex_neighbors(removed);
        scalar_vertices.push_back(removed);
        scalar_vertices.push_back(keep);
        const auto scalars = capture_scalar_patch(std::move(scalar_vertices));

        if (!mesh.remove_edge(half_edge, keep))
            return false;

        clear_removed_vertex_buffers(removed);
        for (const auto &update : updates)
            apply_face_metric_update(update);
        restore_scalar_patch(scalars);
        if (_params.preserve_material_types)
            restore_face_and_edge_material_types();
        _system.update_mesh();
        return true;
    }

    void Remeshing::apply_face_metric_update(const FaceMetricUpdate &update)
    {
        if (_system.mesh().face_vertices(update.face) != update.vertices)
            throw std::logic_error("Remeshing: mesh face vertex order does not match prepared metric basis");
        _system.set_reference_metric(update.face, update.G);
    }

    bool Remeshing::remove_triangle(
        int face,
        std::optional<bool> preserve_Gbar,
        std::optional<bool> enforce_compatibility)
    {
        const auto &mesh = _system.mesh();
        if (!mesh.validFaceIndex(face) || mesh.mFaces[face].erased)
            return false;

        const auto edges = mesh.triangle_edges_shortest_first(face);
        for (int edge_index : edges)
        {
            if (remove_edge(edge_index, invalid_index, preserve_Gbar, enforce_compatibility))
                return true;
        }
        return false;
    }

    int Remeshing::remove_edges_shorter_than(
        double min_length,
        std::optional<bool> preserve_Gbar,
        std::optional<bool> enforce_compatibility)
    {
        if (!std::isfinite(min_length) || min_length < 0.0)
            throw std::invalid_argument("Remeshing::remove_edges_shorter_than: threshold must be finite and non-negative");

        const bool preserve = preserve_Gbar.value_or(_params.preserve_Gbar);
        const bool enforce = enforce_compatibility.value_or(_params.enforce_compatibility);

        auto &mesh = _system.mesh();
        int removed = 0;
        while (true)
        {
            std::vector<std::pair<double, int>> candidates;
            for (const auto &he : mesh.mHalfEdges)
            {
                if (!he.inUse || he.erased || he.from == invalid_index || he.to == invalid_index)
                    continue;
                if (he.pair != invalid_index && he.id > he.pair)
                    continue;
                if (!mesh.validVertexIndex(he.from) || !mesh.validVertexIndex(he.to))
                    continue;

                const double len = mesh.edge_length(he.id);
                if (len < min_length)
                    candidates.push_back({len, he.id});
            }

            if (candidates.empty())
                break;

            std::sort(candidates.begin(), candidates.end(),
                      [](const auto &a, const auto &b)
                      {
                          if (a.first == b.first)
                              return a.second < b.second;
                          return a.first < b.first;
                      });

            bool removed_this_pass = false;
            for (const auto &candidate : candidates)
            {
                const int he_id = candidate.second;
                if (!mesh.validHalfEdgeIndex(he_id) || mesh.mHalfEdges[he_id].erased)
                    continue;
                if (mesh.edge_length(he_id) >= min_length)
                    continue;
                if (remove_edge(he_id, invalid_index, preserve, enforce))
                {
                    ++removed;
                    removed_this_pass = true;
                    break;
                }
            }

            if (!removed_this_pass)
                break;
        }
        return removed;
    }

    int Remeshing::split_edges_longer_than(
        double max_length,
        std::optional<bool> preserve_Gbar,
        std::optional<bool> enforce_compatibility)
    {
        if (!std::isfinite(max_length) || max_length <= 0.0)
            throw std::invalid_argument("Remeshing::split_edges_longer_than: threshold must be finite and positive");

        const bool preserve = preserve_Gbar.value_or(_params.preserve_Gbar);
        const bool enforce = enforce_compatibility.value_or(_params.enforce_compatibility);

        auto &mesh = _system.mesh();
        int split = 0;
        while (true)
        {
            std::vector<std::pair<double, int>> candidates;
            for (const auto &he : mesh.mHalfEdges)
            {
                if (!he.inUse || he.erased || he.from == invalid_index || he.to == invalid_index)
                    continue;
                if (he.pair != invalid_index && he.id > he.pair)
                    continue;
                if (!mesh.validVertexIndex(he.from) || !mesh.validVertexIndex(he.to))
                    continue;
                if (!mesh.can_split_edge(he.id))
                    continue;

                const double len = mesh.edge_length(he.id);
                if (len > max_length)
                    candidates.push_back({len, he.id});
            }

            if (candidates.empty())
                break;

            std::sort(candidates.begin(), candidates.end(),
                      [](const auto &a, const auto &b)
                      {
                          if (a.first == b.first)
                              return a.second < b.second;
                          return a.first > b.first;
                      });

            bool split_this_pass = false;
            for (const auto &candidate : candidates)
            {
                const int he_id = candidate.second;
                if (!mesh.validHalfEdgeIndex(he_id) || mesh.mHalfEdges[he_id].erased)
                    continue;
                if (!mesh.can_split_edge(he_id) || mesh.edge_length(he_id) <= max_length)
                    continue;
                if (split_edge(he_id, preserve, enforce) != invalid_index)
                {
                    ++split;
                    split_this_pass = true;
                    break;
                }
            }

            if (!split_this_pass)
                break;
        }
        return split;
    }

    int Remeshing::remove_triangles_smaller_than(
        double min_area,
        std::optional<bool> preserve_Gbar,
        std::optional<bool> enforce_compatibility)
    {
        if (!std::isfinite(min_area) || min_area < 0.0)
            throw std::invalid_argument("Remeshing::remove_triangles_smaller_than: threshold must be finite and non-negative");

        const bool preserve = preserve_Gbar.value_or(_params.preserve_Gbar);
        const bool enforce = enforce_compatibility.value_or(_params.enforce_compatibility);

        auto &mesh = _system.mesh();
        if (_params.min_triangle_area <= 0.0 && !mesh.mFaces.empty())
        {
            _system.needs_update({"normals"});
            _system.update_mesh(false, false);
        }

        int removed = 0;
        while (true)
        {
            std::vector<std::pair<double, int>> candidates;
            for (const auto &f : mesh.mFaces)
            {
                if (!f.inUse || f.erased || f.he == invalid_index)
                    continue;
                if (f.area < min_area)
                    candidates.push_back({f.area, f.id});
            }

            if (candidates.empty())
                break;

            std::sort(candidates.begin(), candidates.end(),
                      [](const auto &a, const auto &b)
                      {
                          if (a.first == b.first)
                              return a.second < b.second;
                          return a.first < b.first;
                      });

            bool removed_this_pass = false;
            for (const auto &candidate : candidates)
            {
                const int face_id = candidate.second;
                if (!mesh.validFaceIndex(face_id) || mesh.mFaces[face_id].erased)
                    continue;
                if (remove_triangle(face_id, preserve, enforce))
                {
                    ++removed;
                    removed_this_pass = true;
                    break;
                }
            }

            if (!removed_this_pass)
                break;
        }
        return removed;
    }

    int Remeshing::equiangulate(
        std::optional<bool> enforce_compatibility,
        std::optional<bool> preserve_Gbar,
        std::optional<int> max_passes)
    {
        const bool preserve = preserve_Gbar.value_or(_params.preserve_Gbar);
        const bool enforce = enforce_compatibility.value_or(_params.enforce_compatibility);
        const int passes = max_passes.value_or(_params.equiangulate_max_passes);
        if (passes <= 0)
            throw std::invalid_argument("Remeshing::equiangulate: max_passes must be positive");

        auto can_flip = [&](int he_idx) // WebShell: with some slack
        {
            const auto &mesh = _system.mesh();
            return _params.equiangulate_slack <= 0.0 ||
                   mesh.cotangent_opposite(he_idx) + mesh.cotangent_opposite(mesh.mHalfEdges[he_idx].pair) < -_params.equiangulate_slack;
        };
        auto do_flip = [&](int he_idx)
        {
            // Mesh::equiangulate has already checked the candidate's physical geometry.
            if (!flip_input_is_valid(he_idx, preserve && enforce))
                return false;
            return flip_flippable_edge(he_idx, preserve, enforce);
        };

        const int num_edges = _system.mesh().equiangulate(do_flip, can_flip, passes);
        if (_params.preserve_material_types)
            restore_face_and_edge_material_types();
        _system.update_mesh();
        return num_edges;
    }

    void Remeshing::refine(
        std::optional<bool> preserve_Gbar,
        std::optional<bool> enforce_compatibility)
    {
        const bool preserve = preserve_Gbar.value_or(_params.preserve_Gbar);
        const bool enforce = enforce_compatibility.value_or(_params.enforce_compatibility);

        // Collect face indices upfront to avoid mutating while iterating.
        auto &mesh = _system.mesh();
        std::vector<int> faces_to_split;
        faces_to_split.reserve(mesh.mFaces.size());
        for (const auto &f : mesh.mFaces)
            if (f.inUse && !f.erased)
                faces_to_split.push_back(f.id);

        for (int fid : faces_to_split)
            split_face_centroid_impl(fid, preserve, enforce, false);

        equiangulate(enforce, preserve);
        mesh.orient_face_normals();

        // Update cached geometry and resize/zero force, energy, and stress buffers.
        _system.update_mesh();
        reset_all_component_buffers();
    }

    bool Remeshing::edge_removal_geometry_is_valid(const MeshT::EdgeRemovalInfo &info) const
    {
        const auto &mesh = _system.mesh();
        std::vector<TopologyGeometry::Triangle> proposed;
        std::unordered_set<int> removed{info.face0, info.face1};

        for (int fid : incident_faces_for_vertex(info.v_remove))
        {
            if (fid == info.face0 || fid == info.face1)
                continue;

            const auto verts = mesh.face_vertices(fid);
            std::array<Vec3, 3> old_positions;
            std::array<Vec3, 3> new_positions;
            for (int i = 0; i < 3; ++i)
            {
                old_positions[i] = mesh.mVertices[verts[i]].r;
                new_positions[i] = (verts[i] == info.v_remove)
                    ? mesh.mVertices[info.v_keep].r
                    : old_positions[i];
            }

            Vec3 old_normal, new_normal;
            double old_quality, new_quality;
            if (!TopologyGeometry::triangle(old_positions, old_normal, old_quality) ||
                !TopologyGeometry::triangle(new_positions, new_normal, new_quality) ||
                !TopologyGeometry::aligned(old_normal, new_normal) ||
                new_quality < _params.min_triangle_quality)
                return false;

            auto new_vertices = verts;
            for (int &v : new_vertices)
                if (v == info.v_remove)
                    v = info.v_keep;
            proposed.push_back({new_vertices, new_positions});
            removed.insert(fid);
        }

        return mesh.replacement_faces_are_valid(proposed, removed);
    }

    bool Remeshing::collapse_area_stretches_are_valid(
        const EdgeCollapsePatch &patch, const std::vector<ReferenceMetric> &new_metrics, double factor) const
    {
        const auto &mesh = _system.mesh();

        // Before collapse: measure A / A0 on every face touching the vertex being removed.
        double old_min = std::numeric_limits<double>::infinity();
        double old_max = 0.0;
        for (int face : incident_faces_for_vertex(patch.removed))
        {
            const double A = mesh.face_area_and_normal(face).first;
            const double A0 = mesh.getFace(face)._property.A0;
            const double stretch = A / A0;
            if (!std::isfinite(stretch) || stretch <= 0.0)
                return false;
            old_min = std::min(old_min, stretch);
            old_max = std::max(old_max, stretch);
        }

        // After collapse: each proposed face must stay within the expanded old range.
        const double lower = old_min / factor;
        const double upper = old_max * factor;
        for (std::size_t i = 0; i < new_metrics.size(); ++i)
        {
            const double A = mesh.face_area_and_normal(patch.destination_vertices[i]).first;
            const double A0 = new_metrics[i].area;
            const double stretch = A / A0;
            if (!std::isfinite(stretch) || stretch <= 0.0 || stretch < lower || stretch > upper)
                return false;
        }
        return true;
    }

    bool Remeshing::reference_metric_is_valid_for_collapse(const Mat2x2 &G) const
    {
        double scale = 0.0;
        for (const auto &row : G.data)
            for (double x : row)
            {
                if (!std::isfinite(x))
                    return false;
                scale = std::max(scale, std::abs(x));
            }
        if (scale <= 0.0)
            return false;

        const Mat2x2 normalized = G / scale;
        const double d = det(normalized);
        if (!std::isfinite(d) || d <= 0.0 || normalized[0][0] <= 0.0)
            return false;

        const SquaredEdgeLengths lengths = squared_edge_lengths(normalized);
        const double edge_sum = lengths.ij + lengths.ik + lengths.jk;
        if (!std::isfinite(edge_sum) || edge_sum <= 0.0)
            return false;

        const double quality = 2.0 * std::sqrt(3.0) * std::sqrt(d) / edge_sum;
        return std::isfinite(quality) && quality >= _params.min_triangle_quality;
    }

    std::vector<int> Remeshing::incident_faces_for_vertex(int vid) const
    {
        const auto &mesh = _system.mesh();
        std::vector<int> faces;
        std::unordered_set<int> seen;
        for (int he : mesh.vertex_he_ring(vid))
        {
            if (!mesh.validHalfEdgeIndex(he))
                continue;
            const int fid = mesh.mHalfEdges[he].face;
            if (mesh.validFaceIndex(fid) && seen.insert(fid).second)
                faces.push_back(fid);
        }
        return faces;
    }

    // Read live positions, not cached face areas: batches can change several
    // faces before update_mesh is called (equiangulation and refinement).
    double Remeshing::scalar_barycentric_area(int vertex) const
    {
        const auto &mesh = _system.mesh();
        long double area = 0.0L;
        for (int h : mesh.vertex_he_ring(vertex))
        {
            const int f = mesh.getHalfEdge(h).face;
            if (mesh.validFaceIndex(f))
                area += mesh.face_area_and_normal(f).first / 3.0L;
        }
        return static_cast<double>(area);
    }

    Remeshing::ScalarPatch Remeshing::capture_scalar_patch(std::vector<int> vertices) const
    {
        static_assert(kMaxScalarSlots == 3, "Remeshing::ScalarPatch assumes kMaxScalarSlots == 3");
        ScalarPatch patch;
        patch.slots = _system._fields.num_slots();
        if (patch.slots == 0)
            return patch;
        std::sort(vertices.begin(), vertices.end());
        vertices.erase(std::unique(vertices.begin(), vertices.end()), vertices.end());
        patch.vertices = std::move(vertices);
        for (int id : patch.vertices)
        {
            const double area = scalar_barycentric_area(id);
            if (!std::isfinite(area) || area <= 0.0)
                throw std::runtime_error("Scalar remap requires positive barycentric areas");
            const auto &property = _system.mesh().getVertex(id)._property;
            for (int s = 0; s < patch.slots; ++s)
            {
                const double c = property.*slot_ptr(s);
                if (!std::isfinite(c))
                    throw std::runtime_error("Scalar remap requires finite concentrations");
                patch.amounts[s] += static_cast<long double>(area) * c;
                patch.nonnegative[s] = patch.nonnegative[s] && c >= 0.0;
            }
        }
        return patch;
    }

    void Remeshing::restore_scalar_patch(const ScalarPatch &patch)
    {
        if (patch.slots == 0)
            return;
        auto &mesh = _system.mesh();
        std::vector<int> ids;
        std::vector<double> areas;
        for (int id : patch.vertices)
            if (mesh.validVertexIndex(id))
            {
                ids.push_back(id);
                areas.push_back(scalar_barycentric_area(id));
            }
        std::array<std::vector<double>, kMaxScalarSlots> corrected;
        for (int s = 0; s < patch.slots; ++s)
        {
            std::vector<double> trial;
            for (int id : ids)
                trial.push_back(mesh.getVertex(id)._property.*slot_ptr(s));
            corrected[s] = conservative_scalar_projection(
                areas, trial, patch.amounts[s], patch.nonnegative[s]);
        }
        for (std::size_t i = 0; i < ids.size(); ++i)
        {
            auto &v = mesh.getVertex(ids[i]);
            v.bary_area = areas[i];
            for (int s = 0; s < patch.slots; ++s)
            {
                v._property.*slot_ptr(s) = corrected[s][i];
                v._property.chems_N[s] = areas[i] * corrected[s][i];
            }
        }
    }

    Remeshing::MeshT::VertexProperty Remeshing::average_vertex_properties(
        std::initializer_list<int> vertex_indices) const
    {
        if (vertex_indices.size() == 0)
            throw std::runtime_error("average_vertex_properties: no vertices provided");

        const auto &mesh = _system.mesh();
        const auto &first_prop = mesh.getVertex(*vertex_indices.begin()).property();
        MeshT::VertexProperty out;
        out.mass = 0.0;
        const double inv_count = 1.0 / static_cast<double>(vertex_indices.size());

        bool same_vert_type = true;
        bool same_vert_type_id = true;
        bool same_vert_type_name = true;
        bool same_constraint = true;

        for (int vertex_index : vertex_indices)
        {
            const auto &prop = mesh.getVertex(vertex_index).property();

            same_vert_type = same_vert_type && (prop.vert_type == first_prop.vert_type);
            same_vert_type_id = same_vert_type_id && (prop.vert_type_id == first_prop.vert_type_id);
            same_vert_type_name = same_vert_type_name && (prop.vert_type_name == first_prop.vert_type_name);
            same_constraint = same_constraint && (prop.constraint == first_prop.constraint);

            out.mass += prop.mass;
            out.vel += prop.vel;
            out.force += prop.force;
            out.viscous_force += prop.viscous_force;
            out.phi += prop.phi;
            out.psi += prop.psi;
            out.rho += prop.rho;
            out.U += prop.U;
            out.V += prop.V;
            out.W += prop.W;
        }

        out.mass *= inv_count;
        out.vel *= inv_count;
        out.force *= inv_count;
        out.viscous_force *= inv_count;
        out.phi *= inv_count;
        out.psi *= inv_count;
        out.rho *= inv_count;
        out.U *= inv_count;
        out.V *= inv_count;
        out.W *= inv_count;

        out.vert_type = same_vert_type ? first_prop.vert_type : -1;
        out.vert_type_id = same_vert_type_id ? first_prop.vert_type_id : -1;
        out.vert_type_name = same_vert_type_name ? first_prop.vert_type_name : "";
        out.constraint = same_constraint ? first_prop.constraint : "";
        return out;
    }

    void Remeshing::interpolate_vertex_component_buffers(
        int v_new, std::initializer_list<int> source_vertices)
    {
        if (source_vertices.size() == 0)
            throw std::runtime_error("interpolate_vertex_component_buffers: no vertices provided");

        const std::size_t n_vertices = _system.mesh().mVertices.size();
        const double inv_count = 1.0 / static_cast<double>(source_vertices.size());
        auto mean_vertex_component = [&](auto &buf, const auto &zero)
        {
            if (buf.size() < n_vertices)
                buf.resize(n_vertices, zero);

            auto value = zero;
            bool valid_sources = true;
            for (int vertex_index : source_vertices)
            {
                if (vertex_index < 0 || vertex_index >= static_cast<int>(buf.size()))
                {
                    valid_sources = false;
                    break;
                }
                value += buf[vertex_index];
            }

            if (valid_sources)
            {
                value *= inv_count;
                buf[v_new] = value;
            }
            else
            {
                buf[v_new] = zero;
            }
        };

        for (auto &kv : _system.force_components)
            mean_vertex_component(kv.second, Vec3{0.0, 0.0, 0.0});
        for (auto &kv : _system.energy_components)
            mean_vertex_component(kv.second, 0.0);
    }

    void Remeshing::clear_removed_vertex_buffers(int removed)
    {
        auto clear_entry = [&](auto &buf, const auto &zero)
        {
            if (removed >= 0 && removed < static_cast<int>(buf.size()))
                buf[removed] = zero;
        };
        for (auto &kv : _system.force_components)
            clear_entry(kv.second, Vec3{0.0, 0.0, 0.0});
        for (auto &kv : _system.energy_components)
            clear_entry(kv.second, 0.0);
    }

    void Remeshing::reset_stress_buffers()
    {
        const std::size_t n_faces = _system.mesh().mFaces.size();
        for (auto &kv : _system.stress_components)
            kv.second.assign(n_faces, Mat2x2{});
    }

    void Remeshing::reset_all_component_buffers()
    {
        const std::size_t n_vertices = _system.mesh().mVertices.size();
        for (auto &kv : _system.force_components)
            kv.second.assign(n_vertices, Vec3{0.0, 0.0, 0.0});
        for (auto &kv : _system.energy_components)
            kv.second.assign(n_vertices, 0.0);
        reset_stress_buffers();
    }

    std::string Remeshing::vertex_material_name(int vertex_index) const
    {
        if (!_system.mesh().validVertexIndex(vertex_index))
            return "";
        return _system.mesh().getVertex(vertex_index).property().vert_type_name;
    }

    void Remeshing::copy_vertex_material(int target, int source)
    {
        auto &dst = _system.mesh().getVertex(target).property();
        const auto &src = _system.mesh().getVertex(source).property();
        dst.vert_type = src.vert_type;
        dst.vert_type_id = src.vert_type_id;
        dst.vert_type_name = src.vert_type_name;
    }

    void Remeshing::assign_majority_vertex_material(
        int target,
        std::initializer_list<int> sources,
        int tie_break_source)
    {
        std::map<std::string, int> counts;
        for (int source : sources)
        {
            const std::string name = vertex_material_name(source);
            if (!name.empty())
                ++counts[name];
        }
        if (counts.empty())
            return;

        int max_count = 0;
        for (const auto &[name, count] : counts)
            max_count = std::max(max_count, count);

        std::string selected;
        int winners = 0;
        for (const auto &[name, count] : counts)
        {
            if (count == max_count)
            {
                selected = name;
                ++winners;
            }
        }
        if (winners > 1 && tie_break_source != invalid_index)
            selected = vertex_material_name(tie_break_source);

        for (int source : sources)
        {
            if (vertex_material_name(source) == selected)
            {
                copy_vertex_material(target, source);
                return;
            }
        }
    }

    void Remeshing::restore_face_material_types()
    {
        auto &mesh = _system.mesh();
        for (auto &face : mesh.mFaces)
        {
            if (!face.inUse || face.erased || face.he == invalid_index)
                continue;

            const auto vertices = mesh.face_vertices(face.id);
            std::map<std::string, int> counts;
            for (int vertex : vertices)
            {
                const std::string name = vertex_material_name(vertex);
                if (!name.empty())
                    ++counts[name];
            }
            if (counts.empty())
                continue;

            auto winner = std::max_element(
                counts.begin(), counts.end(),
                [](const auto &a, const auto &b)
                {
                    if (a.second != b.second)
                        return a.second < b.second;
                    return a.first > b.first;
                });
            _system.addFaceType(winner->first);
            const int type_id = _system._face_type_name_id.at(winner->first);
            face._property.face_type = type_id;
            face._property.face_type_id = type_id;
            face._property.face_type_name = winner->first;
        }
    }

    void Remeshing::restore_edge_material_types()
    {
        auto &mesh = _system.mesh();
        for (auto &he : mesh.mHalfEdges)
        {
            if (!he.inUse || he.erased || he.from == invalid_index || he.to == invalid_index)
                continue;
            if (he.pair != invalid_index && he.id > he.pair)
                continue;

            const std::string from_type = vertex_material_name(he.from);
            const std::string to_type = vertex_material_name(he.to);
            if (from_type.empty() || to_type.empty())
                continue;
            const std::string edge_type = from_type == to_type ? from_type : "interface";
            _system.addEdgeType(edge_type);
            const int type_id = _system._edge_type_name_id.at(edge_type);

            auto set_type = [&](int halfedge_index)
            {
                if (!mesh.validHalfEdgeIndex(halfedge_index))
                    return;
                auto &property = mesh.mHalfEdges[halfedge_index]._property;
                property.he_type = type_id;
                property.he_type_id = type_id;
                property.he_type_name = edge_type;
            };
            set_type(he.id);
            set_type(he.pair);
        }
    }

    void Remeshing::restore_face_and_edge_material_types()
    {
        restore_face_material_types();
        restore_edge_material_types();
    }
} // namespace AS
