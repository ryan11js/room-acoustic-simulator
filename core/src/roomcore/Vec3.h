#pragma once

#include <cmath>
#include <algorithm>

namespace rc
{
/*  World coordinate convention (used everywhere in the project):
      +X = right, +Y = forward (length of room / car), +Z = up.  Right-handed.
    Azimuth is measured from +Y (straight ahead), counter-clockwise when viewed from above,
    so +90 deg points LEFT (-X).  Elevation is positive upward.  This matches the
    az/el convention of D'Andrea Fonseca et al. (2021), Table II. */
struct Vec3
{
    double x = 0, y = 0, z = 0;

    constexpr Vec3() = default;
    constexpr Vec3 (double X, double Y, double Z) : x (X), y (Y), z (Z) {}

    constexpr Vec3 operator+ (const Vec3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    constexpr Vec3 operator- (const Vec3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    constexpr Vec3 operator- () const              { return { -x, -y, -z }; }
    constexpr Vec3 operator* (double s) const      { return { x * s, y * s, z * s }; }
    constexpr Vec3 operator/ (double s) const      { return { x / s, y / s, z / s }; }
    Vec3& operator+= (const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-= (const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*= (double s)      { x *= s; y *= s; z *= s; return *this; }

    double operator[] (int i) const { return i == 0 ? x : (i == 1 ? y : z); }
    double& operator[] (int i)      { return i == 0 ? x : (i == 1 ? y : z); }

    bool operator== (const Vec3& o) const { return x == o.x && y == o.y && z == o.z; }
};

inline constexpr Vec3 operator* (double s, const Vec3& v) { return v * s; }
inline constexpr double dot (const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline constexpr Vec3 cross (const Vec3& a, const Vec3& b)
{
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
inline double length (const Vec3& v)   { return std::sqrt (dot (v, v)); }
inline double length2 (const Vec3& v)  { return dot (v, v); }
inline Vec3 normalize (const Vec3& v)
{
    const double l = length (v);
    return l > 1e-300 ? v / l : Vec3 { 0, 0, 0 };
}
inline Vec3 vmin (const Vec3& a, const Vec3& b) { return { std::min (a.x, b.x), std::min (a.y, b.y), std::min (a.z, b.z) }; }
inline Vec3 vmax (const Vec3& a, const Vec3& b) { return { std::max (a.x, b.x), std::max (a.y, b.y), std::max (a.z, b.z) }; }

inline Vec3 reflectDir (const Vec3& d, const Vec3& n) { return d - n * (2.0 * dot (d, n)); }

constexpr double kPi = 3.14159265358979323846;
inline double degToRad (double d) { return d * kPi / 180.0; }
inline double radToDeg (double r) { return r * 180.0 / kPi; }

/** Unit vector for azimuth/elevation in degrees (see convention above). */
inline Vec3 dirFromAzEl (double azDeg, double elDeg)
{
    const double az = degToRad (azDeg), el = degToRad (elDeg);
    return { -std::sin (az) * std::cos (el), std::cos (az) * std::cos (el), std::sin (el) };
}

/** Inverse of dirFromAzEl. Returns {azDeg in (-180,180], elDeg}. */
inline void azElFromDir (const Vec3& d, double& azDeg, double& elDeg)
{
    const Vec3 u = normalize (d);
    azDeg = radToDeg (std::atan2 (-u.x, u.y));
    elDeg = radToDeg (std::asin (std::clamp (u.z, -1.0, 1.0)));
}

/** Rotate v about the +Z axis by angleDeg (counter-clockwise seen from above). */
inline Vec3 rotateZ (const Vec3& v, double angleDeg)
{
    const double a = degToRad (angleDeg), c = std::cos (a), s = std::sin (a);
    return { c * v.x - s * v.y, s * v.x + c * v.y, v.z };
}
} // namespace rc
