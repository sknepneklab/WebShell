#pragma once

#include <cstddef>

#include "vec.hpp"
#include "mat.hpp"

namespace AS
{

using Vec2 = AS::Vec<2>;
using Vec3 = AS::Vec<3>;
using Mat3x3 = AS::Mat<3, 3>;
using Mat2x2 = AS::Mat<2, 2>;
using Mat2x3 = AS::Mat<2, 3>;
using Mat3x2 = AS::Mat<3, 2>;

inline constexpr int invalid_index = -1; 

/**
 * @brief Simple POD for a vertex in an index-based half-edge mesh.
 *
 * @tparam Property A user type storing per-vertex data (e.g. position).
 */
template <class Property>
struct Vertex
{
    bool inUse = false;
    int  nextFree = invalid_index; // Next free slot in the freelist

    int id = invalid_index;  // Unique ID for this vertex
    
    Vec3 r = {0.0, 0.0, 0.0};  //  Vertex position in 3D space
    
    bool erased = true;
    int he = invalid_index;  // Index of one half-edge emanating from this vertex

    bool fixed = false;      // is this vertex fixed in space?
    bool boundary = false;   // is this vertex on the mesh boundary?

    Vec3 n = {0.0, 0.0, 0.0};        // normal at vertex (one of two below depending on system setting)
    Vec3 n_bary = {0.0, 0.0, 0.0};     // normal at vertex (averaged from faces using barycentric dual area)
    Vec3 n_mixed = {0.0, 0.0, 0.0};     // normal at vertex (averaged from faces using mixed voronoi dual area)
    double voro_area { 0.0 };     // voronoi dual area around vertex
    double bary_area { 0.0 };     // barycentric dual area
    Vec3 gradA = {0.0, 0.0, 0.0}; // gradient of the total area at vertex
    Vec3 gradV = {0.0, 0.0, 0.0}; // gradient of the total volume at vertex
    double H = 0.0;                   // mean curvature at vertex - either GK or Brakke method depending on system setting
    double H_brakke = 0.0;               // mean curvature at vertex - Brakke method grad(A) dot grad(V) / |grad(V)|^2
    double H_GK = 0.0;                   // mean curvature at vertex - Gompper-Kroll method 0.5 * LaplaceR dot normal
    double K = 0.0;               // gaussian curvature at vertex


    // Custom per-vertex data
    using Prop      = typename Property::VertexProperty;
    Prop  _property;                 // ← only vertex data lives here

    Prop& property() { return _property; } // Accessor for property
    const Prop& property() const { return _property; } // Const accessor

};

/**
 * @brief Simple POD for a half-edge in an index-based half-edge mesh.
 *
 * @tparam Property A user type storing per-edge data.
 */
template <class Property>
struct HalfEdge
{
    bool inUse = false;
    int  nextFree = invalid_index; // Next free slot in the freelist

    int id = invalid_index;  // Unique ID for this half-edge

    bool erased = true;
    
    // Indices describing half-edge connectivity
    int from = invalid_index;   // the vertex this half-edge points from
    int to = invalid_index;     // the vertex this half-edge points to
    int pair = invalid_index;   // the opposite half-edge (reverse direction)
    int next = invalid_index;   // the next half-edge around the same face
    int prev = invalid_index;   // the previous half-edge around the same face
    int face = invalid_index;   // the face this half-edge borders

    double laplace_weight { 0.0 }; // cotangent Laplace-Beltrami weight

    // Custom per-edge data
    using Prop      = typename Property::HEProperty;
    Prop  _property;                 // ← only HE data

    Prop& property() { return _property; } // Accessor for property
    const Prop& property() const { return _property; } // Const accessor
};

/**
 * @brief Simple POD for a face in an index-based half-edge mesh.
 *
 * @tparam Property A user type storing per-face data (e.g. color, material).
 */
template <class Property>
struct Face
{
    bool inUse = false;
    int  nextFree = invalid_index; // Next free slot in the freelist

    int id = invalid_index;        // Unique ID for this face
    bool erased = false;

    // One half-edge bounding this face
    int he = invalid_index;
    
    Vec3 n;                             // normal vector
    double area            { 0.0 };    // area of the face
    Mat2x2 g;                     // metric tensor

    // Custom per-face data
    using Prop      = typename Property::FaceProperty;
    Prop  _property;                 // ← only face data

    Prop& property() { return _property; } // Accessor for property
    const Prop& property() const { return _property; } // Const accessor
};

} // namespace AS
