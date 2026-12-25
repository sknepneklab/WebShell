// In order to avoid circular dependencies, we need to ensure that the VertexHandle class is defined after the 
// Mesh and VertexT classes are fully defined. Therefore, we will define the VertexHandle class in a separate file
// and include it here. This file will contain the implementation of the HalfEdgeHandle class methods.
// Implementation of HalfEdgeHandle

// Constructor
template <class Property>
HalfEdgeHandle<Property>::HalfEdgeHandle(MeshT* mesh, int idx)
    : mesh(mesh), idx(idx), revision(mesh ? mesh->topology_revision() : 0)
{
    // Null/negative handles are invalid navigation results, not fatal errors.
    // Optional: check index range if you like
}

// Validity check
template <class Property>
bool HalfEdgeHandle<Property>::valid() const 
{
    return mesh && revision == mesh->topology_revision() && idx >= 0 && static_cast<size_t>(idx) < mesh->mHalfEdges.size() &&
           mesh->mHalfEdges[idx].inUse && !mesh->mHalfEdges[idx].erased;
}

// Access underlying half-edge data
template <class Property>
typename HalfEdgeHandle<Property>::HalfEdgeT& HalfEdgeHandle<Property>::he() 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return mesh->mHalfEdges[idx];
}

template <class Property>
const typename HalfEdgeHandle<Property>::HalfEdgeT& HalfEdgeHandle<Property>::he() const 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return mesh->mHalfEdges[idx];
}

// Navigation
template <class Property>
typename HalfEdgeHandle<Property>::VertexHandleT HalfEdgeHandle<Property>::to()  
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int vIdx = he().to;
    return VertexHandleT(mesh, vIdx);
}
template <class Property>
typename HalfEdgeHandle<Property>::VertexHandleT HalfEdgeHandle<Property>::to() const 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int vIdx = he().to;
    return VertexHandleT(mesh, vIdx);
}

template <class Property>
typename HalfEdgeHandle<Property>::VertexHandleT HalfEdgeHandle<Property>::from() 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int vIdx = he().from;
    return VertexHandleT(mesh, vIdx);
}
template <class Property>
typename HalfEdgeHandle<Property>::VertexHandleT HalfEdgeHandle<Property>::from() const 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int vIdx = he().from;
    return VertexHandleT(mesh, vIdx);
}

template <class Property>
typename HalfEdgeHandle<Property>::HalfEdgeHandleT HalfEdgeHandle<Property>::pair() 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int heIdx = he().pair;
    return HalfEdgeHandleT(mesh, heIdx);
}
template <class Property>
typename HalfEdgeHandle<Property>::HalfEdgeHandleT HalfEdgeHandle<Property>::pair() const 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int heIdx = he().pair;
    return HalfEdgeHandleT(mesh, heIdx);
}

template <class Property>
typename HalfEdgeHandle<Property>::HalfEdgeHandleT HalfEdgeHandle<Property>::next() 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int heIdx = he().next;
    return HalfEdgeHandleT(mesh, heIdx);
}
template <class Property>
typename HalfEdgeHandle<Property>::HalfEdgeHandleT HalfEdgeHandle<Property>::next() const 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int heIdx = he().next;
    return HalfEdgeHandleT(mesh, heIdx);
}

template <class Property>
typename HalfEdgeHandle<Property>::HalfEdgeHandleT HalfEdgeHandle<Property>::prev() 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int heIdx = he().prev;
    return HalfEdgeHandleT(mesh, heIdx);
}
template <class Property>
typename HalfEdgeHandle<Property>::HalfEdgeHandleT HalfEdgeHandle<Property>::prev() const 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int heIdx = he().prev;
    return HalfEdgeHandleT(mesh, heIdx);
}

template <class Property>
typename HalfEdgeHandle<Property>::FaceHandleT HalfEdgeHandle<Property>::face() const 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int fIdx = he().face;
    return FaceHandleT(mesh, fIdx);
}

template <class Property>
double HalfEdgeHandle<Property>::laplace_weight() const 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return he().laplace_weight;
}

// Property access
template <class Property>
typename HalfEdgeHandle<Property>::HEProperty& HalfEdgeHandle<Property>::property() 
{
    return he()._property;
}
template <class Property>
const typename HalfEdgeHandle<Property>::HEProperty& HalfEdgeHandle<Property>::property() const 
{
    return he()._property;
}
