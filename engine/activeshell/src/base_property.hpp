// ────────────────────────────────────────────────────────────────
//  base_property.hpp     (compatible with AS::Mesh<Property>)
// ────────────────────────────────────────────────────────────────
#pragma once                                 // modern include-guard

namespace AS
{

/**
 * @brief  Default “kitchen-sink” property set.
 *
 * You pass the whole struct as the template argument to
 * `AS::Mesh<Property>`.  Each element (vertex / half-edge / face)
 * stores **its dedicated sub-property**:
 *
 *   - Vertex   →  VertexProperty
 *   - HalfEdge →  HEProperty
 *   - Face     →  FaceProperty
 *
 * If you do not need all four sub-blocks you can trim this file or
 * provide your own Property type with the same nested names.
 */
struct BaseProperty
{
    /*------------------------------------------------------------
     * Per–Half-Edge data
     *-----------------------------------------------------------*/
    struct HEProperty
    {
        int he_type { -1 };
    };

    /*------------------------------------------------------------
     * Per-Vertex data
     *-----------------------------------------------------------*/
    struct VertexProperty
    {
        int vert_type { -1 };

        VertexProperty() = default;
        VertexProperty(const VertexProperty&) = default;
        VertexProperty& operator=(const VertexProperty&) = default;
    };

    /*------------------------------------------------------------
     * Per-Edge data   (optional -- Mesh<> doesn’t use it yet,
     *                  but you can keep it for your own tables)
     *-----------------------------------------------------------*/
    struct EdgeProperty
    {
        int edge_type { -1 };
    };

    /*------------------------------------------------------------
     * Per-Face data
     *-----------------------------------------------------------*/
    struct FaceProperty
    {
        int face_type { -1 };

        FaceProperty() = default;
        FaceProperty(const FaceProperty&) = default;
        FaceProperty& operator=(const FaceProperty&) = default;
    };
};

} // namespace AS
