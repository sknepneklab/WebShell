// integrator_registry.hpp
#pragma once
#include <map>
#include <memory>
#include <functional>
#include <string>
#include "class_factory.hpp" // your ClassFactory
#include "mechanics_manager.hpp"
#include "chemistry_manager.hpp" // for ChemistryManager class
#include "integrator.hpp"        // your Integrator base class

namespace AS
{

    /* Alias types */
    using IntegratorParamTable = std::map<std::string, double>;
    using IntegratorPtr = std::unique_ptr<Integrator>;

    /* Function that builds a Integrator component */
    using IntegratorFactoryFn = std::function<IntegratorPtr(System &, MechanicsManager *, ChemistryManager *, const IntegratorParamTable &, Hydrodynamics *)>;

    /* Central registry ------------------------------------------------*/
    class IntegratorRegistry
    {
    public:
        static IntegratorRegistry &instance()
        {
            static IntegratorRegistry inst;
            return inst;
        }
        void register_type(const std::string &key, IntegratorFactoryFn fn)
        {
            registry[key] = std::move(fn);
        }
        IntegratorPtr create(const std::string &key,
                             System &sys,
                             MechanicsManager *MechanicsManager,
                             ChemistryManager *chemistryManager,
                             const IntegratorParamTable &params,
                             Hydrodynamics *hydrodynamics = nullptr)
        {
            auto it = registry.find(key);
            if (it == registry.end())
                throw std::runtime_error("Unknown integrator type: " + key);
            return it->second(sys, MechanicsManager, chemistryManager, params, hydrodynamics);
        }

    private:
        std::map<std::string, IntegratorFactoryFn> registry;
    };

} // namespace AS
