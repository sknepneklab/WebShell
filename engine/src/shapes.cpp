/* This file is part of WebShell. */

#include "shapes.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>

namespace webshell
{
  namespace
  {
    const double PI = std::acos(-1.0), ROW = std::sqrt(3.0) / 2;

    /** Leave out vertices that hang on a single triangle, and the triangles with them. */
    void trim(Surface& s)
    {
      for (bool again = true; again;)
      {
        std::vector<int> triangles(s.r.size(), 0), number(s.r.size(), -1);
        for (const auto& f : s.faces) for (int v : f) triangles[v]++;
        std::vector<std::array<int, 3>> faces;
        for (const auto& f : s.faces) if (std::all_of(f.begin(), f.end(), [&](int v) { return triangles[v] > 1; })) faces.push_back(f);
        again = faces.size() < s.faces.size();
        s.faces = faces;
        std::vector<char> used(s.r.size(), 0);
        for (const auto& f : s.faces) for (int v : f) used[v] = 1;
        std::size_t n = 0;
        for (std::size_t i = 0; i < s.r.size(); i++)
          if (used[i]) { number[i] = static_cast<int>(n);  s.r[n] = s.r[i];  s.home[n] = s.home[i];  n++; }
        s.r.resize(n);
        s.home.resize(n);
        for (auto& f : s.faces) for (int& v : f) v = number[v];
      }
      if (s.faces.empty()) throw std::invalid_argument("This surface is too small.");
    }

    void complete(Surface& s)
    {
      s.grown.assign(s.r.size(), 0.0);
      s.held.assign(s.r.size(), 0);
      s.rest_equilateral();
    }
  }

  void Surface::rest_as_built()
  {
    rest.resize(faces.size());
    for (std::size_t f = 0; f < faces.size(); f++)
      for (int k = 0; k < 3; k++) rest[f][k] = (r[faces[f][(k + 1) % 3]] - r[faces[f][k]]).len2();
  }

  void Surface::rest_equilateral() { rest.assign(faces.size(), {1.0, 1.0, 1.0}); }

  Surface sphere(int m, int n)
  {
    if (m < 0 || n < 0 || m + n < 1) throw std::invalid_argument("The two numbers of the lattice cannot both be zero.");
    const double t = (1 + std::sqrt(5.0)) / 2;
    const std::vector<Vec3> corner = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
    const std::vector<std::array<int, 3>> sides = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
                                                   {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
    std::map<std::pair<int, int>, int> across;          // the corner of the side to the left of a directed edge
    for (const auto& f : sides) for (int k = 0; k < 3; k++) across[{f[k], f[(k + 1) % 3]}] = f[(k + 2) % 3];

    Surface s;
    s.kind = Surface::Kind::SPHERE;
    std::map<std::array<long, 3>, int> number;
    std::set<std::array<int, 3>> seen;
    const long T = static_cast<long>(m) * m + static_cast<long>(m) * n + static_cast<long>(n) * n;

    // Lattice point (i, j) in terms of the corners (0, 0), (m, n) and (-n, m + n) of a side, times T
    auto weights = [&](long i, long j) { long v = i * (m + n) + j * n, w = j * m - i * n;  return std::array<long, 3>{T - v - w, v, w}; };
    auto place = [&](const std::array<int, 3>& f, std::array<long, 3> w)
    {
      std::array<int, 3> c = f;
      for (int k = 0; k < 3; k++)
        if (w[k] < 0)                                   // beyond the edge opposite to corner k, so on the next side
        {
          int a = (k + 1) % 3, b = (k + 2) % 3;
          c[k] = across.at({f[b], f[a]});
          w[a] += w[k];  w[b] += w[k];  w[k] = -w[k];
          break;
        }
      Vec3 p = (double(w[0]) * corner[c[0]] + double(w[1]) * corner[c[1]] + double(w[2]) * corner[c[2]]) / double(T);
      auto [it, fresh] = number.try_emplace({std::lround(p[0] * 1e6), std::lround(p[1] * 1e6), std::lround(p[2] * 1e6)}, static_cast<int>(s.r.size()));
      if (fresh) s.r.push_back(p);
      return it->second;
    };
    for (const auto& f : sides)
      for (long i = -n - 1; i <= m + 1; i++)
        for (long j = -1; j <= m + n + 1; j++)
          for (int down = 0; down < 2; down++)
          {
            std::array<std::array<long, 3>, 3> w = down ? std::array<std::array<long, 3>, 3>{weights(i + 1, j), weights(i + 1, j + 1), weights(i, j + 1)}
                                                        : std::array<std::array<long, 3>, 3>{weights(i, j), weights(i + 1, j), weights(i, j + 1)};
            bool inside = true;
            for (int k = 0; k < 3; k++) inside = inside && w[0][k] + w[1][k] + w[2][k] >= 0;
            if (!inside) continue;
            std::array<int, 3> face = {place(f, w[0]), place(f, w[1]), place(f, w[2])}, sorted = face;
            std::sort(sorted.begin(), sorted.end());
            if (seen.insert(sorted).second) s.faces.push_back(face);
          }
    if (static_cast<long>(s.r.size()) != 10 * T + 2 || static_cast<long>(s.faces.size()) != 20 * T) throw std::logic_error("The sphere is not complete.");

    // As large as the area of its triangles demands
    s.size = std::sqrt(s.faces.size() * ROW / 2 / (4 * PI));
    for (Vec3& p : s.r) { p = p.normalized();  s.home.push_back(p);  p = s.size * p; }
    complete(s);
    return s;
  }

  Surface disc(int sectors, double radius, bool round)
  {
    if (sectors < 3 || sectors > 12) throw std::invalid_argument("A disc has 3 to 12 sectors.");
    Surface s;
    s.kind = Surface::Kind::DISC;
    s.size = radius;
    std::map<std::array<int, 3>, int> number;           // sector, i, j with i > 0
    auto at = [&](int sector, int i, int j)
    {
      if (i == 0 && j == 0) sector = 0;
      else if (i == 0) { sector = (sector + 1) % sectors;  i = j;  j = 0; }
      double x = i + 0.5 * j, y = ROW * j, d = std::hypot(x, y);
      if (round ? d > radius + 1e-9 : i + j > radius + 1e-9) return -1;
      auto [it, fresh] = number.try_emplace({sector, i, j}, static_cast<int>(s.r.size()));
      if (fresh)
      {
        double angle = (sector * PI / 3 + std::atan2(y, x)) * 6 / sectors;
        s.r.push_back({d * std::cos(angle), d * std::sin(angle), 0.0});
        s.home.push_back(s.r.back() / radius);
      }
      return it->second;
    };
    int most = static_cast<int>(std::ceil(radius)) + 1;
    for (int k = 0; k < sectors; k++)
      for (int i = 0; i <= most; i++)
        for (int j = 0; j <= most; j++)
        {
          std::array<int, 3> up = {at(k, i, j), at(k, i + 1, j), at(k, i, j + 1)}, down = {at(k, i + 1, j), at(k, i + 1, j + 1), at(k, i, j + 1)};
          for (const auto& f : {up, down}) if (std::min({f[0], f[1], f[2]}) >= 0) s.faces.push_back(f);
        }
    trim(s);
    complete(s);
    return s;
  }

  Surface sheet(double length, double width)
  {
    Surface s;
    s.kind = Surface::Kind::SHEET;
    int columns = static_cast<int>(std::lround(length)), rows = static_cast<int>(std::lround(width / ROW));
    if (columns < 2 || rows < 2) throw std::invalid_argument("This sheet is too small.");
    s.size = rows * ROW / 2;
    for (int j = 0; j <= rows; j++)
      for (int i = 0; i <= columns; i++)
      {
        s.r.push_back({i + 0.5 * (j % 2) - 0.5 * columns - 0.25, j * ROW - s.size, 0.0});
        s.home.push_back({s.r.back()[0] / (0.5 * columns), s.r.back()[1] / s.size, 0.0});
      }
    auto at = [&](int i, int j) { return j * (columns + 1) + i; };
    for (int j = 0; j < rows; j++)
      for (int i = 0; i < columns; i++)
        if (j % 2 == 0) { s.faces.push_back({at(i, j), at(i + 1, j), at(i, j + 1)});  s.faces.push_back({at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)}); }
        else { s.faces.push_back({at(i, j), at(i + 1, j), at(i + 1, j + 1)});  s.faces.push_back({at(i, j), at(i + 1, j + 1), at(i, j + 1)}); }
    trim(s);
    complete(s);
    return s;
  }
}
