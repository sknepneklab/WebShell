// stress.hpp
#pragma once
#include <string>
#include <iterator>
#include <map>
#include "stress.hpp"
#include "stress_registry.hpp"

namespace AS
{

    class StressCauchyGreen : public Stress
    {
    public:
        using Mat2x2 = Mat<2, 2>;
        struct Params
        {
            double Y = 1.0;
            double nu = 0.3;
        };

        using StressParamsType = std::map<std::string, Params>;

        StressCauchyGreen(System &sys, const StressParamsType &params) : Stress(sys), _params(params)
        {
            _system.register_regular_updates({"metric_tensors"});
            init_components();
        }

        /** Apply stresses; return energy contribution */
        void compute() override;

        /// Compute sparse Jacobian contributions for all faces (displacement-based)
        SparseContributionList compute_J() override;

        /** Compute energy contribution **/
        double energy() const override;

        /** Unique short name (e.g. "harmonic") */
        std::string name() const override { return "cauchy_green"; };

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
                if (kv.second.count("Y"))
                    p.Y = kv.second.at("Y");
                if (kv.second.count("nu"))
                    p.nu = kv.second.at("nu");
                out[kv.first] = p;
            }
            return out;
        }

        /* inline variable triggers registration exactly once (C++17) */
        inline static const bool registered_ = []()
        {
            StressRegistry::instance().register_type(
                "cauchy_green",
                [](System &sys, const StressParamTable &P) -> StressPtr
                {
                    return std::make_unique<StressCauchyGreen>(sys, to_params(P));
                });
            return true;
        }();

        /* ------------------------------------------------------------------- */

        std::map<std::string, Params> _params;

        Mat2x2 compute_strain(const Face<Property> &f) const;
        Mat2x2 compute_stress_for_face(const Face<Property> &f) const;
    };

} // namespace AS
