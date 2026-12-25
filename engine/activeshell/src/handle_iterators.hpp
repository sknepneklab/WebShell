#pragma once

#include <cstddef>
#include <stdexcept>
#include <vector>
// Include your handle class headers:
#include "handles.hpp"

namespace AS 
{

// Generic iterator for any handle type
template <class MeshT, class HandleT, class ContainerT>
class HandleIterator 
{
public:
    using value_type = HandleT;
    using difference_type = std::ptrdiff_t;
    using iterator_category = std::forward_iterator_tag;

    HandleIterator(MeshT* mesh, int idx, const ContainerT* container, std::size_t revision)
        : mesh_(mesh), idx_(idx), container_(container), revision_(revision)
    {
        skip_to_valid();
    }

    value_type operator*() const { check_valid(); return value_type(mesh_, idx_); }

    HandleIterator& operator++() {
        check_valid();
        ++idx_;
        skip_to_valid();
        return *this;
    }

    bool operator==(const HandleIterator& other) const {
        return mesh_ == other.mesh_ && idx_ == other.idx_;
    }
    bool operator!=(const HandleIterator& other) const {
        return !(*this == other);
    }

private:
    void check_valid() const {
        if (mesh_ && revision_ != mesh_->topology_revision())
            throw std::runtime_error("Mesh iterator invalidated by topology change");
    }
    void skip_to_valid() {
        if (!mesh_ || !container_) return;
        int n = static_cast<int>(container_->size());
        while (idx_ < n && (!(*container_)[idx_].inUse || (*container_)[idx_].erased))
            ++idx_;
    }
    MeshT* mesh_;
    int idx_;
    const ContainerT* container_;
    std::size_t revision_;
};

// Generic range for any handle type
template <class MeshT, class HandleT, class ContainerT>
class HandleRange 
{
public:
    using iterator = HandleIterator<MeshT, HandleT, ContainerT>;

    HandleRange(MeshT* mesh, const ContainerT* container)
        : mesh_(mesh), container_(container), revision_(mesh->topology_revision()) {}
    
    // Constructor for const mesh
    HandleRange(const MeshT* mesh, const ContainerT* container)
        : mesh_(const_cast<MeshT*>(mesh)), container_(container), revision_(mesh->topology_revision()) {}

    iterator begin() const { return iterator(mesh_, 0, container_, revision_); }
    iterator end() const   { return iterator(mesh_, static_cast<int>(container_->size()), container_, revision_); }

private:
    MeshT* mesh_;
    const ContainerT* container_;
    std::size_t revision_;
};


}
