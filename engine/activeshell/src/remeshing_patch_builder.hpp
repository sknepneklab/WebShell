#pragma once

#include "remeshing_patch.hpp"
#include <map>
#include <set>

namespace AS
{
    template <class Property> class Mesh;
    struct Property;
}

namespace AS::ReferenceMetricChart
{
    // Copies mesh data into a local patch without changing the mesh. The caller
    // chooses affected faces, proposed connectivity and anchors for its operation.
    // The mesh must remain unchanged while the builder is in use.
    class RemeshingPatchBuilder
    {
    public:
        explicit RemeshingPatchBuilder(const Mesh<Property> &mesh);

        // Return the patch-local index for mesh_vertex, registering it once on first use.
        std::size_t get_or_add_vertex(int mesh_vertex);
        // Register a proposed vertex without allocating a mesh slot.
        std::size_t add_inserted_vertex(const Vec3 &position);
        // Preserve the mesh face's barycentric order and copy each old face once.
        void add_old_face(int mesh_face);
        // Inputs use patch-local indices returned by get_or_add_vertex or add_inserted_vertex.
        void add_proposed_face(const TriangleVertexIndices &vertices);
        void set_anchors(std::size_t a, std::size_t b);

        // Collect outside-face constraints after the full old patch is known.
        // Returns an owned snapshot; chart construction validates its geometry.
        RemeshingPatch build() const;

    private:
        const Mesh<Property> &_mesh;
        RemeshingPatch _patch;
        std::map<int, std::size_t> _local_vertices;
        std::set<int> _old_faces;

        std::vector<FixedReferenceLength> collect_boundary_constraints() const;
        // Measure a half-edge using the reference metric of its owning face.
        double reference_edge_length_sq(int half_edge) const;
    };
}
