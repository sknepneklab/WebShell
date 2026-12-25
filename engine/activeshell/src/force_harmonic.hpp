// force_harmonic.hpp
#pragma once
#include <cmath>
#include <map>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include "force.hpp"
#include "force_registry.hpp"
#include "vec.hpp"   // if you need vectors

#include <iostream>

namespace AS 
{

class ForceHarmonic : public Force 
{
public:
    struct Params 
    {
        double k  = 1.0;
        double l0 = 1.0;
        bool use_edge_l0 = false;
        bool l0_from_initial = false;
    };

    using ForceParamType = std::map<std::string, Params>;

    ForceHarmonic(System& sys, StressManager* stress_manager, const ForceParamType& params) : Force(sys, stress_manager), _params(params)
    {
        validate_params(_params);
        initialise_edge_rest_lengths();
        init_components();
    }

    void compute() override; 

    double energy() const override; 
        
    std::string name() const override { return "harmonic"; }
    
    void set_params(const ParamTable& params) override
    {
        ForceParamType converted = to_params(params);
        validate_params(converted);
        _params = std::move(converted);
        initialise_edge_rest_lengths();
    }


private:

    /* ---------- SELF-REGISTRATION BLOCK -------------------------------- */

    /* helper: convert generic ParamTable → map<string,Params> */
    static ForceParamType
    to_params(const ParamTable& P) 
    {
        ForceParamType out;
        for (auto& kv : P) 
        {
            Params p;
            if (kv.second.count("k"))  p.k  = kv.second.at("k");
            if (kv.second.count("l0")) p.l0 = kv.second.at("l0");
            if (kv.second.count("use_edge_l0"))
                p.use_edge_l0 = static_cast<bool>(kv.second.at("use_edge_l0"));
            if (kv.second.count("l0_from_config"))
                p.use_edge_l0 = static_cast<bool>(kv.second.at("l0_from_config"));
            if (kv.second.count("l0_from_initial"))
            {
                p.l0_from_initial = static_cast<bool>(kv.second.at("l0_from_initial"));
                p.use_edge_l0 = p.use_edge_l0 || p.l0_from_initial;
            }
            out[kv.first] = p;
        }
        return out;
    }

    static void validate_params(const ForceParamType& params)
    {
        for (const auto& [type, p] : params)
        {
            if (!std::isfinite(p.k) || p.k < 0.0)
                throw std::invalid_argument("ForceHarmonic k must be finite and non-negative for edge type '" + type + "'.");
            if (!p.use_edge_l0 && (!std::isfinite(p.l0) || p.l0 <= 0.0))
                throw std::invalid_argument("ForceHarmonic l0 must be finite and positive for edge type '" + type + "'.");
        }
    }

    const Params& params_for_edge(const System::MeshT::HalfEdgeT& he) const
    {
        const auto it = _params.find(he._property.he_type_name);
        if (it == _params.end())
            throw std::runtime_error("ForceHarmonic has no parameters for edge type '" +
                                     he._property.he_type_name + "'.");
        return it->second;
    }

    double rest_length(const System::MeshT::HalfEdgeT& he, const Params& params) const
    {
        if (!params.use_edge_l0)
            return params.l0;

        const double edge_l0 = he._property.l0;
        if (!std::isfinite(edge_l0) || edge_l0 <= 0.0)
            throw std::runtime_error("ForceHarmonic requires a finite, positive per-edge l0 for half-edge " +
                                     std::to_string(he.id) + ".");
        return edge_l0;
    }

    void initialise_edge_rest_lengths()
    {
        auto& mesh = _system.mesh();
        for (auto& he : mesh.mHalfEdges)
        {
            if (!he.inUse || he.erased)
                continue;
            if (he.pair != invalid_index && he.id > he.pair)
                continue;

            const Params& params = params_for_edge(he);
            if (!params.l0_from_initial)
                continue;

            const double length = (mesh.mVertices[he.to].r - mesh.mVertices[he.from].r).len();
            if (!std::isfinite(length) || length <= 0.0)
                throw std::runtime_error("ForceHarmonic cannot initialise l0 from a zero-length or invalid edge.");

            he._property.l0 = length;
            if (he.pair != invalid_index && mesh.validHalfEdgeIndex(he.pair))
                mesh.mHalfEdges[he.pair]._property.l0 = length;
        }
    }

    /* inline variable triggers registration exactly once (C++17) */
    inline static const bool registered_ = []() 
    {
        ForceRegistry::instance().register_type(
            "harmonic",
            [](System& sys, StressManager* stress_manager, const ParamTable& P) -> ForcePtr {
                return std::make_unique<ForceHarmonic>(sys, stress_manager, to_params(P));
            });
        return true;
    }();

    /* ------------------------------------------------------------------- */

    std::map<std::string, Params> _params;

};

} // namespace AS
