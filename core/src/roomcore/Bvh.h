#pragma once

#include "roomcore/Vec3.h"

#include <vector>

namespace rc
{
struct Triangle
{
    Vec3 v0, v1, v2;
    Vec3 normal;        // unit, air side of the owning surface
    int surface = -1;
    int solid = -1;
};

struct RayHit
{
    double t = 0;
    int triangle = -1;
};

/** Bounding-volume hierarchy over triangles (median split, leaf size <= 4). */
class Bvh
{
public:
    void build (const std::vector<Triangle>& triangles);

    /** Closest hit with t in (tMin, tMax). Two-sided triangle test. */
    bool intersect (const Vec3& origin, const Vec3& dir, double tMin, double tMax, RayHit& hit) const;

    /** Any hit with t in (tMin, tMax), ignoring triangles of up to two surfaces. */
    bool occluded (const Vec3& origin, const Vec3& dir, double tMin, double tMax,
                   int ignoreSurfaceA = -1, int ignoreSurfaceB = -1) const;

    /** Count all crossings of the ray (t > tMin) with triangles of a given solid (parity tests). */
    int countCrossings (const Vec3& origin, const Vec3& dir, double tMin, int solid) const;

    const std::vector<Triangle>& triangles() const { return tris; }

private:
    struct Node
    {
        Vec3 bmin, bmax;
        int left = -1, right = -1;   // child nodes (internal)
        int first = 0, count = 0;    // triangle range (leaf if count > 0)
    };

    int buildRecursive (int first, int count);
    static bool hitTriangle (const Triangle& t, const Vec3& o, const Vec3& d, double& tOut);
    static bool hitBox (const Vec3& bmin, const Vec3& bmax, const Vec3& o, const Vec3& invD, double tMin, double tMax);

    std::vector<Triangle> tris;
    std::vector<Node> nodes;
};
} // namespace rc
