#pragma once

#include "mesh_structs.hpp"
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace AS::ReferenceMetricChart
{
    using TriangleVertexIndices = std::array<std::size_t, 3>;

    struct PatchVertex
    {
        Vec3 position;                   // Current physical position, before chart projection.
        int mesh_vertex = invalid_index; // Existing mesh slot, or invalid_index for a proposed new vertex.
    };

    struct OldFace
    {
        TriangleVertexIndices vertices;
        Mat2x2 reference_metric; // Notes: G_F = bar(g)_F, in face barycentric coordinates.
    };

    struct FixedReferenceLength
    {
        std::array<std::size_t, 2> vertices;
        double squared_length; // Notes: prescribed s_e, not the edge length itself.
    };

    // Ordered by the mesh half-edge: a->b, with opposite vertices c and d.
    // The old oriented triangles are (a,b,c) and (b,a,d).
    struct FlipVertices
    {
        std::size_t a, b, c, d;
    };

    // Local vertex labels for exact affine subdivisions; m is the new vertex.
    struct MidpointSplitVertices
    {
        std::size_t a, b, c, d, m;
    };

    struct CentroidSplitVertices
    {
        std::size_t a, b, c, m;
    };

    // Snapshot of a local mesh patch undergoing a topological operation:
    // physical vertex positions, old faces with stored reference metrics G_F,
    // proposed new face connectivity, and boundary s_e fixed by outside faces.
    struct RemeshingPatch
    {
        std::vector<PatchVertex> vertices;
        std::vector<OldFace> old_faces;               // Include the old faces that the operation deletes.
        std::vector<TriangleVertexIndices> new_faces; // Proposed connectivity; metrics are calculated later.

        // Two distinct local vertices, chosen from the operation topology, used
        // to set chart origin v_a=(0,0) and direction v_b.y=0, v_b.x>0 in the notes.
        std::array<std::size_t, 2> anchors{};

        // Squared reference edge lengths prescribed by unchanged outside faces on the patch boundary.
        std::vector<FixedReferenceLength> fixed_lengths;

        // At most one operation tag is set (for exact chart unfolding); all indices are patch-local.
        std::optional<FlipVertices> flip;
        std::optional<MidpointSplitVertices> midpoint_split;
        std::optional<CentroidSplitVertices> centroid_split;
    };
}
