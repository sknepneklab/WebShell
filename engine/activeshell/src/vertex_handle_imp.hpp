// In order to avoid circular dependencies, we need to ensure that the VertexHandle class is defined after the 
// Mesh and VertexT classes are fully defined. Therefore, we will define the VertexHandle class in a separate file
// and include it here. This file will contain the implementation of the VertexHandle class methods.

// Definitions that require Mesh, VertexT, etc. to be fully defined

template <class Property>
VertexHandle<Property>::VertexHandle(MeshT* mesh, int idx)
    : mesh(mesh), idx(idx), revision(mesh ? mesh->topology_revision() : 0)
{
    // Null/negative handles are invalid navigation results, not fatal errors.
    // You can check index range if you want, or just rely on valid()
}

template <class Property>
bool VertexHandle<Property>::valid() const
{
    return mesh && revision == mesh->topology_revision() && idx >= 0 && static_cast<size_t>(idx) < mesh->mVertices.size() &&
           mesh->mVertices[idx].inUse && !mesh->mVertices[idx].erased;
}

// Ergonomic property access
template <class Property>
typename VertexHandle<Property>::VertexT& VertexHandle<Property>::v()
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return mesh->mVertices[idx];
}
template <class Property>
const typename VertexHandle<Property>::VertexT& VertexHandle<Property>::v() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return mesh->mVertices[idx];
}

template <class Property>
int& VertexHandle<Property>::id()       { return v().id; }
template <class Property>
const int& VertexHandle<Property>::id() const { return v().id; }

template <class Property>
typename VertexHandle<Property>::VProperty& VertexHandle<Property>::property()       { return v()._property; }
template <class Property>
const typename VertexHandle<Property>::VProperty& VertexHandle<Property>::property() const { return v()._property; }

template <class Property>
Vec3& VertexHandle<Property>::r()       { return v().r; }
template <class Property>
const Vec3& VertexHandle<Property>::r() const { return v().r; }

template <class Property>
bool& VertexHandle<Property>::erased()       { return v().erased; }
template <class Property>
const bool& VertexHandle<Property>::erased() const { return v().erased; }

template <class Property>
const Vec3& VertexHandle<Property>::n_bary() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return v().n_bary;
}
template <class Property>
const Vec3& VertexHandle<Property>::n_mixed() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return v().n_mixed;
}
template <class Property>
double VertexHandle<Property>::voro_area() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return v().voro_area;
}
template <class Property>
double VertexHandle<Property>::bary_area() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return v().bary_area;
}
template <class Property>
const Vec3& VertexHandle<Property>::gradA() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return v().gradA;
}
template <class Property>
const Vec3& VertexHandle<Property>::gradV() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return v().gradV;
}
template <class Property>
double VertexHandle<Property>::H_brakke() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return v().H_brakke;
}
template <class Property>
double VertexHandle<Property>::H_GK() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return v().H_GK;
}
template <class Property>
double VertexHandle<Property>::K() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return v().K;
}
template <class Property>
int VertexHandle<Property>::valence() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    return static_cast<int>(ring().size());
}

// Navigation to halfedge (returns handle)
template <class Property>
typename VertexHandle<Property>::HalfEdgeHandleT VertexHandle<Property>::he()
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int heIdx = v().he;
    return HalfEdgeHandleT(mesh, heIdx);
}
template <class Property>
typename VertexHandle<Property>::HalfEdgeHandleT VertexHandle<Property>::he() const
{
    if (!valid()) throw std::runtime_error("Invalid or stale mesh handle; reacquire after topology changes");
    int heIdx = v().he;
    return HalfEdgeHandleT(mesh, heIdx);
}

// Ring of incident half-edges (non-const)
template<class Property>
std::vector<typename VertexHandle<Property>::HalfEdgeHandleT> VertexHandle<Property>::ring() 
{
    std::vector<HalfEdgeHandleT> out;
    if (!valid()) return out;
    int start_he = v().he;
    if (start_he < 0) return out;

    const auto indices = detail::build_vertex_ring(mesh, start_he);
    out.reserve(indices.size());
    for (int he_idx : indices) {
        HalfEdgeHandleT h(mesh, he_idx);
        if (h.valid()) out.push_back(h);
    }
    return out;
}

// Const version
template<class Property>
std::vector<typename VertexHandle<Property>::HalfEdgeHandleT> VertexHandle<Property>::ring() const 
{
    std::vector<HalfEdgeHandleT> out;
    if (!valid()) return out;
    int start_he = v().he;
    if (start_he < 0) return out;

    const auto indices = detail::build_vertex_ring(mesh, start_he);
    out.reserve(indices.size());
    for (int he_idx : indices) {
        HalfEdgeHandleT h(mesh, he_idx);
        if (h.valid()) out.push_back(h);
    }
    return out;
}

template<class Property>
std::vector<typename VertexHandle<Property>::VertexHandleT> VertexHandle<Property>::neighbor_vertices() 
{
    std::vector<VertexHandleT> out;
    for (auto& heh : ring()) {
        out.push_back(heh.v_to());
    }
    return out;
}

template<class Property>
std::vector<typename VertexHandle<Property>::VertexHandleT> VertexHandle<Property>::neighbor_vertices() const 
{
    std::vector<VertexHandleT> out;
    for (const auto& heh : ring()) {
        out.push_back(heh.v_to());
    }
    return out;
}


// Optional operator->
template <class Property>
typename VertexHandle<Property>::VertexT* VertexHandle<Property>::operator->() { return &v(); }
template <class Property>
const typename VertexHandle<Property>::VertexT* VertexHandle<Property>::operator->() const { return &v(); }
