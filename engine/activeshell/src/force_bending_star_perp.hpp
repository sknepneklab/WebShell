// force_bending_star_perp.hpp
#pragma once
#include <map>
#include <iterator>
#include "force.hpp"
#include "force_registry.hpp"
#include "vec.hpp" // if you need vectors
#include "mat.hpp" // if you need matrices

#include <iostream>

namespace AS
{

    class ForceBendingStarPerp : public Force
    {
    public:
        using VertexT = Vertex<Property>;
        using HalfEdgeT = HalfEdge<Property>;
        using FaceT = Face<Property>;

        struct Params
        {
            double kappa = 1.0;
            double H0 = 0.0;
        };

        using ForceParamType = std::map<std::string, Params>;

        ForceBendingStarPerp(System &sys, StressManager *stress_manager, const ForceParamType &params) : Force(sys, stress_manager), _params(params)
        {
            // This force always needs these geometric quantities refreshed each step
            _system.register_regular_updates({"normals", "gradients", "voronoi_areas", "barycentric_areas", "laplacian_weights", "curvatures"});
            init_components();
        }

        void compute() override;

        SparseContributionList compute_J() override;

        double energy() const override;

        std::string name() const override { return "bending_star_perp"; }

        void set_params(const ParamTable &params) override
        {
            _params = to_params(params);
        }

    private:
        /* ---------- SELF-REGISTRATION BLOCK -------------------------------- */

        /* helper: convert generic ParamTable → map<string,Params> */
        static ForceParamType
        to_params(const ParamTable &P)
        {
            ForceParamType out;
            for (auto &kv : P)
            {
                Params p;
                if (kv.second.count("kappa"))
                    p.kappa = kv.second.at("kappa");
                if (kv.second.count("H0"))
                    p.H0 = kv.second.at("H0");
                out[kv.first] = p;
            }
            return out;
        }

        /* inline variable triggers registration exactly once (C++17) */
        inline static const bool registered_ = []()
        {
            ForceRegistry::instance().register_type(
                "bending_star_perp",
                [](System &sys, StressManager *stress_manager, const ParamTable &P) -> ForcePtr
                {
                    return std::make_unique<ForceBendingStarPerp>(sys, stress_manager, to_params(P));
                });
            return true;
        }();

        /* ------------------------------------------------------------------- */

        std::map<std::string, Params> _params;
    };

} // namespace AS
