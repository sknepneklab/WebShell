#include "remeshing_patch_builder.hpp"
#include "mesh.hpp"
#include "property.hpp"
#include "reference_metric.hpp"
#include <stdexcept>

namespace AS::ReferenceMetricChart
{
    RemeshingPatchBuilder::RemeshingPatchBuilder(const Mesh<Property> &mesh) : _mesh(mesh) {}

    std::size_t RemeshingPatchBuilder::get_or_add_vertex(int mesh_vertex)
    {
        const auto found = _local_vertices.find(mesh_vertex);
        if (found != _local_vertices.end())
            return found->second;
        if (!_mesh.validVertexIndex(mesh_vertex))
            throw std::invalid_argument("Cannot add an invalid mesh vertex to a remeshing patch");

        const std::size_t local = _patch.vertices.size();
        _patch.vertices.push_back({_mesh.getVertex(mesh_vertex).r, mesh_vertex});
        _local_vertices.emplace(mesh_vertex, local);
        return local;
    }

    std::size_t RemeshingPatchBuilder::add_inserted_vertex(const Vec3 &position)
    {
        const std::size_t local = _patch.vertices.size();
        _patch.vertices.push_back({position, invalid_index});
        return local;
    }

    void RemeshingPatchBuilder::add_old_face(int mesh_face)
    {
        if (_old_faces.count(mesh_face))
            return;
        if (!_mesh.validFaceIndex(mesh_face))
            throw std::invalid_argument("Cannot add an invalid mesh face to a remeshing patch");

        const auto vertices = _mesh.face_vertices(mesh_face);
        // The metric is expressed in precisely this vertex order.
        const TriangleVertexIndices local{get_or_add_vertex(vertices[0]),
                                          get_or_add_vertex(vertices[1]),
                                          get_or_add_vertex(vertices[2])};
        _patch.old_faces.push_back({local, _mesh.getFace(mesh_face)._property.G});
        _old_faces.insert(mesh_face);
    }

    void RemeshingPatchBuilder::add_proposed_face(const TriangleVertexIndices &vertices)
    {
        for (std::size_t vertex : vertices)
            if (vertex >= _patch.vertices.size())
                throw std::out_of_range("Proposed face refers to an unregistered local vertex");
        _patch.new_faces.push_back(vertices);
    }

    void RemeshingPatchBuilder::set_anchors(std::size_t a, std::size_t b)
    {
        if (a >= _patch.vertices.size() || b >= _patch.vertices.size() || a == b)
            throw std::invalid_argument("Patch anchors must be distinct registered local vertices");
        _patch.anchors = {a, b};
    }

    RemeshingPatch RemeshingPatchBuilder::build() const
    {
        RemeshingPatch result = _patch;
        result.fixed_lengths = collect_boundary_constraints();
        return result;
    }

    std::vector<FixedReferenceLength> RemeshingPatchBuilder::collect_boundary_constraints() const
    {
        std::vector<FixedReferenceLength> fixed;
        for (int face : _old_faces)
            for (int half_edge : _mesh.face_half_edges(face))
            {
                const auto &edge = _mesh.getHalfEdge(half_edge);
                if (!_mesh.validHalfEdgeIndex(edge.pair))
                    continue; // Physical boundary: no outside face supplies a length.
                const int outside = _mesh.getHalfEdge(edge.pair).face;
                if (!_mesh.validFaceIndex(outside) || _old_faces.count(outside))
                    continue; // Includes every old patch face, even disappearing ones.

                fixed.push_back({{_local_vertices.at(edge.from), _local_vertices.at(edge.to)},
                                 reference_edge_length_sq(edge.pair)});
            }
        return fixed;
    }

    double RemeshingPatchBuilder::reference_edge_length_sq(int half_edge) const
    {
        const int face = _mesh.getHalfEdge(half_edge).face;
        const auto half_edges = _mesh.face_half_edges(face);
        const auto lengths = squared_edge_lengths(_mesh.getFace(face)._property.G).in_cycle_order();

        for (std::size_t i = 0; i < 3; ++i)
            if (half_edge == half_edges[i])
            {
                if (!std::isfinite(lengths[i]) || lengths[i] <= 0.0)
                    throw std::runtime_error("Non-positive boundary reference edge length squared");
                return lengths[i];
            }

        throw std::runtime_error("Half-edge is not part of its owning face cycle");
    }
}
