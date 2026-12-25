// class_factory.hpp
#pragma once
#include <memory>
#include <unordered_map>
#include <string>
#include <stdexcept>

namespace AS 
{

template <typename BaseType>
class ClassFactory 
{
public:
    using ptrBaseType = std::unique_ptr<BaseType>;

    ClassFactory()  = default;
    ClassFactory(ClassFactory&&)            = default;
    ClassFactory& operator=(ClassFactory&&) = default;

    /*  EXPLICITLY DISABLE COPYING  */
    ClassFactory(const ClassFactory&)            = delete;
    ClassFactory& operator=(const ClassFactory&) = delete;

    template<typename DerivedType, typename... Args> 
    void add(const std::string& key, Args&& ... args) 
    {
        if (factory_map.count(key))
            throw std::invalid_argument(key + " already exists in the factory.");
        factory_map[key] = std::make_unique<DerivedType>(std::forward<Args>(args)...);
    }

    void remove(const std::string& key) { factory_map.erase(key); }

    BaseType* get(const std::string& key) 
    {
        auto it = factory_map.find(key);
        if (it == factory_map.end()) throw std::invalid_argument(key + " not found in factory.");
        return it->second.get();
    }

    const BaseType* get(const std::string& key) const
    {
        auto it = factory_map.find(key);
        if (it == factory_map.end()) throw std::invalid_argument(key + " not found in factory.");
        return it->second.get();
    }

    bool exists(const std::string& key) const { return factory_map.count(key) > 0; }
    std::unordered_map<std::string, ptrBaseType>& all() { return factory_map; }

    void add_ptr(const std::string& name, std::unique_ptr<BaseType> ptr) 
    {
        if (factory_map.find(name) != factory_map.end())
            throw std::invalid_argument(name + " already exists in the class factory.");
        factory_map[name] = std::move(ptr);
}


private:
    std::unordered_map<std::string, ptrBaseType> factory_map;
};


} // namespace AS
