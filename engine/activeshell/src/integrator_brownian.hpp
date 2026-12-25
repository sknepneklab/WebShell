// integrator.hpp
#pragma once
#include <string>
#include <iterator>
#include <chrono>
#include "integrator.hpp"
#include "integrator_mechanics_mode.hpp"
#include "integrator_registry.hpp"
#include "rng.hpp"

namespace AS
{

    class BrownianIntegrator : public Integrator, public MechanicsModeProvider
    {
    public:
        struct Params
        {
            int seed = 0;                       // Random seed for RNG
            double gamma = 1.0;                 // Friction coefficient
            double T = 0.0;                     // Temperature
            bool normalise_friction = true;     // Whether to normalise friction by vertex area
            bool use_voro_dual = false;         // Whether to use Voronoi dual areas for normalisation (if true) or barycentric areas (if false)
        };

        explicit BrownianIntegrator(System &sys, MechanicsManager *MechanicsManager, ChemistryManager *chemistryManager, const Params &params)
            : Integrator(sys, MechanicsManager, chemistryManager),
              _params{params},
              _rng{RNG((params.seed >= 0) ? params.seed : std::chrono::system_clock::now().time_since_epoch().count())}
        {
            if (!_MechanicsManager)
                throw std::runtime_error("BrownianIntegrator requires MechanicsManager to be non-null.");
            if (params.use_voro_dual)
                sys.register_regular_updates({"voronoi_areas"});
            else
                sys.register_regular_updates({"barycentric_areas"});
        }

        virtual ~BrownianIntegrator() = default;

        std::string name() const override { return "brownian"; }
        Mode mechanics_mode() const override { return Mode::Explicit; }

        void apply() override;
        void set_params(const IntegratorParamTable &params) override
        {
            if (params.count("gamma"))
                _params.gamma = params.at("gamma");
            if (params.count("T"))
                _params.T = params.at("T");
            if (params.count("seed"))
            {
                _params.seed = static_cast<unsigned int>(params.at("seed"));
                _rng = RNG((_params.seed >= 0) ? _params.seed : std::chrono::system_clock::now().time_since_epoch().count());
            }
            if (params.count("use_voro_dual"))
                _params.use_voro_dual = static_cast<bool>(params.at("use_voro_dual"));

            if (params.count("normalise_friction"))
                _params.normalise_friction = static_cast<bool>(params.at("normalise_friction"));

        }

    private:
        /* helper: convert generic ParamTable → map<string,Params> */
        static Params
        to_params(const IntegratorParamTable &P)
        {
            Params out;
            if (P.count("gamma"))
                out.gamma = P.at("gamma");
            if (P.count("T"))
                out.T = P.at("T");
            if (P.count("seed"))
                out.seed = static_cast<unsigned int>(P.at("seed"));
            if (P.count("normalise_friction"))
                out.normalise_friction = static_cast<bool>(P.at("normalise_friction"));
            if (P.count("use_voro_dual"))
                out.use_voro_dual = static_cast<bool>(P.at("use_voro_dual"));
            return out;
        }

        /* inline variable triggers registration exactly once (C++17) */
        inline static const bool registered_ = []()
        {
            IntegratorRegistry::instance().register_type(
                "brownian",
                [](System &sys, MechanicsManager *MechanicsManager, ChemistryManager *chemistryManager, const IntegratorParamTable &P, Hydrodynamics *hydrodynamics) -> IntegratorPtr
                {
                    (void)hydrodynamics;
                    return std::make_unique<BrownianIntegrator>(sys, MechanicsManager, chemistryManager, to_params(P));
                });
            return true;
        }();

        /* ------------------------------------------------------------------- */

        Params _params;
        RNG _rng;
    };

} // namespace AS
