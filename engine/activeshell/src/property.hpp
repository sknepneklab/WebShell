#pragma once

#include <map>
#include <string>
#include <array>

#include "vec.hpp"            //  AS::Vec
#include "base_property.hpp"  //  AS::BaseProperty

namespace AS
{

using std::map;
using std::string;
using std::array;
using Vec3 = AS::Vec<3>;

// How many scalar/vector slots you hard-wire into VertexProperty
constexpr int kMaxScalarSlots = 3;  // phi, psi, rho
constexpr int kMaxVectorSlots = 4;  // vel + three user vector slots (U,V,W)

/**
 * @brief  Rich per-element property bundle compatible with AS::Mesh.
 *
 * Pass this type as the template parameter to `AS::Mesh<Property>`.
 * Only the relevant nested sub-property is stored in each mesh
 * element (vertex / half-edge / face).
 */
struct Property : public BaseProperty
{
    /*------------------------------------------------------------
     * Per-Half-Edge data
     *-----------------------------------------------------------*/
    struct HEProperty : public BaseProperty::HEProperty
    {
        double                l0             { 0.0 };   // native length
        int                   he_type_id     { -1 };    // half-edge type (e.g. 0, 1, 2, …)
        string                he_type_name   {""};
        map<string, Vec3>     force_type;              // forces by tag

        HEProperty() = default;
        HEProperty(const HEProperty&) = default;
        HEProperty(HEProperty&&) = default;
        HEProperty& operator=(const HEProperty&) = default;
        HEProperty& operator=(HEProperty&&) = default;
    };

    /*------------------------------------------------------------
     * Per-Vertex data
     *-----------------------------------------------------------*/
    struct VertexProperty : public BaseProperty::VertexProperty
    {
        double                mass           { 1.0 };     // scalar mass
        int                   vert_type_id   { -1 };      // vertex type (e.g. 0, 1, 2, …)
        string                vert_type_name { "" };      // name of the vertex type
        Vec3                  vel;                        // velocity
        Vec3                  force;                      // accumulated force
        Vec3                  viscous_force {0.0, 0.0, 0.0}; // internal viscous force
        string                constraint;                 // "x", "y", "radial", …
        //map<string, Vec3>     f_type;                   // forces by tag
        double                phi          { 0.0 };       // scalar field 1
        double                psi          { 0.0 };       // scalar field 2
        double                rho          { 0.0 };       // scalar field 3
        array<double, kMaxScalarSlots>  chem_rhs{};       // chemistry RHS values
        array<double, kMaxScalarSlots>  chems_N{};       // numbers (i.e. effective "masses" for chemistry)
        Vec3                  U;                         // user vector field slot 0
        Vec3                  V;                         // user vector field slot 1
        Vec3                  W;                         // user vector field slot 2

        VertexProperty() = default;
        VertexProperty(const VertexProperty&) = default;
        VertexProperty(VertexProperty&&) = default;
        VertexProperty& operator=(const VertexProperty&) = default;
        VertexProperty& operator=(VertexProperty&&) = default;
    };

    /*------------------------------------------------------------
     * Per-Edge data   (optional — not used by Mesh yet)
     *-----------------------------------------------------------*/
    struct EdgeProperty : public BaseProperty::EdgeProperty
    {
        double l0 { 0.0 };     // native length
    };

    /*------------------------------------------------------------
     * Per-Face data
     *-----------------------------------------------------------*/
    struct FaceProperty : public BaseProperty::FaceProperty
    {
        int face_type_id       { -1 };
        string face_type_name  { "" }; // name of the face type
        Mat2x2 G;              // 2x2 reference metric tensor
        Mat2x2 Ginv;           // inverse of G
        double A0 { 0.0 };     // reference area
        Mat2x2 stress;         // 2x2 stress tensor
        double Y { 0.0 };      // Young's modulus
        double nu { 0.5 };     // Poisson's ratio
        Mat2x2 saved_strain; // stored strain tensor from previous step

        FaceProperty() = default;
        FaceProperty(const FaceProperty&) = default;
        FaceProperty(FaceProperty&&) = default;
        FaceProperty& operator=(const FaceProperty&) = default;
        FaceProperty& operator=(FaceProperty&&) = default;
    };
};

} // namespace AS
