#pragma once
#include <cstddef>
#include <stdexcept>

namespace AS 
{

/**
 * Adapter for iterating over mesh local ranges (rings) with proxy handles.
 *
 * @tparam MeshT    Mesh type (e.g. Mesh<Property>)
 * @tparam Range    mesh.vertex_ring(v) or mesh.face_ring(f), must provide iterator of indices
 * @tparam Proxy    Handle or proxy class to construct from (mesh*, idx)
 */
template<class MeshT, class Range, class Proxy>
class RingAdapter
{
    using Iter = typename Range::iterator;

public:
    // Inner iterator
    struct iterator 
    {
        MeshT* mesh;
        Iter   it;
        std::size_t revision;
        void check_valid() const
        {
            if (revision != mesh->topology_revision())
                throw std::runtime_error("Mesh ring invalidated by topology change");
        }

        iterator& operator++() { check_valid(); ++it; return *this; }
        bool operator==(const iterator& o) const { return it == o.it; }
        bool operator!=(const iterator& o) const { return it != o.it; }
        Proxy operator*() const { check_valid(); return Proxy(mesh, *it); }
    };

    RingAdapter(MeshT& mesh, Range range)
        : mesh_(&mesh), range_(std::move(range)), revision_(mesh.topology_revision()) {}

    iterator begin() { return iterator{mesh_, range_.begin(), revision_}; }
    iterator end()   { return iterator{mesh_, range_.end(), revision_}; }

    // Optionally, provide const overloads
    iterator begin() const { return iterator{mesh_, range_.begin(), revision_}; }
    iterator end()   const { return iterator{mesh_, range_.end(), revision_}; }

private:
    MeshT* mesh_;
    Range  range_;
    std::size_t revision_;
};

} // namespace AS
