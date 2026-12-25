// constraint_registry.hpp
#pragma once

#include <map>
#include <memory>
#include <functional>
#include <string>
#include <stdexcept>

#include "constraint.hpp"

namespace AS
{

using ConstraintParamTable = std::map<std::string, double>;
using ConstraintPtr = std::unique_ptr<Constraint>;
using ConstraintFactoryFn = std::function<ConstraintPtr(System &, const ConstraintParamTable &)>;

class ConstraintRegistry
{
public:
    static ConstraintRegistry &instance()
    {
        static ConstraintRegistry inst;
        return inst;
    }

    void register_type(const std::string &key, ConstraintFactoryFn fn)
    {
        registry[key] = std::move(fn);
    }

    ConstraintPtr create(const std::string &key,
                         System &sys,
                         const ConstraintParamTable &params)
    {
        auto it = registry.find(key);
        if (it == registry.end())
            throw std::runtime_error("Unknown constraint type: " + key);
        return it->second(sys, params);
    }

private:
    std::map<std::string, ConstraintFactoryFn> registry;
};

} // namespace AS
