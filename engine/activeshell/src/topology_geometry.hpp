#pragma once

#include "vec.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <limits>

namespace AS::TopologyGeometry
{
    constexpr double tolerance = 128.0 * std::numeric_limits<double>::epsilon();

    inline bool finite(const Vec3 &v)
    {
        return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
    }

    inline double max_component(const Vec3 &v)
    {
        return std::max({std::abs(v[0]), std::abs(v[1]), std::abs(v[2])});
    }

    // Dimensionless edges keep area, quality and orientation checks independent
    // of simulation length units. The returned normal is not normalized.
    inline bool triangle(const std::array<Vec3, 3> &p, Vec3 &normal, double &quality)
    {
        if (!finite(p[0]) || !finite(p[1]) || !finite(p[2]))
            return false;
        Vec3 a = p[1] - p[0], b = p[2] - p[0];
        const double scale = std::max(max_component(a), max_component(b));
        if (!std::isfinite(scale) || scale <= 0.0)
            return false;
        a = a / scale;
        b = b / scale;
        normal = a.cross(b);
        const double length = normal.len();
        quality = 2.0 * std::sqrt(3.0) * length / (a.len2() + b.len2() + (a-b).len2());
        return std::isfinite(quality) && quality > tolerance;
    }

    inline bool aligned(const Vec3 &a, const Vec3 &b)
    {
        return a.dot(b) > 1e-12 * a.len() * b.len();
    }

    // Check the rounded 3D insertion position before replacing the parent face.
    inline bool valid_subdivision(const std::array<Vec3, 3> &parent,
                                  std::initializer_list<std::array<Vec3, 3>> children)
    {
        Vec3 parent_normal, child_normal;
        double quality;
        if (!triangle(parent, parent_normal, quality))
            return false;
        for (const auto &child : children)
            if (!triangle(child, child_normal, quality) || !aligned(parent_normal, child_normal))
                return false;
        return true;
    }

    struct Triangle
    {
        std::array<int, 3> ids;
        std::array<Vec3, 3> points;
    };

    // Intersections on a topologically shared vertex/edge are allowed. All
    // other contacts (including coplanar overlap) are rejected. This is a local
    // predicate; callers choose the neighborhood, not a global surface search.
    inline bool overlap(const Triangle &first, const Triangle &second)
    {
        // Broad-phase rejection before normalization or plane tests.
        for (int k = 0; k < 3; ++k)
        {
            const double lo0 = std::min({first.points[0][k], first.points[1][k], first.points[2][k]});
            const double hi0 = std::max({first.points[0][k], first.points[1][k], first.points[2][k]});
            const double lo1 = std::min({second.points[0][k], second.points[1][k], second.points[2][k]});
            const double hi1 = std::max({second.points[0][k], second.points[1][k], second.points[2][k]});
            if (hi0 < lo1 || hi1 < lo0)
                return false;
        }
        std::array<Vec3, 3> a, b;
        const Vec3 origin = first.points[0];
        double scale = 0.0;
        for (int i = 0; i < 3; ++i)
        {
            a[i] = first.points[i] - origin;
            b[i] = second.points[i] - origin;
            scale = std::max({scale, max_component(a[i]), max_component(b[i])});
        }
        if (!std::isfinite(scale) || scale <= 0.0)
            return true;
        for (int i = 0; i < 3; ++i) { a[i] = a[i] / scale; b[i] = b[i] / scale; }
        std::array<Vec3, 3> common;
        int count = 0;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                if (first.ids[i] == second.ids[j])
                    common[count++] = a[i];
        if (count == 3)
            return true;
        if (count == 2)
        {
            // Non-coplanar triangles sharing an edge can only intersect on
            // that edge. Coplanar triangles overlap iff their third vertices
            // are on the same side. This is the common manifold-neighbor case.
            const Vec3 edge=common[1]-common[0];
            Vec3 side0, side1;
            for(int i=0;i<3;++i)
            {
                if(first.ids[i]!=second.ids[0] && first.ids[i]!=second.ids[1] && first.ids[i]!=second.ids[2])
                    side0=edge.cross(a[i]-common[0]);
                if(second.ids[i]!=first.ids[0] && second.ids[i]!=first.ids[1] && second.ids[i]!=first.ids[2])
                    side1=edge.cross(b[i]-common[0]);
            }
            const double product=side0.len()*side1.len();
            if(product<=0.0) return true;
            if(side0.cross(side1).len()>tolerance*product) return false;
            return side0.dot(side1)>=0.0;
        }
        if (count == 1)
        {
            auto separates = [&](const auto &p,const auto &q)
            {
                Vec3 n=(p[1]-p[0]).cross(p[2]-p[0]);
                const double length=n.len();
                if(length<=tolerance) return false;
                n=n/length;
                bool above=true,below=true,coplanar=true;
                for(const auto &point:q)
                    if((point-common[0]).len2()>tolerance*tolerance)
                    {
                        const double d=n.dot(point-common[0]);
                        above &= d>tolerance;
                        below &= d<-tolerance;
                        coplanar &= std::abs(d)<=tolerance;
                    }
                if(above || below) return true;
                if(!coplanar) return false;
                for(int i=0;i<3;++i)
                {
                    if((p[i]-common[0]).len2()>tolerance*tolerance && (p[(i+1)%3]-common[0]).len2()>tolerance*tolerance)
                        continue;
                    const Vec3 edge=p[(i+1)%3]-p[i];
                    bool outside=true;
                    for(int j=0;j<3;++j)
                        if((q[j]-common[0]).len2()>tolerance*tolerance)
                            outside &= edge.cross(q[j]-p[i]).dot(n)<-tolerance*edge.len();
                    if(outside) return true;
                }
                return false;
            };
            if(separates(a,b) || separates(b,a)) return false;
        }
        auto allowed = [&](const Vec3 &p)
        {
            if (count == 0) return false;
            if (count == 1) return (p-common[0]).len() <= tolerance;
            const Vec3 edge = common[1]-common[0];
            const double t = (p-common[0]).dot(edge) / edge.len2();
            return t >= -tolerance && t <= 1.0+tolerance &&
                   (p-common[0]-std::clamp(t, 0.0, 1.0)*edge).len() <= tolerance;
        };
        auto edge_hits = [&](const Vec3 &p, const Vec3 &q, const std::array<Vec3,3> &tri)
        {
            Vec3 n = (tri[1]-tri[0]).cross(tri[2]-tri[0]);
            const double norm = n.len();
            if (norm <= tolerance) return true;
            n = n / norm;
            const double dp = n.dot(p-tri[0]), dq = n.dot(q-tri[0]);
            if ((dp > tolerance && dq > tolerance) || (dp < -tolerance && dq < -tolerance))
                return false;
            double lower = 0.0, upper = 1.0;
            if (std::abs(dp) > tolerance || std::abs(dq) > tolerance)
            {
                const double t = dp/(dp-dq);
                if (t < -tolerance || t > 1.0+tolerance) return false;
                lower = upper = std::clamp(t, 0.0, 1.0);
            }
            // Clip the segment (or its plane crossing) against the triangle.
            for (int i = 0; i < 3; ++i)
            {
                const Vec3 edge = tri[(i+1)%3]-tri[i];
                const double length = edge.len();
                if (length <= tolerance) return true;
                const double s0 = edge.cross(p-tri[i]).dot(n)/length;
                const double s1 = edge.cross(q-tri[i]).dot(n)/length;
                if (s0 < -tolerance && s1 < -tolerance) return false;
                if (s0 < -tolerance) lower = std::max(lower, s0/(s0-s1));
                if (s1 < -tolerance) upper = std::min(upper, s0/(s0-s1));
            }
            if (lower > upper+tolerance) return false;
            return !allowed(p+lower*(q-p)) || !allowed(p+upper*(q-p));
        };
        for (int i = 0; i < 3; ++i)
            if (edge_hits(a[i], a[(i+1)%3], b) || edge_hits(b[i], b[(i+1)%3], a))
                return true;
        return false;
    }
}
