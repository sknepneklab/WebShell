// constraint_volume.hpp
#pragma once

#include "constraint.hpp"
#include "constraint_registry.hpp"

namespace AS
{

class VolumeConstraint : public Constraint
{
public:
    struct Params
    {
        double target{0.0};
        double tolerance{1e-6};
    };

    VolumeConstraint(System &sys, const Params &params)
        : Constraint(sys, params.target, params.tolerance) 
    {
        _system.register_regular_updates({"gradients"});
    }

    ~VolumeConstraint() override = default;

    std::string name() const override { return "volume"; }

    double value() const override { return _system.compute_volume(); }

    std::vector<int> involved_vertices() const override
    {
        std::vector<int> ids;
        ids.reserve(_system.mesh().mVertices.size());
        for (const auto &v : _system.mesh().mVertices)
            if (v.inUse && !v.erased)
                ids.push_back(v.id);
        return ids;
    }

    Vec3 gradient(int v_idx) const override
    {
        if (v_idx < 0 || v_idx >= static_cast<int>(_system.mesh().mVertices.size()))
            return Vec3{0.0, 0.0, 0.0};
        const auto &v = _system.mesh().mVertices[v_idx];
        if (!v.inUse || v.erased)
            return Vec3{0.0, 0.0, 0.0};
        return v.gradV;
    }

private:
    static Params to_params(const ConstraintParamTable &P)
    {
        Params out;
        if (P.count("target"))
            out.target = P.at("target");
        else
            throw std::runtime_error("VolumeConstraint requires a 'target' parameter.");

        if (P.count("tolerance"))
            out.tolerance = P.at("tolerance");
        else if (P.count("tol"))
            out.tolerance = P.at("tol");

        return out;
    }

    inline static const bool registered_ = []()
    {
        ConstraintRegistry::instance().register_type(
            "volume",
            [](System &sys, const ConstraintParamTable &P) -> ConstraintPtr
            { return std::make_unique<VolumeConstraint>(sys, to_params(P)); });
        return true;
    }();
};

} // namespace AS
