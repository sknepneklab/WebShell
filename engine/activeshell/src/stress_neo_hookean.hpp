// stress.hpp
#pragma once
#include <string>
#include <iterator>
#include <map>
#include "stress.hpp"
#include "stress_registry.hpp"

namespace AS
{

    class StressNeoHookean : public Stress
    {
    public:
        using Mat2x2 = Mat<2, 2>;
        struct Params
        {
            double mu = 1.0;
            double kappa = 1.0;
        };

        using StressParamsType = std::map<std::string, Params>;

        StressNeoHookean(System &sys, const StressParamsType &params) : Stress(sys), _params(params)
        {
            _system.register_regular_updates({"metric_tensors", "normals"}); // normals are needed for areas
            init_components();
        }

        /** Apply stresses; return energy contribution */
        void compute() override;

        /** Compute energy contribution **/
        double energy() const override;

        /** Unique short name (e.g. "harmonic") */
        std::string name() const override { return "neo_hookean"; };

        void set_params(const StressParamTable &params) override
        {
            _params = to_params(params);
        }

        void set_field_name(const std::string &) override {}

    private:
        /* ---------- SELF-REGISTRATION BLOCK -------------------------------- */

        /* helper: convert generic ParamTable → map<string,Params> */
        static StressParamsType
        to_params(const StressParamTable &P)
        {
            StressParamsType out;
            for (auto &kv : P)
            {
                Params p;
                if (kv.second.count("mu"))
                    p.mu = kv.second.at("mu");
                if (kv.second.count("kappa"))
                    p.kappa = kv.second.at("kappa");
                out[kv.first] = p;
            }
            return out;
        }

        /* inline variable triggers registration exactly once (C++17) */
        inline static const bool registered_ = []()
        {
            StressRegistry::instance().register_type(
                "neo_hookean",
                [](System &sys, const StressParamTable &P) -> StressPtr
                {
                    return std::make_unique<StressNeoHookean>(sys, to_params(P));
                });
            return true;
        }();

        /* ------------------------------------------------------------------- */

        std::map<std::string, Params> _params;
    };

} // namespace AS
