#include "roomcore/Bvh.h"

#include <algorithm>
#include <limits>

namespace rc
{
void Bvh::build (const std::vector<Triangle>& triangles)
{
    tris = triangles;
    nodes.clear();
    nodes.reserve (tris.size() * 2 + 1);
    if (! tris.empty())
        buildRecursive (0, (int) tris.size());
}

int Bvh::buildRecursive (int first, int count)
{
    Node node;
    node.bmin = { 1e300, 1e300, 1e300 };
    node.bmax = { -1e300, -1e300, -1e300 };
    Vec3 cmin = node.bmin, cmax = node.bmax;

    for (int i = first; i < first + count; ++i)
    {
        const auto& t = tris[(size_t) i];
        node.bmin = vmin (node.bmin, vmin (t.v0, vmin (t.v1, t.v2)));
        node.bmax = vmax (node.bmax, vmax (t.v0, vmax (t.v1, t.v2)));
        const Vec3 c = (t.v0 + t.v1 + t.v2) / 3.0;
        cmin = vmin (cmin, c);
        cmax = vmax (cmax, c);
    }

    const int index = (int) nodes.size();
    nodes.push_back (node);

    if (count <= 4)
    {
        nodes[(size_t) index].first = first;
        nodes[(size_t) index].count = count;
        return index;
    }

    const Vec3 ext = cmax - cmin;
    const int axis = ext.x > ext.y ? (ext.x > ext.z ? 0 : 2) : (ext.y > ext.z ? 1 : 2);
    const int mid = first + count / 2;
    std::nth_element (tris.begin() + first, tris.begin() + mid, tris.begin() + first + count,
                      [axis] (const Triangle& a, const Triangle& b)
                      {
                          return (a.v0[axis] + a.v1[axis] + a.v2[axis]) < (b.v0[axis] + b.v1[axis] + b.v2[axis]);
                      });

    const int l = buildRecursive (first, mid - first);
    const int r = buildRecursive (mid, first + count - mid);
    nodes[(size_t) index].left = l;
    nodes[(size_t) index].right = r;
    nodes[(size_t) index].count = 0;
    return index;
}

bool Bvh::hitTriangle (const Triangle& t, const Vec3& o, const Vec3& d, double& tOut)
{
    // Moller-Trumbore, two-sided
    const Vec3 e1 = t.v1 - t.v0, e2 = t.v2 - t.v0;
    const Vec3 p = cross (d, e2);
    const double det = dot (e1, p);
    if (std::abs (det) < 1e-14) return false;
    const double inv = 1.0 / det;
    const Vec3 s = o - t.v0;
    const double u = dot (s, p) * inv;
    if (u < -1e-9 || u > 1.0 + 1e-9) return false;
    const Vec3 q = cross (s, e1);
    const double v = dot (d, q) * inv;
    if (v < -1e-9 || u + v > 1.0 + 1e-9) return false;
    tOut = dot (e2, q) * inv;
    return true;
}

bool Bvh::hitBox (const Vec3& bmin, const Vec3& bmax, const Vec3& o, const Vec3& invD, double tMin, double tMax)
{
    for (int a = 0; a < 3; ++a)
    {
        double t0 = (bmin[a] - o[a]) * invD[a];
        double t1 = (bmax[a] - o[a]) * invD[a];
        if (t0 > t1) std::swap (t0, t1);
        tMin = std::max (tMin, t0);
        tMax = std::min (tMax, t1);
        if (tMax < tMin) return false;
    }
    return true;
}

namespace
{
Vec3 safeInverse (const Vec3& d)
{
    auto inv = [] (double v) { return std::abs (v) < 1e-300 ? (v >= 0 ? 1e300 : -1e300) : 1.0 / v; };
    return { inv (d.x), inv (d.y), inv (d.z) };
}
} // namespace

bool Bvh::intersect (const Vec3& o, const Vec3& d, double tMin, double tMax, RayHit& hit) const
{
    if (nodes.empty()) return false;
    const Vec3 invD = safeInverse (d);
    int stack[128];
    int sp = 0;
    stack[sp++] = 0;
    bool found = false;
    double best = tMax;

    while (sp > 0)
    {
        const Node& n = nodes[(size_t) stack[--sp]];
        if (! hitBox (n.bmin, n.bmax, o, invD, tMin, best)) continue;

        if (n.count > 0)
        {
            for (int i = n.first; i < n.first + n.count; ++i)
            {
                double t;
                if (hitTriangle (tris[(size_t) i], o, d, t) && t > tMin && t < best)
                {
                    best = t;
                    hit.t = t;
                    hit.triangle = i;
                    found = true;
                }
            }
        }
        else if (sp < 126)
        {
            stack[sp++] = n.left;
            stack[sp++] = n.right;
        }
    }
    return found;
}

bool Bvh::occluded (const Vec3& o, const Vec3& d, double tMin, double tMax, int ignoreA, int ignoreB) const
{
    if (nodes.empty()) return false;
    const Vec3 invD = safeInverse (d);
    int stack[128];
    int sp = 0;
    stack[sp++] = 0;

    while (sp > 0)
    {
        const Node& n = nodes[(size_t) stack[--sp]];
        if (! hitBox (n.bmin, n.bmax, o, invD, tMin, tMax)) continue;

        if (n.count > 0)
        {
            for (int i = n.first; i < n.first + n.count; ++i)
            {
                const auto& tri = tris[(size_t) i];
                if (tri.surface == ignoreA || tri.surface == ignoreB) continue;
                double t;
                if (hitTriangle (tri, o, d, t) && t > tMin && t < tMax)
                    return true;
            }
        }
        else if (sp < 126)
        {
            stack[sp++] = n.left;
            stack[sp++] = n.right;
        }
    }
    return false;
}

int Bvh::countCrossings (const Vec3& o, const Vec3& d, double tMin, int solid) const
{
    int count = 0;
    for (const auto& tri : tris)
    {
        if (tri.solid != solid) continue;
        double t;
        if (hitTriangle (tri, o, d, t) && t > tMin)
            ++count;
    }
    return count;
}
} // namespace rc
