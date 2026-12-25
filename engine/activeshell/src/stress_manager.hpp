// mechanics_manager.hpp
#pragma once
#include <vector>
#include <string>
#include "class_factory.hpp"
#include "stress_registry.hpp"
#include <iostream>

namespace AS
{

    class StressManager
    {
    public:
        explicit StressManager(System &sys) : _system{sys} {}

        StressManager(StressManager &&) = default;
        StressManager &operator=(StressManager &&) = delete;

        /*  DISABLE COPYING  */
        StressManager(const StressManager &) = delete;
        StressManager &operator=(const StressManager &) = delete;

        /** Python-style add: type string + param dict */
        void add(const std::string &type,
                 const StressParamTable &params,
                 const std::string &name = "",
                 const std::string &field_name = "")
        {
            std::string key = name.empty() ? type + std::to_string(_order.size()) : name;
            auto comp = StressRegistry::instance().create(type, _system, params);
            comp->set_field_name(field_name);       // set field name if provided
            _factory.add_ptr(key, std::move(comp)); // reuse your ClassFactory!
            _order.push_back(key);
            _enabled[key] = true; // default enabled state
        }

        /** Set parameters for a stress by name */
        void set_params(const std::string &key, const StressParamTable &params)
        {
            if (_factory.get(key))
                _factory.get(key)->set_params(params);
            else
                throw std::invalid_argument("Cannot set parameters. Stress type not found: " + key);
        }

        // void set_implicit_mode(const std::string& key, bool mode)
        // {
        //     if (auto* stress = _factory.get(key))
        //         stress->set_implicit_mode(mode);
        //     else
        //         throw std::invalid_argument("Cannot set implicit mode. Stress type not found: " + key);
        // }

        /** Apply all stresses; return total energy */
        void compute_stresses()
        {
            // need to reset all stresses first
            for (auto &f : _system.mesh().mFaces)
                if (f.inUse)
                    f._property.stress = Mat2x2{0.0, 0.0, 0.0, 0.0}; // reset stresses
            // then compute each stress in order
            for (auto &key : _order)
                if (_enabled[key]) // only compute if enabled
                {
                    _system.zero_stress_component(_factory.get(key)->name());
                    _factory.get(key)->compute();
                }
        }

        /** Compute total energy from all enabled stresses */
        double total_energy() const
        {
            double energy = 0.0;
            for (const auto &key : _order)
            {
                if (_enabled.at(key))
                    energy += _factory.get(key)->energy();
            }
            return energy;
        }

        /** Enable or disable a stress by name */
        void set_enabled(const std::string &key, bool enabled)
        {
            if (_enabled.count(key))
                _enabled[key] = enabled;
            else
                throw std::invalid_argument("Cannot enable stress. Stress type not found: " + key);
        }

        /** Set implicit mode on all enabled stresses */
        void set_all_implicit_mode(bool implicit_mode)
        {
            for (const auto &key : get_enabled_stresses())
            {
                Stress *stress = get(key);
                if (stress)
                    stress->set_implicit_mode(implicit_mode);
            }
        }

        /** Set implicit mode on a specific stress by name or key */
        void set_implicit_mode(const std::string &name, bool implicit_mode)
        {
            Stress *stress = get(name);
            if (!stress)
                throw std::invalid_argument("Cannot set implicit mode. Stress not found: " + name);
            stress->set_implicit_mode(implicit_mode);
        }

        /** Get a list of enabled stresses */
        std::vector<std::string> get_enabled_stresses() const
        {
            std::vector<std::string> enabled_stresses;
            for (const auto &key : _order)
            {
                if (_enabled.at(key))
                {
                    enabled_stresses.push_back(key);
                }
            }
            return enabled_stresses;
        }

        bool is_empty() const
        {
            // Check if there are no integrators or all are disabled
            return _order.empty() || std::none_of(_order.begin(), _order.end(),
                                                  [this](const std::string &key)
                                                  { return _enabled.at(key); });
        }

        Stress *get(const std::string &key) { return _factory.get(key); }

    private:
        System &_system;
        ClassFactory<Stress> _factory;
        std::vector<std::string> _order;
        std::unordered_map<std::string, bool> _enabled; // maps stress type name to ID
    };

} // namespace AS
