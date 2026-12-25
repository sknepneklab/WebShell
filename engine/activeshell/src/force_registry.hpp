// force_registry.hpp
#pragma once
#include <map>
#include <memory>
#include <functional>
#include <string>
#include "stress_manager.hpp"
#include "class_factory.hpp"   // your ClassFactory
#include "force.hpp"          // your Force base class

namespace AS 
{

/* Alias types */
using ParamTable = std::map<std::string, std::map<std::string,double>>;
using ForcePtr   = std::unique_ptr<Force>;

/* Function that builds a Force component */
using ForceFactoryFn = std::function<ForcePtr(System&, StressManager*, const ParamTable&)>;

/* Central registry ------------------------------------------------*/
class ForceRegistry 
{
public:
    static ForceRegistry& instance() 
    {
        static ForceRegistry inst;
        return inst;
    }
    void register_type(const std::string& key, ForceFactoryFn fn) 
    {
        registry[key] = std::move(fn);
    }
    ForcePtr create(const std::string& key,
                    System& sys,
                    StressManager* stress_manager,
                    const ParamTable& params) 
    {
        auto it = registry.find(key);
        if (it == registry.end())
            throw std::runtime_error("Unknown force type: " + key);
        return it->second(sys, stress_manager, params);
    }

private:
    
    std::map<std::string, ForceFactoryFn> registry;
};


} // namespace AS
