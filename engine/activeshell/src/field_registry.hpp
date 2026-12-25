// field_registry.hpp
#pragma once
#include <string>
#include <unordered_map>
#include <vector>
#include <stdexcept>
#include <string_view>

#include "property.hpp" // <- must define AS::Property::VertexProperty with phi/psi/rho

namespace AS
{

    // Pointer-to-member for scalar/vector fields on VertexProperty
    using ScalarFieldPtr = double AS::Property::VertexProperty::*;
    using VectorFieldPtr = Vec3 AS::Property::VertexProperty::*;
    static constexpr const char* kFieldNames[kMaxScalarSlots] = { "phi", "psi", "rho" };
    static constexpr const char* kVectorFieldNames[kMaxVectorSlots] = { "vel", "U", "V", "W" };
   

    // Map slot index -> pointer-to-member (compile-time dispatch table)
    inline ScalarFieldPtr slot_ptr(int slot)
    {
        switch (slot)
        {
        case 0:
            return &AS::Property::VertexProperty::phi;
        case 1:
            return &AS::Property::VertexProperty::psi;
        case 2:
            return &AS::Property::VertexProperty::rho;
        default:
            throw std::runtime_error("no such scalar slot: " + std::to_string(slot));
        }
    }

    inline VectorFieldPtr vector_slot_ptr(int slot)
    {
        switch (slot)
        {
        case 0:
            return &AS::Property::VertexProperty::vel;
        case 1:
            return &AS::Property::VertexProperty::U;
        case 2:
            return &AS::Property::VertexProperty::V;
        case 3:
            return &AS::Property::VertexProperty::W;
        default:
            throw std::runtime_error("no such vector slot: " + std::to_string(slot));
        }
    }

    // Optional: name canonicalisation if you want case-insensitive keys later
    inline std::string canonical(std::string s) { return s; }

    struct FieldRegistry
    {
        FieldRegistry()
        {
            reset_vector_defaults();
        }

        // slot -> name (in insertion order)
        std::vector<std::string> names;
        // name -> slot
        std::unordered_map<std::string, int> idx;
        // vector slot -> name
        std::vector<std::string> vector_names;
        // vector name -> slot
        std::unordered_map<std::string, int> vector_idx;
        

        // Register a field name into the next free slot; returns its slot index
        int add(const std::string &name)
        {
            auto key = canonical(name);
            auto it = idx.find(key); 
            if (it != idx.end())
                return it->second;
            if (static_cast<int>(names.size()) >= kMaxScalarSlots)
                throw std::runtime_error("only " + std::to_string(kMaxScalarSlots) + " scalar slots supported");
            int s = static_cast<int>(names.size());
            names.push_back(key);
            idx.emplace(key, s);
            return s;
        }

        // Look up slot index by name (throws if missing)
        int slot_of(const std::string &name) const
        {
            auto key = canonical(name);
            auto it = idx.find(key);
            if (it == idx.end())
                throw std::runtime_error("unknown field name: " + key);
            return it->second;
        }

        // Vector fields
        int add_vector(const std::string &name)
        {
            auto key = canonical(name);
            auto it = vector_idx.find(key);
            if (it != vector_idx.end())
                return it->second;
            if (static_cast<int>(vector_names.size()) >= kMaxVectorSlots)
                throw std::runtime_error("only " + std::to_string(kMaxVectorSlots) + " vector slots supported");
            int s = static_cast<int>(vector_names.size());
            vector_names.push_back(key);
            vector_idx.emplace(key, s);
            return s;
        }

        int vector_slot_of(const std::string &name) const
        {
            auto key = canonical(name);
            auto it = vector_idx.find(key);
            if (it == vector_idx.end())
                throw std::runtime_error("unknown vector field name: " + key);
            return it->second;
        }

        // Look up pointer-to-member by name (throws if missing)
        ScalarFieldPtr ptr_of(const std::string &name) const
        {
            return slot_ptr(slot_of(name));
        }

        VectorFieldPtr vector_ptr_of(const std::string &name) const
        {
            return vector_slot_ptr(vector_slot_of(name));
        }

        // Non-throwing variants (return -1 / nullptr on miss)
        int try_slot_of(const std::string &name) const
        {
            auto key = canonical(name);
            auto it = idx.find(key);
            return it == idx.end() ? -1 : it->second;
        }
        ScalarFieldPtr try_ptr_of(const std::string &name) const
        {
            int s = try_slot_of(name);
            return (s < 0) ? nullptr : slot_ptr(s);
        }
        int try_vector_slot_of(const std::string &name) const
        {
            auto key = canonical(name);
            auto it = vector_idx.find(key);
            return it == vector_idx.end() ? -1 : it->second;
        }
        VectorFieldPtr try_vector_ptr_of(const std::string &name) const
        {
            int s = try_vector_slot_of(name);
            return (s < 0) ? nullptr : vector_slot_ptr(s);
        }

        // Helpers
        int num_slots() const { return static_cast<int>(names.size()); }
        const std::string &name_of(int slot) const { return names.at(slot); }
        int num_vector_slots() const { return static_cast<int>(vector_names.size()); }
        const std::string &vector_name_of(int slot) const { return vector_names.at(slot); }
        
        std::string_view fixed_name_of(const std::string& name) const 
        {
            int s = try_slot_of(name);
            return (s < 0) ? std::string_view{} : std::string_view(kFieldNames[s]);
        }
        std::string_view fixed_vector_name_of(const std::string& name) const
        {
            int s = try_vector_slot_of(name);
            return (s < 0) ? std::string_view{} : std::string_view(kVectorFieldNames[s]);
        }

        void clear()
        {
            names.clear();
            idx.clear();
            reset_vector_defaults();
        }

    private:
        void reset_vector_defaults()
        {
            vector_names.clear();
            vector_idx.clear();
            add_vector("vel");
        }
    };

} // namespace AS
