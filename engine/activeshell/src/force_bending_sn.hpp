// force_bending_sn.hpp
#pragma once
#include <map>
#include <iterator>
#include "force.hpp"
#include "force_registry.hpp"
#include "vec.hpp"   // if you need vectors
#include "mat.hpp"   // if you need matrices

#include <iostream>

namespace AS 
{


class ForceBendingSN : public Force 
{
public:
    struct Params 
    {
        double kappa  = 1.0;
    };

    using ForceParamType = std::map<std::string, Params>;

    ForceBendingSN(System& sys, StressManager* stress_manager, const ForceParamType& params) : Force(sys, stress_manager), _params(params) 
    { 
        _system.register_regular_updates({"normals"});
        init_components();
    }

    void compute() override; 

    double energy() const override;

    std::string name() const override { return "bending_sn"; }

    void set_params(const ParamTable& params) override
    {
        _params = to_params(params);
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
            if (kv.second.count("kappa"))  p.kappa  = kv.second.at("kappa");
            out[kv.first] = p;
        }
        return out;
    }

    /* inline variable triggers registration exactly once (C++17) */
    inline static const bool registered_ = []() 
    {
        ForceRegistry::instance().register_type(
            "bending_sn",
            [](System& sys, StressManager* stress_manager, const ParamTable& P) -> ForcePtr {
                return std::make_unique<ForceBendingSN>(sys, stress_manager, to_params(P));
            });
        return true;
    }();

    /* ------------------------------------------------------------------- */

    std::map<std::string, Params> _params;

};

} // namespace AS
