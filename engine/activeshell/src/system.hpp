#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "dec_field.hpp"
#include "field_registry.hpp" // FieldRegistry, slot_ptr()
#include "json.hpp"           // nlohmann::json (single header)
#include "mesh.hpp"           // AS::Mesh template
#include "property.hpp"       // AS::Property bundle
#include "reference_metric.hpp"

namespace AS
{
    class Remeshing;

    /**
     * @brief  A thin manager that owns a mesh and can populate it from
     *         a JSON file in the format:
     *
     *         {
     *           "mesh": {
     *              "vertices": [
     *                 { "id": 0, "r": [x,y,z], "properties": {...} },
     *                 ...
     *              ],
     *              "faces": [
     *                 { "id": 0, "verts": [v0,v1,v2], "properties": {...} },
     *                 ...
     *              ]
     *           }
     *         }
     */
    class System
    {
    public:
        using MeshT = Mesh<Property>;

        using ForceCompT = std::unordered_map<std::string, std::vector<Vec3>>;
        using EnergyCompT = std::unordered_map<std::string, std::vector<double>>;
        using StressCompT = std::unordered_map<std::string, std::vector<Mat2x2>>;

        System()
        {
            init_update_tasks();
        }
        ~System() = default;

        //-----------------------------------------------------------------
        //  Load JSON file and build the mesh
        //-----------------------------------------------------------------
        void load(const std::string &);

        void set_reference_metric(int fid, const Mat2x2 &G)
        {
            if (!_mesh.validFaceIndex(fid))
                throw std::invalid_argument("set_reference_metric: invalid face index");
            assign_reference_metric(_mesh.mFaces[fid]._property, G);
        }

        //-----------------------------------------------------------------
        //  Expose mesh (const + non-const)
        //-----------------------------------------------------------------
        const MeshT &mesh() const { return _mesh; }
        MeshT &mesh() { return _mesh; }

        double compute_volume() const
        {
            double volume = 0.0;
            for (const auto &face : _mesh.mFaces)
            {
                if (!face.inUse || face.erased)
                    continue;
                const auto &he = _mesh.getHalfEdge(face.he);
                volume += face.area * face.n.dot(_mesh.getVertex(he.from).r);
            }
            return volume / 3.0; // Assuming the mesh is closed and convex
        }

        double compute_area() const
        {
            double area = 0.0;
            for (const auto &face : _mesh.mFaces)
            {
                if (!face.inUse || face.erased)
                    continue;
                area += face.area;
            }
            return area;
        }

        Vec3 compute_mean_position() const
        {
            Vec3 accum{0.0, 0.0, 0.0};
            double total_area = 0.0;
            for (const auto &vert : _mesh.mVertices)
            {
                if (!vert.inUse)
                    continue;
                accum += vert.r * vert.voro_area;
                total_area += vert.voro_area;
            }
            if (total_area == 0.0)
                return Vec3{0.0, 0.0, 0.0};
            Vec3 mean = accum / total_area;
            return mean;
        }

        void set_scalar_field_at_vertex(int vIdx, const std::string &field_name, double value)
        {
            const int slot = _fields.slot_of(field_name);
            auto ptr = slot_ptr(slot);
            auto &vertex = _mesh.getVertex(vIdx);
            vertex._property.*ptr = value;
            if (slot < kMaxScalarSlots)
                vertex._property.chems_N[slot] = value * vertex.bary_area;
        }

        int register_scalar_field(const std::string &field_name)
        {
            return _fields.add(field_name);
        }

        // Concentrations and amounts use the same lumped, linear-element mass.
        // update_mesh refreshes these areas whenever scalar fields are registered.
        void compute_scalar_amounts_from_concentration()
        {
            for (auto &v : _mesh.mVertices)
                if (v.inUse && !v.erased)
                    for (int s = 0; s < _fields.num_slots(); ++s)
                        v._property.chems_N[s] = v.bary_area * (v._property.*slot_ptr(s));
        }

        void compute_scalar_concentrations_from_amounts()
        {
            for (auto &v : _mesh.mVertices)
                if (v.inUse && !v.erased)
                    for (int s = 0; s < _fields.num_slots(); ++s)
                    {
                        if (!std::isfinite(v.bary_area) || v.bary_area <= 0.0)
                            throw std::runtime_error("Scalar transport requires positive barycentric areas");
                        v._property.*slot_ptr(s) = v._property.chems_N[s] / v.bary_area;
                    }
        }

        int register_vector_field(const std::string &field_name)
        {
            return _fields.add_vector(field_name);
        }

        void set_vector_field_at_vertex(int vIdx, const std::string &field_name, const Vec3 &value)
        {
            auto ptr = _fields.vector_ptr_of(field_name);
            _mesh.getVertex(vIdx)._property.*ptr = value;
        }

        Vec3 vector_field_at_vertex(int vIdx, const std::string &field_name) const
        {
            auto ptr = _fields.vector_ptr_of(field_name);
            return _mesh.getVertex(vIdx)._property.*ptr;
        }

        VertexScalarField vertex_scalar_field(const std::string &field_name) const
        {
            const int slot = _fields.slot_of(field_name);
            const auto ptr = slot_ptr(slot);
            std::vector<double> values;
            const auto ids = _mesh.vinvmap();
            values.reserve(ids.size());
            for (int vertex : ids)
                values.push_back(_mesh.getVertex(vertex)._property.*ptr);
            return VertexScalarField(_mesh, std::move(values));
        }

        VertexVectorField vertex_vector_field(const std::string &field_name) const
        {
            const auto ptr = _fields.vector_ptr_of(field_name);
            std::vector<Vec3> values;
            const auto ids = _mesh.vinvmap();
            values.reserve(ids.size());
            for (int vertex : ids)
                values.push_back(_mesh.getVertex(vertex)._property.*ptr);
            return VertexVectorField(_mesh, std::move(values));
        }

        void store_vertex_scalar_field(const std::string &field_name, const VertexScalarField &field)
        {
            if (field.mesh_ptr() != &_mesh ||
                field.topology_revision() != _mesh.topology_revision() ||
                field.topology_signature() != mesh_field_topology_signature(_mesh))
                throw std::invalid_argument("store_vertex_scalar_field: incompatible mesh or topology");
            const int slot = _fields.slot_of(field_name);
            const auto ptr = slot_ptr(slot);
            const auto ids = _mesh.vinvmap();
            if (field.size() != ids.size())
                throw std::invalid_argument("store_vertex_scalar_field: field has wrong size");
            for (std::size_t i = 0; i < ids.size(); ++i)
            {
                auto &vertex = _mesh.getVertex(ids[i]);
                vertex._property.*ptr = field.values()[i];
                if (slot < kMaxScalarSlots)
                    vertex._property.chems_N[slot] = field.values()[i] * vertex.bary_area;
            }
        }

        void store_vertex_vector_field(const std::string &field_name, const VertexVectorField &field)
        {
            if (field.mesh_ptr() != &_mesh ||
                field.topology_revision() != _mesh.topology_revision() ||
                field.topology_signature() != mesh_field_topology_signature(_mesh))
                throw std::invalid_argument("store_vertex_vector_field: incompatible mesh or topology");
            const auto ptr = _fields.vector_ptr_of(field_name);
            const auto ids = _mesh.vinvmap();
            if (field.size() != ids.size())
                throw std::invalid_argument("store_vertex_vector_field: field has wrong size");
            for (std::size_t i = 0; i < ids.size(); ++i)
                _mesh.getVertex(ids[i])._property.*ptr = field.values()[i];
        }

        std::pair<double, double> edge_lens() const
        {
            double min_len = std::numeric_limits<double>::max();
            double max_len = 0.0;
            bool found = false;

            for (const auto &he : _mesh.mHalfEdges)
            {
                if (!he.inUse || he.erased || he.from == invalid_index || he.to == invalid_index)
                    continue;
                if (he.pair != invalid_index && he.id > he.pair)
                    continue;
                if (!_mesh.validVertexIndex(he.from) || !_mesh.validVertexIndex(he.to))
                    continue;

                const double len = (_mesh.mVertices[he.to].r - _mesh.mVertices[he.from].r).len();
                min_len = std::min(min_len, len);
                max_len = std::max(max_len, len);
                found = true;
            }

            if (!found)
                return {0.0, 0.0};
            return {min_len, max_len};
        }

        std::pair<double, double> face_areas() const
        {
            double min_area = std::numeric_limits<double>::max();
            double max_area = 0.0;
            bool found = false;

            for (const auto &f : _mesh.mFaces)
            {
                if (!f.inUse || f.erased || f.he == invalid_index)
                    continue;

                const int he0 = f.he;
                if (!_mesh.validHalfEdgeIndex(he0))
                    continue;
                const int he1 = _mesh.mHalfEdges[he0].next;
                if (!_mesh.validHalfEdgeIndex(he1))
                    continue;
                const int he2 = _mesh.mHalfEdges[he1].next;
                if (!_mesh.validHalfEdgeIndex(he2) || _mesh.mHalfEdges[he2].next != he0)
                    continue;

                const Vec3 &p0 = _mesh.mVertices[_mesh.mHalfEdges[he0].from].r;
                const Vec3 &p1 = _mesh.mVertices[_mesh.mHalfEdges[he1].from].r;
                const Vec3 &p2 = _mesh.mVertices[_mesh.mHalfEdges[he2].from].r;
                const double area = 0.5 * (p1 - p0).cross(p2 - p0).len();
                min_area = std::min(min_area, area);
                max_area = std::max(max_area, area);
                found = true;
            }

            if (!found)
                return {0.0, 0.0};
            return {min_area, max_area};
        }

        void addVertexType(const std::string &name)
        {
            if (_vert_type_name_id.find(name) == _vert_type_name_id.end())
                _vert_type_name_id[name] = _vert_type_name_id.size();
        }
        void addFaceType(const std::string &name)
        {
            if (_face_type_name_id.find(name) == _face_type_name_id.end())
                _face_type_name_id[name] = _face_type_name_id.size();
        }
        void addEdgeType(const std::string &name)
        {
            if (_edge_type_name_id.find(name) == _edge_type_name_id.end())
                _edge_type_name_id[name] = _edge_type_name_id.size();
        }

        FieldRegistry &fields() { return _fields; }
        const FieldRegistry &fields() const { return _fields; }

        // Mark mesh-derived quantities that must be refreshed before the next use.
        void needs_update(std::initializer_list<std::string> names)
        {
            for (const auto &name : names)
                mark_pending(name);
        }

        // Register quantities that should be refreshed on every update_mesh() call
        void register_regular_updates(std::initializer_list<std::string> names)
        {
            for (const auto &name : names)
                add_regular_update(name);
        }

        void clear_regular_updates()
        {
            _regular_update_set.clear();
            _regular_updates.clear();
        }

        const std::vector<std::string> &regular_updates() const { return _regular_updates; }

        double mean_edge_length() const { return _mean_edge_length; }

        // Run only the requested update routines, respecting declared dependencies.
        // If force_all is true, every known quantity is refreshed regardless of prior requests.
        // If include_regular is true, all registered regular updates are also refreshed.
        void update_mesh(bool force_all = false, bool include_regular = true)
        {
            _mesh.update_boundary_flags();
            if (_fields.num_slots() > 0)
                mark_pending("barycentric_areas");
            if (_geometry_topology_revision != _mesh.topology_revision())
            {
                mark_pending("normals");
                mark_pending("metric_tensors");
                mark_pending("mean_edge_length");
            }

            if (force_all)
            {
                for (const auto &name : _update_order)
                    mark_pending(name);
            }
            else if (include_regular)
            {
                for (const auto &name : _regular_updates)
                    mark_pending(name);
            }

            // Reset completion flags for this update cycle
            for (auto &kv : _update_tasks)
                kv.second.completed = false;

            for (const auto &name : _update_order)
            {
                auto it = _update_tasks.find(name);
                if (it == _update_tasks.end())
                    continue;
                auto &task = it->second;
                if (!task.pending)
                    continue;

                for (const auto &dep : task.deps)
                {
                    if (!_update_tasks.at(dep).completed)
                        throw std::runtime_error("Dependency '" + dep + "' not satisfied before updating '" + name + "'");
                }

                (this->*task.fn)();
                task.pending = false;
                task.completed = true;
            }
            _geometry_topology_revision = _mesh.topology_revision();
        }

        void ensure_force_component(const std::string &name)
        {
            size_t n = _mesh.mVertices.size();
            if (n == 0)
                throw std::runtime_error("There are no vertices in the mesh. Please read the mesh before adding force components.");
            auto &buf = force_components[name];
            if (buf.size() != n)
                buf.assign(n, Vec3{0.0, 0.0, 0.0});
        }

        void ensure_energy_component(const std::string &name)
        {
            size_t n = _mesh.mVertices.size();
            if (n == 0)
                throw std::runtime_error("There are no vertices in the mesh. Please read the mesh before adding energy components.");
            auto &buf = energy_components[name];
            if (buf.size() != n)
                buf.assign(n, 0.0);
        }

        void ensure_stress_component(const std::string &name)
        {
            size_t n = _mesh.mFaces.size();
            if (n == 0)
                throw std::runtime_error("There are no faces in the mesh. Please read the mesh before adding stress components.");
            auto &buf = stress_components[name];
            if (buf.size() != n)
                buf.assign(n, Mat2x2{});
        }

        void zero_force_component(const std::string &name)
        {
            auto it = force_components.find(name);
            if (it != force_components.end())
                std::fill(it->second.begin(), it->second.end(), Vec3{0.0, 0.0, 0.0});
        }

        void zero_energy_component(const std::string &name)
        {
            auto it = energy_components.find(name);
            if (it != energy_components.end())
                std::fill(it->second.begin(), it->second.end(), 0.0);
        }

        void zero_stress_component(const std::string &name)
        {
            auto it = stress_components.find(name);
            if (it != stress_components.end())
                std::fill(it->second.begin(), it->second.end(), Mat2x2{});
        }

        const ForceCompT &get_force_components() const
        {
            return force_components;
        }

        const EnergyCompT &get_energy_components() const
        {
            return energy_components;
        }

        const StressCompT &get_stress_components() const
        {
            return stress_components;
        }

        Vec3 vertex_force_component(int vIdx, const std::string &name) const
        {
            return force_components.at(name)[vIdx];
        }

        double vertex_energy_component(int vIdx, const std::string &name) const
        {
            return energy_components.at(name)[vIdx];
        }

        Mat2x2 face_stress_component(int fIdx, const std::string &name) const
        {
            return stress_components.at(name)[fIdx];
        }

        void add_vertex_force_component(int vIdx, const std::string &name, const Vec3 &val)
        {
            force_components[name][vIdx] += val;
        }

        void add_vertex_energy_component(int vIdx, const std::string &name, double val)
        {
            energy_components[name][vIdx] += val;
        }

        void add_face_stress_component(int fIdx, const std::string &name, const Mat2x2 &val)
        {
            stress_components[name][fIdx] += val;
        }

        double simulation_time() const { return _simulation_time; }
        void set_simulation_time(double t) { _simulation_time = t; }

        void use_gk_curvature(bool use_gk) { _use_gk_curvature = use_gk; }
        bool gk_curvature() const { return _use_gk_curvature; }

        // WebShell: without this, only the curvature that the bending model needs is kept up to date
        void use_all_curvatures(bool all) { _all_curvatures = all; }

        void use_barycentric_normals(bool use_bary) { _use_barycentric_normals = use_bary; }
        bool barycentric_normals() const { return _use_barycentric_normals; }

        void set_dt(double dt) { _dt = dt; }
        double dt() const { return _dt; }

        std::size_t mesh_changed() const { return _mesh.topology_revision(); }

    private:
        friend class Remeshing;
        // Forward prepared connectivity flip from Remeshing without exposing Mesh::flip_edge_prepared publicly.
        void flip_edge_prepared(int half_edge) { _mesh.flip_edge_prepared(half_edge); }

        void update_normals()
        {
            for (auto &face : _mesh.mFaces)
            {
                if (!face.inUse || face.erased)
                    continue;
                std::tie(face.area, face.n) = _mesh.face_area_and_normal(face.id);
            }
            for (auto &vertex : _mesh.mVertices)
            {
                if (!vertex.inUse || vertex.erased)
                    continue;
                vertex.n_bary = _mesh.vertex_normal_bary(vertex.id);
                if (_all_curvatures || _use_gk_curvature || !_use_barycentric_normals) // WebShell: only what is used
                    vertex.n_mixed = _mesh.vertex_normal_mixed(vertex.id);
                if (_use_barycentric_normals)
                    vertex.n = vertex.n_bary;
                else
                    vertex.n = vertex.n_mixed;
            }
        }
        void update_gradients()
        {
            if (!_update_tasks.at("normals").completed)
                throw std::runtime_error("update_gradients: normals must be updated first");
            for (auto &v : _mesh.mVertices)
            {
                if (!v.inUse || v.erased)
                    continue;
                v.gradA = _mesh.grad_A(v.id);
                v.gradV = _mesh.grad_V(v.id);
            }
        }
        void update_curvatures()
        {
            if (!(_update_tasks.at("normals").completed && _update_tasks.at("gradients").completed))
                throw std::runtime_error("update_curvatures: normals and gradients must be updated first");
            if (!_update_tasks.at("laplacian_weights").completed)
                throw std::runtime_error("update_curvatures: laplacian_weights must be updated first when using GK curvature");
            for (auto &v : _mesh.mVertices)
            {
                if (!v.inUse || v.erased)
                    continue;
                if (_all_curvatures || _use_gk_curvature) // WebShell: only what is used
                    v.H_GK = _mesh.mean_curvature_GK(v.id);
                v.H_brakke = _mesh.mean_curvature_brakke(v.id);

                if (_use_gk_curvature)
                    v.H = v.H_GK;
                else
                    v.H = v.H_brakke;

                if (_all_curvatures) // WebShell: only what is used
                    v.K = _mesh.gaussian_curvature(v.id);
            }
        }
        void update_voronoi_areas()
        {
            if (!_update_tasks.at("normals").completed)
                throw std::runtime_error("update_voronoi_areas: normals must be updated first");
            for (auto &v : _mesh.mVertices)
            {
                if (!v.inUse || v.erased)
                    continue;
                v.voro_area = _mesh.vertex_voronoi_dual_area(v.id);
            }
        }
        void update_bary_areas()
        {
            if (!_update_tasks.at("normals").completed)
                throw std::runtime_error("update_bary_areas: normals must be updated first");
            for (auto &v : _mesh.mVertices)
            {
                if (!v.inUse || v.erased)
                    continue;
                v.bary_area = _mesh.vertex_barycentric_dual_area(v.id);
            }
        }

        void update_laplacian_weights()
        {
            for (auto &he : _mesh.mHalfEdges)
            {
                if (!he.inUse || he.erased)
                    continue;
                int pair_idx = _mesh.halfEdgePair(he.id);
                if (pair_idx == invalid_index)
                {
                    // boundary, but still compute cotangent weight
                    he.laplace_weight = _mesh.laplace_weights(he.id);
                    continue;
                }

                if (pair_idx < 0 || pair_idx >= static_cast<int>(_mesh.mHalfEdges.size()) ||
                    !_mesh.mHalfEdges[pair_idx].inUse)
                {
                    he.laplace_weight = _mesh.laplace_weights(he.id);
                    continue;
                }

                auto &hep = _mesh.getHalfEdge(pair_idx);
                if (hep.id > he.id)
                    continue; // only compute once per pair

                double w = _mesh.laplace_weights(he.id);
                he.laplace_weight = w;
                hep.laplace_weight = w;
            }
        }

        void update_metric_tensors()
        {
            for (auto &f : _mesh.mFaces)
            {
                if (!f.inUse || f.erased)
                    continue;
                f.g = _mesh.get_metric_tensor(f.id);
            }
        }

        void update_mean_edge_length()
        {
            _mean_edge_length = _mesh.mean_edge_length();
        }

        using UpdateFn = void (System::*)();

        struct UpdateTask
        {
            UpdateFn fn;
            std::vector<std::string> deps;
            bool pending = false;
            bool completed = false;
        };

        void init_update_tasks()
        {
            _update_order = {"normals", "gradients", "voronoi_areas", "barycentric_areas", "laplacian_weights", "curvatures", "metric_tensors", "mean_edge_length"};

            _update_tasks = {
                {"normals", {&System::update_normals, {}, false, false}},
                {"gradients", {&System::update_gradients, {"normals"}, false, false}},
                {"voronoi_areas", {&System::update_voronoi_areas, {"normals"}, false, false}},
                {"barycentric_areas", {&System::update_bary_areas, {"normals"}, false, false}},
                {"laplacian_weights", {&System::update_laplacian_weights, {}, false, false}},
                {"curvatures", {&System::update_curvatures, {"normals", "gradients"}, false, false}},
                {"metric_tensors", {&System::update_metric_tensors, {}, false, false}},
                {"mean_edge_length", {&System::update_mean_edge_length, {}, false, false}}};
        }

        void mark_pending(const std::string &name)
        {
            auto it = _update_tasks.find(name);
            if (it == _update_tasks.end())
                throw std::runtime_error("Unknown update target '" + name + "'");
            if (it->second.pending)
                return;

            it->second.pending = true;
            for (const auto &dep : it->second.deps)
                mark_pending(dep);
        }

        void add_regular_update(const std::string &name)
        {
            if (_update_tasks.find(name) == _update_tasks.end())
                throw std::runtime_error("Unknown update target '" + name + "'");
            if (_regular_update_set.insert(name).second)
                _regular_updates.push_back(name);
        }

        void load_impl(const std::string &filename);
        MeshT _mesh;
        std::size_t _geometry_topology_revision = std::numeric_limits<std::size_t>::max();

        std::unordered_map<std::string, int> _vert_type_name_id; // maps vertex type name to ID
        std::unordered_map<std::string, int> _face_type_name_id; // maps face type name to ID
        std::unordered_map<std::string, int> _edge_type_name_id; // maps edge type name to ID

        ForceCompT force_components;
        EnergyCompT energy_components;
        StressCompT stress_components;
        FieldRegistry _fields; // shared registry for scalar fields (phi, psi, ...)

        std::unordered_map<std::string, UpdateTask> _update_tasks;
        std::vector<std::string> _update_order;
        std::unordered_set<std::string> _regular_update_set;
        std::vector<std::string> _regular_updates;

        double _simulation_time = 0.0;
        double _mean_edge_length = 1.0;

        bool _use_gk_curvature = false;
        bool _all_curvatures = true;
        bool _use_barycentric_normals = true; // if false, use mixed-area normals by default

        double _dt = 0.0; // Simulation time step
    };

} // namespace AS
