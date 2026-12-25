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

    class ForceBendingGK : public Force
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

        ForceBendingGK(System &sys, StressManager *stress_manager, const ForceParamType &params) : Force(sys, stress_manager), _params(params)
        {
            // This force always needs these geometric quantities refreshed each step
            _system.register_regular_updates({"normals", "gradients", "barycentric_areas", "voronoi_areas", "laplacian_weights", "curvatures"});
            init_components();
        }

        void compute() override;

        double energy() const override;

        std::string name() const override { return "bending_GK"; }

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
                "bending_GK",
                [](System &sys, StressManager *stress_manager, const ParamTable &P) -> ForcePtr
                {
                    return std::make_unique<ForceBendingGK>(sys, stress_manager, to_params(P));
                });
            return true;
        }();

        /* ------------------------------------------------------------------- */

        std::map<std::string, Params> _params;

        bool vertex_in_face(int v_id, int f_id) const
        {
            auto &mesh = _system.mesh();
            const FaceT &f = mesh.mFaces[f_id];
            const HalfEdgeT &he0 = mesh.mHalfEdges[f.he];
            const HalfEdgeT &he1 = mesh.getHalfEdge(he0.next);
            const HalfEdgeT &he2 = mesh.getHalfEdge(he1.next);

            return (v_id == he0.from || v_id == he1.from || v_id == he2.from);
        }
        double compute_S_f(int vp_id, int f_id) const;
        Vec3 compute_grad_S_f(int vp_id, int vi_id, int f_id) const;
        Vec3 compute_grad_dual_area_contrib(int vp_id, int vi_id, int f_id) const;
        Vec3 compute_grad_dual_area(int vp_id, int vi_id) const;
        Vec3 compute_grad_cotangent(int vr_id, int vi_id, int f_id) const;
        Mat3x3 compute_grad_lap_R(int vp_id, int vi_id) const;
        Mat3x3 compute_grad_vertex_normal(int vp_id, int vi_id) const;
        Vec3 compute_grad_H_GK(int vp_id, int vi_id) const;
    };

} // namespace AS
