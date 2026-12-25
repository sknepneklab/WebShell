#pragma once

#include <array>
#include <vector>
#include <stdexcept>
#include <string>

namespace AS
{

    struct SparseContribution
    {
        int row = 0;
        int col = 0;
        double value = 0.0;
    };

    using SparseContributionList = std::vector<SparseContribution>;
    using DofMap9 = std::array<int, 9>;
    using DenseBlock9x9 = std::array<std::array<double, 9>, 9>;

    inline int dof_index(int vertex_id, int component)
    {
        return 3 * vertex_id + component;
    }

    inline DofMap9 face_dofs(int vi, int vj, int vk)
    {
        return DofMap9{dof_index(vi, 0), dof_index(vi, 1), dof_index(vi, 2),
                       dof_index(vj, 0), dof_index(vj, 1), dof_index(vj, 2),
                       dof_index(vk, 0), dof_index(vk, 1), dof_index(vk, 2)};
    }

    inline void append_face_dense_block(SparseContributionList &out,
                                        const DofMap9 &dofs,
                                        const DenseBlock9x9 &block)
    {
        for (int row = 0; row < 9; ++row)
            for (int col = 0; col < 9; ++col)
                if (block[row][col] != 0.0)
                    out.push_back(SparseContribution{dofs[row], dofs[col], block[row][col]});
    }

    // Chemistry scalar field DOF mapping: maps (vertex_id, slot) to global DOF
    inline int chem_dof_index(int vertex_id, int slot, int num_slots)
    {
        if (vertex_id < 0)
            throw std::runtime_error("chem_dof_index: negative vertex id: " + std::to_string(vertex_id));
        if (num_slots <= 0)
            throw std::runtime_error("chem_dof_index: invalid number of slots: " + std::to_string(num_slots));
        if (slot < 0 || slot >= num_slots)
            throw std::runtime_error("chem_dof_index: slot out of range: " + std::to_string(slot) + " / " + std::to_string(num_slots));
        return vertex_id * num_slots + slot;
    }

    // Helper to add a scalar Jacobian entry for chemistry
    inline void add_chem_jacobian_entry(SparseContributionList &jacobians,
                                        int vi, int vj, int row_slot, int col_slot, int num_slots,
                                        double value)
    {
        const int dof_i = chem_dof_index(vi, row_slot, num_slots);
        const int dof_j = chem_dof_index(vj, col_slot, num_slots);
        jacobians.push_back(SparseContribution{dof_i, dof_j, value});
    }

} // namespace AS