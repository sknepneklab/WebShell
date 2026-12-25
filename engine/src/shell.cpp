/* This file is part of WebShell. */

#include "shell.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>

#include "constraint_manager.hpp"
#include "constraint_volume.hpp"
#include "force_bending_GK.hpp"
#include "force_bending_sn.hpp"
#include "force_bending_star_perp.hpp"
#include "force_harmonic.hpp"
#include "force_tangent_stress.hpp"
#include "integrator_brownian.hpp"
#include "integrator_fire.hpp"
#include "mechanics_manager.hpp"
#include "reference_metric.hpp"
#include "remeshing.hpp"
#include "stress_cauchy_green.hpp"
#include "stress_manager.hpp"
#include "stress_neo_hookean.hpp"
#include "system.hpp"

namespace webshell
{
  using AS::invalid_index;
  using Mesh = AS::System::MeshT;
  using Table = std::map<std::string, std::map<std::string, double>>;

  namespace
  {
    const double PI = std::acos(-1.0), KAPPA = 1.0;
    const std::string STRETCH = "stretching", BEND = "bending", VOLUME = "volume";
    constexpr int LOOK = 10;                         // steps between two looks at the forces
    constexpr int GROW = 5;                          // steps between two small pieces of growth
    constexpr double SLACK = 0.1;                    // of the rule for flips, see ActiveShells' Remeshing::Params

    template <typename T> bool alive(const T& t) { return t.inUse && !t.erased; }

    /** Eigenvalues of a symmetric matrix, the smallest one first */
    std::array<double, 3> eigenvalues(double xx, double yy, double zz, double xy, double xz, double yz)
    {
      double q = (xx + yy + zz) / 3, p = std::sqrt(((xx - q) * (xx - q) + (yy - q) * (yy - q) + (zz - q) * (zz - q) + 2 * (xy * xy + xz * xz + yz * yz)) / 6);
      if (p <= 1e-300) return {q, q, q};
      double a = (xx - q) / p, b = (yy - q) / p, c = (zz - q) / p, d = xy / p, e = xz / p, f = yz / p;
      double r = std::clamp((a * (b * c - f * f) - d * (d * c - f * e) + e * (d * f - b * e)) / 2, -1.0, 1.0), phi = std::acos(r) / 3;
      double large = q + 2 * p * std::cos(phi), small = q + 2 * p * std::cos(phi + 2 * PI / 3);
      return {small, 3 * q - large - small, large};
    }
  }

  struct Shell::Parts
  {
    AS::System system;
    AS::ChemistryManager none;                       // there is no chemistry here, but integrators ask for it
    std::unique_ptr<AS::StressManager> stresses;
    std::unique_ptr<AS::MechanicsManager> mechanics;
    std::unique_ptr<AS::ConstraintManager> constraints;
    std::unique_ptr<AS::Integrator> integrator;
    AS::FireIntegrator* fire = nullptr;              // the same one, if it is of this kind
    std::unique_ptr<AS::Remeshing> remeshing;

    Mesh& mesh() { return system.mesh(); }
  };

  Shell::Shell() { load(sphere(3, 3)); }
  Shell::~Shell() = default;

  // ---------------------------------------------------------------------------------------------------- making a shell

  void Shell::build(const Surface& s)
  {
    const std::size_t N = s.r.size();
    if (N > static_cast<std::size_t>(MOST)) throw std::invalid_argument("A shell can have at most " + std::to_string(MOST) + " vertices here.");
    if (N < 4 || s.rest.size() != s.faces.size()) throw std::invalid_argument("This shell is not complete.");
    auto parts = std::make_unique<Parts>();
    Mesh& mesh = parts->mesh();
    for (std::size_t i = 0; i < N; i++)
    {
      for (int k = 0; k < 3; k++) if (!std::isfinite(s.r[i][k])) throw std::invalid_argument("A vertex has no place.");
      auto& v = mesh.mVertices[mesh.addVertex(s.r[i])];
      v.fixed = i < s.held.size() && s.held[i];
      if (i < s.home.size()) v._property.U = s.home[i];
      if (i < s.grown.size()) v._property.V = {s.grown[i], 0.0, 0.0};
      if (i < s.velocity.size()) v._property.vel = s.velocity[i];
    }
    for (std::size_t f = 0; f < s.faces.size(); f++)
    {
      for (int v : s.faces[f]) if (v < 0 || v >= static_cast<int>(N)) throw std::invalid_argument("A triangle has a corner that does not exist.");
      int id = mesh.addFace(std::vector<int>(s.faces[f].begin(), s.faces[f].end()));
      parts->system.set_reference_metric(id, AS::metric_from_squared_lengths(s.rest[f][0], s.rest[f][2], s.rest[f][1]));
    }
    for (const auto& v : mesh.mVertices) if (v.he == invalid_index) throw std::invalid_argument("A vertex belongs to no triangle.");
    AS::Remeshing::Params rules;
    rules.equiangulate_slack = SLACK;
    parts->remeshing = std::make_unique<AS::Remeshing>(parts->system, rules);
    parts->system.update_mesh(true);
    _p = std::move(parts);
    _kind = s.kind;
    _size = s.size;
    _grabbed = -1;
    _settling = 0;
    touch();
    assemble();
  }

  void Shell::load(const Surface& s)
  {
    build(s);
    _first_volume = !s.closed() ? 0 : s.volume > 0 ? s.volume : _p->system.compute_volume();
    _first_area = 0;
    for (const auto& f : _p->mesh().mFaces) _first_area += f._property.A0;
    // The size stands for the shell as it was made, before anything has grown
    double factor = 0, weight = 0;
    for (const auto& f : _p->mesh().mFaces)
      for (int v : _p->mesh().face_vertices(f.id)) { factor += f._property.A0 * std::exp(-2 * _p->mesh().mVertices[v]._property.V[0]);  weight += f._property.A0; }
    _first_area = s.area > 0 ? s.area : _first_area * factor / weight;
    _volume_now = 1;
    _steps = 0;
    _counts = {};
    _message.clear();
    assemble();
  }

  void Shell::restore(const Surface& s)
  {
    build(s);
    _message.clear();
  }

  Surface Shell::surface() const
  {
    const Mesh& mesh = _p->mesh();
    Surface s;
    s.kind = _kind;
    s.size = _size;
    s.volume = _first_volume;
    s.area = _first_area;
    std::vector<int> number(mesh.mVertices.size(), -1);
    for (const auto& v : mesh.mVertices)
      if (alive(v))
      {
        number[v.id] = static_cast<int>(s.r.size());
        s.r.push_back(v.r);
        s.home.push_back(v._property.U);
        s.grown.push_back(v._property.V[0]);
        s.held.push_back(v.fixed && v.id != _grabbed);
        s.velocity.push_back(v._property.vel);
      }
    for (const auto& f : mesh.mFaces)
      if (alive(f))
      {
        auto corners = mesh.face_vertices(f.id);
        for (int& c : corners) c = number[c];
        s.faces.push_back(corners);
        s.rest.push_back(AS::squared_edge_lengths(f._property.G).in_cycle_order());
      }
    return s;
  }

  // ----------------------------------------------------------------------------------------------- forces and settings

  void Shell::settings(const Settings& s)
  {
    if (!(s.gamma >= 0) || !std::isfinite(s.gamma)) throw std::invalid_argument("The Föppl–von Kármán number cannot be negative.");
    if (!(s.poisson > -1 && s.poisson < 1)) throw std::invalid_argument("Poisson's ratio of a sheet is between -1 and 1.");
    if (!(s.longest > 2 * s.shortest * 0.99) && s.remesh) throw std::invalid_argument("The longest edge must be at least twice as long as the shortest one, or edges are split and removed in turns.");
    if (!(s.volume > 0.02)) throw std::invalid_argument("Some volume must be left.");
    // Names are checked before anything is taken apart: settings that are refused leave the shell as it was
    auto known = [](const std::string& name, std::initializer_list<const char*> names, const std::string& what)
    {
      for (const char* n : names) if (name == n) return;
      throw std::invalid_argument("There is no " + what + " called " + name + ".");
    };
    known(s.stretching, {"springs", "cauchy_green", "neo_hookean"}, "stretching model");
    known(s.bending, {"normals", "area_gradient", "laplacian", "none"}, "bending model");
    known(s.method, {"fire", "brownian"}, "method");
    known(s.where, {"everywhere", "centre", "rim"}, "place for growth");
    if (!(s.step > 0 && s.tolerance > 0 && s.temperature >= 0)) throw std::invalid_argument("The step and the tolerance have to be positive, and the temperature cannot be negative.");
    if (!(s.edge > 0 && s.shortest > 0 && s.remesh_every > 0)) throw std::invalid_argument("Edges need a positive length.");
    if (!(s.growth_limit > 0 && s.spot > 0) || !std::isfinite(s.growth_rate) || !std::isfinite(s.curvature)) throw std::invalid_argument("This growth is not possible.");
    const bool starts = s.keep_volume && !_settings.keep_volume && _kind == Surface::Kind::SPHERE;
    _settings = s;
    _growing = s.grow;
    if (starts) _volume_now = _p->system.compute_volume() / _first_volume;
    assemble();
  }

  void Shell::assemble()
  {
    Parts& p = *_p;
    const Settings& s = _settings;
    _Y = s.gamma * KAPPA / (_size * _size);
    touch();
    p.integrator.reset();
    p.fire = nullptr;
    p.constraints.reset();
    p.mechanics.reset();
    p.stresses.reset();
    p.system.use_gk_curvature(s.bending == "laplacian");
    p.system.use_all_curvatures(false);

    p.stresses = std::make_unique<AS::StressManager>(p.system);
    p.mechanics = std::make_unique<AS::MechanicsManager>(p.system, *p.stresses);
    if (s.stretching == "springs") { synchronise_springs();  p.mechanics->add("harmonic", Table{{"", {{"k", std::sqrt(3.0) / 2 * _Y}, {"use_edge_l0", 1}}}}, STRETCH); }
    else
    {
      if (s.stretching == "cauchy_green") p.stresses->add("cauchy_green", Table{{"", {{"Y", _Y}, {"nu", s.poisson}}}}, STRETCH);
      else if (s.stretching == "neo_hookean") p.stresses->add("neo_hookean", Table{{"", {{"mu", _Y / (2 * (1 + s.poisson))}, {"kappa", _Y * s.poisson / (1 - s.poisson * s.poisson)}}}}, STRETCH);
      else throw std::invalid_argument("There is no stretching model called " + s.stretching + ".");
      p.mechanics->add("tangent_stress", Table{}, STRETCH);
    }
    // ActiveShells measures curvature as (c1 + c2)/2, and its sign is the opposite one in the Laplacian of the places
    const double H0 = s.curvature / _size;
    if (s.bending == "normals") p.mechanics->add("bending_sn", Table{{"", {{"kappa", 2 / std::sqrt(3.0) * KAPPA}}}}, BEND);
    else if (s.bending == "area_gradient") p.mechanics->add("bending_star_perp", Table{{"", {{"kappa", 4 * KAPPA}, {"H0", H0}}}}, BEND);
    else if (s.bending == "laplacian") p.mechanics->add("bending_GK", Table{{"", {{"kappa", 4 * KAPPA}, {"H0", -H0}}}}, BEND);
    else if (s.bending != "none") throw std::invalid_argument("There is no bending model called " + s.bending + ".");

    // Only what these models need is found again at every step
    p.system.clear_regular_updates();
    p.system.register_regular_updates({"normals"});
    if (s.stretching != "springs") p.system.register_regular_updates({"metric_tensors"});
    if (s.bending == "area_gradient" || s.bending == "laplacian") p.system.register_regular_updates({"gradients", "barycentric_areas", "laplacian_weights", "curvatures"});
    if (s.bending == "laplacian") p.system.register_regular_updates({"voronoi_areas"});

    p.constraints = std::make_unique<AS::ConstraintManager>(p.system);
    if (s.keep_volume && _kind == Surface::Kind::SPHERE)
    {
      const double exact = 1e-9 * _first_volume;
      p.constraints->set_tolerance(exact);
      p.constraints->add("volume", {{"target", _volume_now * _first_volume}, {"tolerance", exact}}, VOLUME);
    }

    if (s.method == "fire")
    {
      auto fire = std::make_unique<AS::FireIntegrator>(p.system, p.mechanics.get(), &p.none, AS::IntegratorParamTable{{"dt_max", s.step}});
      p.fire = fire.get();
      p.integrator = std::move(fire);
      p.integrator->set_time_step(0.3 * s.step);
      p.integrator->set_constraint_manager(p.constraints.get());
    }
    else if (s.method == "brownian")
    {
      AS::BrownianIntegrator::Params b;
      b.seed = 1 + static_cast<int>(_steps % 1000000);
      b.T = s.temperature;
      b.normalise_friction = false;
      p.integrator = std::make_unique<AS::BrownianIntegrator>(p.system, p.mechanics.get(), &p.none, b);
    }
    else throw std::invalid_argument("There is no method called " + s.method + ".");
    hold_rim();
    p.system.update_mesh();
    add_masses();
  }

  void Shell::hold_rim()
  {
    for (auto& v : _p->mesh().mVertices) if (alive(v) && v.id != _grabbed) v.fixed = _settings.rim_held && v.boundary;
  }

  void Shell::synchronise_springs()
  {
    Mesh& mesh = _p->mesh();
    for (const auto& f : mesh.mFaces)
      if (alive(f))
      {
        const auto edges = mesh.face_half_edges(f.id);
        const auto lengths = AS::squared_edge_lengths(f._property.G).in_cycle_order();
        for (int k = 0; k < 3; k++) mesh.mHalfEdges[edges[k]]._property.l0 = std::sqrt(lengths[k]);
      }
  }

  /** The mass of a vertex is the stiffness it feels when its neighbours do not move. All of them then vibrate equally
      fast, and one time step is right for the whole shell. The masses have no influence on the result. */
  void Shell::add_masses()
  {
    _touched = true;
    Mesh& mesh = _p->mesh();
    std::vector<double> stretching(mesh.mVertices.size(), 0.0), bending(mesh.mVertices.size(), 0.0), area(mesh.mVertices.size(), 0.0);
    for (const auto& f : mesh.mFaces)
    {
      if (!alive(f)) continue;
      const auto v = mesh.face_vertices(f.id);
      const auto rest = AS::squared_edge_lengths(f._property.G).in_cycle_order();
      double strain = 1;
      std::array<double, 3> now;
      for (int k = 0; k < 3; k++) { now[k] = (mesh.mVertices[v[(k + 1) % 3]].r - mesh.mVertices[v[k]].r).len2();  strain = std::max(strain, now[k] / rest[k]); }
      const double A = std::max(f.area, 1e-3 * (now[0] + now[1] + now[2]));
      for (int k = 0; k < 3; k++)
      {
        stretching[v[k]] += strain * rest[(k + 1) % 3] / (4 * f._property.A0);
        bending[v[k]] += now[(k + 1) % 3] / (4 * A);
        area[v[k]] += A / 3;
      }
    }
    const double kappa = _settings.bending == "none" ? 0 : KAPPA;
    for (auto& v : mesh.mVertices)
      if (alive(v)) v._property.mass = std::max(1e-12, 1.5 * _Y * stretching[v.id] + 2.25 * kappa * bending[v.id] * bending[v.id] / area[v.id]);
    if (_settings.method == "brownian")
    {
      double most = 0;
      for (const auto& v : mesh.mVertices) if (alive(v)) most = std::max(most, v._property.mass);
      _p->integrator->set_time_step(0.3 * _settings.step / most);
    }
  }

  void Shell::topology_changed()
  {
    touch();
    if (_settings.stretching == "springs") synchronise_springs();
    _p->system.update_mesh();
    hold_rim();
    add_masses();
  }

  // ----------------------------------------------------------------------------------------------------------- running

  double Shell::residual() const
  {
    double most = 0;
    for (const auto& v : _p->mesh().mVertices) if (alive(v) && !v.fixed) most = std::max(most, v._property.force.len() / v._property.mass);
    return most;
  }

  int Shell::run(int steps)
  {
    _message.clear();
    if (_finished) return 0;
    const Surface before = surface();
    const long first = _steps;
    try
    {
      for (int done = 0; done < steps; done++)
      {
        const bool growing = grow_step(), moving = volume_step();
        if (_p->fire) _p->fire->reuse_forces(!_touched);
        _p->integrator->apply();
        _touched = false;
        if (_grabbed >= 0) stay();
        _steps++;
        if (_settings.remesh && _steps % _settings.remesh_every == 0) remesh();
        if (_steps % LOOK) continue;
        const double left = residual();
        if (!std::isfinite(left)) throw std::runtime_error("The forces have become too large.");
        if (_steps % (5 * LOOK) == 0) add_masses();
        if (_settling > 0) { _settling--;  equalise(); }    // some edges near sharp tips can only be flipped now
        const bool quiet = _settings.method == "fire" || _settings.temperature == 0;
        if (quiet && !growing && !moving && left < _settings.tolerance && _grabbed < 0 && !(_settings.remesh && remesh() > 0))
        {
          _finished = true;
          _message = "The shell is at rest.";
          break;
        }
      }
      // Forces add up to zero, but rounding errors do not
      Mesh& mesh = _p->mesh();
      Vec3 middle{0.0, 0.0, 0.0};
      double number = 0;
      bool held = false;
      for (const auto& v : mesh.mVertices) if (alive(v)) { middle += v.r;  number++;  held = held || v.fixed; }
      if (!held) for (auto& v : mesh.mVertices) if (alive(v)) v.r -= middle / number;
    }
    catch (const std::exception& e)
    {
      const long done = _steps;
      const std::string problem = e.what();
      restore(before);
      _steps = first;
      _message = problem.empty() ? "The shell cannot follow." : problem;
      return static_cast<int>(std::min<long>(done - first, steps - 1));
    }
    return static_cast<int>(_steps - first);
  }

  /** While one vertex is held, the middle of the shell stays where it was. A free shell would only follow the hand. */
  void Shell::stay()
  {
    Vec3 drift{0.0, 0.0, 0.0}, velocity{0.0, 0.0, 0.0};
    double all = 0, free = 0;
    Mesh& mesh = _p->mesh();
    for (const auto& v : mesh.mVertices)
      if (alive(v)) { drift += v.r - _anchor;  all++;  if (!v.fixed) { velocity += v._property.vel;  free++; } }
    if (free < 0.5 * all) return;
    drift = drift / free;
    velocity = velocity / free;
    for (auto& v : mesh.mVertices) if (alive(v) && !v.fixed) { v.r -= drift;  v._property.vel -= velocity; }
    _p->system.update_mesh();
    _touched = true;
  }

  bool Shell::volume_step()
  {
    if (!_settings.keep_volume || _kind != Surface::Kind::SPHERE) return false;
    const double left = _settings.volume - _volume_now, most = _settings.volume_rate / 1e4;
    if (left == 0) return false;
    _volume_now = std::abs(left) <= most ? _settings.volume : _volume_now + std::copysign(most, left);
    _p->constraints->set_params(VOLUME, {{"target", _volume_now * _first_volume}});
    return true;
  }

  // ----------------------------------------------------------------------------------------------------------- growing

  double Shell::growth_profile(const Vec3& home) const
  {
    if (_settings.where == "everywhere") return 1;
    double d = _kind == Surface::Kind::SPHERE ? std::acos(std::clamp(home.normalized()[2], -1.0, 1.0)) / (PI / 2) : _kind == Surface::Kind::DISC ? home.len() : std::abs(home[1]);
    if (_settings.where == "rim") d = _kind == Surface::Kind::SPHERE ? std::abs(1 - d) : std::max(0.0, 1 - d);
    else if (_settings.where != "centre") throw std::invalid_argument("A shell cannot grow at the place " + _settings.where + ".");
    return std::exp(-d * d / (_settings.spot * _settings.spot));
  }

  bool Shell::grow_step()
  {
    if (!_settings.grow || _steps % GROW) return _settings.grow && _growing;
    Mesh& mesh = _p->mesh();
    std::vector<double> amount(mesh.mVertices.size(), 0.0);
    const double rate = GROW * _settings.growth_rate / 1e4, limit = std::log(_settings.growth_limit);
    double most = 0;
    for (const auto& v : mesh.mVertices)
      if (alive(v))
      {
        const double p = growth_profile(v._property.U);
        amount[v.id] = std::clamp(p * limit - v._property.V[0], 0.0, p * rate);
        if (p > 0.05) most = std::max(most, amount[v.id] / p);
      }
    _growing = most > 1e-9;
    if (_growing) grow_by(amount);
    return _growing;
  }

  /** Every edge at rest becomes longer by the mean of the growth at its ends. Both triangles at an edge agree about its
      length, so the shape at rest stays a surface that could be glued from flat triangles. */
  void Shell::grow_by(const std::vector<double>& amount)
  {
    Mesh& mesh = _p->mesh();
    std::vector<double> length(mesh.mHalfEdges.size(), 0.0);
    for (const auto& f : mesh.mFaces)
      if (alive(f))
      {
        const auto edges = mesh.face_half_edges(f.id);
        const auto rest = AS::squared_edge_lengths(f._property.G).in_cycle_order();
        for (int k = 0; k < 3; k++) length[edges[k]] = rest[k];
      }
    for (const auto& h : mesh.mHalfEdges) if (alive(h) && h.pair != invalid_index && h.pair < h.id) length[h.id] = length[h.pair];
    for (const auto& h : mesh.mHalfEdges) if (alive(h)) length[h.id] *= std::exp(amount[h.from] + amount[h.to]);
    std::vector<std::pair<int, AS::ReferenceMetric>> metrics;
    for (const auto& f : mesh.mFaces)
      if (alive(f))
      {
        const auto e = mesh.face_half_edges(f.id);
        const double a = length[e[0]], b = length[e[1]], c = length[e[2]], sixteen = 2 * (a * b + b * c + c * a) - a * a - b * b - c * c;
        if (!(sixteen > 1e-3 * (a + b + c) * (a + b + c)))
          throw std::runtime_error("Growth is too uneven for these triangles. Remesh more often, refine the shell, or let a wider part grow.");
        metrics.emplace_back(f.id, AS::checked_reference_metric(AS::metric_from_squared_lengths(a, c, b)));
      }
    for (const auto& [id, m] : metrics) { auto& f = mesh.mFaces[id]._property;  f.G = m.G;  f.Ginv = m.Ginv;  f.A0 = m.area; }
    for (auto& v : mesh.mVertices) if (alive(v)) v._property.V[0] += amount[v.id];
    if (_settings.stretching == "springs") synchronise_springs();
    touch();
  }

  // -------------------------------------------------------------------------------------------------------- remeshing

  /** One for equal sides, zero for a triangle without area */
  double Shell::quality(int face) const
  {
    const Mesh& mesh = _p->mesh();
    const auto v = mesh.face_vertices(face);
    const Vec3 &a = mesh.mVertices[v[0]].r, &b = mesh.mVertices[v[1]].r, &c = mesh.mVertices[v[2]].r;
    return 2 * std::sqrt(3.0) * (b - a).cross(c - a).len() / ((b - a).len2() + (c - b).len2() + (a - c).len2());
  }

  /** Edges inside that are longer (or shorter) than a length, the most extreme ones first */
  std::vector<int> Shell::edges_beyond(double length, bool longer) const
  {
    const Mesh& mesh = _p->mesh();
    std::vector<std::pair<double, int>> found;
    for (const auto& h : mesh.mHalfEdges)
      if (alive(h) && h.pair != invalid_index && h.id < h.pair)
      {
        const double l = mesh.edge_length(h.id);
        if (longer ? l > length : l < length) found.emplace_back(longer ? -l : l, h.id);
      }
    std::sort(found.begin(), found.end());
    std::vector<int> ids;
    for (const auto& f : found) ids.push_back(f.second);
    return ids;
  }

  /** Remeshing::split_edges_longer_than and remove_edges_shorter_than can undo each other for ever, because a split
      also makes two short edges across, and a collapse makes others longer. Here an edge is left alone if that would
      happen. The change itself, with the shape at rest, is made by ActiveShells. */
  int Shell::split_long(double length)
  {
    const double low = _settings.shortest * _settings.edge;
    int n = split_rim(length), done = 1;
    for (int round = 0; round < 10 && done; round++)
    {
      done = 0;
      for (int id : edges_beyond(length, true))
      {
        const Mesh& mesh = _p->mesh();
        const auto& h = mesh.mHalfEdges[id];
        if (!alive(h) || h.pair == invalid_index || mesh.edge_length(id) <= length) continue;
        // The strain has no limit where a single point is pulled: finer triangles would only show more of it.
        if (_grabbed >= 0 && (h.from == _grabbed || h.to == _grabbed || mesh.opposite_vertex(id).id == _grabbed || mesh.opposite_vertex(h.pair).id == _grabbed)) continue;
        const Vec3 middle = 0.5 * (mesh.mVertices[h.from].r + mesh.mVertices[h.to].r);
        if (std::min((mesh.opposite_vertex(id).r - middle).len(), (mesh.opposite_vertex(h.pair).r - middle).len()) < low) continue;
        if (_p->remeshing->split_edge(id) != invalid_index) done++;
      }
      n += done;
      if (size() > MOST) throw std::runtime_error("This shell has reached the largest number of vertices, " + std::to_string(MOST) + ".");
    }
    _counts.splits += n;
    if (n) topology_changed();
    return n;
  }

  int Shell::collapse_short(double length)
  {
    const double high = _settings.longest * _settings.edge;
    int n = 0, done = 1;
    for (int round = 0; round < 10 && done; round++)
    {
      done = 0;
      for (int id : edges_beyond(length, false))
      {
        const Mesh& mesh = _p->mesh();
        const auto& h = mesh.mHalfEdges[id];
        if (!alive(h) || h.pair == invalid_index || mesh.edge_length(id) >= length) continue;
        for (const auto& [keep, remove] : {std::pair<int, int>{h.from, h.to}, std::pair<int, int>{h.to, h.from}})
        {
          double most = 0;
          for (int j : mesh.vertex_neighbors(remove)) if (j != keep) most = std::max(most, (mesh.mVertices[j].r - mesh.mVertices[keep].r).len());
          if (most > high || remove == _grabbed) continue;
          // ActiveShells makes no triangle worse than a fixed limit. Where there is a worse one already, a change for
          // the better is enough, or the mesh would be stuck.
          double worst = 1;
          for (int v : {keep, remove}) for (int i : mesh.vertex_he_ring(v)) if (mesh.mHalfEdges[i].face != invalid_index) worst = std::min(worst, quality(mesh.mHalfEdges[i].face));
          const double usual = _p->remeshing->params().min_triangle_quality;
          _p->remeshing->set_min_triangle_quality(std::min(usual, 1.5 * worst));
          const bool removed = _p->remeshing->remove_edge(id, keep);
          _p->remeshing->set_min_triangle_quality(usual);
          if (removed) { done++;  break; }
        }
      }
      n += done;
    }
    _counts.collapses += n;
    if (n) topology_changed();
    return n;
  }

  int Shell::equalise()
  {
    int n = _p->remeshing->equiangulate();
    _counts.flips += n;
    if (n) topology_changed();
    return n;
  }

  /** The same steps in the same order as Remeshing::fix_mesh, but counted, and with edges at the rim */
  int Shell::remesh()
  {
    const double low = _settings.shortest * _settings.edge, high = _settings.longest * _settings.edge;
    _p->system.needs_update({"mean_edge_length"});
    _p->system.update_mesh();
    if (_p->system.mean_edge_length() > 0.87 * high) return refine();    // all of it is too coarse
    int n = split_long(high) + collapse_short(low), flips = equalise();
    if (flips) n += flips + collapse_short(low);
    return n;
  }

  int Shell::refine()
  {
    const int before = size();
    if (3 * before > MOST) throw std::runtime_error("A finer shell would have more than " + std::to_string(MOST) + " vertices.");
    const double edge = _p->mesh().mean_edge_length();
    _p->remeshing->refine();
    if (_kind != Surface::Kind::SPHERE) { split_rim(0.75 * edge);  _p->remeshing->equiangulate(); }
    topology_changed();
    _settling = 5;
    _counts.splits += size() - before;
    return size() - before;
  }

  /** ActiveShells leaves edges at the rim alone. Here they are cut in half together with the triangle behind them. */
  int Shell::split_rim(double length)
  {
    if (_kind == Surface::Kind::SPHERE) return 0;
    int n = 0;
    for (int round = 0; round < 8; round++)
    {
      Surface s = surface();
      std::map<std::pair<int, int>, int> sides;
      for (const auto& f : s.faces) for (int k = 0; k < 3; k++) sides[std::minmax(f[k], f[(k + 1) % 3])]++;
      const std::size_t faces = s.faces.size();
      int cut = 0;
      for (std::size_t f = 0; f < faces; f++)
      {
        const auto c = s.faces[f];
        const auto rest = s.rest[f];
        int best = -1;
        double most = length * length;
        for (int k = 0; k < 3; k++)
          if (sides[std::minmax(c[k], c[(k + 1) % 3])] == 1)
          {
            double l = (s.r[c[(k + 1) % 3]] - s.r[c[k]]).len2();
            if (l > most) { most = l;  best = k; }
          }
        if (best < 0) continue;
        const int a = c[best], b = c[(best + 1) % 3], top = c[(best + 2) % 3], middle = static_cast<int>(s.r.size());
        const double ab = rest[best], bt = rest[(best + 1) % 3], ta = rest[(best + 2) % 3], half = ab / 4, up = (2 * bt + 2 * ta - ab) / 4;
        s.r.push_back(0.5 * (s.r[a] + s.r[b]));
        s.home.push_back(0.5 * (s.home[a] + s.home[b]));
        s.grown.push_back(0.5 * (s.grown[a] + s.grown[b]));
        s.velocity.push_back(0.5 * (s.velocity[a] + s.velocity[b]));
        s.held.push_back(s.held[a] && s.held[b]);
        s.faces[f] = {a, middle, top};
        s.rest[f] = {half, up, ta};
        s.faces.push_back({middle, b, top});
        s.rest.push_back({half, bt, up});
        cut++;
      }
      if (!cut) break;
      n += cut;
      const int grabbed = _grabbed;
      const bool finished = _finished;
      if (grabbed >= 0) break;                       // numbers would change under the hand
      build(s);
      _finished = finished;
    }
    return n;
  }

  int Shell::edge_between(int a, int b) const
  {
    const Mesh& mesh = _p->mesh();
    const auto ids = mesh.vinvmap();
    if (a < 0 || b < 0 || a >= static_cast<int>(ids.size()) || b >= static_cast<int>(ids.size())) throw std::invalid_argument("There is no such vertex.");
    int h = mesh.getHE_from_vertices(ids[a], ids[b]);
    if (h == invalid_index) h = mesh.getHE_from_vertices(ids[b], ids[a]);
    if (h == invalid_index) throw std::invalid_argument("These two vertices are not neighbours.");
    return h;
  }

  void Shell::split(int a, int b)
  {
    const int h = edge_between(a, b);
    if (_p->mesh().mHalfEdges[h].pair == invalid_index) throw std::runtime_error("This edge is at the rim. Only edges inside can be split by hand.");
    if (_p->remeshing->split_edge(h) == invalid_index) throw std::runtime_error("This edge cannot be split, because a triangle would become too thin.");
    _counts.splits++;
    topology_changed();
  }

  void Shell::collapse(int a, int b)
  {
    const int h = edge_between(a, b);
    if (_p->mesh().mHalfEdges[h].pair == invalid_index) throw std::runtime_error("This edge is at the rim. Only edges inside can be removed.");
    if (!_p->remeshing->remove_edge(h)) throw std::runtime_error("This edge cannot be removed. A triangle would become too thin or fold over, or the rim would change.");
    _counts.collapses++;
    topology_changed();
  }

  void Shell::flip(int a, int b)
  {
    const int h = edge_between(a, b);
    if (_p->mesh().mHalfEdges[h].pair == invalid_index) throw std::runtime_error("This edge is at the rim. Only edges inside can be flipped.");
    if (!_p->mesh().check_if_edge_flippable(h)) throw std::runtime_error("This edge cannot be flipped. The new triangles would fold over, or the new edge is there already.");
    if (!_p->remeshing->flip_edge(h)) throw std::runtime_error("This edge cannot be flipped, because the two triangles do not make a convex shape when they are at rest.");
    _counts.flips++;
    topology_changed();
  }

  // ---------------------------------------------------------------------------------------------------------- by hand

  void Shell::shake(double amount, unsigned seed)
  {
    std::mt19937 generator(seed);
    std::normal_distribution<double> normal(0.0, amount);
    for (auto& v : _p->mesh().mVertices) if (alive(v) && !v.fixed) for (int k = 0; k < 3; k++) v.r[k] += normal(generator);
    _p->system.update_mesh();
    touch();
  }

  void Shell::bend(double amount)
  {
    if (_kind == Surface::Kind::SPHERE) return;
    const Status s = status();
    int inside = 0;                                  // charge of the defects inside
    for (int k = 0; k < 7; k++) inside += (3 - k) * s.counts[k];
    for (auto& v : _p->mesh().mVertices)
      if (alive(v) && !v.fixed)
      {
        const Vec3& h = v._property.U;
        v.r[2] += amount * _size * (inside < 0 ? h[0] * h[0] - h[1] * h[1] : 1 - h[0] * h[0] - h[1] * h[1]);
      }
    _p->system.update_mesh();
    touch();
  }

  void Shell::stretch(double factor)
  {
    for (auto& v : _p->mesh().mVertices) if (alive(v)) { v.r[0] /= std::sqrt(factor);  v.r[1] /= std::sqrt(factor);  v.r[2] *= factor; }
    _p->system.update_mesh();
    add_masses();
    touch();
  }

  void Shell::pull(int vertex, const Vec3& to, double width)
  {
    Mesh& mesh = _p->mesh();
    const auto ids = mesh.vinvmap();
    const bool same = vertex < 0 && _grabbed >= 0;   // numbers can change while a vertex is held
    if (!same && (vertex < 0 || vertex >= static_cast<int>(ids.size()))) throw std::invalid_argument("There is no such vertex.");
    const int id = same ? _grabbed : ids[vertex];
    if (_grabbed != id)
    {
      release();
      double n = 0;
      _anchor = Vec3{0.0, 0.0, 0.0};
      for (const auto& v : mesh.mVertices) if (alive(v)) { _anchor += v.r;  n++; }
      _anchor = _anchor / n;
    }
    _grabbed = id;
    mesh.mVertices[id].fixed = true;
    const Vec3 from = mesh.mVertices[id].r, by = to - from;
    for (auto& v : mesh.mVertices)
      if (alive(v) && (v.id == id || !v.fixed)) v.r += std::exp(-(v.r - from).len2() / (width * width)) * by;
    mesh.mVertices[id].r = to;
    _p->system.update_mesh();
    touch();
  }

  void Shell::release()
  {
    if (_grabbed < 0) return;
    Mesh& mesh = _p->mesh();
    const int id = _grabbed;
    _grabbed = -1;
    if (mesh.validVertexIndex(id) && alive(mesh.mVertices[id])) mesh.mVertices[id].fixed = _settings.rim_held && mesh.mVertices[id].boundary;
    touch();
  }

  void Shell::swell(int vertex, double width, double amount)
  {
    Mesh& mesh = _p->mesh();
    const auto ids = mesh.vinvmap();
    if (vertex < 0 || vertex >= static_cast<int>(ids.size())) throw std::invalid_argument("There is no such vertex.");
    const Vec3 at = mesh.mVertices[ids[vertex]].r;
    std::vector<double> by(mesh.mVertices.size(), 0.0);
    for (const auto& v : mesh.mVertices) if (alive(v)) by[v.id] = amount * std::exp(-(v.r - at).len2() / (width * width));
    grow_by(by);
    add_masses();
  }

  // ------------------------------------------------------------------------------------------------------- measuring

  int Shell::size() const
  {
    int n = 0;
    for (const auto& v : _p->mesh().mVertices) n += alive(v);
    return n;
  }

  /** What stretching does to one triangle. The formulas are those of the models, for the energy and for the mean tension. */
  Shell::Strain Shell::strain(int face) const
  {
    const Mesh& mesh = _p->mesh();
    const auto& f = mesh.mFaces[face];
    const auto& rest = f._property;
    const AS::Mat2x2 g = mesh.get_metric_tensor(face);
    const auto [large, small] = AS::principal_stretches(rest.Ginv, g);
    Strain s;
    s.J = AS::area_stretch(rest.A0, g);
    s.shear = small > 0 ? large / small - 1 : 0;
    if (_settings.stretching == "springs")
    {
      const double k = std::sqrt(3.0) / 2 * _Y;
      double virial = 0;
      for (int id : mesh.face_half_edges(face))
      {
        const auto& h = mesh.mHalfEdges[id];
        const double l = mesh.edge_length(id), d = l - h._property.l0, share = h.pair == invalid_index ? 1 : 0.5;
        s.energy += share * 0.5 * k * d * d / rest.A0;
        virial += share * k * d * l;
      }
      s.tension = virial / (2 * s.J * rest.A0);
    }
    else if (_settings.stretching == "cauchy_green")
    {
      const double e = 0.5 * (large * large - 1), d = 0.5 * (small * small - 1), nu = _settings.poisson, c = _Y / (1 - nu * nu);
      s.energy = 0.5 * c * (e * e + d * d + 2 * nu * e * d);
      s.tension = 0.5 * c * (large * large * (e + nu * d) + small * small * (d + nu * e)) / s.J;
    }
    else
    {
      const double nu = _settings.poisson, mu = _Y / (2 * (1 + nu)), lambda = _Y * nu / (1 - nu * nu), sum = large * large + small * small - 2;
      s.energy = 0.5 * mu * sum - mu * std::log(s.J) + 0.5 * lambda * (s.J - 1) * (s.J - 1);
      s.tension = 0.5 * mu * sum / s.J + lambda * (s.J - 1);
    }
    return s;
  }

  double Shell::mismatch() const
  {
    const Mesh& mesh = _p->mesh();
    double most = 0;
    for (const auto& f : mesh.mFaces) if (alive(f)) most = std::max(most, AS::face_max_reference_incompatibility(mesh.f_handle(f.id)));
    return most;
  }

  double Shell::stretching_energy() const
  {
    double sum = 0;
    for (const auto& f : _p->mesh().mFaces) if (alive(f)) sum += strain(f.id).energy * f._property.A0;
    return sum;
  }

  Shell::Status Shell::status()
  {
    Mesh& mesh = _p->mesh();
    Status s;
    s.steps = _steps;
    _p->system.needs_update({"barycentric_areas"});
    _p->system.update_mesh();
    if (!_p->mechanics->is_empty())
    {
      if (_settings.stretching != "springs") { _p->system.ensure_energy_component(_settings.stretching);  _p->system.zero_energy_component(_settings.stretching); }
      _p->mechanics->total_energy();                 // makes room for the energies of the vertices
      if (_settings.stretching != "springs") _p->system.zero_energy_component(_settings.stretching);
      s.stretching = _settings.stretching == "springs" ? 0 : _p->stresses->total_energy();
    }
    std::vector<int> neighbours(mesh.mVertices.size(), 0);
    double total = 0, square = 0;
    s.shortest = std::numeric_limits<double>::max();
    for (const auto& h : mesh.mHalfEdges)
    {
      if (!alive(h)) continue;
      neighbours[h.from]++;
      if (h.pair == invalid_index) { neighbours[h.to]++;  s.rim++; }
      else if (h.pair < h.id) continue;
      const double l = mesh.edge_length(h.id);
      s.edges++;
      s.edge += l;
      s.shortest = std::min(s.shortest, l);
      s.longest = std::max(s.longest, l);
    }
    s.edge /= s.edges;
    s.quality = 1;
    for (const auto& f : mesh.mFaces)
    {
      if (!alive(f)) continue;
      s.faces++;
      s.area += f.area;
      s.rest_area += f._property.A0;
      double sides = 0;
      for (int h : mesh.face_half_edges(f.id)) { const double l = mesh.edge_length(h);  sides += l * l; }
      s.quality = std::min(s.quality, 4 * std::sqrt(3.0) * f.area / sides);
    }
    if (_settings.stretching == "springs") s.stretching = _p->mechanics->get(STRETCH)->energy();
    Vec3 middle{0.0, 0.0, 0.0};
    for (const auto& v : mesh.mVertices)
    {
      if (!alive(v)) continue;
      s.vertices++;
      middle += v.bary_area * v.r;
      total += v.bary_area;
      s.grown = std::max(s.grown, std::exp(v._property.V[0]));
      const int z = neighbours[v.id];
      s.charge += (v.boundary ? 4 : 6) - z;
      if (!v.boundary) s.counts[std::clamp(z - 3, 0, 6)]++;
    }
    middle = middle / total;
    double xx = 0, yy = 0, zz = 0, xy = 0, xz = 0, yz = 0;
    for (const auto& v : mesh.mVertices)
    {
      if (!alive(v)) continue;
      const Vec3 d = v.r - middle;
      const double w = v.bary_area / total, l = d.len();
      s.radius += w * l;
      square += w * l * l;
      xx += w * d[0] * d[0];  yy += w * d[1] * d[1];  zz += w * d[2] * d[2];
      xy += w * d[0] * d[1];  xz += w * d[0] * d[2];  yz += w * d[1] * d[2];
    }
    s.roughness = std::max(0.0, square / (s.radius * s.radius) - 1);
    s.height = std::sqrt(std::max(0.0, eigenvalues(xx, yy, zz, xy, xz, yz)[0]) / square);
    if (_settings.bending != "none") s.bending = _p->mechanics->get(BEND)->energy();
    if (_kind == Surface::Kind::SPHERE) s.volume = _p->system.compute_volume() / _first_volume;
    s.gamma = _settings.gamma * s.rest_area / _first_area;
    s.residual = residual();
    return s;
  }

  std::vector<Vec3> Shell::places() const
  {
    std::vector<Vec3> r;
    for (const auto& v : _p->mesh().mVertices) if (alive(v)) r.push_back(v.r);
    return r;
  }

  std::vector<Vec3> Shell::normals()
  {
    std::vector<Vec3> n;
    for (const auto& v : _p->mesh().mVertices) if (alive(v)) n.push_back(v.n_bary);
    return n;
  }

  std::vector<int> Shell::triangles() const
  {
    const Mesh& mesh = _p->mesh();
    std::vector<int> number(mesh.mVertices.size(), -1), t;
    int n = 0;
    for (const auto& v : mesh.mVertices) if (alive(v)) number[v.id] = n++;
    for (const auto& f : mesh.mFaces) if (alive(f)) for (int v : mesh.face_vertices(f.id)) t.push_back(number[v]);
    return t;
  }

  std::vector<double> Shell::values(const std::string& name)
  {
    Mesh& mesh = _p->mesh();
    AS::System& system = _p->system;
    std::vector<double> out(mesh.mVertices.size(), 0.0), weight;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    auto from_faces = [&](auto value)
    {
      weight.assign(out.size(), 0.0);
      for (const auto& f : mesh.mFaces)
        if (alive(f))
        {
          const double x = value(f), w = f._property.A0;
          for (int v : mesh.face_vertices(f.id)) { out[v] += w * x;  weight[v] += w; }
        }
      for (std::size_t i = 0; i < out.size(); i++) if (weight[i] > 0) out[i] /= weight[i];
    };
    auto from_vertices = [&](auto value) { for (const auto& v : mesh.mVertices) if (alive(v)) out[v.id] = value(v); };

    if (name == "neighbours")
    {
      for (const auto& h : mesh.mHalfEdges) if (alive(h)) { out[h.from]++;  if (h.pair == invalid_index) out[h.to]++; }
    }
    else if (name == "curvature" || name == "gauss")
    {
      system.use_all_curvatures(true);
      system.needs_update({"normals", "gradients", "laplacian_weights", "voronoi_areas", "curvatures"});
      system.update_mesh();
      system.use_all_curvatures(false);
      from_vertices([&](const auto& v) { return v.boundary ? nan : name == "gauss" ? v.K : v.H_brakke; });
      // The rim has no curvature of its own. It takes the colour of its neighbours.
      std::vector<double> inner = out;
      for (const auto& v : mesh.mVertices)
      {
        if (!alive(v) || !v.boundary) continue;
        double sum = 0, n = 0;
        for (int j : mesh.vertex_neighbors(v.id)) if (std::isfinite(inner[j])) { sum += inner[j];  n++; }
        out[v.id] = n > 0 ? sum / n : 0;
      }
    }
    else if (name == "bending")
    {
      if (_settings.bending != "none")
      {
        system.update_mesh();
        const std::string component = _p->mechanics->get(BEND)->name();
        system.ensure_energy_component(component);
        system.zero_energy_component(component);
        _p->mechanics->get(BEND)->energy();
        const auto& energy = system.get_energy_components().at(component);
        from_vertices([&](const auto& v) { return energy[v.id] / v.bary_area; });
      }
    }
    else if (name == "stretching") from_faces([&](const auto& f) { return strain(f.id).energy; });
    else if (name == "strain") from_faces([&](const auto& f) { return strain(f.id).J - 1; });
    else if (name == "shear") from_faces([&](const auto& f) { return strain(f.id).shear; });
    else if (name == "tension") from_faces([&](const auto& f) { return strain(f.id).tension; });
    else if (name == "growth") from_vertices([](const auto& v) { return std::exp(v._property.V[0]); });
    else if (name == "force") from_vertices([](const auto& v) { return v.fixed ? 0 : v._property.force.len() / v._property.mass; });
    else if (name == "quality")
      from_faces([&](const auto& f)
      {
        double sides = 0;
        for (int h : mesh.face_half_edges(f.id)) { const double l = mesh.edge_length(h);  sides += l * l; }
        return 4 * std::sqrt(3.0) * mesh.face_area_and_normal(f.id).first / sides;
      });
    else if (name == "height")
    {
      const Status s = status();
      Vec3 middle{0.0, 0.0, 0.0};
      double total = 0;
      for (const auto& v : mesh.mVertices) if (alive(v)) { middle += v.bary_area * v.r;  total += v.bary_area; }
      middle = middle / total;
      if (_kind == Surface::Kind::SPHERE) from_vertices([&](const auto& v) { return (v.r - middle).len() / s.radius - 1; });
      else from_vertices([&](const auto& v) { return (v.r - middle)[2] / _size; });
    }
    else throw std::invalid_argument("There is no quantity called " + name + ".");

    std::vector<double> compact;
    for (const auto& v : mesh.mVertices) if (alive(v)) compact.push_back(out[v.id]);
    return compact;
  }
}
