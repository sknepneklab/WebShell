/* This file is part of WebShell. Triangulated surfaces to start from. */
#pragma once

#include <array>
#include <vector>

#include "mesh_structs.hpp"

namespace webshell
{
  using AS::Vec3;

  /** Everything that defines a shell at one moment: where it is, how it is connected, and which shape it wants to have */
  struct Surface
  {
    enum class Kind { SPHERE, DISC, SHEET };

    Kind kind = Kind::SPHERE;
    double size = 1.0;                              //!< radius of the sphere or disc, half the width of the sheet, when it was made
    double volume = 0.0;                            //!< of a sphere when it was made, or 0 if that is now
    double area = 0.0;                              //!< at rest when it was made, before anything had grown, or 0 to find it from the growth
    std::vector<Vec3> r;                            //!< places of the vertices
    std::vector<std::array<int, 3>> faces;          //!< counterclockwise seen from outside
    std::vector<std::array<double, 3>> rest;        //!< squared lengths at rest of the edges 01, 12 and 20 of each face
    std::vector<Vec3> home;                         //!< where the material was in the beginning, in units of the size
    std::vector<double> grown;                      //!< logarithm of the factor by which lengths at rest have grown
    std::vector<char> held;                         //!< vertices that do not move
    std::vector<Vec3> velocity;                     //!< of the search for the minimum; may be left out

    bool closed() const { return kind == Kind::SPHERE; }
    void rest_as_built();                           //!< no stress in the present shape
    void rest_equilateral();                        //!< every edge would like to have the length one
  };

  /** The sphere of Caspar and Klug with 10(mm + mn + nn) + 2 vertices, twelve of them with five neighbours */
  Surface sphere(int m, int n);
  /** A disc made of sectors of 60 degrees of a triangular lattice. Six make a flat one. It is round or has as many
      corners as sectors; the radius is then the distance of the corners from the centre. */
  Surface disc(int sectors, double radius, bool round = true);
  Surface sheet(double length, double width);
}
