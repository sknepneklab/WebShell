// In order to avoid circular dependencies, we need to ensure that the VertexHandle class is defined after the
// Mesh and VertexT classes are fully defined. Therefore, we will define the VertexHandle class in a separate file
// and include it here. This file will contain the implementation of the FaceHandle class methods.

// Implementation of FaceHandle
template <class Property>
FaceHandle<Property>::FaceT& FaceHandle<Property>::f()
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return mesh->mFaces[idx];
}

template <class Property>
const typename FaceHandle<Property>::FaceT& FaceHandle<Property>::f() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return mesh->mFaces[idx];
}

template <class Property>
FaceHandle<Property>::FaceHandle(MeshT* mesh, int idx)
    : mesh(mesh), idx(idx), revision(mesh ? mesh->topology_revision() : 0)
{
    // Null/negative handles are invalid navigation results, not fatal errors.
    // Optional: check index range if you like  
}

template <class Property>
bool FaceHandle<Property>::valid() const
{
    return mesh && revision == mesh->topology_revision() && idx >= 0 && static_cast<size_t>(idx) < mesh->mFaces.size() &&
           mesh->mFaces[idx].inUse && !mesh->mFaces[idx].erased;
}

template <class Property>
int FaceHandle<Property>::index() const
{
    return idx;
}

template <class Property>
int FaceHandle<Property>::idx_py() const
{
    return idx;     
}

template <class Property>
double FaceHandle<Property>::area() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return f().area; // Access the area directly from the face

}

template <class Property>
const Vec3& FaceHandle<Property>::n() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return f().n; // Access the normal directly from the face
}

template <class Property>
typename FaceHandle<Property>::FProperty& FaceHandle<Property>::property()
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return f()._property; // Access the face property   
}
template <class Property>
const typename FaceHandle<Property>::FProperty& FaceHandle<Property>::property() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return f()._property; // Access the face property   
}

    
template <class Property>
typename FaceHandle<Property>::HalfEdgeHandleT FaceHandle<Property>::he()
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int heIdx = f().he;
    return HalfEdgeHandleT(mesh, heIdx); // Return the half-edge handle 
}
template <class Property>
typename FaceHandle<Property>::HalfEdgeHandleT FaceHandle<Property>::he() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int heIdx = f().he;
    return HalfEdgeHandleT(mesh, heIdx); // Return the half-edge handle
}

template<class Property>
std::vector<typename FaceHandle<Property>::HalfEdgeHandleT>
FaceHandle<Property>::ring() 
{
    std::vector<HalfEdgeHandleT> out;
    auto h = he();
    if (!h.valid()) return out;
    auto start = h;
    do {
        out.push_back(h);
        h = h.next();
    } while (h.valid() && h.index() != start.index());
    return out;
}

template<class Property>
std::vector<typename FaceHandle<Property>::HalfEdgeHandleT>
FaceHandle<Property>::ring() const 
{
    std::vector<HalfEdgeHandleT> out;
    auto h = he();
    if (!h.valid()) return out;
    auto start = h;
    do {
        out.push_back(h);
        h = h.next();
    } while (h.valid() && h.index() != start.index());
    return out;
}

template<class Property>
typename FaceHandle<Property>::FaceT* FaceHandle<Property>::operator->() 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    // The mesh pointer and index are available
    // Return pointer to the underlying face struct
    return &mesh->mFaces[idx];
}

template<class Property>
const typename FaceHandle<Property>::FaceT* FaceHandle<Property>::operator->() const 
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return &mesh->mFaces[idx];
}
