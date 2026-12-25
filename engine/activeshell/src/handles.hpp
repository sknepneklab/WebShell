#pragma once

#include <cassert>
#include <cstddef>
#include <stdexcept>
#include "mesh_structs.hpp"   // forward-declare Mesh here if you want minimal deps

namespace AS 
{



// Forward declaration
template <class Property> class Mesh;
template <class Property> class VertexHandle;
template <class Property> class HalfEdgeHandle;
template <class Property> class FaceHandle;



// Single VertexHandle type for both C++ and Python
template <class Property>
class VertexHandle
{
public:
    using MeshT = Mesh<Property>;
    using VertexT = Vertex<Property>;
    using VProperty = typename Property::VertexProperty;
    using HalfEdgeHandleT = HalfEdgeHandle<Property>;
    using VertexHandleT = VertexHandle<Property>;

    // Default => invalid
    VertexHandle() : mesh{nullptr}, idx{invalid_index} {}

    // Construct with a mesh pointer + index
    VertexHandle(MeshT* mesh, int idx);

    // Validity checks
    bool valid() const;
    bool isValid() const { return valid(); } // Alias for C++ style

    // Access index for Python
    int idx_py() const { return idx; }
    int index()  const { return idx; }

    // Ergonomic access to underlying data (DEFER DEFINITION)
    int& id();
    const int& id() const;

    VProperty& property();
    const VProperty& property() const;

    Vec3& r();
    const Vec3& r() const;

    bool& erased();
    const bool& erased() const;

    const Vec3& n_bary() const;
    const Vec3& n_mixed() const;
    double voro_area() const;
    double bary_area() const;
    const Vec3& gradA() const;
    const Vec3& gradV() const;
    double H_brakke() const;
    double H_GK() const;
    double K() const;
    int valence() const;
    bool fixed() const { return v().fixed; }
    bool boundary() const { return v().boundary; }
    void set_fixed(bool val) { v().fixed = val; }

    // Navigation: get outgoing halfedge handle
    HalfEdgeHandleT he();
    HalfEdgeHandleT he() const;


    std::vector<HalfEdgeHandleT> ring();
    std::vector<HalfEdgeHandleT> ring() const;
    
    std::vector<VertexHandleT> neighbor_vertices();
    std::vector<VertexHandleT> neighbor_vertices() const;


    // Operator for C++ (optional)
    VertexT* operator->();
    const VertexT* operator->() const;

    // Comparison
    bool operator==(const VertexHandle& other) const { return mesh == other.mesh && idx == other.idx && revision == other.revision; }
    bool operator!=(const VertexHandle& other) const { return !(*this == other); }

private:
    // Helper to get reference to vertex (DEFER DEFINITION)
    VertexT& v();
    const VertexT& v() const;

    MeshT* mesh;
    int idx;
    std::size_t revision = 0;
};


template <class Property>
class HalfEdgeHandle 
{
public:
    using MeshT = Mesh<Property>;
    using HalfEdgeT = typename MeshT::HalfEdgeT;
    using HEProperty = typename Property::HEProperty;

    // Handles for navigation
    using VertexHandleT = VertexHandle<Property>;
    using FaceHandleT = FaceHandle<Property>;
    using HalfEdgeHandleT = HalfEdgeHandle<Property>;

    // Default constructor: invalid handle
    HalfEdgeHandle() : mesh{nullptr}, idx{invalid_index} {}
    HalfEdgeHandle(MeshT* mesh, int idx);

    // Validity check
    bool valid() const;

    // Index for Python/C++
    int idx_py() const { return idx; }
    int index() const { return idx; }

    // Navigation (deferred definitions!)
    VertexHandleT to();
    VertexHandleT to() const;
    VertexHandleT from();
    VertexHandleT from() const;

    HalfEdgeHandleT pair();
    HalfEdgeHandleT pair() const;
    HalfEdgeHandleT next();
    HalfEdgeHandleT next() const;
    HalfEdgeHandleT prev();
    HalfEdgeHandleT prev() const;

    FaceHandleT face() const;

    double laplace_weight() const;

    // Property access (deferred)
    HEProperty& property();
    const HEProperty& property() const;


    // Comparison
    bool operator==(const HalfEdgeHandle& other) const { return mesh == other.mesh && idx == other.idx && revision == other.revision; }
    bool operator!=(const HalfEdgeHandle& other) const { return !(*this == other); }

private:
    // Access to underlying data (optional, for C++ ergonomics)
    HalfEdgeT& he();
    const HalfEdgeT& he() const;
    MeshT* mesh;
    int idx;
    std::size_t revision = 0;
};


// FaceHandle class for handling faces in a mesh

template<class Property>
class FaceHandle
{
public:
    using MeshT     = Mesh<Property>;
    using FaceT     = Face<Property>;
    using FProperty = typename Property::FaceProperty;
    using HalfEdgeHandleT = HalfEdgeHandle<Property>;

    FaceHandle() : mesh{nullptr}, idx{-1} {}
    FaceHandle(MeshT* mesh, int idx);

    bool valid() const;
    int index()  const;
    int idx_py() const;

    
    double area() const;
    
    const Vec3& n() const;

    FProperty& property();
    const FProperty& property() const;

    HalfEdgeHandleT he();
    HalfEdgeHandleT he() const;

    std::vector<HalfEdgeHandleT> ring(); 
    std::vector<HalfEdgeHandleT> ring() const;


    FaceT* operator->();
    const FaceT* operator->() const;

private:
    FaceT& f();             // DEFER DEFINITION!
    const FaceT& f() const; // DEFER DEFINITION!

    MeshT* mesh;
    int idx;
    std::size_t revision = 0;
};


} // namespace AS
