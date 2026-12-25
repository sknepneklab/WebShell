/* This file is part of WebShell. An elastic shell: the parts of ActiveShells that need no solver, put together. */
#pragma once

#include <array>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "shapes.hpp"

namespace webshell
{
  /** Energies are in units of the bending rigidity, lengths in units of the edges of the lattice. */
  struct Settings
  {
    // material
    double gamma = 100;                             //!< Foeppl-von Karman number, Y size^2 / kappa, for the size that the shell was made with
    std::string stretching = "springs";             //!< springs, cauchy_green or neo_hookean
    std::string bending = "normals";                //!< normals, area_gradient, laplacian or none
    double poisson = 1.0 / 3;
    double curvature = 0;                           //!< mean curvature at rest times the size
    bool rim_held = false;
    // volume
    bool keep_volume = false;
    double volume = 1;                              //!< in units of the volume that the shell was made with
    double volume_rate = 2;                         //!< percent of that volume per 100 steps
    // motion
    std::string method = "fire";                    //!< fire or brownian
    double step = 1;                                //!< longest step, in units of the inverse of the fastest vibration
    double tolerance = 1e-6;                        //!< a shell is at rest when no vertex would move further than this by itself
    double temperature = 0;
    // growth
    bool grow = false;
    std::string where = "everywhere";               //!< everywhere, centre or rim
    double spot = 0.3;                              //!< width of the part that grows, in units of the size
    double growth_rate = 1;                         //!< percent of length per 100 steps
    double growth_limit = 2;                        //!< largest factor for lengths
    // remeshing
    bool remesh = false;
    int remesh_every = 50;
    double edge = 1;                                //!< wanted length of an edge
    double shortest = 0.6, longest = 1.5;           //!< in units of the wanted length
  };

  class Shell
  {
  public:
    static constexpr int MOST = 12000;              //!< vertices

    struct Status
    {
      long steps = 0;
      int vertices = 0, edges = 0, faces = 0, rim = 0;
      double stretching = 0, bending = 0;           //!< energies
      double residual = 0;                          //!< largest distance that a vertex would move by itself
      double radius = 0, roughness = 0;             //!< mean distance from the centre, and its variance divided by the square of the mean
      double height = 0;                            //!< distance from the best plane (root mean square) divided by the radius
      double volume = 0, area = 0, rest_area = 0;   //!< volume in units of the one that the shell was made with
      double gamma = 0;                             //!< with the size that the shell has at rest now
      double edge = 0, shortest = 0, longest = 0;
      double quality = 0;                           //!< of the worst triangle; one for equal sides
      double grown = 1;                             //!< largest factor for lengths
      std::array<int, 7> counts{};                  //!< inner vertices with at most 3, 4, 5, 6, 7, 8, and at least 9 neighbours
      int charge = 0;                               //!< sum of 6 - neighbours, at the rim 4 - neighbours
      double energy() const { return stretching + bending; }
    };
    struct Counts { long splits = 0, collapses = 0, flips = 0; };

    Shell();
    ~Shell();
    Shell(const Shell&) = delete;

    void load(const Surface& surface);              //!< a new shell
    void restore(const Surface& surface);           //!< the same shell as it was before
    Surface surface() const;                        //!< vertices are numbered without gaps
    void settings(const Settings& s);
    const Settings& settings() const { return _settings; }
    void shake(double amount, unsigned seed);       //!< move all vertices at random, by about this length
    void bend(double amount);                       //!< lift the middle of a flat shell, or turn it into a saddle
    void stretch(double factor);                    //!< pull the shell along z and keep its volume

    int run(int steps);                             //!< steps that were done
    bool finished() const { return _finished; }
    void again() { touch(); }
    const std::string& message() const { return _message; }

    // Remeshing. Each returns the number of changes.
    int split_long(double length);
    int collapse_short(double length);
    int equalise();                                 //!< flip edges to even out the angles
    int refine();
    int remesh();
    void split(int a, int b);                       //!< the edge between two vertices; throws if it is not possible
    void collapse(int a, int b);
    void flip(int a, int b);

    // By hand
    void pull(int vertex, const Vec3& to, double width);     //!< -1 for the one that is held already
    void release();
    void swell(int vertex, double width, double amount);

    int size() const;
    long steps() const { return _steps; }
    Status status();
    const Counts& counts() const { return _counts; }
    std::vector<Vec3> places() const;
    std::vector<Vec3> normals();
    std::vector<int> triangles() const;
    std::vector<double> values(const std::string& name);
    double stiffness() const { return _Y; }
    double mismatch() const;                        //!< largest relative difference between two triangles about the length of their edge at rest
    double stretching_energy() const;               //!< from the formulas for the colours; status() asks ActiveShells
    double made_with_size() const { return _size; }

    struct Parts;                                   //!< the objects of ActiveShells

  private:
    void touch() { _finished = false;  _touched = true; }   //!< forces have to be found again
    void build(const Surface& surface);
    void assemble();                                //!< forces and integrators for the present settings
    void topology_changed();
    void add_masses();
    void hold_rim();
    void update_all();
    void synchronise_springs();
    void grow_by(const std::vector<double>& amount);
    double growth_profile(const Vec3& home) const;
    bool grow_step();
    bool volume_step();
    void stay();
    double residual() const;
    int split_rim(double length);
    std::vector<int> edges_beyond(double length, bool longer) const;
    double quality(int face) const;
    int edge_between(int a, int b) const;
    struct Strain { double J = 1, shear = 0, energy = 0, tension = 0; };
    Strain strain(int face) const;

    std::unique_ptr<Parts> _p;
    Settings _settings;
    Surface::Kind _kind = Surface::Kind::SPHERE;
    double _size = 1, _first_volume = 1, _first_area = 1, _Y = 1, _volume_now = 1;
    long _steps = 0;
    int _grabbed = -1;
    Vec3 _anchor;                                   //!< where the middle of the shell was when a vertex was grabbed
    int _settling = 0;                              //!< looks at the forces for which edges are still flipped after a refinement
    bool _finished = false, _touched = true, _growing = false;
    std::string _message;
    Counts _counts;
  };
}
