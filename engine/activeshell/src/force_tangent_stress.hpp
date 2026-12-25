// force_harmonic.hpp
#pragma once
#include <map>
#include <iterator>
#include "force.hpp"
#include "force_registry.hpp"
#include "vec.hpp" // if you need vectors

#include <iostream>

namespace AS
{

    class ForceTangentStress : public Force
    {
    public:
        struct Params
        {
        };

        using ForceParamsType = std::map<std::string, Params>;

        ForceTangentStress(System &sys, StressManager *stress_manager, const ForceParamsType &params) : Force(sys, stress_manager), _params(params)
        {
            if (!_stress_manager)
                throw std::invalid_argument("StressManager pointer cannot be null for ForceTangentStress.");
            init_components();
        }

        void compute() override;

        SparseContributionList compute_J() override;

        SparseContributionList compute_Jvel() override;

        double energy() const override;

        std::string name() const override { return "tangent_stress"; }

        void set_params(const ParamTable &P) override
        {
            _params = to_params(P);
        }

    private:
        /* ---------- SELF-REGISTRATION BLOCK -------------------------------- */

        /* helper: convert generic ParamTable → map<string,Params> */
        static ForceParamsType
        to_params(const ParamTable &P)
        {
            ForceParamsType out;
            for (const auto &[k, v] : P)
            {
                (void)v; // parse into Params if/when you add fields
                out.emplace(k, Params{});
            }
            return out;
        }

        /* inline variable triggers registration exactly once (C++17) */
        inline static const bool registered_ = []()
        {
            ForceRegistry::instance().register_type(
                "tangent_stress",
                [](System &sys, StressManager *stress_manager, const ParamTable &P) -> ForcePtr
                {
                    return std::make_unique<ForceTangentStress>(sys, stress_manager, to_params(P));
                });
            return true;
        }();

        /* ------------------------------------------------------------------- */

        std::map<std::string, Params> _params;
    };

} // namespace AS
