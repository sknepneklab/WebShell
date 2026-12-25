#include "reference_metric_chart_construction.hpp"
#include "reference_metric.hpp"
#include "topology_geometry.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>

namespace AS::ReferenceMetricChart
{
    ChartResult::ChartResult(RemeshingPatch patch, std::vector<Vec2> coordinates,
                             double distortion, std::size_t iterations, bool exact)
        : _patch(std::move(patch)), _completed_coordinates(std::move(coordinates)),
          _distortion(distortion), _iterations(iterations), _exact(exact) {}

    ChartConstruction::ChartConstruction(
        RemeshingPatch patch,
        bool use_exact,
        double compatibility_tolerance)
        : _patch(std::move(patch)), _compatibility_tolerance(compatibility_tolerance)
    {
        if (!std::isfinite(_compatibility_tolerance) || _compatibility_tolerance < 0.0)
            throw std::invalid_argument("Compatibility tolerance must be finite and non-negative");
        prepare_patch();
        if (use_exact && (_patch.midpoint_split || _patch.centroid_split))
        {
            initialise_exact_split_parent();
            _exact = true;
        }
        else if (use_exact && _patch.flip)
        {
            initialise_exact_flip();
            _exact = true;
        }
        else
        {
            initialise_coordinates();
        }
    }

    // Check and record everything that stays fixed when chart vertices move.
    void ChartConstruction::prepare_patch()
    {
        const std::size_t n = _patch.vertices.size();

        // TopologyGeometry::Triangle stores vertex IDs as int.
        if (n > static_cast<std::size_t>(std::numeric_limits<int>::max()))
            throw std::invalid_argument("Patch vertex IDs exceed the intersection helper's index range");

        if (_patch.anchors[0] >= n || _patch.anchors[1] >= n || _patch.anchors[0] == _patch.anchors[1])
            throw std::invalid_argument("Chart construction needs two distinct patch anchors");

        // Validate physical R^3 positions before projecting onto the tangent plane.
        for (const PatchVertex &vertex : _patch.vertices)
            if (!TopologyGeometry::finite(vertex.position))
                throw std::invalid_argument("Physical patch positions must be finite");

        for (const OldFace &face : _patch.old_faces)
            _old_triangles.push_back(face.vertices);

        _boundary = prepare_boundary(_old_triangles);
        if (_boundary != prepare_boundary(_patch.new_faces))
            throw std::invalid_argument("Old and proposed triangles must have the same directed boundary");

        // Validate old reference metrics once and find the patch length scale l_scale.
        double metric_scale = 0.0;
        std::vector<bool> old_vertex(n, false);
        for (OldFace &face : _patch.old_faces)
        {
            face.reference_metric = checked_reference_metric(face.reference_metric).G;
            metric_scale = std::max(metric_scale, squared_edge_lengths(face.reference_metric).max());
            for (std::size_t vertex : face.vertices)
                old_vertex[vertex] = true;
        }
        // Split vertices are appended after the parent chart has been constructed.
        if (int(_patch.flip.has_value()) + int(_patch.midpoint_split.has_value()) +
            int(_patch.centroid_split.has_value()) > 1)
            throw std::invalid_argument("A patch can describe only one operation");
        std::optional<std::size_t> inserted;
        if (_patch.midpoint_split) inserted = _patch.midpoint_split->m;
        if (_patch.centroid_split) inserted = _patch.centroid_split->m;
        if (inserted && (inserted.value() != n - 1 || old_vertex[inserted.value()]))
            throw std::invalid_argument("Subdivision needs one new vertex after the parent vertices");
        _parent_vertex_count = inserted ? n - 1 : n;
        _parent_coordinates = std::vector<Vec2>(_parent_vertex_count);
        validate_split_patch();
        for (std::size_t vertex = 0; vertex < n; ++vertex)
            if (!old_vertex[vertex] && inserted != vertex)
                throw std::invalid_argument("General chart construction does not yet support inserted or unused vertices");

        _length_scale = std::sqrt(metric_scale);

        // Store normalised s_ij,F / l_scale^2 for each old face-edge incidence.
        for (const OldFace &face : _patch.old_faces)
        {
            const Mat2x2 G = face.reference_metric / metric_scale;
            const auto lengths = squared_edge_lengths(G).in_basis_order(); // (ij, ik, jk)
            for (double length : lengths)
                if (!std::isfinite(length) || length <= 0.0)
                    throw std::runtime_error("Reference edge length is not representable at the patch scale");

            const TriangleVertexIndices &v = face.vertices;
            _edge_terms.push_back({v[0], v[1], lengths[0]});
            _edge_terms.push_back({v[0], v[2], lengths[1]});
            _edge_terms.push_back({v[1], v[2], lengths[2]});
        }
    }

    // Verify manifold directed edges and extract the single simple closed outer boundary loop.
    ChartConstruction::Boundary ChartConstruction::prepare_boundary(
        const std::vector<TriangleVertexIndices> &faces) const
    {
        if (faces.empty())
            throw std::invalid_argument("A patch triangulation cannot be empty");

        // 1. Each directed half-edge may appear at most once within the triangulation.
        std::set<DirectedEdge> directed;
        for (const TriangleVertexIndices &face : faces)
        {
            for (std::size_t vertex : face)
                if (vertex >= _patch.vertices.size())
                    throw std::invalid_argument("A patch face refers to a missing vertex");

            for (std::size_t i = 0; i < 3; ++i)
            {
                const bool inserted = directed.emplace(face[i], face[(i + 1) % 3]).second;
                if (!inserted)
                    throw std::invalid_argument("Two patch faces use the same directed edge");
            }
        }

        // 2. Unpaired directed half-edges form the patch's outer boundary.
        Boundary boundary;
        for (const DirectedEdge &edge : directed)
            if (directed.count({edge.second, edge.first}) == 0)
                boundary.insert(edge);
        if (boundary.empty())
            throw std::invalid_argument("Patch triangulation has no outer boundary");

        // 3. The outer boundary must form one simple closed cycle with no pinched vertices.
        std::map<std::size_t, std::size_t> next;
        std::set<std::size_t> incoming;
        for (const auto &[from, to] : boundary)
        {
            const bool new_outgoing = next.emplace(from, to).second;
            const bool new_incoming = incoming.insert(to).second;
            if (!new_outgoing || !new_incoming)
                throw std::invalid_argument("A boundary vertex has multiple incoming or outgoing connections");
        }

        const std::size_t start = next.begin()->first;
        std::size_t current = start;
        for (std::size_t step = 0; step < boundary.size(); ++step)
        {
            const auto edge = next.find(current);
            if (edge == next.end())
                throw std::invalid_argument("Patch boundary has a broken end");
            current = edge->second;
            if (current == start && step + 1 != boundary.size())
                throw std::invalid_argument("Patch boundary has more than one loop");
        }
        if (current != start)
            throw std::invalid_argument("Patch boundary does not close");
        return boundary;
    }

    // Place the apex of an ordered reference triangle (a, b, apex) with s = (s_ab, s_a_apex, s_b_apex)
    // when a = (0, 0) and b = (l_ab, 0), using sign = +1 above or -1 below the v^1-axis.
    Vec2 ChartConstruction::unfold_triangle_apex(const SquaredEdgeLengths &s, double l_ab, double sign)
    {
        const double x = (s.ij + s.ik - s.jk) / (2.0 * l_ab);
        const double height_sq = s.ik - x * x;
        if (!std::isfinite(height_sq) || height_sq <= 0.0)
            throw std::runtime_error("Exact chart has a degenerate reference triangle");
        return {x, sign * std::sqrt(height_sq)};
    }

    SquaredEdgeLengths ChartConstruction::reference_edge_lengths(const TriangleVertexIndices &vertices) const
    {
        // Find the old face and look up its normalised squared side lengths in the requested vertex order.
        const double scale_sq = _length_scale * _length_scale;
        for (const OldFace &face : _patch.old_faces)
            if (std::is_permutation(face.vertices.begin(), face.vertices.end(), vertices.begin()))
                return squared_edge_lengths_in_order(face.reference_metric / scale_sq, face.vertices, vertices);

        throw std::invalid_argument("Requested vertex order does not identify an old patch face");
    }

    void ChartConstruction::initialise_exact_flip()
    {
        const auto [a, b, c, d] = _patch.flip.value();
        if (_patch.vertices.size() != 4 || _patch.old_faces.size() != 2 || _patch.new_faces.size() != 2 ||
            _patch.anchors != std::array<std::size_t, 2>{a, b})
            throw std::invalid_argument("Invalid edge-flip patch");

        std::vector<Vec2> coordinates = unfold_edge(a, b, c, d);

        // For flips, valid_parent_coordinates also checks _patch.new_faces = {(c,d,b), (d,c,a)}
        // for positive anticlockwise area (0 < x_cross < L_ab) and non-overlap.
        if (!valid_parent_coordinates(coordinates))
            throw std::runtime_error("Exact flip chart is invalid for the proposed triangulation");
        _parent_coordinates = std::move(coordinates);
        _evaluation = evaluate(_parent_coordinates);
    }

    // Unfold the two parents of either an edge flip or an interior edge split.
    std::vector<Vec2> ChartConstruction::unfold_edge(
        std::size_t a, std::size_t b, std::size_t c, std::size_t d) const
    {
        const SquaredEdgeLengths abc = reference_edge_lengths({a, b, c});
        const SquaredEdgeLengths abd = reference_edge_lengths({a, b, d});

        // Both parents must measure the shared edge (a, b) equally; do not average a disagreement.
        if (std::abs(abc.ij - abd.ij) > _compatibility_tolerance * std::max(abc.ij, abd.ij))
            throw ReferenceCompatibilityError("Exact edge chart requires compatible shared reference lengths");

        const double l_ab = std::sqrt(abc.ij);
        std::vector<Vec2> coordinates(_parent_vertex_count);
        coordinates[a] = {0, 0};
        coordinates[b] = {l_ab, 0};
        coordinates[c] = unfold_triangle_apex(abc, l_ab, +1.0);
        coordinates[d] = unfold_triangle_apex(abd, l_ab, -1.0);
        return coordinates;
    }

    void ChartConstruction::validate_split_patch() const
    {
        if (_patch.midpoint_split)
        {
            const auto [a, b, c, d, m] = _patch.midpoint_split.value();
            const std::set<std::size_t> vertices{a, b, c, d, m};
            if (_patch.vertices.size() != 5 || vertices != std::set<std::size_t>{0, 1, 2, 3, 4} ||
                _patch.old_faces.size() != 2 ||
                _patch.new_faces != std::vector<TriangleVertexIndices>{{a, m, c}, {m, b, c}, {b, m, d}, {m, a, d}} ||
                _patch.anchors != std::array<std::size_t, 2>{a, b})
                throw std::invalid_argument("Invalid midpoint subdivision patch");
        }
        else if (_patch.centroid_split)
        {
            const auto [a, b, c, m] = _patch.centroid_split.value();
            const std::set<std::size_t> vertices{a, b, c, m};
            if (_patch.vertices.size() != 4 || vertices != std::set<std::size_t>{0, 1, 2, 3} ||
                _patch.old_faces.size() != 1 ||
                _patch.new_faces != std::vector<TriangleVertexIndices>{{a, b, m}, {b, c, m}, {c, a, m}} ||
                _patch.anchors != std::array<std::size_t, 2>{a, b})
                throw std::invalid_argument("Invalid centroid subdivision patch");
        }
    }

    void ChartConstruction::initialise_exact_split_parent()
    {
        if (_patch.midpoint_split)
        {
            const auto [a, b, c, d, m] = _patch.midpoint_split.value();
            _parent_coordinates = unfold_edge(a, b, c, d);
        }
        else
        {
            const auto [a, b, c, m] = _patch.centroid_split.value();
            // Embed the single parent reference triangle using the same cosine-rule layout.
            const SquaredEdgeLengths abc = reference_edge_lengths({a, b, c});
            const double l_ab = std::sqrt(abc.ij);
            _parent_coordinates[a] = {0, 0};
            _parent_coordinates[b] = {l_ab, 0};
            _parent_coordinates[c] = unfold_triangle_apex(abc, l_ab, +1.0);
        }
        if (!valid_parent_coordinates(_parent_coordinates))
            throw std::runtime_error("Exact subdivision produced an invalid parent chart");
        _evaluation = evaluate(_parent_coordinates);
    }

    // Construct an initial trial chart by projecting physical R^3 positions onto the patch tangent plane.
    void ChartConstruction::initialise_coordinates()
    {
        // Fix both coordinates of anchor a and the y-coordinate of anchor b (leaving v_b.x > 0 free).
        _free_coordinate_indices.clear();
        for (std::size_t vertex = 0; vertex < _parent_vertex_count; ++vertex)
        {
            if (vertex == _patch.anchors[0])
                continue;
            _free_coordinate_indices.push_back(2 * vertex);
            if (vertex != _patch.anchors[1])
                _free_coordinate_indices.push_back(2 * vertex + 1);
        }

        // Compute area-weighted mean normal of the patch's old faces.
        Vec3 mean_normal; // Notes: sum A_F n_hat_F, then normalised to n_hat.
        double normal_weight = 0.0;
        for (const TriangleVertexIndices &face : _old_triangles)
        {
            const Vec3 &a = _patch.vertices[face[0]].position;
            const Vec3 &b = _patch.vertices[face[1]].position;
            const Vec3 &c = _patch.vertices[face[2]].position;
            const Vec3 normal = (b - a).cross(c - a);
            mean_normal += normal;
            normal_weight += normal.len();
        }

        // normalise (and check weights are sensible)
        constexpr double tolerance = 64.0 * std::numeric_limits<double>::epsilon();
        const double normal_length = mean_normal.len();
        if (!std::isfinite(normal_length) || normal_length <= tolerance * normal_weight)
            throw std::runtime_error("Cannot define the initial chart's average normal");

        mean_normal = mean_normal / normal_length; // final normal

        // Notes: origin r_a, direction r_b-r_a, and its tangent-plane projection.
        const Vec3 &origin = _patch.vertices[_patch.anchors[0]].position;            // set first anchor as origin of the chart
        const Vec3 direction = _patch.vertices[_patch.anchors[1]].position - origin; // put second anchor in the direction of the chart's x-axis
        const Vec3 projected = direction - mean_normal * mean_normal.dot(direction); // project into the tangent plane
        const double anchor_length = projected.len();
        if (!std::isfinite(anchor_length) || anchor_length <= tolerance * direction.len())
            throw std::runtime_error("Cannot define the initial chart's anchor direction");
        const Vec3 ex = projected / anchor_length, ey = mean_normal.cross(ex); // Notes: t_1, t_2.

        std::vector<Vec2> projected_positions(_parent_vertex_count);
        for (std::size_t i = 0; i < _parent_vertex_count; ++i)
        {
            const Vec3 relative = _patch.vertices[i].position - origin; // compute the relative position of the vertex to the origin
            projected_positions[i] = Vec2{relative.dot(ex), relative.dot(ey)};
        }
        projected_positions[_patch.anchors[0]] = Vec2{0, 0};
        projected_positions[_patch.anchors[1]] = Vec2{anchor_length, 0};

        // Normalise initial chart coordinates by the maximum projected old-edge length,
        // so both initial coordinates and normalised reference targets are O(1).
        double max_projected_edge_sq = 0.0;
        for (const EdgeTerm &edge : _edge_terms)
            max_projected_edge_sq = std::max(
                max_projected_edge_sq, (projected_positions[edge.to] - projected_positions[edge.from]).len2());
        const double projected_scale = std::sqrt(max_projected_edge_sq);
        if (!std::isfinite(projected_scale) || projected_scale <= 0.0)
            throw std::runtime_error("Cannot define the initial chart's physical length scale");

        for (std::size_t i = 0; i < _parent_vertex_count; ++i)
            _parent_coordinates[i] = projected_positions[i] / projected_scale;

        if (!valid_parent_coordinates(_parent_coordinates)) // check initial coords are valid
            throw std::runtime_error("Initial chart is invalid for the old or proposed triangulation");
        _evaluation = evaluate(_parent_coordinates); // compute initial evaluation of the chart
    }

    bool ChartConstruction::valid_parent_coordinates(const std::vector<Vec2> &parent_coordinates) const
    {
        if (parent_coordinates.size() != _parent_vertex_count ||
            !valid_triangles(parent_coordinates, _old_triangles))
            return false;

        // Splits construct only the parents; their children are checked after insertion.
        if (_patch.midpoint_split || _patch.centroid_split)
            return true;
        // Flips and collapses must also admit the proposed faces during construction.
        return valid_triangles(parent_coordinates, _patch.new_faces);
    }

    bool ChartConstruction::valid_completed_coordinates(const std::vector<Vec2> &completed_coordinates) const
    {
        return completed_coordinates.size() == _patch.vertices.size() &&
            valid_triangles(completed_coordinates, _old_triangles) &&
            valid_triangles(completed_coordinates, _patch.new_faces);
    }

    // The same geometric checks apply to either triangulation, using its supplied coordinates.
    bool ChartConstruction::valid_triangles(
        const std::vector<Vec2> &coordinates, const std::vector<TriangleVertexIndices> &faces)
    {
        for (const Vec2 &point : coordinates)
            if (!std::isfinite(point[0]) || !std::isfinite(point[1]))
                return false; // A chart position contains NaN or infinity.

        std::vector<TopologyGeometry::Triangle> triangles;
        for (const TriangleVertexIndices &face : faces)
        {
            TopologyGeometry::Triangle triangle;
            for (std::size_t i = 0; i < 3; ++i)
            {
                const Vec2 &point = coordinates[face[i]];
                triangle.ids[i] = static_cast<int>(face[i]);
                triangle.points[i] = Vec3{point[0], point[1], 0};
            }
            Vec3 normal;
            double quality;
            if (!TopologyGeometry::triangle(triangle.points, normal, quality))
                return false; // A triangle is degenerate or below the quality tolerance.
            if (normal[2] <= 0.0)
                return false; // A triangle is not counterclockwise in the chart.
            triangles.push_back(triangle);
        }
        for (std::size_t i = 0; i < triangles.size(); ++i)
            for (std::size_t j = i + 1; j < triangles.size(); ++j)
                if (TopologyGeometry::overlap(triangles[i], triangles[j]))
                    return false; // Faces in this triangulation overlap beyond allowed shared connections.
        return true;
    }

    // Compute energies and jacobians for the current proposal
    ChartEvaluation ChartConstruction::evaluate(const std::vector<Vec2> &coordinates) const
    {
        ChartEvaluation result{DenseVector(_edge_terms.size()),
                               DenseMatrix(_edge_terms.size(), 2 * coordinates.size())};
        // Iterate over each directed edge in the patch, compute the residual and jacobian contributions
        for (std::size_t c = 0; c < _edge_terms.size(); ++c)
        {
            const EdgeTerm &edge = _edge_terms[c];
            const Vec2 displacement = coordinates[edge.to] - coordinates[edge.from];      // Notes: d_ij^mu.
            const double residual = displacement.len2() / edge.reference_length_sq - 1.0; // Notes: r_ij,F.
            result.residuals[c] = residual;
            result.objective += residual * residual;
            for (std::size_t axis = 0; axis < 2; ++axis) // axis is mu; column 2*vertex + axis indexes v_vertex^mu.
            {
                const double value = 2 * displacement[axis] / edge.reference_length_sq;
                result.jacobian(c, 2 * edge.from + axis) = -value;
                result.jacobian(c, 2 * edge.to + axis) = value;
            }
        }
        return result;
    }

    ChartResult ChartConstruction::build(const ChartSolverOptions &options)
    {
        if (options.max_iterations == 0 || options.max_attempts == 0 ||
            !std::isfinite(options.initial_damping) || options.initial_damping <= 0.0 ||
            !std::isfinite(options.residual_tolerance) || options.residual_tolerance <= 0.0 ||
            !std::isfinite(options.gradient_tolerance) || options.gradient_tolerance <= 0.0 ||
            !std::isfinite(options.step_tolerance) || options.step_tolerance <= 0.0)
            throw std::invalid_argument("Chart solver limits and tolerances must be finite and positive");

        const std::size_t iterations = _exact ? 0 : optimise(options);
        std::vector<Vec2> completed_coordinates(_patch.vertices.size());
        std::copy(_parent_coordinates.begin(), _parent_coordinates.end(), completed_coordinates.begin());

        // The parent chart is finished. Add the prescribed vertex without another solve.
        if (_patch.midpoint_split)
        {
            const auto [a, b, c, d, m] = _patch.midpoint_split.value();
            completed_coordinates[m] = (_parent_coordinates[a] + _parent_coordinates[b]) * 0.5;
        }
        else if (_patch.centroid_split)
        {
            const auto [a, b, c, m] = _patch.centroid_split.value();
            completed_coordinates[m] = (_parent_coordinates[a] + _parent_coordinates[b] + _parent_coordinates[c]) / 3.0;
        }
        for (Vec2 &point : completed_coordinates)
            point = point * _length_scale;
        if (!valid_completed_coordinates(completed_coordinates))
            throw std::runtime_error("Completed chart is invalid for the old or proposed triangulation");
        return ChartResult(_patch, std::move(completed_coordinates), _evaluation.objective, iterations, _exact);
    }

    // Maps between our flattened vector of free coordinates and the 2D chart coordinates of each vertex.
    std::vector<Vec2> ChartConstruction::displaced_coordinates(const DenseVector &step) const
    {
        auto trial = _parent_coordinates;
        for (std::size_t a = 0; a < _free_coordinate_indices.size(); ++a)
        {
            const std::size_t component = _free_coordinate_indices[a];
            trial[component / 2][component % 2] += step[a];
        }
        return trial;
    }

    // Damped Gauss-Newton on the free coordinates. Only accepted trials update
    // the stored coordinates and evaluation, keeping these two records in step.
    std::size_t ChartConstruction::optimise(const ChartSolverOptions &options)
    {
        double damping = options.initial_damping; // Notes: lambda.
        for (std::size_t iteration = 0;; ++iteration)
        {
            if (!std::isfinite(_evaluation.objective))
                throw std::runtime_error("Chart objective is not finite");
            const std::size_t n = _free_coordinate_indices.size();
            // M contains only free columns of the full Jacobian in the notes.
            const DenseMatrix M = select_columns(_evaluation.jacobian, _free_coordinate_indices);
            const DenseMatrix Mt = transpose(M);
            const DenseMatrix H = Mt * M;
            const auto half_gradient = Mt * _evaluation.residuals; // Notes: g = M^T r = (1/2) dE_chart/dv_free.

            for (std::size_t a = 0; a < n; ++a)
                if (!std::isfinite(half_gradient[a]) || !std::isfinite(H(a, a)))
                    throw std::runtime_error("Chart derivatives are not finite");
            const double half_gradient_norm = max_abs(half_gradient);

            const double residual_count = static_cast<double>(_evaluation.residuals.size()); // Notes: N_R.
            if (std::sqrt(_evaluation.objective / residual_count) <= options.residual_tolerance ||
                2.0 * half_gradient_norm / residual_count <= options.gradient_tolerance)
                return iteration;
            if (iteration == options.max_iterations)
                throw std::runtime_error("Chart optimiser reached its iteration limit without convergence");

            double coordinate_scale = 1.0;
            for (const Vec2 &point : _parent_coordinates)
                coordinate_scale = std::max({coordinate_scale, std::abs(point[0]), std::abs(point[1])});

            bool accepted = false;
            for (std::size_t attempt = 0; attempt < options.max_attempts; ++attempt)
            {
                // Notes: (H + lambda diag(H)) Delta v_free = -g.
                DenseMatrix damped = H;
                for (std::size_t a = 0; a < n; ++a)
                    damped(a, a) += damping * H(a, a);
                DenseVector step;
                try
                {
                    step = solve_scaled_spd_system(damped, -half_gradient);
                }
                catch (const std::runtime_error &)
                {
                    damping *= 10.0;
                    continue;
                }
                const double max_step = max_abs(step);

                auto trial = displaced_coordinates(step);
                if (trial[_patch.anchors[1]][0] > 0.0 && valid_parent_coordinates(trial))
                {
                    ChartEvaluation trial_evaluation = evaluate(trial);
                    // Predicted decrease in E_chart = r^T r from the Gauss-Newton quadratic model.
                    const double predicted =
                        -2.0 * dot(half_gradient, step) - dot(step, H * step);
                    const double actual = _evaluation.objective - trial_evaluation.objective;

                    const double objective_resolution =
                        64.0 * std::numeric_limits<double>::epsilon() * _evaluation.objective;
                    // Excessive damping can round the trial back to the current point.
                    // Try a larger step before judging convergence from its size.
                    if (damping > 1.0 && actual == 0.0 && predicted >= 0.0 && predicted <= objective_resolution)
                    {
                        damping /= 10.0;
                        continue;
                    }

                    // On curved patches E_chart* > 0, so near the minimum a weakly damped step can
                    // fall below double-precision objective resolution before gradient_tolerance hits.
                    const bool converged_step =
                        attempt == 0 && damping <= 1.0 &&
                        (max_step <= options.step_tolerance * coordinate_scale ||
                         (predicted > 0.0 &&
                          predicted <= objective_resolution));

                    if (std::isfinite(trial_evaluation.objective) && std::isfinite(predicted) && predicted > 0.0 && actual > 0.0)
                    {
                        const double ratio = actual / predicted; // Notes: rho.
                        if (ratio > 1e-4)
                        {
                            _parent_coordinates = std::move(trial);
                            _evaluation = std::move(trial_evaluation);
                            if (converged_step)
                                return iteration + 1;
                            if (ratio > 0.75)
                                damping = std::max(damping / 3.0, 1e-12);
                            else if (ratio < 0.25)
                                damping *= 2.0;
                            accepted = true;
                            break;
                        }
                    }
                    if (converged_step)
                        return iteration;
                }
                damping *= 10; // increase damping if the trial was not accepted
            }
            if (!accepted)
                throw std::runtime_error("Chart optimiser could not find an acceptable step after multiple damping attempts");
        }
    }
}
