/* This file is part of WebShell. Tests of the engine: engine_tests [group ...] */

#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <numeric>
#include <random>
#include <set>
#include <string>

#include "force_bending_GK.hpp"
#include "force_bending_sn.hpp"
#include "force_bending_star_perp.hpp"
#include "force_harmonic.hpp"
#include "force_tangent_stress.hpp"
#include "mechanics_manager.hpp"
#include "shell.hpp"
#include "stress_cauchy_green.hpp"
#include "stress_neo_hookean.hpp"

using namespace webshell;

static int failed = 0, passed = 0;
static void check(bool ok, const std::string& what) { (ok ? passed : failed)++;  if (!ok) std::printf("  FAILED %s\n", what.c_str()); }
static void near(double a, double b, double within, const std::string& what)
{
  check(std::abs(a - b) <= within, what + ": " + std::to_string(a) + " instead of " + std::to_string(b));
}
static std::string refused(const std::function<void()>& f) { try { f(); } catch (const std::exception& e) { return e.what(); }  return ""; }

static Settings with(double gamma, const std::string& bending = "normals", const std::string& stretching = "springs")
{
  Settings s;
  s.gamma = gamma;  s.bending = bending;  s.stretching = stretching;  s.tolerance = 1e-7;
  return s;
}
static bool rest(Shell& s, int most = 20000)
{
  for (int k = 0; k < most / 100 && !s.finished(); k++) if (s.run(100) < 100) break;
  return s.finished();
}
static int inner_charge(const Shell::Status& s) { int q = 0;  for (int k = 0; k < 7; k++) q += (3 - k) * s.counts[k];  return q; }

// ------------------------------------------------------------------------------------------------------------- shapes

static void shapes()
{
  for (auto [m, n] : {std::pair{1, 0}, {1, 1}, {2, 0}, {2, 1}, {1, 2}, {3, 1}, {5, 2}, {7, 0}})
  {
    Shell s;
    s.load(sphere(m, n));
    const auto q = s.status();
    const int T = m * m + m * n + n * n;
    const std::string name = "sphere " + std::to_string(m) + ", " + std::to_string(n);
    check(q.vertices == 10 * T + 2 && q.edges == 30 * T && q.faces == 20 * T, name + " has all parts");
    check(q.counts[2] == 12 && q.counts[3] == q.vertices - 12 && q.charge == 12, name + " has twelve vertices with five neighbours");
    if (T > 3) near(q.edge, 1, 0.06, name + " has edges of length one");
    check(q.volume == 1 || std::abs(q.volume - 1) < 1e-12, name + " has its own volume");
    near(q.rest_area, 20 * T * std::sqrt(3.0) / 4, 1e-9 * q.rest_area, name + " has equal triangles at rest");
  }
  for (int fold : {3, 4, 5, 6, 7, 8})
    for (bool round : {true, false})
    {
      Shell s;
      s.load(disc(fold, 6, round));
      const auto q = s.status();
      const std::string name = std::to_string(fold) + (round ? "-fold round disc" : "-fold flake");
      check(q.vertices - q.edges + q.faces == 1, name + " is a disc");
      check(q.charge == 6, name + " has a total charge of six");
      check(inner_charge(q) == 6 - fold, name + " has one defect");
      if (!round) check(q.vertices == 1 + fold * 21, name + " has all vertices");
    }
  Shell s;
  s.load(sheet(20, 8));
  const auto q = s.status();
  check(q.vertices - q.edges + q.faces == 1 && inner_charge(q) == 0, "a sheet has no defect");
  check(q.shortest > 0.999999 && q.longest < 1.000001, "a sheet has equal edges");
  check(!refused([] { sphere(0, 0); }).empty() && !refused([] { disc(2, 5); }).empty() && !refused([] { sheet(1, 1); }).empty(), "impossible shapes are refused");
}

// ---------------------------------------------------------------------------------------------------------- gradients

/** Every force of ActiveShells against differences of its energy, on a closed and on an open crumpled surface */
static void gradients()
{
  using namespace AS;
  using Table = std::map<std::string, std::map<std::string, double>>;
  struct Model { std::string name;  std::function<void(MechanicsManager&, StressManager&)> add; };
  auto bending = [](const std::string& name) { return Model{name, [name](auto& m, auto&) { m.add(name, Table{{"", {{"kappa", 1.0}, {"H0", 0.1}}}}, "b"); }}; };
  const std::vector<Model> models = {
    {"harmonic", [](auto& m, auto&) { m.add("harmonic", Table{{"", {{"k", 1.0}, {"l0", 0.9}}}}, "s"); }},
    {"cauchy_green", [](auto& m, auto& s) { s.add("cauchy_green", Table{{"", {{"Y", 1.0}, {"nu", 0.3}}}}, "c");  m.add("tangent_stress", Table{}, "s"); }},
    {"neo_hookean", [](auto& m, auto& s) { s.add("neo_hookean", Table{{"", {{"mu", 0.4}, {"kappa", 0.3}}}}, "c");  m.add("tangent_stress", Table{}, "s"); }},
    bending("bending_sn"), bending("bending_star_perp"), bending("bending_GK")};
  for (const Model& model : models)
    for (bool open : {false, true})
    {
      const Surface shape = open ? sheet(5, 4) : sphere(2, 0);
      System system;
      system.use_gk_curvature(model.name == "bending_GK");
      Mesh<Property>& mesh = system.mesh();
      for (const auto& p : shape.r) mesh.addVertex(p);
      for (std::size_t f = 0; f < shape.faces.size(); f++)
        system.set_reference_metric(mesh.addFace(std::vector<int>(shape.faces[f].begin(), shape.faces[f].end())), Mat2x2{1.0, 0.5, 0.5, 1.0});
      std::mt19937 generator(3);
      std::normal_distribution<double> normal(0, 0.06);
      for (auto& v : mesh.mVertices) for (int k = 0; k < 3; k++) v.r[k] += normal(generator);
      system.update_mesh(true);
      StressManager stresses(system);
      MechanicsManager mechanics(system, stresses);
      model.add(mechanics, stresses);
      system.update_mesh(true);
      mechanics.compute_forces();
      std::vector<Vec3> force;
      for (const auto& v : mesh.mVertices) force.push_back(v._property.force);
      double error = 0, largest = 0;
      const double h = 1e-5;
      for (auto& v : mesh.mVertices)
        for (int k = 0; k < 3; k++)
        {
          const double x = v.r[k];
          v.r[k] = x + h;  system.update_mesh(true);  const double up = mechanics.total_energy();
          v.r[k] = x - h;  system.update_mesh(true);  const double down = mechanics.total_energy();
          v.r[k] = x;
          error = std::max(error, std::abs((down - up) / (2 * h) - force[v.id][k]));
          largest = std::max(largest, force[v.id].len());
        }
      check(error < 1e-7 * std::max(1.0, largest), model.name + (open ? " on an open" : " on a closed") + " surface: force and energy differ by " + std::to_string(error));
    }
}

// ----------------------------------------------------------------------------------------------------------- energies

static void energies()
{
  for (const std::string stretching : {"springs", "cauchy_green", "neo_hookean"})
    for (bool open : {false, true})
    {
      Shell s;
      s.load(open ? sheet(8, 6) : sphere(3, 1));
      s.settings(with(300, "normals", stretching));
      s.shake(0.05, 5);
      const double a = s.status().stretching, b = s.stretching_energy();
      near(b, a, 1e-9 * a, "the energy of " + stretching + " from the formulas for colours");
    }
  // A flat sheet that is a little larger than it wants to be: E = Y e^2 / (1 - nu) per area for all models
  for (const std::string stretching : {"springs", "cauchy_green", "neo_hookean"})
  {
    Surface u = disc(6, 12, false);
    const double e = 1e-4;
    for (auto& f : u.rest) for (double& l : f) l = 1 / ((1 + e) * (1 + e));
    Shell s;
    s.load(u);
    s.settings(with(1000, "none", stretching));
    const auto q = s.status();
    const double expected = s.stiffness() * e * e / (1 - 1.0 / 3) * q.rest_area;
    near(q.stretching / expected, 1, stretching == "springs" ? 0.05 : 0.002, stretching + " has the right modulus");   // edges at the rim count fully
    const auto t = s.values("tension");
    near(t[0] / (s.stiffness() * e / (1 - 1.0 / 3)), 1, 0.002, stretching + " has the right tension");
  }
  // The bending energy of a sphere, 8 pi kappa from the mean curvature, and one third of it from normals
  for (const auto& [bending, expected, within] : {std::tuple{"area_gradient", 8 * M_PI, 0.01}, {"laplacian", 8 * M_PI, 0.02}, {"normals", 8 * M_PI / 3, 0.02}})
  {
    Shell s;
    s.load(sphere(12, 0));
    s.settings(with(0, bending));
    near(s.status().bending / expected, 1, within, std::string("bending of a sphere by ") + bending);
  }
  Shell s;
  Settings o = with(0, "area_gradient");
  o.curvature = 1;
  s.load(sphere(12, 0));
  s.settings(o);
  check(s.status().bending < 0.05, "a sphere with the right spontaneous curvature is not bent");
  o.bending = "laplacian";
  s.settings(o);
  check(s.status().bending < 0.1, "the sign of the spontaneous curvature is the same for both models");
}

// ------------------------------------------------------------------------------------------------------------ buckling

static double height(int fold, double gamma)
{
  Shell s;
  s.load(disc(fold, 10, false));
  s.settings(with(gamma));
  s.bend(0.1);
  s.shake(0.01, 1);
  check(rest(s), std::to_string(fold) + "-fold flake comes to rest");
  return s.status().height;
}
static void discs()
{
  check(height(5, 112) < 1e-3, "a small five-fold flake is flat below the transition");
  check(height(5, 135) > 0.05, "a small five-fold flake is a cone above the transition");
  check(height(7, 160) < 1e-3, "a small seven-fold flake is flat below the transition");
  check(height(7, 190) > 0.05, "a small seven-fold flake is a saddle above the transition");
  check(height(6, 1000) < 1e-3, "a flake without a defect stays flat");
}

/** Where the square of the height goes to zero, for a flake of this size */
static double threshold(int fold, double radius, double low, double high)
{
  Shell s;
  s.load(disc(fold, radius, false));
  Settings o = with(high);
  o.tolerance = 1e-9;
  s.settings(o);
  s.bend(0.15);
  s.shake(0.01, 1);
  double g[2] = {high, low}, h[2];
  for (int k = 0; k < 2; k++)
  {
    o.gamma = g[k];
    s.settings(o);
    rest(s);
    h[k] = std::pow(s.status().height, 2);
  }
  return g[1] - h[1] * (g[0] - g[1]) / (h[0] - h[1]);
}
/** Seung and Nelson, Phys. Rev. A 38, 1005 (1988), give 154 and 192 for large flakes, measured to their corners.
    A flake of radius R behaves like a continuous one that is larger by the same small length for all R. */
static void thresholds(int fold, double published, std::array<double, 4> at)
{
  const double small = threshold(fold, 8, at[0], at[1]), large = threshold(fold, 16, at[2], at[3]);
  const double ratio = std::sqrt(large / small), more = (ratio - 1) / (1.0 / 8 - ratio / 16), all = large * std::pow(1 + more / 16, 2);
  std::printf("  %d-fold: %.1f and %.1f for radius 8 and 16, %.1f for large flakes (published: %.0f)\n", fold, small, large, all, published);
  check(more > 0.5 && more < 1, "the correction of the radius is less than an edge");
  near(all / published, 1, 0.08, std::to_string(fold) + "-fold transition for large flakes");
}
static void five() { thresholds(5, 154, {122, 126, 133, 137}); }
static void seven() { thresholds(7, 192, {168, 172, 183, 187}); }

static void spheres()
{
  double before = 0;
  for (double gamma : {60.0, 300.0, 1000.0, 10000.0})
  {
    Shell s;
    s.load(sphere(6, 0));
    s.settings(with(gamma));
    check(rest(s), "a sphere comes to rest");
    const double now = s.status().roughness;
    if (gamma == 60) check(now < 5e-6, "a small sphere is round");
    else check(now > 1.3 * before && now > 1e-4, "a larger sphere has more pronounced corners");
    before = now;
  }
  near(before, 1.75e-3, 2e-4, "asphericity far above the transition");
}
static void models()
{
  for (const std::string bending : {"normals", "area_gradient", "laplacian"})
    for (const std::string stretching : {"springs", "cauchy_green", "neo_hookean"})
    {
      Shell s;
      s.load(sphere(3, 0));
      s.settings(with(1000, bending, stretching));
      s.shake(0.02, 2);
      const double start = s.status().energy();
      check(rest(s, 3000), bending + " with " + stretching + " comes to rest");
      const auto q = s.status();
      check(q.energy() < start && q.roughness > 5e-4 && q.roughness < 3e-3, bending + " with " + stretching + " makes an icosahedron");
    }
}

// -------------------------------------------------------------------------------------------------- volume and thermal

static void volume()
{
  Shell s;
  s.load(sphere(5, 0));
  Settings o = with(500);
  o.keep_volume = true;
  o.volume = 0.8;
  o.volume_rate = 4;
  s.settings(o);
  s.shake(0.02, 1);
  s.run(200);
  near(s.status().volume, 0.92, 0.002, "the volume shrinks slowly");
  check(rest(s, 6000), "a deflated sphere comes to rest");
  near(s.status().volume, 0.8, 1e-7, "the volume is the one that was asked for");
  Shell loaded;
  loaded.load(s.surface());
  loaded.settings(o);
  near(loaded.status().volume, 0.8, 1e-7, "a deflated sphere that was saved still knows its first volume");
  check(rest(loaded, 2000), "and comes to rest again");
  near(loaded.status().energy(), s.status().energy(), 1e-4, "with the same energy");
  o.keep_volume = false;
  s.settings(o);
  rest(s);
  Shell other;
  other.load(sphere(5, 0));
  other.settings(o);
  rest(other);
  near(s.status().energy(), other.status().energy(), 1e-5, "without the constraint the sphere returns");
}
static void thermal()
{
  Shell s;
  s.load(sphere(3, 0));
  Settings o = with(200);
  o.method = "brownian";
  o.temperature = 0;
  s.settings(o);
  const double start = s.status().energy();
  s.run(500);
  check(s.status().energy() < start, "without heat, Brownian motion goes downhill");
  o.temperature = 0.05;
  s.settings(o);
  s.run(3000);
  check(!s.finished(), "a warm shell never comes to rest");
  // Equipartition: about kT/2 for each of the 3N - 6 degrees of freedom, above the energy at rest
  double sum = 0;
  for (int k = 0; k < 200; k++) { s.run(50);  sum += s.status().energy() / 200; }
  o.method = "fire";
  s.settings(o);
  rest(s);
  const auto q = s.status();
  near((sum - q.energy()) / (0.5 * o.temperature * (3 * q.vertices - 6)), 1, 0.12, "thermal energy");
}

// ------------------------------------------------------------------------------------------------- growth, remeshing

static void growth()
{
  Shell s;
  s.load(sphere(3, 0));
  Settings o = with(100, "area_gradient", "cauchy_green");
  o.grow = true;
  o.growth_limit = 2;
  o.growth_rate = 5;
  s.settings(o);
  const double r = s.status().radius;
  check(rest(s, 6000), "a growing sphere comes to rest when growth is over");
  auto q = s.status();
  near(q.grown, 2, 1e-9, "lengths have doubled");
  near(q.gamma, 400, 1e-6, "the Foeppl-von Karman number has grown with the area");
  near(q.radius / r, 2, 0.1, "the sphere has doubled");
  check(q.vertices == 92, "without remeshing the vertices stay");

  o.remesh = true;
  s.load(sphere(3, 0));
  s.settings(o);
  check(rest(s, 6000), "the same with remeshing");
  q = s.status();
  check(q.vertices > 250 && q.charge == 12 && q.counts[2] == 12, "a finer sphere with the same twelve defects");
  near(q.gamma, 400, 1e-6, "refining does not change the shape at rest");
  check(q.longest < 1.5 && q.shortest > 0.6, "edges have the wanted length");
  check(s.mismatch() < 1e-10, "triangles agree about their edges at rest");

  for (const Surface& u : {disc(6, 8), sheet(20, 8)})
  {
    s.load(u);
    o.where = "rim";
    o.gamma = 1000;
    o.growth_limit = 1.8;
    s.settings(o);
    s.shake(0.02, 1);
    s.run(2000);
    q = s.status();
    check(s.message().empty() || s.finished(), "growth of the rim: " + s.message());
    check(q.height > 0.1, "a growing rim makes the sheet buckle");
    check(q.vertices - q.edges + q.faces == 1 && q.charge == 6, "it is still a sheet");
    check(q.rim > 1.3 * 2 * M_PI * 6, "the rim has more edges now");
    check(s.mismatch() < 1e-10, "and all triangles agree");
  }
}
static void remeshing()
{
  // Changes on a round sphere at rest keep the shape at rest
  Shell s;
  s.load(sphere(4, 0));
  s.settings(with(100, "area_gradient", "cauchy_green"));
  const double area = s.status().rest_area;
  const auto t = s.triangles();
  s.split(t[0], t[1]);
  auto q = s.status();
  check(q.vertices == 163 && q.charge == 12 && q.vertices - q.edges + q.faces == 2, "a split adds one vertex");
  near(q.rest_area, area, 1e-9 * area, "a split keeps the area at rest");
  s.collapse(162, t[0]);
  q = s.status();
  check(q.vertices == 162 && q.charge == 12, "a collapse takes one away");
  const auto a = s.triangles();
  std::set<std::pair<int, int>> edges;
  for (std::size_t f = 0; f < a.size(); f += 3) for (int k = 0; k < 3; k++) edges.insert(std::minmax(a[f + k], a[f + (k + 1) % 3]));
  s.flip(a[60], a[61]);
  const auto b = s.triangles();
  std::set<std::pair<int, int>> others;
  for (std::size_t f = 0; f < b.size(); f += 3) for (int k = 0; k < 3; k++) others.insert(std::minmax(b[f + k], b[f + (k + 1) % 3]));
  std::vector<std::pair<int, int>> gone;
  std::set_difference(edges.begin(), edges.end(), others.begin(), others.end(), std::back_inserter(gone));
  check(gone.size() == 1 && gone[0] == std::pair<int, int>(std::minmax(a[60], a[61])), "a flip changes one edge");
  check(s.mismatch() < 1e-10, "triangles agree after changes by hand");

  // Pulled to twice its length and given a new mesh, a sphere still knows that it was round
  Surface u = sphere(6, 0);
  u.rest_as_built();
  s.load(u);
  Settings o = with(300, "area_gradient", "cauchy_green");
  s.settings(o);
  s.stretch(2);
  q = s.status();
  near(q.volume, 1, 1e-9, "stretching by hand keeps the volume");
  o.remesh = true;
  s.settings(o);
  s.remesh();
  q = s.status();
  check(s.counts().splits > 50 && s.counts().flips > 50 && q.vertices != 362, "the stretched sphere gets a new mesh");
  check(q.shortest > 0.5 && q.longest < 1.7, "with edges of the right length");
  check(rest(s, 5000), "it comes to rest");
  q = s.status();
  check(q.roughness < 1e-5 && std::abs(q.volume - 1) < 0.01, "and is round again: " + std::to_string(q.roughness));
  check(s.remesh() == 0, "at rest there is nothing left to change");
}
static void refinement()
{
  Shell s;
  s.load(sphere(1, 0));
  s.settings(with(1000, "area_gradient", "cauchy_green"));
  double before = 0;
  int n = 12;
  for (int k = 0; k < 5; k++)
  {
    rest(s);
    s.refine();
    check(rest(s), "a refined icosahedron comes to rest");
    const auto q = s.status();
    n = 3 * n - 4;
    check(q.vertices == n && q.counts[2] == 12 && q.counts[3] == n - 12, "it has twelve five-fold vertices and no others");
    near(q.rest_area, 20 * std::sqrt(3.0) / 4, 1e-8, "and the same area at rest");
    if (k > 2) near(q.energy() / before, 1, k == 3 ? 0.04 : 0.035, "the energy converges");
    before = q.energy();
  }
  s.load(disc(5, 5));
  s.refine();
  const auto q = s.status();
  check(q.vertices - q.edges + q.faces == 1 && q.charge == 6 && q.quality > 0.5, "an open shell can be refined too");
}

// ------------------------------------------------------------------------------------------------------------ by hand

static void hands()
{
  Shell s;
  s.load(sphere(4, 0));
  s.settings(with(300));
  rest(s);
  const auto calm = s.status();
  const Surface before = s.surface();
  Vec3 to = 1.6 * s.places()[20];
  s.pull(20, to, 1.5);
  for (int k = 0; k < 10; k++) s.run(100);
  check(!s.finished(), "a shell is not at rest while it is held");
  near((s.places()[20] - to).len(), 0, 1e-12, "the held vertex stays where it is");
  check(s.status().energy() > calm.energy() + 1, "pulling costs energy");
  s.release();
  check(rest(s), "after letting go it comes to rest");
  near(s.status().energy(), calm.energy(), 1e-4, "as it was before");
  s.swell(20, 2, 0.3);
  check(s.status().grown > 1.3, "a brush makes a spot grow");
  s.restore(before);
  const auto again = s.status();
  near(again.energy(), calm.energy(), 1e-9, "going back gives the same shell");
  near(again.grown, 1, 1e-12, "without the growth");

  s.load(sheet(8, 6));
  Settings held = with(100);
  held.rim_held = true;
  s.settings(held);
  const auto old = s.places();
  const auto force = s.values("neighbours");
  s.shake(0.1, 3);
  s.run(50);
  const auto now = s.places();
  bool still = true, moved = false;
  for (std::size_t i = 0; i < now.size(); i++) (std::abs(old[i][1]) > 2.59 ? still : moved) = std::abs(old[i][1]) > 2.59 ? still && (now[i] - old[i]).len() == 0 : moved || (now[i] - old[i]).len() > 0;
  check(still && moved, "a held rim stays, and the inside moves");
  check(refused([&] { s.flip(0, 1); }).find("rim") != std::string::npos, "an edge at the rim cannot be flipped");
  check(refused([&] { s.split(0, 30); }).find("neighbours") != std::string::npos, "only neighbours have an edge");
  check(!refused([&] { Settings o = with(100);  o.poisson = 1.2;  s.settings(o); }).empty(), "impossible settings are refused");
  check(!refused([&] { Settings o = with(100);  o.stretching = "glue";  s.settings(o); }).empty(), "unknown models are refused");
  {
    Shell kept;
    kept.load(sphere(3, 0));
    kept.settings(with(200));
    const double before = kept.status().energy();
    for (int k = 0; k < 4; k++)
    {
      Settings o = with(900);
      (k == 0 ? o.stretching : k == 1 ? o.bending : k == 2 ? o.method : o.where) = "glue";
      check(!refused([&] { kept.settings(o); }).empty(), "every unknown name is refused");
      near(kept.status().energy(), before, 1e-12, "and nothing has changed");
      for (const char* name : {"neighbours", "curvature", "gauss", "bending", "stretching", "strain", "shear", "tension", "growth", "force", "quality", "height"})
        check(kept.values(name).size() == 92, std::string("there are values for ") + name);
    }
  }
  Surface broken = sphere(2, 0);
  broken.r[0][0] = std::nan("");
  check(!refused([&] { s.load(broken); }).empty(), "broken shells are refused");
}

int main(int argc, char** argv)
{
  const std::vector<std::pair<std::string, void (*)()>> groups = {
    {"shapes", shapes}, {"gradients", gradients}, {"energies", energies}, {"discs", discs}, {"five", five}, {"seven", seven}, {"spheres", spheres}, {"models", models},
    {"volume", volume}, {"thermal", thermal}, {"growth", growth}, {"remeshing", remeshing}, {"refinement", refinement}, {"hands", hands}};
  for (const auto& [name, run] : groups)
  {
    bool wanted = argc < 2;
    for (int k = 1; k < argc; k++) wanted = wanted || name == argv[k];
    if (!wanted) continue;
    const int before = failed;
    try { run(); }
    catch (const std::exception& e) { check(false, name + ": " + e.what()); }
    std::printf("%s %s\n", failed == before ? "ok     " : "FAILED ", name.c_str());
  }
  std::printf("%d checks passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
