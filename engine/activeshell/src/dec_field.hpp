#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

#include "mesh.hpp"
#include "property.hpp"

namespace AS
{

inline std::uint64_t mesh_field_topology_signature(const Mesh<Property> &mesh)
{
    auto combine = [](std::uint64_t &hash, auto value)
    {
        const std::uint64_t bits = static_cast<std::uint64_t>(value);
        hash ^= bits + 0x9e3779b97f4a7c15ULL + (hash << 6U) + (hash >> 2U);
    };

    std::uint64_t hash = 1469598103934665603ULL;
    combine(hash, mesh.mVertices.size());
    combine(hash, mesh.mHalfEdges.size());
    combine(hash, mesh.mFaces.size());
    for (const auto &vertex : mesh.mVertices)
    {
        combine(hash, vertex.id);
        combine(hash, vertex.inUse ? 1 : 0);
        combine(hash, vertex.erased ? 1 : 0);
        combine(hash, vertex.he);
    }
    for (const auto &halfedge : mesh.mHalfEdges)
    {
        combine(hash, halfedge.id);
        combine(hash, halfedge.inUse ? 1 : 0);
        combine(hash, halfedge.erased ? 1 : 0);
        combine(hash, halfedge.from);
        combine(hash, halfedge.to);
        combine(hash, halfedge.pair);
        combine(hash, halfedge.next);
        combine(hash, halfedge.prev);
        combine(hash, halfedge.face);
    }
    for (const auto &face : mesh.mFaces)
    {
        combine(hash, face.id);
        combine(hash, face.inUse ? 1 : 0);
        combine(hash, face.erased ? 1 : 0);
        combine(hash, face.he);
    }
    return hash;
}

enum class MeshFieldLocation
{
    Vertex,
    Edge,
    Face
};

/**
 * A small mesh-associated field used where the existing fixed vertex-property
 * slots cannot represent edge- and face-based DEC forms.  Values use active
 * element order (vmap/fmap and DEC canonical-edge order), never raw sparse IDs.
 */
template <typename Value, MeshFieldLocation Location>
class MeshField
{
public:
    using ValueType = Value;
    using MeshT = Mesh<Property>;
    static constexpr MeshFieldLocation location = Location;

    explicit MeshField(const MeshT &mesh)
        : _mesh(&mesh),
          _topology_revision(mesh.topology_revision()),
          _topology_signature(mesh_field_topology_signature(mesh)),
          _values(expected_size(mesh))
    {
    }

    MeshField(const MeshT &mesh, std::vector<Value> values)
        : _mesh(&mesh),
          _topology_revision(mesh.topology_revision()),
          _topology_signature(mesh_field_topology_signature(mesh)),
          _values(std::move(values))
    {
        validate_size();
    }

    const MeshT &mesh() const { return *_mesh; }
    const MeshT *mesh_ptr() const { return _mesh; }
    std::size_t topology_revision() const { return _topology_revision; }
    std::uint64_t topology_signature() const { return _topology_signature; }

    std::size_t size() const { return _values.size(); }
    bool empty() const { return _values.empty(); }

    Value &operator[](std::size_t index) { return _values.at(index); }
    const Value &operator[](std::size_t index) const { return _values.at(index); }

    std::vector<Value> &values() { return _values; }
    const std::vector<Value> &values() const { return _values; }

    void set_values(std::vector<Value> values)
    {
        const std::size_t expected = expected_size(*_mesh);
        if (values.size() != expected)
            throw std::runtime_error(
                "MeshField: expected " + std::to_string(expected) +
                " values, got " + std::to_string(values.size()));
        _values = std::move(values);
    }

    static std::size_t expected_size(const MeshT &mesh)
    {
        if constexpr (Location == MeshFieldLocation::Vertex)
            return mesh.vmap().size();
        if constexpr (Location == MeshFieldLocation::Face)
            return mesh.fmap().size();

        std::size_t count = 0;
        for (const auto &he : mesh.mHalfEdges)
        {
            if (!he.inUse || he.erased || he.from == invalid_index || he.to == invalid_index)
                continue;
            if (he.pair != invalid_index && he.id > he.pair)
                continue;
            ++count;
        }
        return count;
    }

private:
    void validate_size() const
    {
        if (!_mesh)
            throw std::runtime_error("MeshField: field is not associated with a mesh");
        const std::size_t expected = expected_size(*_mesh);
        if (_values.size() != expected)
            throw std::runtime_error(
                "MeshField: expected " + std::to_string(expected) +
                " values, got " + std::to_string(_values.size()));
    }

    const MeshT *_mesh;
    std::size_t _topology_revision;
    std::uint64_t _topology_signature;
    std::vector<Value> _values;
};

using VertexScalarField = MeshField<double, MeshFieldLocation::Vertex>;
using EdgeScalarField = MeshField<double, MeshFieldLocation::Edge>;
using FaceScalarField = MeshField<double, MeshFieldLocation::Face>;

using VertexVectorField = MeshField<Vec3, MeshFieldLocation::Vertex>;
using EdgeVectorField = MeshField<Vec3, MeshFieldLocation::Edge>;
using FaceVectorField = MeshField<Vec3, MeshFieldLocation::Face>;

} // namespace AS
