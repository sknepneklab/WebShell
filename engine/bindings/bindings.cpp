/* This file is part of WebShell. The engine as a class of a WebAssembly module. */

#include <emscripten/bind.h>

#include "shell.hpp"

using namespace emscripten;
using namespace webshell;

namespace
{
  template <typename T> void get(const val& o, const char* key, T& into) { val v = o[key];  if (!v.isUndefined() && !v.isNull()) into = v.as<T>(); }

  /** A copy, because the memory of the module can move when it grows */
  template <typename T> val copied(const char* type, const std::vector<T>& data) { return val::global(type).new_(val(typed_memory_view(data.size(), data.data()))); }

  template <typename T> std::vector<T> flat(const std::vector<Vec3>& r)
  {
    std::vector<T> out;
    out.reserve(3 * r.size());
    for (const Vec3& p : r) for (int k = 0; k < 3; k++) out.push_back(static_cast<T>(p[k]));
    return out;
  }
  std::vector<double> numbers(const val& o, const char* key) { val v = o[key];  return v.isUndefined() || v.isNull() ? std::vector<double>() : convertJSArrayToNumberVector<double>(v); }
  std::vector<Vec3> places(const std::vector<double>& x)
  {
    if (x.size() % 3) throw std::invalid_argument("Three coordinates are needed for every vertex.");
    std::vector<Vec3> r(x.size() / 3);
    for (std::size_t i = 0; i < x.size(); i++) r[i / 3][i % 3] = x[i];
    return r;
  }

  const std::array<const char*, 3> KINDS = {"sphere", "disc", "sheet"};

  class Module
  {
    //! What has gone wrong, or nothing
    template <typename F> static std::string attempt(F f)
    {
      try { f();  return ""; }
      catch (const std::exception& e) { std::string what = e.what();  return what.empty() ? "Something went wrong." : what; }
    }

  public:
    // Making a shell: one of the shapes, then load()
    std::string sphere(int m, int n) { return attempt([&] { _next = webshell::sphere(m, n); }); }
    std::string disc(int sectors, double radius, bool round) { return attempt([&] { _next = webshell::disc(sectors, radius, round); }); }
    std::string sheet(double length, double width) { return attempt([&] { _next = webshell::sheet(length, width); }); }
    std::string from(const val& o)
    {
      return attempt([&]
      {
        Surface s;
        const std::string kind = o["kind"].as<std::string>();
        for (std::size_t k = 0; k < KINDS.size(); k++) if (kind == KINDS[k]) s.kind = static_cast<Surface::Kind>(k);
        s.size = o["size"].as<double>();
        get(o, "volume", s.volume);
        get(o, "area", s.area);
        s.r = places(numbers(o, "places"));
        s.home = places(numbers(o, "home"));
        s.grown = numbers(o, "grown");
        const std::vector<double> corners = numbers(o, "triangles"), rest = numbers(o, "rest");
        if (corners.empty() || corners.size() % 3 || (!rest.empty() && rest.size() != corners.size())) throw std::invalid_argument("This shell is not complete.");
        for (std::size_t f = 0; f < corners.size(); f += 3)
        {
          s.faces.push_back({static_cast<int>(corners[f]), static_cast<int>(corners[f + 1]), static_cast<int>(corners[f + 2])});
          if (!rest.empty()) s.rest.push_back({rest[f], rest[f + 1], rest[f + 2]});
        }
        for (const auto& f : s.faces) for (int v : f) if (v < 0 || v >= static_cast<int>(s.r.size())) throw std::invalid_argument("A triangle has a corner that does not exist.");
        if (rest.empty()) s.rest_as_built();
        if (s.home.empty()) for (const Vec3& p : s.r) s.home.push_back(p / s.size);
        s.grown.resize(s.r.size(), 0.0);
        s.held.assign(s.r.size(), 0);
        _next = s;
      });
    }
    std::string load(bool as_built) { return attempt([&] { if (as_built) _next.rest_as_built();  m.load(_next); }); }

    std::string settings(const val& o)
    {
      return attempt([&]
      {
        Settings s = m.settings();
#define S(name) get(o, #name, s.name);
        S(gamma) S(stretching) S(bending) S(poisson) S(curvature) S(rim_held) S(keep_volume) S(volume) S(volume_rate) S(method) S(step) S(tolerance)
        S(temperature) S(grow) S(where) S(spot) S(growth_rate) S(growth_limit) S(remesh) S(remesh_every) S(edge) S(shortest) S(longest)
#undef S
        m.settings(s);
      });
    }

    std::string shake(double amount, int seed) { return attempt([&] { m.shake(amount, static_cast<unsigned>(seed)); }); }
    std::string bend(double amount) { return attempt([&] { m.bend(amount); }); }
    std::string stretch(double factor) { return attempt([&] { m.stretch(factor); }); }

    int run(int n) { return m.run(n); }
    bool finished() const { return m.finished(); }
    void again() { m.again(); }
    std::string message() const { return m.message(); }
    int size() const { return m.size(); }

    std::string split_long(double length) { return attempt([&] { m.split_long(length); }); }
    std::string collapse_short(double length) { return attempt([&] { m.collapse_short(length); }); }
    std::string equalise() { return attempt([&] { m.equalise(); }); }
    std::string refine() { return attempt([&] { m.refine(); }); }
    std::string remesh() { return attempt([&] { m.remesh(); }); }
    std::string split(int a, int b) { return attempt([&] { m.split(a, b); }); }
    std::string collapse(int a, int b) { return attempt([&] { m.collapse(a, b); }); }
    std::string flip(int a, int b) { return attempt([&] { m.flip(a, b); }); }
    std::string pull(int vertex, double x, double y, double z, double width) { return attempt([&] { m.pull(vertex, {x, y, z}, width); }); }
    void release() { m.release(); }
    std::string swell(int vertex, double width, double amount) { return attempt([&] { m.swell(vertex, width, amount); }); }

    // Going back: the module keeps copies, and the worker says which one
    int remember() { _kept.push_back(m.surface());  return static_cast<int>(_kept.size()); }
    void forget_first() { if (!_kept.empty()) _kept.erase(_kept.begin()); }
    void forget_all() { _kept.clear(); }
    std::string go_back()
    {
      return attempt([&]
      {
        if (_kept.empty()) return;
        Surface s = std::move(_kept.back());
        _kept.pop_back();
        m.restore(s);
      });
    }

    val status()
    {
      const Shell::Status s = m.status();
      const Shell::Counts& c = m.counts();
      val out = val::object(), counts = val::array();
      for (std::size_t k = 0; k < s.counts.size(); k++) counts.set(k, s.counts[k]);
#define F(name) out.set(#name, s.name);
      F(vertices) F(edges) F(faces) F(rim) F(stretching) F(bending) F(residual) F(radius) F(roughness) F(height) F(volume) F(area) F(rest_area)
      F(gamma) F(edge) F(shortest) F(longest) F(quality) F(grown) F(charge)
#undef F
      out.set("steps", static_cast<double>(s.steps));
      out.set("energy", s.energy());
      out.set("counts", counts);
      out.set("splits", static_cast<double>(c.splits));
      out.set("collapses", static_cast<double>(c.collapses));
      out.set("flips", static_cast<double>(c.flips));
      out.set("size", m.made_with_size());
      out.set("finished", m.finished());
      out.set("message", m.message());
      return out;
    }

    val positions() const { return copied("Float32Array", flat<float>(m.places())); }
    val triangles() const { return copied("Uint32Array", m.triangles()); }
    val values(const std::string& name) { return copied("Float32Array", m.values(name)); }

    //! Everything that is needed to make this shell once more
    val surface() const
    {
      const Surface s = m.surface();
      std::vector<int> corners;
      std::vector<double> rest;
      for (const auto& f : s.faces) corners.insert(corners.end(), f.begin(), f.end());
      for (const auto& f : s.rest) rest.insert(rest.end(), f.begin(), f.end());
      val out = val::object();
      out.set("kind", std::string(KINDS[static_cast<std::size_t>(s.kind)]));
      out.set("size", s.size);
      out.set("volume", s.volume);
      out.set("area", s.area);
      out.set("places", copied("Float64Array", flat<double>(s.r)));
      out.set("home", copied("Float64Array", flat<double>(s.home)));
      out.set("grown", copied("Float64Array", s.grown));
      out.set("triangles", copied("Uint32Array", corners));
      out.set("rest", copied("Float64Array", rest));
      return out;
    }

  private:
    Shell m;
    Surface _next;
    std::vector<Surface> _kept;
  };
}

EMSCRIPTEN_BINDINGS(webshell)
{
  constant("MOST", Shell::MOST + 0);
  class_<Module>("Shell")
    .constructor<>()
#define F(name) .function(#name, &Module::name)
    F(sphere) F(disc) F(sheet) F(from) F(load) F(settings) F(shake) F(bend) F(stretch) F(run) F(finished) F(again) F(message) F(size)
    F(split_long) F(collapse_short) F(equalise) F(refine) F(remesh) F(split) F(collapse) F(flip) F(pull) F(release) F(swell)
    F(remember) F(forget_first) F(forget_all) F(go_back) F(status) F(positions) F(triangles) F(values) F(surface);
#undef F
}
