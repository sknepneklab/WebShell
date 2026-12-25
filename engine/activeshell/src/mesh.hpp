#pragma once

#include "mesh_structs.hpp"
#include "mesh_circulator.hpp"

#include "handle_iterators.hpp"

#include "vec.hpp"
#include "mat.hpp"
#include "topology_geometry.hpp"

#include <vector>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <tuple>
#include <cstdint>
#include <cstddef>
#include <queue>
#include <functional>
#include <array>
#include <algorithm>
#include <initializer_list>
#include <set>

namespace AS
{
    class System;

    /**
     * @brief Oriented index-based triangular half-edge surface in three dimensions.
     *
     * Active elements satisfy inUse && !erased. IDs are vector slot indices;
     * free-list reuse means they are not persistent material identities. Native
     * allocations can invalidate vector references. Handles do not own the mesh.
     * Numerical geometry assumes a manifold triangular fan and nonzero areas.
     * Boundary edges can have no twin or adjacent face; algorithms must check.
     *
     * Mesh topology methods maintain connectivity, not a complete material state.
     * Use System wrappers for reference-metric transfer and field bookkeeping.
     * See the scientific manual's Mesh, topology and reference-metric chapters.
     * @tparam Property Nested VertexProperty, HEProperty and FaceProperty bundle.
     */
    template <class Property>
    class Mesh
    {

    public:
        // (1) Basic types
        using MeshT = Mesh<Property>;
        using VertexT = Vertex<Property>;
        using HalfEdgeT = HalfEdge<Property>;
        using FaceT = Face<Property>;
        using PropertyT = Property;

        // (2) Freed-list heads
        int mFreeVertex = invalid_index;
        int mFreeHalfEdge = invalid_index;
        int mFreeFace = invalid_index;

        // (3) Storage
        std::vector<VertexT> mVertices;
        std::vector<HalfEdgeT> mHalfEdges;
        std::vector<FaceT> mFaces;

        // (4) circulator types
        using VertexRing = VertexNeighborRange<Property>;
        using FaceRing = FaceVertexRange<Property>;
        using VertexHERing = VertexHalfEdgeRange<Property>;

        // (5) Property types
        using VertexProperty = typename Property::VertexProperty;
        using HalfEdgeProperty = typename Property::HEProperty;
        using FaceProperty = typename Property::FaceProperty;

        struct EdgeRemovalInfo
        {
            int half_edge = invalid_index;
            int pair_half_edge = invalid_index;
            int v_keep = invalid_index;
            int v_remove = invalid_index;
            int face0 = invalid_index;
            int face1 = invalid_index;
        };

        struct EdgeSplitInfo
        {
            int half_edge = invalid_index;
            int pair_half_edge = invalid_index;
            int v0 = invalid_index;
            int v1 = invalid_index;
            int v_left = invalid_index;
            int v_right = invalid_index;
            int face0 = invalid_index;
            int face1 = invalid_index;
        };

        struct EquiangulationReport
        {
            int flips = 0;
            int rejected = 0; // candidate visits, not distinct edges
            int passes = 0;
            bool converged = false;
        };

        const EquiangulationReport &equiangulation_report() const { return _equiangulation_report; }

        Mesh() = default;
        Mesh(const Mesh &) = default;
        Mesh &operator=(const Mesh &) = default;
        Mesh(Mesh &&) noexcept = default;
        Mesh &operator=(Mesh &&) noexcept = default;
        ~Mesh() = default;

        /** @brief Cache invalidation token, incremented by supported connectivity edits.
         * Direct public-storage writes can bypass it; it is not an edit count.
         */
        std::size_t topology_revision() const { return _topology_revision; }

        double mean_edge_length() const
        {
            double total_length = 0.0;
            std::size_t edge_count = 0;

            for (const auto &he : mHalfEdges)
            {
                if (!he.inUse || he.erased || he.from < 0 || he.to < 0)
                    continue;
                if (he.pair != invalid_index && he.id > he.pair)
                    continue;

                const auto &from = mVertices.at(he.from);
                const auto &to = mVertices.at(he.to);
                if (!from.inUse || from.erased || !to.inUse || to.erased)
                    continue;

                total_length += (to.r - from.r).len();
                ++edge_count;
            }

            if (edge_count == 0)
                return 1.0;
            return total_length / static_cast<double>(edge_count);
        }

        void replace(Mesh &&other)
        {
            const auto revision = _topology_revision + 1;
            *this = std::move(other);
            _topology_revision = revision;
        }

        void clear()
        {
            mVertices.clear();
            mHalfEdges.clear();
            mFaces.clear();
            mFreeVertex = invalid_index;
            mFreeHalfEdge = invalid_index;
            mFreeFace = invalid_index;
            mEdge2HE.clear(); // Clear the edge-to-half-edge map
            ++_topology_revision;
        }

        // -----------------------------------------------------------
        //  BASIC ALLOCATION / FREE SLOT METHODS (as shown previously)
        // -----------------------------------------------------------
        int addVertex(const Vec3 &r, const VertexProperty &prop = VertexProperty())
        {
            int idx = allocateSlot(mVertices, mFreeVertex);
            mVertices[idx].he = invalid_index;
            mVertices[idx].r = r;            // Set the position
            mVertices[idx].id = idx;         // Optionally set a unique ID
            mVertices[idx].erased = false;   // Not erased
            mVertices[idx]._property = prop; // Set the vertex property

            ++_topology_revision;
            return idx;
        }

        void removeVertex(int vIdx)
        {
            if (!validVertexIndex(vIdx))
                throw std::runtime_error("removeVertex: invalid index");
            freeSlot(mVertices, mFreeVertex, vIdx);
            ++_topology_revision;
        }

        // --------------------------------------------------------------
        //  addHalfEdge
        //
        //  • Always allocates a new slot from the free-list.
        //  • If you pass    fromIdx / toIdx   (≠ invalid_index)
        //        – fills   he.from / he.to
        //        – updates the origin vertex’s outgoing pointer
        //        – links the twin edge automatically via mEdge2HE
        //  • If you pass −1 (invalid_index) for fromIdx or toIdx
        //        – leaves that field unset; you may fix it later.
        //  • Returns the index of the newly created half-edge.
        // --------------------------------------------------------------
        int addHalfEdge(int fromIdx = invalid_index,
                        int toIdx = invalid_index,
                        const HalfEdgeProperty &prop = HalfEdgeProperty())
        {
            /* ---- 1.  allocate slot  ---- */
            int idx = allocateSlot(mHalfEdges, mFreeHalfEdge);
            HalfEdgeT &he = mHalfEdges[idx];

            he.id = idx;
            he.from = fromIdx;
            he.to = toIdx;
            he.pair = invalid_index;
            he.next = invalid_index;
            he.prev = invalid_index;
            he.face = invalid_index;
            he.erased = false;
            he._property = prop;

            /* ---- 2.  if endpoints supplied, handle pair + vertex ptr ---- */
            if (fromIdx != invalid_index && toIdx != invalid_index)
            {
                // a)  set vertex→halfEdge if unset
                if (mVertices[fromIdx].he == invalid_index)
                    mVertices[fromIdx].he = idx;

                // b)  look for pair (toIdx → fromIdx) in the global table
                auto key = edgeKey(fromIdx, toIdx);  // (from<<32)|to
                auto rkey = edgeKey(toIdx, fromIdx); // reverse key

                auto itPair = mEdge2HE.find(rkey);
                if (itPair != mEdge2HE.end())
                {
                    int pairIdx = itPair->second;
                    he.pair = pairIdx;
                    mHalfEdges[pairIdx].pair = idx;
                }

                // c)  register this directed edge so future inserts see it
                mEdge2HE.emplace(key, idx);
            }

            ++_topology_revision;
            return idx;
        }

        int addFace(const FaceProperty &prop = FaceProperty())
        {
            int idx = allocateSlot(mFaces, mFreeFace);
            mFaces[idx].he = invalid_index;
            mFaces[idx]._property = prop;
            ++_topology_revision;
            return idx;
        }

        int addFace(const std::vector<int> &);

        void removeFace(int fIdx)
        {
            if (!validFaceIndex(fIdx))
                throw std::runtime_error("removeFace: invalid index");
            freeSlot(mFaces, mFreeFace, fIdx);
            ++_topology_revision;
        }

        // -----------------------------------------------------------
        //  ACCESSORS
        // -----------------------------------------------------------
        VertexT &getVertex(int idx) { return mVertices.at(idx); }
        const VertexT &getVertex(int idx) const { return mVertices.at(idx); }

        HalfEdgeT &getHalfEdge(int idx) { return mHalfEdges.at(idx); }
        const HalfEdgeT &getHalfEdge(int idx) const { return mHalfEdges.at(idx); }

        FaceT &getFace(int idx) { return mFaces.at(idx); }
        const FaceT &getFace(int idx) const { return mFaces.at(idx); }

        bool validVertexIndex(int idx) const
        {
            return (idx >= 0 && idx < (int)mVertices.size() && mVertices[idx].inUse && !mVertices[idx].erased);
        }
        bool validHalfEdgeIndex(int idx) const
        {
            return (idx >= 0 && idx < (int)mHalfEdges.size() && mHalfEdges[idx].inUse && !mHalfEdges[idx].erased);
        }
        bool validFaceIndex(int idx) const
        {
            return (idx >= 0 && idx < (int)mFaces.size() && mFaces[idx].inUse && !mFaces[idx].erased);
        }

        int getHE_from_vertices(int from, int to) const
        {
            auto key = edgeKey(from, to);
            auto it = mEdge2HE.find(key);
            if (it != mEdge2HE.end())
                return it->second;
            return invalid_index; // not found
        }

        std::unordered_map<int, int> vmap() const
        {
            std::unordered_map<int, int> map;
            map.reserve(mVertices.size());
            int active = 0;
            for (const auto &v : mVertices)
            {
                if (v.inUse && !v.erased)
                    map[v.id] = active++;
            }
            return map;
        }

        int vmap(int vertex_id) const
        {
            const auto map = vmap();
            auto it = map.find(vertex_id);
            return it == map.end() ? invalid_index : it->second;
        }

        std::vector<int> vinvmap() const
        {
            std::vector<int> map;
            map.reserve(mVertices.size());
            for (const auto &v : mVertices)
            {
                if (v.inUse && !v.erased)
                    map.push_back(v.id);
            }
            return map;
        }

        int vinvmap(int active_vertex_index) const
        {
            const auto map = vinvmap();
            return (active_vertex_index >= 0 && active_vertex_index < static_cast<int>(map.size()))
                       ? map[active_vertex_index]
                       : invalid_index;
        }

        std::unordered_map<int, int> fmap() const
        {
            std::unordered_map<int, int> map;
            map.reserve(mFaces.size());
            int active = 0;
            for (const auto &f : mFaces)
            {
                if (f.inUse && !f.erased)
                    map[f.id] = active++;
            }
            return map;
        }

        int fmap(int face_id) const
        {
            const auto map = fmap();
            auto it = map.find(face_id);
            return it == map.end() ? invalid_index : it->second;
        }

        std::vector<int> finvmap() const
        {
            std::vector<int> map;
            map.reserve(mFaces.size());
            for (const auto &f : mFaces)
            {
                if (f.inUse && !f.erased)
                    map.push_back(f.id);
            }
            return map;
        }

        int finvmap(int active_face_index) const
        {
            const auto map = finvmap();
            return (active_face_index >= 0 && active_face_index < static_cast<int>(map.size()))
                       ? map[active_face_index]
                       : invalid_index;
        }

        std::unordered_map<int, int> hemap() const
        {
            std::unordered_map<int, int> map;
            map.reserve(mHalfEdges.size());
            int active = 0;
            for (const auto &he : mHalfEdges)
            {
                if (he.inUse && !he.erased)
                    map[he.id] = active++;
            }
            return map;
        }

        int hemap(int half_edge_id) const
        {
            const auto map = hemap();
            auto it = map.find(half_edge_id);
            return it == map.end() ? invalid_index : it->second;
        }

        std::vector<int> heinvmap() const
        {
            std::vector<int> map;
            map.reserve(mHalfEdges.size());
            for (const auto &he : mHalfEdges)
            {
                if (he.inUse && !he.erased)
                    map.push_back(he.id);
            }
            return map;
        }

        int heinvmap(int active_half_edge_index) const
        {
            const auto map = heinvmap();
            return (active_half_edge_index >= 0 && active_half_edge_index < static_cast<int>(map.size()))
                       ? map[active_half_edge_index]
                       : invalid_index;
        }

        // -----------------------------------------------------------
        //  GETTERS FOR HANDLES
        // -----------------------------------------------------------

        HandleRange<
            Mesh<Property>,
            VertexHandle<Property>,
            std::vector<Vertex<Property>>>
        vertex_handles()
        {
            return HandleRange<
                Mesh<Property>,
                VertexHandle<Property>,
                std::vector<Vertex<Property>>>(this, &mVertices);
        }
        HandleRange<
            Mesh<Property>,
            VertexHandle<Property>,
            std::vector<Vertex<Property>>>
        vertex_handles() const
        {
            return HandleRange<
                Mesh<Property>,
                VertexHandle<Property>,
                std::vector<Vertex<Property>>>(this, &mVertices);
        }
        HandleRange<
            Mesh<Property>,
            HalfEdgeHandle<Property>,
            std::vector<HalfEdge<Property>>>
        half_edge_handles()
        {
            return HandleRange<
                Mesh<Property>,
                HalfEdgeHandle<Property>,
                std::vector<HalfEdge<Property>>>(this, &mHalfEdges);
        }
        HandleRange<
            Mesh<Property>,
            HalfEdgeHandle<Property>,
            std::vector<HalfEdge<Property>>>
        half_edge_handles() const
        {
            return HandleRange<
                Mesh<Property>,
                HalfEdgeHandle<Property>,
                std::vector<HalfEdge<Property>>>(this, &mHalfEdges);
        }
        HandleRange<
            Mesh<Property>,
            FaceHandle<Property>,
            std::vector<Face<Property>>>
        face_handles()
        {
            return HandleRange<
                Mesh<Property>,
                FaceHandle<Property>,
                std::vector<Face<Property>>>(this, &mFaces);
        }
        HandleRange<
            Mesh<Property>,
            FaceHandle<Property>,
            std::vector<Face<Property>>>
        face_handles() const
        {
            return HandleRange<
                Mesh<Property>,
                FaceHandle<Property>,
                std::vector<Face<Property>>>(this, &mFaces);
        }
        // -----------------------------------------------------------
        //  GETTERS FOR HANDLES BY INDEX
        // -----------------------------------------------------------

        VertexHandle<Property> vertex_handle(int vIdx)
        {
            return VertexHandle<Property>(this, vIdx);
        }

        const VertexHandle<Property> vertex_handle(int vIdx) const
        {
            return VertexHandle<Property>(const_cast<Mesh<Property> *>(this), vIdx);
        }

        HalfEdgeHandle<Property> he_handle(int heIdx)
        {
            if (!validHalfEdgeIndex(heIdx))
                throw std::runtime_error("half_edge_handle: invalid index");
            return HalfEdgeHandle<Property>(this, heIdx);
        }
        const HalfEdgeHandle<Property> he_handle(int heIdx) const
        {
            if (!validHalfEdgeIndex(heIdx))
                throw std::runtime_error("half_edge_handle: invalid index");
            return HalfEdgeHandle<Property>(const_cast<Mesh<Property> *>(this), heIdx);
        }
        FaceHandle<Property> f_handle(int fIdx)
        {
            if (!validFaceIndex(fIdx))
                throw std::runtime_error("face_handle: invalid index");
            return FaceHandle<Property>(this, fIdx);
        }
        const FaceHandle<Property> f_handle(int fIdx) const
        {
            if (!validFaceIndex(fIdx))
                throw std::runtime_error("face_handle: invalid index");
            return FaceHandle<Property>(const_cast<Mesh<Property> *>(this), fIdx);
        }

        // -----------------------------------------------------------
        //  HELPER METHODS FOR CIRCULATOR
        // -----------------------------------------------------------
        int find_outgoing_half_edge(int vIdx) const
        {
            auto valid = [&](int heIdx)
            {
                return heIdx != invalid_index &&
                       validHalfEdgeIndex(heIdx) &&
                       !mHalfEdges[heIdx].erased &&
                       mHalfEdges[heIdx].from == vIdx;
            };

            if (valid(mVertices[vIdx].he))
                return mVertices[vIdx].he;

            // Prefer a non-erased outgoing half-edge from this vertex
            for (int heIdx = 0; heIdx < (int)mHalfEdges.size(); ++heIdx)
            {
                if (valid(heIdx))
                    return heIdx;
            }
            return invalid_index;
        }

        int ensure_outgoing_half_edge(int vIdx)
        {
            int heIdx = find_outgoing_half_edge(vIdx);
            if (heIdx != invalid_index)
                mVertices[vIdx].he = heIdx;
            return heIdx;
        }

        int halfEdgeVertex(int heIdx) const
        {
            return mHalfEdges[heIdx].from;
        }
        int halfEdgePair(int heIdx) const
        {
            return mHalfEdges[heIdx].pair;
        }
        int halfEdgeNext(int heIdx) const
        {
            return mHalfEdges[heIdx].next;
        }
        int halfEdgePrev(int heIdx) const
        {
            return mHalfEdges[heIdx].prev;
        }

        // -----------------------------------------------------------

        VertexRing vertex_ring(int v_idx) const
        {
            int start = find_outgoing_half_edge(v_idx);
            return VertexRing(*this, start);
        }

        FaceRing face_ring(int f_idx) const
        {
            // Return a range that uses the "starting half-edge" for fIdx
            return FaceRing(*this, mFaces[f_idx].he);
        }

        VertexHERing vertex_he_ring(int v_idx) const
        {
            int start = find_outgoing_half_edge(v_idx);
            return VertexHERing(*this, start);
        }

        // -----------------------------------------------------------
        //  EDGE and FACE CONNECTIVITY HELPERS
        // -----------------------------------------------------------
        // For a given vertex and a face (triangle), get a vector along the half-edge opposite to the vertex

        const HalfEdgeT &opposite_half_edge(int vid, int fid) const // WebShell: a reference. A copy takes most of the time of a force.
        {
            int he = mFaces[fid].he;
            for (int i = 0; i < 3; ++i)
            {
                if (mHalfEdges[he].from != vid && mHalfEdges[he].to != vid)
                    return mHalfEdges[he];
                he = mHalfEdges[he].next;
            }
            throw std::runtime_error("opposite_half_edge: vertex not part of face");
        }

        Vec3 face_opposite_vector(int f_idx, int v_idx) const
        {
            const HalfEdgeT &he = opposite_half_edge(v_idx, f_idx);
            const VertexT &v_from = mVertices[he.from];
            const VertexT &v_to = mVertices[he.to];
            return v_to.r - v_from.r;

            throw std::runtime_error("face_opposite_vector: vertex not part of face");
        }

        // For a given half-edge, get the vertex opposite to the half-edge
        const VertexT &opposite_vertex(int he_idx) const // WebShell: a reference, not a copy
        {
            const HalfEdgeT &he = mHalfEdges[he_idx];
            const HalfEdgeT &next = mHalfEdges[he.next];
            return mVertices[next.to];
        }

        VertexHandle<Property> opposite_vertex(const HalfEdgeHandle<Property> &heh) const
        {
            return VertexHandle<Property>(const_cast<Mesh<Property> *>(this), opposite_vertex(heh.index()).id);
        }

        std::tuple<Vec3, Vec3> get_edge_vectors(int face_idx) const
        {
            const FaceT &f = mFaces[face_idx];
            const HalfEdgeT &he = mHalfEdges[f.he];
            const HalfEdgeT &hen = mHalfEdges[he.next];
            Vec3 r0 = mVertices[he.from].r;
            Vec3 r1 = mVertices[he.to].r;
            Vec3 r2 = mVertices[hen.to].r;
            Vec3 a1 = r1 - r0;
            Vec3 a2 = r2 - r0;
            return std::make_tuple(a1, a2);
        }

        // Build the 3x3 pushforward matrix for a face, mapping from the 2D tangent space to 3D space
        Mat3x3 build_pushforward(int face_idx) const
        {
            // const FaceT &f = mFaces[face_idx];

            Mat3x3 h;

            auto [a1, a2] = get_edge_vectors(face_idx);
            Vec3 n = a1.cross(a2);
            n = n / n.len(); // Normalize the normal vector

            // Construct the 3x3 matrix with columns [a1, a2, n]
            h.set_col(0, a1);
            h.set_col(1, a2);
            h.set_col(2, n);
            return h;
        }

        Mat3x3 build_pullback(int face_idx) const
        {
            Mat3x3 h = build_pushforward(face_idx);
            // For a 3x3 matrix with orthonormal columns, the inverse is the transpose
            // However, since a1 and a2 may not be orthogonal or normalized, we need to compute the inverse properly
            // We can use the formula for the inverse of a 3x3 matrix or use a library function. For simplicity, let's assume h is invertible
            return inverse(h); // You would need to implement this or use a library function
        }

        // Compute the Euclidean strain tensor for a face given the current geometry and a reference configuration (e.g., rest pose)
        // Note this does rely on the existence of a reference configuration, which we can store as a property on the face or compute from an initial state
        Mat3x3 compute_euclidian_strain(int face_idx, const Mat2x2 &G) const
        {
            Mat3x3 h = build_pushforward(face_idx);
            Mat2x2 g = get_metric_tensor(face_idx);
            Mat2x2 E = 0.5 * (g - G); // Green strain tensor E = 0.5 * (g - G)

            Mat3x3 E_pad = embed_2x2(E);

            Mat3x3 E_euclid = h * E_pad * T(h); // Push forward to 3D space
            return E_euclid;
        }
        // Does face fid contain vertex vid?
        bool face_has_vertex(int fid, int vid) const
        {
            const FaceT &f = mFaces[fid];
            int he0 = f.he;
            int he1 = halfEdgeNext(he0);
            int he2 = halfEdgeNext(he1);

            int v0 = halfEdgeVertex(he0);
            int v1 = halfEdgeVertex(he1);
            int v2 = halfEdgeVertex(he2);
            return (v0 == vid || v1 == vid || v2 == vid);
        }

        int vertex_valence(int v_idx) const
        {
            int valence = 0;
            for ([[maybe_unused]] auto heh : vertex_he_ring(v_idx))
                ++valence;
            return valence;
        }

        void update_boundary_flags()
        {
            for (auto &v : mVertices)
            {
                if (!v.inUse || v.erased)
                {
                    v.boundary = false;
                    continue;
                }

                int start_he = find_outgoing_half_edge(v.id);
                if (start_he == invalid_index)
                {
                    v.boundary = true; // isolated vertex counts as boundary
                    continue;
                }

                bool is_boundary = false;
                const auto ring = detail::build_vertex_ring(this, start_he);
                for (int he_idx : ring)
                {
                    const auto &he = mHalfEdges[he_idx];
                    if (he.pair == invalid_index || he.face == invalid_index)
                    {
                        is_boundary = true;
                        break;
                    }
                    const auto &hep = mHalfEdges[he.pair];
                    if (hep.face == invalid_index)
                    {
                        is_boundary = true;
                        break;
                    }
                }

                v.boundary = is_boundary;
            }
        }

        bool check_if_edge_boundary(int he_idx) const
        {

            const HalfEdgeT &he = mHalfEdges[he_idx];
            int pair_idx = he.pair;
            if (pair_idx == invalid_index)
                return true; // No pair means it's a boundary edge
            return (mVertices[he.from].boundary && mVertices[he.to].boundary);
        }

        bool check_if_edge_flippable(int he_idx) const
        {
            std::string reason;
            return check_if_edge_flippable(he_idx, reason);
        }

        bool check_if_edge_flippable(int he_idx, std::string &reason) const
        {
            if (!validHalfEdgeIndex(he_idx))
            {
                reason = "Half-edge index is invalid";
                return false;
            }

            const HalfEdgeT &he = mHalfEdges[he_idx];
            if (he.pair == invalid_index)
            {
                reason = "Edge is a boundary edge (no pair)";
                return false; // Can't flip a boundary edge
            }

            if (!validHalfEdgeIndex(he.pair))
            {
                reason = "Paired half-edge index is invalid";
                return false;
            }

            if (!validFaceIndex(he.face))
            {
                reason = "One or both adjacent faces are invalid";
                return false;
            }

            const HalfEdgeT &he_pair = mHalfEdges[he.pair];
            if (!validFaceIndex(he_pair.face)) // Can't flip if either face is invalid (e.g., due to previous deletions)
            {
                reason = "One or both adjacent faces are invalid";
                return false;
            }

            if (he.next == invalid_index || he_pair.next == invalid_index)
            {
                reason = "Half-edge next pointer is invalid";
                return false;
            }

            if (!validHalfEdgeIndex(he.next) || !validHalfEdgeIndex(he_pair.next))
            {
                reason = "Half-edge next index is invalid";
                return false;
            }

            int c_vert = mHalfEdges[he.next].to;      // The vertex opposite to he in its face
            int d_vert = mHalfEdges[he_pair.next].to; // The vertex opposite to he_pair in its face

            int he_ind = getHE_from_vertices(c_vert, d_vert); // Check if edge (c_vert, d_vert) already exists
            int he_pair_ind = getHE_from_vertices(d_vert, c_vert);
            if (he_ind != invalid_index || he_pair_ind != invalid_index)
            {
                reason = "Flipping would create a duplicate edge between vertices " + std::to_string(c_vert) + " and " + std::to_string(d_vert);
                return false; // Can't flip if it would create a duplicate edge
            }

            if (!flip_geometry_is_valid(he_idx))
            {
                reason = "Replacement faces fail local geometry checks";
                return false;
            }
            reason = "Edge is flippable";
            return true; // Edge is flippable
        }

        std::array<int, 2> edge_vertices(int he_idx) const
        {
            if (!validHalfEdgeIndex(he_idx) || mHalfEdges[he_idx].erased)
                throw std::runtime_error("edge_vertices: invalid half-edge index");
            return {mHalfEdges[he_idx].from, mHalfEdges[he_idx].to};
        }

        std::array<int, 3> face_vertices(int f_idx) const
        {
            if (!validFaceIndex(f_idx) || mFaces[f_idx].erased)
                throw std::runtime_error("face_vertices: invalid face index");
            int he0 = mFaces[f_idx].he;
            int he1 = validHalfEdgeIndex(he0) ? mHalfEdges[he0].next : invalid_index;
            int he2 = validHalfEdgeIndex(he1) ? mHalfEdges[he1].next : invalid_index;
            if (!validHalfEdgeIndex(he0) || !validHalfEdgeIndex(he1) ||
                !validHalfEdgeIndex(he2) || mHalfEdges[he2].next != he0)
                throw std::runtime_error("face_vertices: face is not triangular");
            return {mHalfEdges[he0].from, mHalfEdges[he1].from, mHalfEdges[he2].from};
        }

        std::array<int, 3> face_half_edges(int f_idx) const
        {
            if (!validFaceIndex(f_idx) || mFaces[f_idx].erased)
                throw std::runtime_error("face_half_edges: invalid face index");
            int he0 = mFaces[f_idx].he;
            int he1 = validHalfEdgeIndex(he0) ? mHalfEdges[he0].next : invalid_index;
            int he2 = validHalfEdgeIndex(he1) ? mHalfEdges[he1].next : invalid_index;
            if (!validHalfEdgeIndex(he0) || !validHalfEdgeIndex(he1) ||
                !validHalfEdgeIndex(he2) || mHalfEdges[he2].next != he0)
                throw std::runtime_error("face_half_edges: face is not triangular");
            return {he0, he1, he2};
        }

        double edge_length(int he_idx) const
        {
            auto verts = edge_vertices(he_idx);
            if (!validVertexIndex(verts[0]) || !validVertexIndex(verts[1]))
                throw std::runtime_error("edge_length: invalid endpoint");
            return (mVertices[verts[1]].r - mVertices[verts[0]].r).len();
        }

        std::vector<int> vertex_neighbors(int v_idx) const
        {
            if (!validVertexIndex(v_idx) || mVertices[v_idx].erased)
                throw std::runtime_error("vertex_neighbors: invalid vertex index");
            std::vector<int> neighbors;
            std::unordered_set<int> seen;
            for (int he_idx : vertex_he_ring(v_idx))
            {
                if (!validHalfEdgeIndex(he_idx) || mHalfEdges[he_idx].erased)
                    continue;
                int vj = mHalfEdges[he_idx].to;
                if (validVertexIndex(vj) && !mVertices[vj].erased && seen.insert(vj).second)
                    neighbors.push_back(vj);
            }
            return neighbors;
        }

        bool edge_removal_info(int he_idx, EdgeRemovalInfo &info,
                               int preferred_v_keep = invalid_index) const;
        bool can_remove_edge(int he_idx) const
        {
            EdgeRemovalInfo info;
            return edge_removal_info(he_idx, info);
        }

        // Only the stars of replacement vertices are searched. Distant surface
        // intersections require a separate global collision structure.
        bool replacement_faces_are_valid(const std::vector<TopologyGeometry::Triangle> &proposed,
                                         const std::unordered_set<int> &removed_faces) const
        {
            std::unordered_set<int> neighbors;
            for (const auto &triangle : proposed)
                for (int vertex : triangle.ids)
                    for (int h : vertex_he_ring(vertex))
                        if (validHalfEdgeIndex(h))
                        {
                            const int face = mHalfEdges[h].face;
                            if (validFaceIndex(face) && !removed_faces.count(face))
                                neighbors.insert(face);
                        }
            for (std::size_t i = 0; i < proposed.size(); ++i)
            {
                for (std::size_t j = 0; j < i; ++j)
                    if (TopologyGeometry::overlap(proposed[i], proposed[j]))
                        return false;
                for (int face : neighbors)
                {
                    const auto vertices = face_vertices(face);
                    const TopologyGeometry::Triangle old{vertices,
                        {mVertices[vertices[0]].r, mVertices[vertices[1]].r, mVertices[vertices[2]].r}};
                    if (TopologyGeometry::overlap(proposed[i], old))
                        return false;
                }
            }
            return true;
        }

        bool flip_geometry_is_valid(int h) const
        {
            const auto &he = mHalfEdges[h];
            const auto &pair = mHalfEdges[he.pair];
            for (int edge : {h, he.pair})
            {
                const int next = mHalfEdges[edge].next;
                const int last = validHalfEdgeIndex(next) ? mHalfEdges[next].next : invalid_index;
                if (!validHalfEdgeIndex(last) || mHalfEdges[last].next != edge)
                    return false;
            }
            const auto old0 = face_vertices(he.face), old1 = face_vertices(pair.face);
            const int a = he.from, b = he.to, c = mHalfEdges[he.next].to,
                      d = mHalfEdges[pair.next].to;
            for (int v : {a,b,c,d})
                if (!validVertexIndex(v)) return false;
            if (a == b || a == c || a == d || b == c || b == d || c == d)
                return false;
            auto points = [&](const std::array<int, 3> &v)
            { return std::array<Vec3,3>{mVertices[v[0]].r, mVertices[v[1]].r, mVertices[v[2]].r}; };
            const std::vector<TopologyGeometry::Triangle> next{
                {{c,d,b}, points({c,d,b})}, {{d,c,a}, points({d,c,a})}};
            Vec3 n0, n1, m0, m1;
            double quality;
            if (!TopologyGeometry::triangle(points(old0), n0, quality) ||
                !TopologyGeometry::triangle(points(old1), n1, quality) ||
                !TopologyGeometry::triangle(next[0].points, m0, quality) ||
                !TopologyGeometry::triangle(next[1].points, m1, quality) ||
                !TopologyGeometry::aligned(n0,m0) || !TopologyGeometry::aligned(n1,m1))
                return false;
            return replacement_faces_are_valid(next, {he.face, pair.face});
        }
        bool edge_split_info(int he_idx, EdgeSplitInfo &info) const;
        bool can_split_edge(int he_idx) const
        {
            EdgeSplitInfo info;
            return edge_split_info(he_idx, info);
        }
        std::vector<int> triangle_edges_shortest_first(int f_idx) const;
        /** @brief Collapse an interior edge to one unchanged endpoint.
         * Requires two triangles, valid outside twins and the local link check.
         * Never removes a fixed vertex; two fixed endpoints reject the edit.
         * Keeps the fixed endpoint, otherwise the smaller ID unless requested.
         * Removes one vertex, three undirected edges and two faces. Does not
         * validate embedding quality or redistribute material/chemical amounts.
         * @return False if preparation fails, without performing the collapse.
         */
        bool remove_edge(int he_idx, int preferred_v_keep = invalid_index);
        /** @brief Split an interior triangular edge at its embedded midpoint.
         * Copies face/half-edge properties; does not pull back reference metrics.
         * Adds one vertex, three undirected edges and two faces. Boundary edges
         * are unsupported. System supplies field and metric transfer.
         * @return New raw vertex slot or invalid_index if preparation fails.
         */
        int split_edge(int he_idx);
        /** @brief Try shortest-first edge collapses around a triangle.
         * Removes the first collapsible edge patch (two triangles), not a hole.
         */
        bool remove_triangle(int f_idx);
        bool validate_mesh() const;

        // -----------------------------------------------------------
        //  FACE GEOMETRY HELPERS (for triangular faces)
        // -----------------------------------------------------------

        // double face_area(int) const;
        Vec3 n(int, bool = true) const;
        std::pair<double, Vec3> face_area_and_normal(int face) const;
        std::pair<double, Vec3> face_area_and_normal(const std::array<int, 3> &vertices) const;
        double face_perimeter(int) const;
        Vec3 face_circumcentre(int) const;
        Vec3 face_centroid(int) const;
        void orient_face_normals();

        // ----------------------------------------------------------
        // VERTEX GEOMETRY HELPERS
        // ----------------------------------------------------------
        double dual_area_contrib(int vidx, int fidx) const;
        double voro_face_average(int fidx, std::initializer_list<double> values) const;
        double vertex_voronoi_dual_area(int) const;
        double vertex_barycentric_dual_area(int) const;
        Vec3 vertex_normal_bary(int) const;
        Vec3 vertex_normal_mixed(int) const;
        double angle_at_vertex(int, int) const;
        bool check_vertex_acute(int, int) const;

        Mat2x2 get_metric_tensor(int face_idx) const
        {
            auto [a1, a2] = get_edge_vectors(face_idx);
            Mat2x2 g;
            g[0][0] = a1.dot(a1);
            g[0][1] = a1.dot(a2);
            g[1][0] = g[0][1];
            g[1][1] = a2.dot(a2);
            return g;
        }

        // Get the cotangent of the angle opposite to the half-edge
        double cotangent_opposite(int he_idx) const
        {
            const HalfEdgeT &he = mHalfEdges[he_idx];
            Vec3 v0 = opposite_vertex(he_idx).r;      // Opposite vertex
            Vec3 v1 = mVertices[he.from].r;           // Vertex at 'from'
            Vec3 v2 = mVertices[he.to].r;             // Vertex at 'to'
            Vec3 e1 = v1 - v0;                        // Edge from opposite vertex to 'from'
            Vec3 e2 = v2 - v0;                        // Edge from opposite vertex to 'to'
            return e1.dot(e2) / (e1.cross(e2)).len(); // Cotangent formula
        }

        double cotangent_opposite(const HalfEdgeHandle<Property> &heh) const
        {
            return cotangent_opposite(heh.index());
        }

        // -----------------------------------------------------------
        //  GRADIENT AND LAPLACIAN HELPERS
        // -----------------------------------------------------------
        Vec3 grad_A(int) const;
        Vec3 grad_V(int) const;
        double laplace_weights(int) const;
        Mat3x3 HessA_face(int fid, int v1_idx, int v2_idx) const;
        Mat3x3 HessA(int v1_idx, int v2_idx) const;
        Mat3x3 HessV_face(int fid, int v1_idx, int v2_idx) const;
        Mat3x3 HessV(int v1_idx, int v2_idx) const;

        // Compute gradient of face normal with respect to vertex position
        // Requires that face normal and area are precomputed
        Mat3x3 grad_face_norm(int f_idx, int v_idx) const
        {
            const FaceT &f = mFaces[f_idx];
            Vec3 n = f.n; // Normal vector of the face
            if (n.is_zero())
                throw std::runtime_error("grad_face_norm: face normal is zero, cannot compute gradient");
            Vec3 e_opp = face_opposite_vector(f_idx, v_idx); // Edge opposite to vertex v_idx
            double A = f.area;                               // Area of the face
            if (A == 0.0)
                throw std::runtime_error("grad_face_norm: face area is zero, cannot compute gradient");
            Vec3 e_x_n = (0.5 / A) * e_opp.cross(n); // Cross product of edge and normal
            return outer(e_x_n, n);                  // Outer product of e_x_n and n
        }

        // Gradient of A_T w.r.t. r_i for face T and vertex i in T
        // Requires that v normal and area are precomputed
        Vec3 grad_A_face(int f_idx, int v_idx) const
        {
            Vec3 e_jk = face_opposite_vector(f_idx, v_idx);
            Vec3 n_face = mFaces[f_idx].n;
            return 0.5 * n_face.cross(e_jk);
        }

        Vec3 grad_V_face(int f_idx, int v_idx) const
        {
            const FaceT &f = mFaces[f_idx];
            int he0 = f.he;
            int he1 = halfEdgeNext(he0);
            int he2 = halfEdgeNext(he1);

            const Vec3 &rp = mVertices[halfEdgeVertex(he0)].r;
            const Vec3 &rq = mVertices[halfEdgeVertex(he1)].r;
            const Vec3 &rr = mVertices[halfEdgeVertex(he2)].r;

            if (halfEdgeVertex(he0) == v_idx)
                return (1.0 / 6.0) * rq.cross(rr);
            else if (halfEdgeVertex(he1) == v_idx)
                return (1.0 / 6.0) * rr.cross(rp);
            else if (halfEdgeVertex(he2) == v_idx)
                return (1.0 / 6.0) * rp.cross(rq);
            else
                throw std::runtime_error("grad_vol: vertex not part of face");
        }

        // Gradient of A_i w.r.t. r_p (p != i), including the 1/3
        // Requires that face normals and areas are precomputed
        Vec3 grad_area_verts(int p_id, int i_id) const
        {
            Vec3 g{0.0, 0.0, 0.0};

            // Loop over faces incident on vertex i
            for (auto he : this->vertex_he_ring(i_id))
            {
                int fid = mHalfEdges[he].face;
                if (fid < 0)
                    continue; // boundary etc.

                // Only faces that also contain p contribute
                if (!face_has_vertex(fid, p_id))
                    continue;

                // For such a face T, contribution is ∇_p A_T
                g += this->grad_A_face(fid, p_id);
            }

            // Because A_i = (1/3) Σ_{T∋i} A_T
            return (1.0 / 3.0) * g;
        }

        //-----------------------------------------------------------
        //  CURVATURE HELPERS
        //-----------------------------------------------------------

        // Compute the Laplace-Beltrami operator applied to the position vector at a vertex
        // using the cotangent formula with voronoi dual area weighting
        // Requires that voronoi area and laplace weights are precomputed
        Vec3 lap_R(int v_id) const
        {
            const auto &v = mVertices[v_id];
            const Vec3 ri = v.r;
            Vec3 lapR{0.0, 0.0, 0.0};
            for (int he : this->vertex_he_ring(v_id))
            {
                int vj = mHalfEdges[he].to;
                if (vj < 0 || !mVertices[vj].inUse)
                    continue;
                double wij = mHalfEdges[he].laplace_weight;
                Vec3 rj = mVertices[vj].r;
                lapR += wij * (rj - ri);
            }
            return lapR / v.voro_area;
        }

        // Calculate mean curvature using the Gompper-Kroll method
        // Nelson book section 3.2.2 (possible divergence of factor of 2 with book)
        // Requires that voronoi area and laplace weights are precomputed
        double mean_curvature_GK(int vid) const
        {
            Vec3 lapR = lap_R(vid);
            return 0.5 * lapR.dot(mVertices[vid].n_mixed);
        }

        // Calculate mean curvature using the Bracket et al. method
        // See surface evolver manual section 16.3.8 or our notes
        // Requires that gradA and gradV are precomputed
        double mean_curvature_brakke(int vid) const
        {
            const auto &v = mVertices[vid];
            return 0.5 * v.gradA.dot(v.gradV) / v.gradV.len2();
        }

        // Calculate Gaussian curvature using the angle deficit method
        // (note that this is really intregral of K over dual area since it has units of radians)
        double gaussian_curvature(int vid) const
        {
            double angle_sum = 0.0;
            bool is_boundary = mVertices[vid].boundary;
            for (const auto &he : this->vertex_he_ring(vid))
            {
                int fid = mHalfEdges[he].face;
                if (fid == invalid_index)
                    continue; // boundary or missing face
                const FaceT &f = mFaces[fid];
                angle_sum += this->angle_at_vertex(f.id, vid);
            }
            return (is_boundary ? M_PI : 2.0 * M_PI) - angle_sum;
        }

        // Geodesic curvature at a vertex. Returns 0 for interior vertices.
        double geodesic_curvature(int vid) const
        {
            if (!validVertexIndex(vid))
                throw std::runtime_error("geodesic_curvature: invalid vertex index");

            if (!mVertices[vid].boundary)
                return 0.0;

            int start_he = find_outgoing_half_edge(vid);
            if (start_he == invalid_index)
                return 0.0; // isolated

            const auto ring = detail::build_vertex_ring(this, start_he);
            std::vector<int> boundary_neighbors;
            boundary_neighbors.reserve(2);

            auto is_boundary_he = [&](int he_idx)
            {
                if (he_idx == invalid_index)
                    return false;
                const auto &bhe = mHalfEdges[he_idx];
                if (bhe.face == invalid_index)
                    return true;
                if (bhe.pair == invalid_index)
                    return true;
                return mHalfEdges[bhe.pair].face == invalid_index;
            };

            auto add_neighbor = [&](int v_idx)
            {
                if (v_idx == invalid_index)
                    return;
                if (std::find(boundary_neighbors.begin(), boundary_neighbors.end(), v_idx) == boundary_neighbors.end())
                    boundary_neighbors.push_back(v_idx);
            };

            for (int he_idx : ring)
            {
                const auto &he = mHalfEdges[he_idx];
                if (is_boundary_he(he_idx))
                {
                    add_neighbor(he.to);
                    if (boundary_neighbors.size() == 2)
                        break;
                }
                // Capture boundary edge entering this vertex (prev half-edge)
                int prev_idx = he.prev;
                if (is_boundary_he(prev_idx))
                {
                    add_neighbor(mHalfEdges[prev_idx].from);
                    if (boundary_neighbors.size() == 2)
                        break;
                }
            }

            if (boundary_neighbors.size() < 2)
                return 0.0; // degenerate boundary vertex

            const Vec3 &v_pos = mVertices[vid].r;
            Vec3 e_prev = mVertices[boundary_neighbors[0]].r - v_pos; // v_- - v
            Vec3 e_next = mVertices[boundary_neighbors[1]].r - v_pos; // v_+ - v

            Vec3 n_hat = mVertices[vid].n;
            if (n_hat.is_zero())
                return 0.0;

            // Project onto tangent plane
            e_prev = e_prev - (e_prev.dot(n_hat)) * n_hat;
            e_next = e_next - (e_next.dot(n_hat)) * n_hat;

            double len_prev = e_prev.len();
            double len_next = e_next.len();
            double l_v = 0.5 * (len_prev + len_next);
            if (len_prev == 0.0 || len_next == 0.0 || l_v == 0.0)
                return 0.0;

            Vec3 u_prev = e_prev / len_prev;
            Vec3 u_next = e_next / len_next;
            double dot = u_prev.dot(u_next);
            dot = std::max(-1.0, std::min(1.0, dot)); // clamp for robustness
            double phi_v = std::acos(dot);            // turning angle of boundary polyline

            return (M_PI - phi_v) / l_v;
        }

        // -----------------------------------------------------------
        //  MESH MODIFICATION OPERATIONS
        // -----------------------------------------------------------

        /** @brief Replace interior diagonal ab of (a,b,c),(b,a,d) by cd.
         * Reuses both face slots and six half-edges without moving vertices.
         * Checks connectivity, orientation, quality and local intersections.
         * @warning Face properties remain in old slots; use System for metric transfer.
         */
        void flip_edge(int he_idx);
        /** @brief Repeatedly flip current-geometry edges with negative cotangent sum.
         * Skips boundary pairs and edges with two boundary endpoints. A finite
         * pass budget bounds work. A bool callback reports accepted/rejected
         * edits; the report records flips, rejection visits and convergence.
         */
        int equiangulate(std::function<bool(int)> flip_edge_fn = {},
                         std::function<bool(int)> can_flip_fn = {}, int max_passes = 100);
        /** @brief Replace a triangle by three triangles at its arithmetic centroid.
         * Copies parent properties to children without reference-coordinate
         * pullback. Suitable for geometry preparation, not strained-state transfer.
         */
        int split_face_centroid(int);

    private:
        friend class System;
        // Only for callers that have prepared this exact patch without mutation.
        void flip_edge_prepared(int he_idx);
        std::unordered_map<uint64_t, int> mEdge2HE; // key = (from<<32)|to
        std::size_t _topology_revision = 0;
        EquiangulationReport _equiangulation_report;

        static inline uint64_t edgeKey(int from, int to)
        {
            return (static_cast<uint64_t>(from) << 32) |
                   static_cast<uint32_t>(to);
        }

        template <typename Element>
        int allocateSlot(std::vector<Element> &container, int &freeHead)
        {
            if (freeHead != invalid_index)
            {
                int idx = freeHead;
                Element &elem = container[idx];
                freeHead = elem.nextFree;
                elem.inUse = true;
                return idx;
            }
            Element e;
            e.inUse = true;
            e.nextFree = invalid_index;
            int newIndex = (int)container.size();
            container.push_back(e);
            return newIndex;
        }

        template <typename Element>
        void freeSlot(std::vector<Element> &container, int &freeHead, int idx)
        {
            Element &elem = container[idx];
            elem.inUse = false;
            elem.nextFree = freeHead;
            freeHead = idx;
        }

        void rebuild_edge_map()
        {
            mEdge2HE.clear();
            for (int he_idx = 0; he_idx < static_cast<int>(mHalfEdges.size()); ++he_idx)
            {
                const auto &he = mHalfEdges[he_idx];
                if (!he.inUse || he.erased || he.from == invalid_index || he.to == invalid_index)
                    continue;
                mEdge2HE[edgeKey(he.from, he.to)] = he_idx;
            }
        }

        void deactivate_half_edge(int he_idx)
        {
            if (!validHalfEdgeIndex(he_idx))
                return;
            auto &he = mHalfEdges[he_idx];
            he.erased = true;
            he.from = invalid_index;
            he.to = invalid_index;
            he.pair = invalid_index;
            he.next = invalid_index;
            he.prev = invalid_index;
            he.face = invalid_index;
            freeSlot(mHalfEdges, mFreeHalfEdge, he_idx);
        }

        void deactivate_face(int f_idx)
        {
            if (!validFaceIndex(f_idx))
                return;
            auto &f = mFaces[f_idx];
            f.erased = true;
            f.he = invalid_index;
            freeSlot(mFaces, mFreeFace, f_idx);
        }

        void deactivate_vertex(int v_idx)
        {
            if (!validVertexIndex(v_idx))
                return;
            auto &v = mVertices[v_idx];
            v.erased = true;
            v.he = invalid_index;
            v.boundary = false;
            freeSlot(mVertices, mFreeVertex, v_idx);
        }
    };

    //-----------------------------------------------------------------
    //  Geometry helpers (for triangular faces)
    //-----------------------------------------------------------------
    // /**
    //  * @brief  Area of the face fIdx (assumes triangle).
    //  */
    // template <class Property>
    // double Mesh<Property>::face_area(int fidx) const
    // {
    //     return mFaces[fidx].area;
    // }

    // Convience function to get face normal, either normalised or scaled by area
    // Note this uses precomputed face normal and area
    template <class Property>
    Vec3 Mesh<Property>::n(int fidx, bool normalised) const
    {
        const FaceT &f = mFaces[fidx];
        return normalised ? f.n : f.area * f.n;
    }

    // Compute both area and normal of face
    //  this is the one used to update face properties
    template <class Property>
    std::pair<double, Vec3> Mesh<Property>::face_area_and_normal(int fidx) const
    {
        const FaceT &f = mFaces[fidx];
        int he0 = f.he;
        int he1 = halfEdgeNext(he0);
        int he2 = halfEdgeNext(he1);

        const Vec3 &p0 = mVertices[halfEdgeVertex(he0)].r;
        const Vec3 &p1 = mVertices[halfEdgeVertex(he1)].r;
        const Vec3 &p2 = mVertices[halfEdgeVertex(he2)].r;

        const Vec3 cross = (p1 - p0).cross(p2 - p0);
        const double twice_area = cross.len();
        if (twice_area <= 0.0)
            return {0.0, Vec3{}};
        return {0.5 * twice_area, cross / twice_area};
    }

    // Three vertex IDs also describe a proposed face before its connectivity exists.
    template <class Property>
    std::pair<double, Vec3> Mesh<Property>::face_area_and_normal(const std::array<int, 3> &vertices) const
    {
        const Vec3 &a = mVertices[vertices[0]].r;
        const Vec3 &b = mVertices[vertices[1]].r;
        const Vec3 &c = mVertices[vertices[2]].r;
        const Vec3 cross = (b - a).cross(c - a);
        const double twice_area = cross.len();
        if (twice_area <= 0.0)
            return {0.0, Vec3{}};
        return {0.5 * twice_area, cross / twice_area};
    }

    // Perimeter of triangular face
    template <class Property>
    double Mesh<Property>::face_perimeter(int fidx) const
    {
        const FaceT &f = mFaces[fidx];
        int he0 = f.he;
        int he1 = halfEdgeNext(he0);
        int he2 = halfEdgeNext(he1);

        const Vec3 &p0 = mVertices[halfEdgeVertex(he0)].r;
        const Vec3 &p1 = mVertices[halfEdgeVertex(he1)].r;
        const Vec3 &p2 = mVertices[halfEdgeVertex(he2)].r;

        double perimeter = (p1 - p0).len() + (p2 - p1).len() + (p0 - p2).len();
        return perimeter;
    }

    // Circumcentre of triangular face
    template <class Property>
    Vec3 Mesh<Property>::face_circumcentre(int fidx) const
    {
        const FaceT &f = mFaces[fidx];
        int he0 = f.he;
        int he1 = halfEdgeNext(he0);
        int he2 = halfEdgeNext(he1);

        const Vec3 &v0 = mVertices[halfEdgeVertex(he0)].r;
        const Vec3 &v1 = mVertices[halfEdgeVertex(he1)].r;
        const Vec3 &v2 = mVertices[halfEdgeVertex(he2)].r;

        Vec3 b = v1 - v0;
        Vec3 c = v2 - v0;
        Vec3 n = b.cross(c);
        double n2 = n.len2();
        // degenerate → return centroid
        if (n2 == 0.0)
            return (1.0 / 3.0) * (v0 + v1 + v2);

        double b2 = b.len2();
        double c2 = c.len2();

        Vec3 term1 = c2 * n.cross(b);
        Vec3 term2 = b2 * c.cross(n);
        Vec3 o = v0 + (0.5 / n2) * (term1 + term2);
        return o;
    }

    /**
     * @brief  Centroid of the face fIdx (assumes triangle).
     */
    template <class Property>
    Vec3 Mesh<Property>::face_centroid(int fidx) const
    {
        const FaceT &f = mFaces[fidx];
        int he0 = f.he;
        int he1 = halfEdgeNext(he0);
        int he2 = halfEdgeNext(he1);
        const Vec3 &p0 = mVertices[halfEdgeVertex(he0)].r;
        const Vec3 &p1 = mVertices[halfEdgeVertex(he1)].r;
        const Vec3 &p2 = mVertices[halfEdgeVertex(he2)].r;
        // Centroid of a triangle is the average of its vertices
        return (1.0 / 3.0) * (p0 + p1 + p2);
    }

    template <class Property>
    void Mesh<Property>::orient_face_normals()
    {
        const int nf = static_cast<int>(mFaces.size());
        std::vector<Vec3> normals(nf, Vec3{0.0, 0.0, 0.0});
        std::vector<char> visited(nf, 0);

        // precompute raw normals
        for (const auto &f : mFaces)
        {
            if (f.inUse && !f.erased)
                normals[f.id] = n(f.id, false);
        }

        // find seed
        std::queue<int> q;
        for (const auto &f : mFaces)
        {
            if (f.inUse && !f.erased)
            {
                q.push(f.id);
                visited[f.id] = 1;
                break;
            }
        }

        // BFS over adjacent faces, flipping neighbor normals to align
        while (!q.empty())
        {
            int fid = q.front();
            q.pop();
            if (normals[fid].is_zero())
                continue;

            int he0 = mFaces[fid].he;
            int he1 = mHalfEdges[he0].next;
            int he2 = mHalfEdges[he1].next;
            int hes[3] = {he0, he1, he2};
            for (int he_idx : hes)
            {
                int pair = mHalfEdges[he_idx].pair;
                if (pair == invalid_index)
                    continue;
                int nface = mHalfEdges[pair].face;
                if (nface == invalid_index || !mFaces[nface].inUse || mFaces[nface].erased)
                    continue;
                if (visited[nface])
                    continue;

                // Align neighbor normal with current
                if (normals[fid].dot(normals[nface]) < 0.0)
                    normals[nface] = -normals[nface];

                visited[nface] = 1;
                q.push(nface);
            }
        }

        // write back normals (normalized)
        for (auto &f : mFaces)
        {
            if (f.inUse && !f.erased)
                f.n = normals[f.id].normalized();
        }
    }

    // ----------------------------------------------------------
    //  VERTEX GEOMETRY HELPERS
    // ----------------------------------------------------------

    // Voronoi dual area contribution of face fidx to vertex vidx using cotangent formula
    template <class Property>
    double Mesh<Property>::dual_area_contrib(int vidx, int fidx) const
    {
        if (!validVertexIndex(vidx) || !validFaceIndex(fidx))
            throw std::runtime_error("voro_area: invalid vertex or face index");

        const FaceT &f = mFaces[fidx];
        int he0 = f.he;
        int he1 = halfEdgeNext(he0);
        int he2 = halfEdgeNext(he1);

        int v0 = halfEdgeVertex(he0);
        int v1 = halfEdgeVertex(he1);
        int v2 = halfEdgeVertex(he2);

        int vj = invalid_index;
        int vk = invalid_index;
        if (vidx == v0)
        {
            vj = v1;
            vk = v2;
        }
        else if (vidx == v1)
        {
            vj = v2;
            vk = v0;
        }
        else if (vidx == v2)
        {
            vj = v0;
            vk = v1;
        }
        else
        {
            throw std::runtime_error("voro_area: vertex not part of face");
        }

        if (vj == invalid_index || vk == invalid_index)
            throw std::runtime_error("voro_area: invalid vertex in face");

        // Check for obtuse angles and return appropriate area as defined by Meyer et al. 2002 (https://www.cis.upenn.edu/~cis6100/Desbrun-diffGeoOps.pdf)
        if (!check_vertex_acute(fidx, vidx))
            return f.area / 2;

        if (!check_vertex_acute(fidx, vj) || !check_vertex_acute(fidx, vk))
            return f.area / 4;

        const Vec3 &ri = mVertices[vidx].r;
        const Vec3 &rj = mVertices[vj].r;
        const Vec3 &rk = mVertices[vk].r;

        Vec3 e_ji = ri - rj;
        Vec3 e_jk = rk - rj;
        Vec3 e_ki = ri - rk;
        Vec3 e_kj = rj - rk;

        double denom_j = e_ji.cross(e_jk).len();
        double denom_k = e_ki.cross(e_kj).len();
        if (denom_j <= 0.0 || denom_k <= 0.0)
            throw std::runtime_error("voro_area: degenerate triangle");

        double cot_alpha = e_ji.dot(e_jk) / denom_j; // angle at vj
        double cot_beta = e_ki.dot(e_kj) / denom_k;  // angle at vk

        double l_ik2 = e_ki.len2();
        double l_ij2 = e_ji.len2();

        return 0.125 * (cot_alpha * l_ik2 + cot_beta * l_ij2);
    }

    template <class Property>
    double Mesh<Property>::voro_face_average(int fidx, std::initializer_list<double> values) const
    {
        if (values.size() != 3)
            throw std::runtime_error("voro_face_average: exactly three values required");
        if (!validFaceIndex(fidx))
            throw std::runtime_error("voro_face_average: invalid face index");

        std::array<double, 3> vals{};
        std::copy_n(values.begin(), 3, vals.begin());

        const FaceT &f = mFaces[fidx];
        int he0 = f.he;
        int he1 = halfEdgeNext(he0);
        int he2 = halfEdgeNext(he1);

        int v0 = halfEdgeVertex(he0);
        int v1 = halfEdgeVertex(he1);
        int v2 = halfEdgeVertex(he2);

        double a0 = dual_area_contrib(v0, fidx);
        double a1 = dual_area_contrib(v1, fidx);
        double a2 = dual_area_contrib(v2, fidx);

        double total_area = a0 + a1 + a2;
        if (total_area <= 0.0)
            throw std::runtime_error("voro_face_average: degenerate Voronoi areas");

        return (a0 * vals[0] + a1 * vals[1] + a2 * vals[2]) / total_area;
    }

    // Compute the dual area associated with a vertex according to the Voronoi construction.
    template <class Property>
    double Mesh<Property>::vertex_voronoi_dual_area(int v_idx) const
    {
        double A = 0.0;
        for (int he_idx : vertex_he_ring(v_idx))
        {
            int fid = mHalfEdges[he_idx].face;
            if (fid != invalid_index)
            {
                A += dual_area_contrib(v_idx, fid);
            }
        }
        return A;
    }

    // Compute the dual area associated with a vertex according to the barycentric construction.
    // I.e., one third of the area of all incident faces.
    // Requires that face areas are precomputed.
    template <class Property>
    double Mesh<Property>::vertex_barycentric_dual_area(int v_idx) const
    {
        double total_area = 0.0;

        for (const auto &he : this->vertex_he_ring(v_idx))
        {
            int fid = mHalfEdges[he].face;
            if (fid != invalid_index)
            {
                const auto &f = mFaces[fid];
                total_area += f.area;
            }
        }
        return total_area / 3.0;
    }

    // Compute the normal at a vertex as area-weighted average of incident face normals - uses bary centric dual area for weighting
    // Requires that face normals and areas are precomputed.
    template <class Property>
    Vec3 Mesh<Property>::vertex_normal_bary(int vidx) const
    {
        if (!validVertexIndex(vidx))
            throw std::runtime_error("vertex_normal: invalid vertex index");

        Vec3 accum{0.0, 0.0, 0.0};
        for (const auto &he : this->vertex_he_ring(vidx))
        {
            int fid = mHalfEdges[he].face;
            if (fid == invalid_index)
                continue;
            const auto &f = mFaces[fid];
            if (f.id != invalid_index)
                accum += f.area * f.n;
        }

        if (accum.is_zero())
            return accum;
        return accum.normalized();
    }

    // Compute the normal at a vertex using the "mixed" area weighting scheme of Meyer et al. 2002 (https://www.cis.upenn.edu/~cis6100/Desbrun-diffGeoOps.pdf)
    // Requires that face normals and areas are precomputed.
    template <class Property>
    Vec3 Mesh<Property>::vertex_normal_mixed(int vidx) const
    {
        if (!validVertexIndex(vidx))
            throw std::runtime_error("vertex_normal: invalid vertex index");

        Vec3 accum{0.0, 0.0, 0.0};
        for (const auto &he : this->vertex_he_ring(vidx))
        {
            int fid = mHalfEdges[he].face;
            if (fid == invalid_index)
                continue;
            const auto &f = mFaces[fid];
            if (f.id != invalid_index)
                accum += dual_area_contrib(vidx, fid) * f.n;
        }

        if (accum.is_zero())
            return accum;
        return accum.normalized();
    }

    template <class Property>
    double Mesh<Property>::angle_at_vertex(int fid, int vid) const
    {
        const FaceT &f = mFaces[fid];
        int he0 = f.he;
        int he1 = halfEdgeNext(he0);
        int he2 = halfEdgeNext(he1);

        const Vec3 &rp = mVertices[halfEdgeVertex(he0)].r;
        const Vec3 &rq = mVertices[halfEdgeVertex(he1)].r;
        const Vec3 &rr = mVertices[halfEdgeVertex(he2)].r;

        if (halfEdgeVertex(he0) == vid)
        {
            Vec3 a = rq - rp;
            Vec3 b = rr - rp;
            return std::acos(a.normalized().dot(b.normalized()));
        }
        else if (halfEdgeVertex(he1) == vid)
        {
            Vec3 a = rr - rq;
            Vec3 b = rp - rq;
            return std::acos(a.normalized().dot(b.normalized()));
        }
        else if (halfEdgeVertex(he2) == vid)
        {
            Vec3 a = rp - rr;
            Vec3 b = rq - rr;
            return std::acos(a.normalized().dot(b.normalized()));
        }
        else
            throw std::runtime_error("angle_at_vertex: vertex not part of face");
    }

    template <class Property>
    bool Mesh<Property>::check_vertex_acute(int fid, int vid) const
    {

        // WebShell: the sign of the scalar product tells the same without an arccosine
        const HalfEdgeT &he = opposite_half_edge(vid, fid);
        const Vec3 &r = mVertices[vid].r;
        return (mVertices[he.from].r - r).dot(mVertices[he.to].r - r) > 0.0;
    }
    // -----------------------------------------------------------
    //  GRADIENT AND LAPLACIAN HELPERS
    // -----------------------------------------------------------

    // Gradient of total area w.r.t. vertex position
    // Note: requires precomputed face areas and normals
    template <class Property>
    Vec3 Mesh<Property>::grad_A(int v_idx) const
    {
        Vec3 gradA = Vec3{0.0, 0.0, 0.0};
        const auto &v = mVertices[v_idx];
        if (!v.inUse)
            return gradA; // isolated vertex

        for (auto he : this->vertex_he_ring(v_idx))
        {
            int f_idx = mHalfEdges[he].face;
            if (f_idx != invalid_index)
                gradA += this->grad_A_face(f_idx, v_idx);
        }

        return gradA;
    }

    // Gradient of total volume w.r.t. vertex position
    template <class Property>
    Vec3 Mesh<Property>::grad_V(int vid) const
    {
        Vec3 gradV = Vec3{0.0, 0.0, 0.0};
        for (const auto &he : this->vertex_he_ring(vid))
        {
            int fid = mHalfEdges[he].face;
            if (fid == invalid_index)
                continue;
            const FaceT &f = mFaces[fid];
            gradV += this->grad_V_face(f.id, vid);
        }
        return gradV;
    }

    // Compute weights of laplacian at half-edge he as length/dual length
    template <class Property>
    double Mesh<Property>::laplace_weights(int he) const
    {
        double cot_alpha = cotangent_opposite(he);
        int pair_idx = halfEdgePair(he);
        if (pair_idx == invalid_index)
            return 0.5 * cot_alpha; // boundary edge: no opposing face
        // return 0.0; // boundary edge: zero weight

        if (pair_idx < 0 || pair_idx >= static_cast<int>(mHalfEdges.size()) ||
            !mHalfEdges[pair_idx].inUse)
        {
            return 0.5 * cot_alpha; // boundary edge: no opposing face
        }

        int hep_idx = mHalfEdges[pair_idx].id;
        double cot_beta = cotangent_opposite(hep_idx);
        return 0.5 * (cot_alpha + cot_beta);
    }

    // Hessian of face area with respect to vertex positions for a single face
    //
    template <class Property>
    Mat3x3 Mesh<Property>::HessA_face(int fid, int v1_idx, int v2_idx) const
    {
        Mat3x3 H{}; // zero

        // Triangle T = (p,q,r) with v1_idx = p
        const auto &he_op = this->opposite_half_edge(v1_idx, fid);
        const auto &vp = mVertices[v1_idx];
        const auto &vq = mVertices[he_op.from];
        const auto &vr = mVertices[he_op.to];

        const int p_id = vp.id;
        const int q_id = vq.id;
        const int r_id = vr.id;

        const Vec3 &rp = vp.r;
        const Vec3 &rq = vq.r;
        const Vec3 &rr = vr.r;

        // Edges as in the formulas
        Vec3 e_qr = rr - rq; // r_r - r_q
        Vec3 c_pr = rp - rr; // r_p - r_r

        // Face normal and area
        Vec3 n = this->n(fid, false); // precomputed normal scaled by area
        double A = mFaces[fid].area;  // precomputed area

        if (A <= 0.0 || n.len2() == 0.0)
            throw std::runtime_error("HessA_face: degenerate triangle");

        Vec3 nhat = n.unit();
        Mat3x3 Pn = tangent_projector(n); // I - n̂ n̂^T
        Mat3x3 Nskew = skew(nhat);        // [n̂]_x
        Mat3x3 S_e_qr = skew(e_qr);       // [e_qr]_x
        Mat3x3 S_c_pr = skew(c_pr);       // [c_pr]_x

        // Precompute H_pp and H_pq for this face
        Mat3x3 H_pp_raw = -(1.0 / (4.0 * A)) * (S_e_qr * Pn * S_e_qr);
        // Enforce symmetry at block level (it should be symmetric in exact math)
        Mat3x3 H_pp = 0.5 * (H_pp_raw + T(H_pp_raw));

        Mat3x3 H_pq =
            0.5 * Nskew - (1.0 / (4.0 * A)) * (S_c_pr * Pn * S_e_qr);

        Mat3x3 H_pr = -H_pp - H_pq; // from ∂/∂r_p (∇_p+∇_q+∇_r)A = 0

        if (v2_idx == p_id)
            H = H_pp;
        else if (v2_idx == q_id)
            H = H_pq;
        else if (v2_idx == r_id)
            H = H_pr;
        else
            throw std::runtime_error("HessA_face: vertex not part of face");

        return H;
    }

    // Hessian of total area w.r.t. vertex positions
    template <class Property>
    Mat3x3 Mesh<Property>::HessA(int v1_idx, int v2_idx) const
    {
        Mat3x3 H = Mat3x3{}; // zero-initialised

        // Loop over all half-edges in the 1-ring of v1
        for (auto he : this->vertex_he_ring(v1_idx))
        {
            const auto &he_pq = mHalfEdges[he];
            int fid = he_pq.face;
            if (fid < 0)
                continue; // skip if no face (boundary / invalid)

            // Face fid contains v1 by construction; get its three vertices
            const auto &he0 = he_pq;                // v1 -> q
            const auto &he1 = mHalfEdges[he0.next]; // q -> r

            int q_id = he0.to;
            int r_id = he1.to;

            if (v1_idx == v2_idx)
            {
                // Diagonal block: this face always contributes
                H += HessA_face(fid, v1_idx, v1_idx);
            }
            else
            {
                // Off-diagonal: only faces that also contain v2_idx contribute
                if (v2_idx == q_id || v2_idx == r_id)
                {
                    H += HessA_face(fid, v1_idx, v2_idx);
                }
            }
        }

        return H;
    }

    // Hessian of face volume with respect to vertex positions for a single face
    template <class Property>
    Mat3x3 Mesh<Property>::HessV_face(int fid, int v1_idx, int v2_idx) const
    {
        Mat3x3 H{};

        const auto &he = this->opposite_half_edge(v1_idx, fid);

        const auto &vq = mVertices[he.from];
        const auto &vr = mVertices[he.to];

        const Vec3 &rq = vq.r;
        const Vec3 &rr = vr.r;

        if (v2_idx == v1_idx)
            H = zeros<3, 3>();
        else if (v2_idx == vq.id)
            H = (1.0 / 6.0) * skew(rr);
        else if (v2_idx == vr.id)
            H = -(1.0 / 6.0) * skew(rq);
        else
            throw std::runtime_error("HessV_face: vertex not part of face");

        return H;
    }

    // Hessian of total volume w.r.t. vertex positions
    template <class Property>
    Mat3x3 Mesh<Property>::HessV(int v1_idx, int v2_idx) const
    {
        Mat3x3 H = Mat3x3{}; // zero-initialised

        // Loop over all half-edges in the 1-ring of v1
        for (auto he : this->vertex_he_ring(v1_idx))
        {
            const auto &he_pq = mHalfEdges[he];
            int fid = he_pq.face;
            if (fid < 0)
                continue; // skip if this half-edge has no face (boundary)

            // Face fid contains v1 by construction; get its three vertices
            const auto &he0 = he_pq;                // v1 -> q
            const auto &he1 = mHalfEdges[he0.next]; // q -> r
            int q_id = he0.to;
            int r_id = he1.to;

            if (v1_idx == v2_idx)
            {
                // Diagonal block: every face incident on v1 contributes
                H += HessV_face(fid, v1_idx, v1_idx);
            }
            else
            {
                // Off-diagonal: only faces that also contain v2_idx contribute
                if (v2_idx == q_id || v2_idx == r_id)
                {
                    H += HessV_face(fid, v1_idx, v2_idx);
                }
            }
        }

        return H;
    }
    // -----------------------------------------------------------
    //  MESH MODIFICATION OPERATIONS
    // -----------------------------------------------------------

    template <class Property>
    bool Mesh<Property>::edge_removal_info(int he_idx, EdgeRemovalInfo &info,
                                           int preferred_v_keep) const
    {
        info = EdgeRemovalInfo{};

        if (!validHalfEdgeIndex(he_idx) || mHalfEdges[he_idx].erased)
            return false;

        const HalfEdgeT &he = mHalfEdges[he_idx];
        const int pair_idx = he.pair;
        if (!validHalfEdgeIndex(pair_idx) || mHalfEdges[pair_idx].erased)
            return false;

        const HalfEdgeT &hep = mHalfEdges[pair_idx];
        if (!validFaceIndex(he.face) || !validFaceIndex(hep.face) ||
            mFaces[he.face].erased || mFaces[hep.face].erased)
            return false;

        const int he1 = he.next;
        const int he2 = validHalfEdgeIndex(he1) ? mHalfEdges[he1].next : invalid_index;
        const int hep1 = hep.next;
        const int hep2 = validHalfEdgeIndex(hep1) ? mHalfEdges[hep1].next : invalid_index;
        if (!validHalfEdgeIndex(he1) || !validHalfEdgeIndex(he2) ||
            !validHalfEdgeIndex(hep1) || !validHalfEdgeIndex(hep2))
            return false;
        if (mHalfEdges[he2].next != he_idx || mHalfEdges[hep2].next != pair_idx)
            return false;

        const int v0 = he.from;
        const int v1 = he.to;
        if (!validVertexIndex(v0) || !validVertexIndex(v1) ||
            mVertices[v0].erased || mVertices[v1].erased)
            return false;
        if (mVertices[v0].fixed && mVertices[v1].fixed)
            return false;

        const int vL = mHalfEdges[he1].to;
        const int vR = mHalfEdges[hep1].to;
        if (!validVertexIndex(vL) || !validVertexIndex(vR) ||
            vL == vR || vL == v0 || vL == v1 || vR == v0 || vR == v1)
            return false;

        const int outside[4] = {mHalfEdges[he1].pair, mHalfEdges[he2].pair,
                                mHalfEdges[hep1].pair, mHalfEdges[hep2].pair};
        for (int out_he : outside)
        {
            if (!validHalfEdgeIndex(out_he) || mHalfEdges[out_he].erased)
                return false;
        }

        int v_keep = invalid_index;
        int v_remove = invalid_index;
        if (preferred_v_keep != invalid_index)
        {
            if (preferred_v_keep != v0 && preferred_v_keep != v1)
                return false;

            v_keep = preferred_v_keep;
            v_remove = (v_keep == v0) ? v1 : v0;
            if (mVertices[v_remove].fixed)
                return false;
        }
        else if (mVertices[v0].fixed)
        {
            v_keep = v0;
            v_remove = v1;
        }
        else if (mVertices[v1].fixed)
        {
            v_keep = v1;
            v_remove = v0;
        }
        else if (v0 < v1)
        {
            v_keep = v0;
            v_remove = v1;
        }
        else
        {
            v_keep = v1;
            v_remove = v0;
        }

        std::unordered_set<int> excluded = {v_keep, v_remove, vL, vR};
        std::unordered_set<int> keep_neighbors;
        for (int vj : vertex_neighbors(v_keep))
        {
            if (excluded.find(vj) == excluded.end())
                keep_neighbors.insert(vj);
        }
        for (int vj : vertex_neighbors(v_remove))
        {
            if (excluded.find(vj) != excluded.end())
                continue;
            if (keep_neighbors.find(vj) != keep_neighbors.end())
                return false;
        }

        // Link vertices alone miss tetrahedral caps: the surviving faces can
        // become the same triangle with opposite winding. Compare face sets in
        // the two endpoint stars before any slots are changed.
        std::set<std::array<int,3>> surviving;
        for (int h : vertex_he_ring(v_keep))
        {
            const int face = mHalfEdges[h].face;
            if (!validFaceIndex(face) || face == he.face || face == hep.face) continue;
            auto vertices = face_vertices(face);
            std::sort(vertices.begin(), vertices.end());
            surviving.insert(vertices);
        }
        for (int h : vertex_he_ring(v_remove))
        {
            const int face = mHalfEdges[h].face;
            if (!validFaceIndex(face) || face == he.face || face == hep.face) continue;
            auto vertices = face_vertices(face);
            for (int &v : vertices) if (v == v_remove) v = v_keep;
            std::sort(vertices.begin(), vertices.end());
            if (!surviving.insert(vertices).second) return false;
        }

        info.half_edge = he_idx;
        info.pair_half_edge = pair_idx;
        info.v_keep = v_keep;
        info.v_remove = v_remove;
        info.face0 = he.face;
        info.face1 = hep.face;
        return true;
    }

    template <class Property>
    bool Mesh<Property>::edge_split_info(int he_idx, EdgeSplitInfo &info) const
    {
        info = EdgeSplitInfo{};

        if (!validHalfEdgeIndex(he_idx))
            return false;

        const HalfEdgeT &he = mHalfEdges[he_idx];
        const int pair_idx = he.pair;
        if (!validHalfEdgeIndex(pair_idx))
            return false;

        const HalfEdgeT &hep = mHalfEdges[pair_idx];
        if (!validFaceIndex(he.face) || !validFaceIndex(hep.face))
            return false;

        const int he1 = he.next;
        const int he2 = validHalfEdgeIndex(he1) ? mHalfEdges[he1].next : invalid_index;
        const int hep1 = hep.next;
        const int hep2 = validHalfEdgeIndex(hep1) ? mHalfEdges[hep1].next : invalid_index;
        if (!validHalfEdgeIndex(he1) || !validHalfEdgeIndex(he2) ||
            !validHalfEdgeIndex(hep1) || !validHalfEdgeIndex(hep2))
            return false;
        if (mHalfEdges[he2].next != he_idx || mHalfEdges[hep2].next != pair_idx)
            return false;

        const int v0 = he.from;
        const int v1 = he.to;
        const int v_left = mHalfEdges[he1].to;
        const int v_right = mHalfEdges[hep1].to;
        if (!validVertexIndex(v0) || !validVertexIndex(v1) ||
            !validVertexIndex(v_left) || !validVertexIndex(v_right))
            return false;
        if (v_left == v_right || v_left == v0 || v_left == v1 ||
            v_right == v0 || v_right == v1)
            return false;

        info.half_edge = he_idx;
        info.pair_half_edge = pair_idx;
        info.v0 = v0;
        info.v1 = v1;
        info.v_left = v_left;
        info.v_right = v_right;
        info.face0 = he.face;
        info.face1 = hep.face;
        return true;
    }

    template <class Property>
    std::vector<int> Mesh<Property>::triangle_edges_shortest_first(int f_idx) const
    {
        auto hes = face_half_edges(f_idx);
        std::vector<int> edges{hes[0], hes[1], hes[2]};
        std::sort(edges.begin(), edges.end(), [&](int a, int b)
                  { return edge_length(a) < edge_length(b); });
        return edges;
    }

    template <class Property>
    bool Mesh<Property>::remove_edge(int he_idx, int preferred_v_keep)
    {
        EdgeRemovalInfo info;
        if (!edge_removal_info(he_idx, info, preferred_v_keep))
            return false;

        const int pair_idx = info.pair_half_edge;
        const HalfEdgeT he = mHalfEdges[he_idx];
        const HalfEdgeT hep = mHalfEdges[pair_idx];
        const int he1 = he.next;
        const int he2 = mHalfEdges[he1].next;
        const int hep1 = hep.next;
        const int hep2 = mHalfEdges[hep1].next;

        const int he1_pair = mHalfEdges[he1].pair;
        const int he2_pair = mHalfEdges[he2].pair;
        const int hep1_pair = mHalfEdges[hep1].pair;
        const int hep2_pair = mHalfEdges[hep2].pair;

        const int v_keep = info.v_keep;
        const int v_remove = info.v_remove;
        const bool keep_was_fixed = mVertices[v_keep].fixed;

        std::unordered_set<int> removed_hes = {he_idx, pair_idx, he1, he2, hep1, hep2};

        // Redirect all surviving half-edges that referenced the removed vertex.
        for (int i = 0; i < static_cast<int>(mHalfEdges.size()); ++i)
        {
            if (!mHalfEdges[i].inUse || mHalfEdges[i].erased || removed_hes.find(i) != removed_hes.end())
                continue;
            if (mHalfEdges[i].from == v_remove)
                mHalfEdges[i].from = v_keep;
            if (mHalfEdges[i].to == v_remove)
                mHalfEdges[i].to = v_keep;
        }

        // Pair the outside half-edges bordering each removed triangle.
        mHalfEdges[he1_pair].pair = he2_pair;
        mHalfEdges[he2_pair].pair = he1_pair;
        mHalfEdges[hep1_pair].pair = hep2_pair;
        mHalfEdges[hep2_pair].pair = hep1_pair;

        deactivate_half_edge(he_idx);
        deactivate_half_edge(pair_idx);
        deactivate_half_edge(he1);
        deactivate_half_edge(he2);
        deactivate_half_edge(hep1);
        deactivate_half_edge(hep2);

        deactivate_face(info.face0);
        deactivate_face(info.face1);
        deactivate_vertex(v_remove);

        mVertices[v_keep].fixed = keep_was_fixed;

        for (auto &v : mVertices)
        {
            if (!v.inUse || v.erased)
                continue;
            ensure_outgoing_half_edge(v.id);
        }

        rebuild_edge_map();
        update_boundary_flags();
        ++_topology_revision;
        return true;
    }

    template <class Property>
    bool Mesh<Property>::remove_triangle(int f_idx)
    {
        if (!validFaceIndex(f_idx) || mFaces[f_idx].erased)
            return false;

        const auto edges = triangle_edges_shortest_first(f_idx);
        for (int he_idx : edges)
        {
            if (remove_edge(he_idx))
                return true;
        }
        return false;
    }

    template <class Property>
    int Mesh<Property>::split_edge(int he_idx)
    {
        EdgeSplitInfo info;
        if (!edge_split_info(he_idx, info))
            return invalid_index;

        const int pair_idx = info.pair_half_edge;
        const HalfEdgeT he = mHalfEdges[he_idx];
        const HalfEdgeT hep = mHalfEdges[pair_idx];
        const int he1 = he.next;
        const int he2 = mHalfEdges[he1].next;
        const int hep1 = hep.next;
        const int hep2 = mHalfEdges[hep1].next;

        const int a = info.v0;
        const int b = info.v1;
        const int c = info.v_left;
        const int d = info.v_right;

        const FaceProperty face0_prop = mFaces[info.face0]._property;
        const FaceProperty face1_prop = mFaces[info.face1]._property;

        const HalfEdgeProperty he_prop = he._property;
        const HalfEdgeProperty hep_prop = hep._property;
        const HalfEdgeProperty he1_prop = mHalfEdges[he1]._property;   // b -> c
        const HalfEdgeProperty he2_prop = mHalfEdges[he2]._property;   // c -> a
        const HalfEdgeProperty hep1_prop = mHalfEdges[hep1]._property; // a -> d
        const HalfEdgeProperty hep2_prop = mHalfEdges[hep2]._property; // d -> b

        const Vec3 &ra = mVertices[a].r, &rb = mVertices[b].r;
        const Vec3 &rc = mVertices[c].r, &rd = mVertices[d].r;
        const Vec3 midpoint = 0.5 * (ra + rb);
        if (!TopologyGeometry::valid_subdivision({ra, rb, rc}, {{ra, midpoint, rc}, {midpoint, rb, rc}}) ||
            !TopologyGeometry::valid_subdivision({rb, ra, rd}, {{rb, midpoint, rd}, {midpoint, ra, rd}}))
            return invalid_index;
        const int v_new = addVertex(midpoint);
        mVertices[v_new].fixed = mVertices[a].fixed && mVertices[b].fixed;

        deactivate_half_edge(he_idx);
        deactivate_half_edge(pair_idx);
        deactivate_half_edge(he1);
        deactivate_half_edge(he2);
        deactivate_half_edge(hep1);
        deactivate_half_edge(hep2);
        deactivate_face(info.face0);
        deactivate_face(info.face1);
        rebuild_edge_map();

        const int f_amc = addFace({a, v_new, c});
        const int f_mbc = addFace({v_new, b, c});
        const int f_bmd = addFace({b, v_new, d});
        const int f_mad = addFace({v_new, a, d});

        mFaces[f_amc]._property = face0_prop;
        mFaces[f_mbc]._property = face0_prop;
        mFaces[f_bmd]._property = face1_prop;
        mFaces[f_mad]._property = face1_prop;

        auto set_half_edge_property = [&](int from, int to, const HalfEdgeProperty &prop)
        {
            const int h = getHE_from_vertices(from, to);
            if (h != invalid_index)
                mHalfEdges[h]._property = prop;
        };

        set_half_edge_property(a, v_new, he_prop);
        set_half_edge_property(v_new, b, he_prop);
        set_half_edge_property(b, v_new, hep_prop);
        set_half_edge_property(v_new, a, hep_prop);
        set_half_edge_property(b, c, he1_prop);
        set_half_edge_property(c, a, he2_prop);
        set_half_edge_property(a, d, hep1_prop);
        set_half_edge_property(d, b, hep2_prop);
        set_half_edge_property(c, v_new, he2_prop);
        set_half_edge_property(v_new, c, he1_prop);
        set_half_edge_property(v_new, d, hep1_prop);
        set_half_edge_property(d, v_new, hep2_prop);

        for (auto &v : mVertices)
        {
            if (!v.inUse || v.erased)
                continue;
            ensure_outgoing_half_edge(v.id);
        }

        rebuild_edge_map();
        update_boundary_flags();
        ++_topology_revision;
        return v_new;
    }

    template <class Property>
    bool Mesh<Property>::validate_mesh() const
    {
        std::unordered_set<uint64_t> directed_edges;
        for (int he_idx = 0; he_idx < static_cast<int>(mHalfEdges.size()); ++he_idx)
        {
            const auto &he = mHalfEdges[he_idx];
            if (!he.inUse || he.erased)
                continue;
            if (he.id != he_idx || !validVertexIndex(he.from) || !validVertexIndex(he.to))
                return false;
            if (!directed_edges.insert(edgeKey(he.from, he.to)).second)
                return false;
            if (he.pair != invalid_index)
            {
                if (!validHalfEdgeIndex(he.pair) || mHalfEdges[he.pair].erased)
                    return false;
                const auto &pair = mHalfEdges[he.pair];
                if (pair.pair != he_idx || pair.from != he.to || pair.to != he.from)
                    return false;
            }
            if (he.face != invalid_index)
            {
                if (!validFaceIndex(he.face) || mFaces[he.face].erased)
                    return false;
            }
            if (he.next != invalid_index)
            {
                if (!validHalfEdgeIndex(he.next) || mHalfEdges[he.next].prev != he_idx)
                    return false;
            }
            if (he.prev != invalid_index)
            {
                if (!validHalfEdgeIndex(he.prev) || mHalfEdges[he.prev].next != he_idx)
                    return false;
            }
        }

        std::set<std::array<int,3>> face_sets;
        for (int f_idx = 0; f_idx < static_cast<int>(mFaces.size()); ++f_idx)
        {
            const auto &f = mFaces[f_idx];
            if (!f.inUse || f.erased)
                continue;
            if (f.id != f_idx || !validHalfEdgeIndex(f.he))
                return false;
            int he0 = f.he;
            int he1 = mHalfEdges[he0].next;
            int he2 = validHalfEdgeIndex(he1) ? mHalfEdges[he1].next : invalid_index;
            if (!validHalfEdgeIndex(he1) || !validHalfEdgeIndex(he2) || mHalfEdges[he2].next != he0)
                return false;
            if (mHalfEdges[he0].face != f_idx || mHalfEdges[he1].face != f_idx || mHalfEdges[he2].face != f_idx)
                return false;
            std::array<int,3> vertices{mHalfEdges[he0].from, mHalfEdges[he1].from, mHalfEdges[he2].from};
            std::sort(vertices.begin(), vertices.end());
            if (vertices[0] == vertices[1] || vertices[1] == vertices[2] || !face_sets.insert(vertices).second)
                return false;
        }

        for (int v_idx = 0; v_idx < static_cast<int>(mVertices.size()); ++v_idx)
        {
            const auto &v = mVertices[v_idx];
            if (!v.inUse || v.erased)
                continue;
            if (v.id != v_idx)
                return false;
            if (v.he != invalid_index)
            {
                if (!validHalfEdgeIndex(v.he) || mHalfEdges[v.he].erased || mHalfEdges[v.he].from != v_idx)
                    return false;
            }
        }

        return true;
    }

    template <class Property>
    int Mesh<Property>::addFace(const std::vector<int> &vertIds)
    {

        // 1.  Create the new Face slot and remember its index

        int fIdx = addFace(); // uses free-list aware helper
        FaceT &f = mFaces[fIdx];
        const int n = static_cast<int>(vertIds.size());
        if (n != 3)
            throw std::runtime_error("addFace: exactly 3 vertices required");

        f.id = fIdx;      // Optionally set a unique ID
        f.erased = false; // Not erased

        // 2.  Walk around the input polygon and create half-edges

        int first = invalid_index, prev = invalid_index;
        for (size_t i = 0; i < vertIds.size(); i++)
        {
            int from = vertIds[i];
            int to = vertIds[(i + 1) % vertIds.size()];

            int heIdx = addHalfEdge(from, to); // pairs auto-linked
            if (first == invalid_index)
                first = heIdx;

            if (prev != invalid_index)
            {
                mHalfEdges[prev].next = heIdx;
                mHalfEdges[heIdx].prev = prev;
            }
            mHalfEdges[heIdx].face = fIdx; // the face we’re building
            prev = heIdx;
        }
        /* close ring */
        mHalfEdges[prev].next = first;
        mHalfEdges[first].prev = prev;
        mFaces[fIdx].he = first;

        // final bookkeeping on the face
        f.he = first;
        f.inUse = true;
        // If you store 'nsides' etc. compute it here.
        f.erased = false; // Not erased
        return fIdx;      // return the index of the new face
    }

    // Flip an interior edge shared by two triangles.
    // he_idx must reference one of the half-edges of the edge to flip.
    template <class Property>
    void Mesh<Property>::flip_edge(int he_idx)
    {
        if (!validHalfEdgeIndex(he_idx))
            throw std::runtime_error("flip_edge: invalid half-edge index");

        std::string reason;
        if (!check_if_edge_flippable(he_idx, reason))
            throw std::runtime_error("flip_edge: edge is not flippable because " + reason);
        flip_edge_prepared(he_idx);
    }

    template <class Property>
    void Mesh<Property>::flip_edge_prepared(int he_idx)
    {
        HalfEdgeT &he = mHalfEdges[he_idx];
        int pair_idx = he.pair;
        HalfEdgeT &hep = mHalfEdges[pair_idx];

        // Gather the local half-edge cycle around the two triangles
        int he1 = he.next;   // a->b -> b->c
        int hep1 = hep.next; // b->a -> a->d
        if (he1 == invalid_index || hep1 == invalid_index)
            throw std::runtime_error("flip_edge: incomplete half-edge cycle");

        int he2 = mHalfEdges[he1].next;   // b->c -> c->a
        int hep2 = mHalfEdges[hep1].next; // a->d -> d->b
        if (he2 == invalid_index || hep2 == invalid_index)
            throw std::runtime_error("flip_edge: incomplete half-edge cycle");

        // Ensure both faces are triangles
        if (mHalfEdges[he2].next != he_idx || mHalfEdges[hep2].next != pair_idx)
            throw std::runtime_error("flip_edge: non-triangular configuration");

        int f0 = he.face;
        int f1 = hep.face;

        int a = he.from;
        int b = he.to;
        int c = mHalfEdges[he1].to;  // opposite vertex in first face
        int d = mHalfEdges[hep1].to; // opposite vertex in second face

        // Update edge map: remove old directed entries
        mEdge2HE.erase(edgeKey(a, b));
        mEdge2HE.erase(edgeKey(b, a));

        // Reassign the flipped edge endpoints
        he.from = c;
        he.to = d;
        hep.from = d;
        hep.to = c;

        // Register new directed edges
        mEdge2HE[edgeKey(c, d)] = he_idx;
        mEdge2HE[edgeKey(d, c)] = pair_idx;

        int he_bc = he1;  // b -> c
        int he_ca = he2;  // c -> a
        int he_ad = hep1; // a -> d
        int he_db = hep2; // d -> b

        // Reassign faces to the reused half-edges
        mHalfEdges[he_bc].face = f0;
        mHalfEdges[he_db].face = f0;
        mHalfEdges[he_ca].face = f1;
        mHalfEdges[he_ad].face = f1;

        // Wire the first face (c -> d -> b)
        he.next = he_db;
        he.prev = he_bc;
        mHalfEdges[he_db].next = he_bc;
        mHalfEdges[he_db].prev = he_idx;
        mHalfEdges[he_bc].next = he_idx;
        mHalfEdges[he_bc].prev = he_db;
        mFaces[f0].he = he_idx;

        // Wire the second face (d -> c -> a)
        hep.next = he_ca;
        hep.prev = he_ad;
        mHalfEdges[he_ca].next = he_ad;
        mHalfEdges[he_ca].prev = pair_idx;
        mHalfEdges[he_ad].next = pair_idx;
        mHalfEdges[he_ad].prev = he_ca;
        mFaces[f1].he = pair_idx;

        // Refresh vertex→half-edge pointers if they pointed at the flipped edge
        auto refresh_vertex_he = [&](int v_idx, int new_he)
        {
            auto &v = mVertices[v_idx];
            if (v.he == he_idx || v.he == pair_idx || v.he == invalid_index)
                v.he = new_he;
        };

        refresh_vertex_he(a, he_ad); // vertex a keeps an outgoing half-edge
        refresh_vertex_he(b, he_bc); // vertex b keeps an outgoing half-edge
        refresh_vertex_he(c, he_idx);
        refresh_vertex_he(d, pair_idx);

        ++_topology_revision;
    }

    // Iteratively flip edges until all internal edges satisfy the local Delaunay (equiangular) condition.
    template <class Property>
    int Mesh<Property>::equiangulate(std::function<bool(int)> flip_edge_fn,
                                     std::function<bool(int)> can_flip_fn, int max_passes)
    {
        if (max_passes <= 0)
            throw std::invalid_argument("equiangulate: max_passes must be positive");
        _equiangulation_report = {};
        update_boundary_flags();

        auto cot_opposite = [&](int he_idx, double &cot_out) -> bool
        {
            const HalfEdgeT &he = mHalfEdges[he_idx];
            if (!validHalfEdgeIndex(he.next) || !validVertexIndex(mHalfEdges[he.next].to))
                return false;
            const Vec3 &v0 = mVertices[mHalfEdges[he.next].to].r; // opposite vertex position
            const Vec3 &v1 = mVertices[he.from].r;
            const Vec3 &v2 = mVertices[he.to].r;
            Vec3 e1 = v1 - v0;
            Vec3 e2 = v2 - v0;
            const double scale = std::max(TopologyGeometry::max_component(e1), TopologyGeometry::max_component(e2));
            if (!std::isfinite(scale) || scale <= 0.0) return false;
            e1 = e1 / scale;
            e2 = e2 / scale;
            double denom = (e1.cross(e2)).len();
            if (!std::isfinite(denom) || denom <= 0.0)
                return false; // degenerate; skip
            cot_out = e1.dot(e2) / denom;
            return true;
        };

        bool flipped = true;
        int flip_count = 0;
        while (flipped && _equiangulation_report.passes < max_passes)
        {
            ++_equiangulation_report.passes;
            flipped = false;
            int n_he = static_cast<int>(mHalfEdges.size());
            for (int he_idx = 0; he_idx < n_he; ++he_idx)
            {
                if (!validHalfEdgeIndex(he_idx))
                    continue;
                HalfEdgeT &he = mHalfEdges[he_idx];
                if (he.erased || he.pair == invalid_index)
                    continue; // boundary or erased
                int pair_idx = he.pair;
                if (!validHalfEdgeIndex(pair_idx) || he_idx > pair_idx ||
                    !validVertexIndex(he.from) || !validVertexIndex(he.to))
                    continue; // process each valid undirected edge once per pass

                // Skip edges with both endpoints on the boundary
                if (mVertices[he.from].boundary && mVertices[he.to].boundary)
                    continue;

                HalfEdgeT &hep = mHalfEdges[pair_idx];
                if (!validFaceIndex(he.face) || !validFaceIndex(hep.face))
                    continue; // skip boundary/non-face edges

                if (can_flip_fn && !can_flip_fn(he_idx)) continue;

                double cotA = 0.0, cotB = 0.0;
                if (!cot_opposite(he_idx, cotA) || !cot_opposite(pair_idx, cotB))
                    continue; // degenerate triangles; skip

                // Delaunay condition: cot(alpha) + cot(beta) < 0 implies alpha + beta > pi
                // A roundoff-sized violation must not cause flip oscillation.
                const double angle_tol = TopologyGeometry::tolerance * std::max({1.0, std::abs(cotA), std::abs(cotB)});
                if (cotA + cotB < -angle_tol)
                {
                    if (!check_if_edge_flippable(he_idx))
                    {
                        ++_equiangulation_report.rejected;
                        continue;
                    }
                    const auto revision = topology_revision();
                    if (flip_edge_fn)
                    {
                        if (!flip_edge_fn(he_idx))
                        {
                            ++_equiangulation_report.rejected;
                            continue;
                        }
                    }
                    else
                        flip_edge_prepared(he_idx);
                    if (topology_revision() == revision)
                        throw std::logic_error("equiangulate: callback reported success without a topology change");
                    flipped = true;
                    ++flip_count;
                    _equiangulation_report.flips = flip_count;
                }
            }
        }
        _equiangulation_report.converged = !flipped;
        return flip_count;
    }

    // Split a triangular face into three triangles by inserting the centroid.
    // Returns the index of the new centroid vertex.
    template <class Property>
    int Mesh<Property>::split_face_centroid(int f_idx)
    {
        if (!validFaceIndex(f_idx))
            throw std::runtime_error("split_face_centroid: invalid face index");

        int he0_idx = mFaces[f_idx].he;
        int he1_idx = mHalfEdges[he0_idx].next;
        int he2_idx = mHalfEdges[he1_idx].next;
        if (mHalfEdges[he2_idx].next != he0_idx)
            throw std::runtime_error("split_face_centroid: face is not triangular");

        // Copy properties and endpoint indices before we add new half-edges
        const int v0 = mHalfEdges[he0_idx].from;
        const int v1 = mHalfEdges[he0_idx].to;
        const int v2 = mHalfEdges[he1_idx].to;
        auto he0_prop = mHalfEdges[he0_idx]._property;
        auto he1_prop = mHalfEdges[he1_idx]._property;
        auto he2_prop = mHalfEdges[he2_idx]._property;

        const Vec3 centroid = face_centroid(f_idx);
        const Vec3 &a = mVertices[v0].r, &b = mVertices[v1].r, &c = mVertices[v2].r;
        if (!TopologyGeometry::valid_subdivision({a, b, c}, {{a, b, centroid}, {b, c, centroid}, {c, a, centroid}}))
            return invalid_index;
        int v_new = addVertex(centroid);

        // Cache face property to propagate
        auto face_prop = mFaces[f_idx]._property;

        // New half-edges around centroid (pairs set explicitly below)
        int h_v1_c = addHalfEdge(v1, v_new, he0_prop); // b -> c*
        int h_c_v1 = addHalfEdge(v_new, v1, he1_prop); // c* -> b

        int h_v2_c = addHalfEdge(v2, v_new, he1_prop); // c -> c*
        int h_c_v2 = addHalfEdge(v_new, v2, he2_prop); // c* -> c

        int h_v0_c = addHalfEdge(v0, v_new, he2_prop); // a -> c*
        int h_c_v0 = addHalfEdge(v_new, v0, he0_prop); // c* -> a

        // Create two new faces; reuse original face slot for the first
        int f1_idx = addFace(face_prop);
        int f2_idx = addFace(face_prop);
        mFaces[f1_idx].id = f1_idx;
        mFaces[f2_idx].id = f2_idx;
        mFaces[f1_idx].erased = false;
        mFaces[f2_idx].erased = false;

        // Reassign outer half-edges to the appropriate faces
        mHalfEdges[he0_idx].face = f_idx;
        mHalfEdges[he1_idx].face = f1_idx;
        mHalfEdges[he2_idx].face = f2_idx;

        // Face 0: v0 -> v1 -> c
        mHalfEdges[he0_idx].next = h_v1_c;
        mHalfEdges[he0_idx].prev = h_c_v0;
        mHalfEdges[h_v1_c].face = f_idx;
        mHalfEdges[h_v1_c].next = h_c_v0;
        mHalfEdges[h_v1_c].prev = he0_idx;
        mHalfEdges[h_c_v0].face = f_idx;
        mHalfEdges[h_c_v0].next = he0_idx;
        mHalfEdges[h_c_v0].prev = h_v1_c;
        mFaces[f_idx].he = he0_idx;
        mFaces[f_idx]._property = face_prop;

        // Face 1: v1 -> v2 -> c
        mHalfEdges[he1_idx].next = h_v2_c;
        mHalfEdges[he1_idx].prev = h_c_v1;
        mHalfEdges[h_v2_c].face = f1_idx;
        mHalfEdges[h_v2_c].next = h_c_v1;
        mHalfEdges[h_v2_c].prev = he1_idx;
        mHalfEdges[h_c_v1].face = f1_idx;
        mHalfEdges[h_c_v1].next = he1_idx;
        mHalfEdges[h_c_v1].prev = h_v2_c;
        mFaces[f1_idx].he = he1_idx;
        mFaces[f1_idx]._property = face_prop;

        // Face 2: v2 -> v0 -> c
        mHalfEdges[he2_idx].next = h_v0_c;
        mHalfEdges[he2_idx].prev = h_c_v2;
        mHalfEdges[h_v0_c].face = f2_idx;
        mHalfEdges[h_v0_c].next = h_c_v2;
        mHalfEdges[h_v0_c].prev = he2_idx;
        mHalfEdges[h_c_v2].face = f2_idx;
        mHalfEdges[h_c_v2].next = he2_idx;
        mHalfEdges[h_c_v2].prev = h_v0_c;
        mFaces[f2_idx].he = he2_idx;
        mFaces[f2_idx]._property = face_prop;

        // Ensure pairs for the new centroid edges
        mHalfEdges[h_v1_c].pair = h_c_v1;
        mHalfEdges[h_c_v1].pair = h_v1_c;
        mHalfEdges[h_v2_c].pair = h_c_v2;
        mHalfEdges[h_c_v2].pair = h_v2_c;
        mHalfEdges[h_v0_c].pair = h_c_v0;
        mHalfEdges[h_c_v0].pair = h_v0_c;

        // Set convenient outgoing half-edges
        mVertices[v_new].he = h_c_v0;
        mVertices[v0].he = h_v0_c;
        mVertices[v1].he = h_v1_c;
        mVertices[v2].he = h_v2_c;

        return v_new;
    }

    // In order to avoid circular dependencies, we need to ensure that the VertexHandle class is defined after the
    // Mesh and VertexT classes are fully defined. Therefore, we include the handle implementations here.

#include "vertex_handle_imp.hpp"
#include "half_edge_handle_imp.hpp"
#include "face_handle_imp.hpp"

} // namespace AS
