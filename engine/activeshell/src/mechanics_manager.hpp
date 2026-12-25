// mechanics_manager.hpp
#pragma once
#include <algorithm>
#include <vector>
#include <string>
#include "class_factory.hpp"
#include "force_registry.hpp"
#include "stress_manager.hpp"
#include "sparse_contribution.hpp"
#include "profiler.hpp"
#include <iostream>

namespace AS
{

    class MechanicsManager
    {
    public:
        explicit MechanicsManager(System &sys)
            : _system{sys}, _stress_manager{nullptr}, _topology_revision{sys.mesh().topology_revision()} {}
        explicit MechanicsManager(System &sys, StressManager &stress_manager)
            : _system{sys}, _stress_manager{&stress_manager}, _topology_revision{sys.mesh().topology_revision()} {}

        MechanicsManager(MechanicsManager &&) = default;
        MechanicsManager &operator=(MechanicsManager &&) = delete;

        /*  DISABLE COPYING  */
        MechanicsManager(const MechanicsManager &) = delete;
        MechanicsManager &operator=(const MechanicsManager &) = delete;

        /** Python-style add: type string + param dict */
        void add(const std::string &type,
                 const ParamTable &params,
                 const std::string &name = "",
                 const std::string &field_name = "")
        {
            std::string key = name.empty() ? type + std::to_string(_order.size()) : name;
            auto comp = ForceRegistry::instance().create(type, _system, _stress_manager, params);
            if (!field_name.empty())
                comp->set_field_name(field_name);
            _factory.add_ptr(key, std::move(comp)); // reuse your ClassFactory!
            _order.push_back(key);
            _enabled[key] = true; // default enabled state
        }

        void remove(const std::string &key)
        {
            if (!_factory.exists(key))
                throw std::invalid_argument("Cannot remove force. Force not found: " + key);
            _factory.remove(key);
            _order.erase(std::remove(_order.begin(), _order.end(), key), _order.end());
            _enabled.erase(key);
        }

        /** Set parameters for a force by name */
        void set_params(const std::string &key, const ParamTable &params)
        {
            if (_factory.get(key))
                _factory.get(key)->set_params(params);
            else
                throw std::invalid_argument("Cannot set parameters. Force type not found: " + key);
        }

        /** Apply all forces; return total energy */
        void compute_forces()
        {
            Profiler::ScopedTimer timer("Compute forces");
            notify_topology_change_if_needed();
            // need to reset all forces first
            for (auto &v : _system.mesh().mVertices)
                if (v.inUse)
                    v._property.force = Vec3{0.0, 0.0, 0.0}; // reset forces
            // then compute each force in order
            for (auto &key : _order)
                if (_enabled[key]) // only compute if enabled
                {
                    _system.ensure_force_component(get(key)->name());
                    _system.zero_force_component(get(key)->name());
                    get(key)->compute();
                }
        }

        /**
         * Compute sparse Jacobian contributions from all enabled forces.
         * Each force/stress owns its face loop and emits global sparse triples.
         */
        SparseContributionList compute_J()
        {
            SparseContributionList jacobians;
            for (const auto &key : _order)
            {
                if (!_enabled.at(key))
                    continue;

                auto *force = get(key);
                if (!force)
                    continue;

                auto force_contribs = force->compute_J();
                jacobians.insert(jacobians.end(), force_contribs.begin(), force_contribs.end());
            }
            return jacobians;
        }

        /**
         * Compute sparse velocity-based Jacobian contributions from all enabled forces.
         * (Maps velocity → force, unscaled by dt)
         */
        SparseContributionList compute_all_Jvel()
        {
            SparseContributionList jvel;
            for (const auto &key : _order)
            {
                if (!_enabled.at(key))
                    continue;

                auto *force = get(key);
                if (!force)
                    continue;

                auto force_contribs = force->compute_Jvel();
                jvel.insert(jvel.end(), force_contribs.begin(), force_contribs.end());
            }
            return jvel;
        }

        /** Compute total energy from all enabled forces */
        double total_energy() const
        {
            Profiler::ScopedTimer timer("Compute energy");
            double energy = 0.0;
            for (const auto &key : _order)
            {
                if (_enabled.at(key))
                {
                    _system.ensure_energy_component(get(key)->name());
                    _system.zero_energy_component(get(key)->name());
                    energy += get(key)->energy();
                }
            }
            return energy;
        }

        /** Enable or disable a force by name */
        void set_enabled(const std::string &key, bool enabled)
        {
            if (_enabled.count(key))
                _enabled[key] = enabled;
            else
                throw std::invalid_argument("Cannot enable force. Force type not found: " + key);
        }

        // (Removed) selective recompute no longer needed under updated implicit semantics.

        /** Get a list of enabled forces */
        std::vector<std::string> get_enabled_forces() const
        {
            std::vector<std::string> enabled_forces;
            for (const auto &key : _order)
            {
                if (_enabled.at(key))
                {
                    enabled_forces.push_back(key);
                }
            }
            return enabled_forces;
        }

        StressManager *stress_manager() const { return _stress_manager; }

        void on_vertex_positions_changed()
        {
            const auto &mesh = _system.mesh();
            for (const auto &key : _order)
                if (_enabled.at(key))
                    get(key)->on_vertex_positions_changed(mesh);
        }

        void on_mesh_topology_changed()
        {
            const auto &mesh = _system.mesh();
            for (const auto &key : _order)
                if (_enabled.at(key))
                    get(key)->on_mesh_topology_changed(mesh);
            _topology_revision = mesh.topology_revision();
        }

        /** Set implicit mode on all enabled mechanics components (stresses and forces) */
        void set_all_mechanics_implicit_mode(bool implicit_mode)
        {
            if (_stress_manager)
                _stress_manager->set_all_implicit_mode(implicit_mode);

            for (const auto &force_key : get_enabled_forces())
            {
                auto *force = get(force_key);
                if (force)
                    force->set_implicit_mode(implicit_mode);
            }
        }

        /** Set implicit mode on a specific force by name or key */
        void set_implicit_mode(const std::string &name, bool implicit_mode)
        {
            auto *force = get(name);
            if (!force)
                throw std::invalid_argument("Cannot set implicit mode. Force not found: " + name);
            force->set_implicit_mode(implicit_mode);
        }

        bool is_empty() const
        {
            // Check if there are no integrators or all are disabled
            return _order.empty() || std::none_of(_order.begin(), _order.end(),
                                                  [this](const std::string &key)
                                                  { return _enabled.at(key); });
        }

        Force *get(const std::string &key) { return _factory.get(key); }
        const Force *get(const std::string &key) const { return _factory.get(key); }

    private:
        void notify_topology_change_if_needed()
        {
            if (_topology_revision != _system.mesh().topology_revision())
                on_mesh_topology_changed();
        }

        System &_system;
        StressManager *_stress_manager;
        ClassFactory<Force> _factory;
        std::vector<std::string> _order;
        std::unordered_map<std::string, bool> _enabled; // maps force type name to ID
        std::size_t _topology_revision;
    };

} // namespace AS
