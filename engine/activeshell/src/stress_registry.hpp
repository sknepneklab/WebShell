// stress_registry.hpp
#pragma once
#include <map>
#include <memory>
#include <functional>
#include <string>
#include "class_factory.hpp"   // your ClassFactory
#include "stress.hpp"          // your Stress base class

namespace AS 
{

/* Alias types */
using StressParamTable = std::map<std::string, std::map<std::string,double>>;
using StressPtr   = std::unique_ptr<Stress>;

/* Function that builds a Stress component */
using StressFactoryFn = std::function<StressPtr(System&, const StressParamTable&)>;

/* Central registry ------------------------------------------------*/
class StressRegistry 
{
public:
    static StressRegistry& instance() 
    {
        static StressRegistry inst;
        return inst;
    }
    void register_type(const std::string& key, StressFactoryFn fn)
    {
        registry[key] = std::move(fn);
    }
    StressPtr create(const std::string& key,
                    System& sys,
                    const StressParamTable& params) 
    {
        auto it = registry.find(key);
        if (it == registry.end())
            throw std::runtime_error("Unknown stress type: " + key);
        return it->second(sys, params);
    }

private:

    std::map<std::string, StressFactoryFn> registry;
};


} // namespace AS
