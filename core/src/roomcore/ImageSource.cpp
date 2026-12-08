#include "roomcore/ImageSource.h"

#include <cmath>

namespace rc
{
namespace
{
constexpr double kEps = 1e-7;

BandArray airAmplitude (const BandArray& airDbPerM, double distance)
{
    BandArray a {};
    for (int b = 0; b < kNumBands; ++b)
        a[(size_t) b] = std::pow (10.0, -airDbPerM[(size_t) b] * distance / 20.0);
    return a;
}

bool pointInSurface (const AcousticMesh& mesh, const Surface& s, const Vec3& p)
{
    for (int ti : s.triangles)
    {
        const Triangle& t = mesh.triangles[(size_t) ti];
        const Vec3 v0 = t.v1 - t.v0, v1 = t.v2 - t.v0, v2 = p - t.v0;
        const double d00 = dot (v0, v0), d01 = dot (v0, v1), d11 = dot (v1, v1);
        const double d20 = dot (v2, v0), d21 = dot (v2, v1);
        const double den = d00 * d11 - d01 * d01;
        if (std::abs (den) < 1e-20) continue;
        const double v = (d11 * d20 - d01 * d21) / den;
        const double w = (d00 * d21 - d01 * d20) / den;
        const double u = 1.0 - v - w;
        if (u >= -1e-9 && v >= -1e-9 && w >= -1e-9) return true;
    }
    return false;
}

bool segmentClear (const AcousticMesh& mesh, const Vec3& a, const Vec3& b, int ignoreA, int ignoreB)
{
    const Vec3 d = b - a;
    const double len = length (d);
    if (len < 1e-9) return true;
    return ! mesh.bvh.occluded (a, d / len, 1e-6, len - 1e-6, ignoreA, ignoreB);
}

// ---- shoebox lattice --------------------------------------------------------------------------
void shoeboxPaths (const AcousticMesh& mesh, const Speaker& spk, const std::vector<Listener>& listeners,
                   const BandArray& air, double tMax, std::vector<std::vector<SoundPath>>& out, IsmInfo& info)
{
    const Vec3 lo = mesh.boundsMin;
    const Vec3 L = mesh.boundsMax - mesh.boundsMin;
    const Vec3 s = spk.position - lo;
    const double rMax = tMax * kSpeedOfSound;

    // per-wall specular amplitude: walls x0, x1, y0, y1, z0, z1
    std::array<BandArray, 6> wallAmp;
    for (int w = 0; w < 6; ++w)
        wallAmp[(size_t) w] = mesh.surfaces[(size_t) mesh.shoeboxWall[(size_t) w]].specularAmplitude;

    // precompute powers of wall amplitudes
    const int nMax[3] = { (int) std::ceil (rMax / (2.0 * L.x)) + 1,
                          (int) std::ceil (rMax / (2.0 * L.y)) + 1,
                          (int) std::ceil (rMax / (2.0 * L.z)) + 1 };

    auto powBand = [] (const BandArray& a, int k)
    {
        BandArray r = bandsFill (1.0);
        for (int b = 0; b < kNumBands; ++b) r[(size_t) b] = std::pow (a[(size_t) b], k);
        return r;
    };

    const DirectivityTable directivity (spk);

    for (size_t li = 0; li < listeners.size(); ++li)
    {
        const Vec3 r = listeners[li].position - lo;
        auto& paths = out[li];

        for (int qx = 0; qx <= 1; ++qx)
        for (int nx = -nMax[0]; nx <= nMax[0]; ++nx)
        {
            const double ix = (1 - 2 * qx) * s.x + 2.0 * nx * L.x;
            const double dx = ix - r.x;
            if (std::abs (dx) > rMax) continue;
            for (int qy = 0; qy <= 1; ++qy)
            for (int ny = -nMax[1]; ny <= nMax[1]; ++ny)
            {
                const double iy = (1 - 2 * qy) * s.y + 2.0 * ny * L.y;
                const double dy = iy - r.y;
                if (dx * dx + dy * dy > rMax * rMax) continue;
                for (int qz = 0; qz <= 1; ++qz)
                for (int nz = -nMax[2]; nz <= nMax[2]; ++nz)
                {
                    const double iz = (1 - 2 * qz) * s.z + 2.0 * nz * L.z;
                    const double dz = iz - r.z;
                    const double dist = std::sqrt (dx * dx + dy * dy + dz * dz);
                    if (dist > rMax || dist < 1e-6) continue;
                    ++info.candidates;

                    // reflection counts per wall (Allen & Berkley): |n - q| on the min wall, |n| on the max wall
                    const int cx0 = std::abs (nx - qx), cx1 = std::abs (nx);
                    const int cy0 = std::abs (ny - qy), cy1 = std::abs (ny);
                    const int cz0 = std::abs (nz - qz), cz1 = std::abs (nz);

                    // emission direction at the real source: mirror the image->listener vector back
                    Vec3 emit = { r.x - ix, r.y - iy, r.z - iz };
                    if (qx) emit.x = -emit.x;
                    if (qy) emit.y = -emit.y;
                    if (qz) emit.z = -emit.z;
                    const BandArray dir = directivity (emit);

                    const auto px0 = powBand (wallAmp[0], cx0), px1 = powBand (wallAmp[1], cx1);
                    const auto py0 = powBand (wallAmp[2], cy0), py1 = powBand (wallAmp[3], cy1);
                    const auto pz0 = powBand (wallAmp[4], cz0), pz1 = powBand (wallAmp[5], cz1);
                    const auto airA = airAmplitude (air, dist);

                    SoundPath p;
                    p.distanceM = dist;
                    p.delayS = dist / kSpeedOfSound;
                    p.order = cx0 + cx1 + cy0 + cy1 + cz0 + cz1;
                    p.imagePosition = Vec3 { ix, iy, iz } + lo;
                    p.arrival = normalize (p.imagePosition - listeners[li].position);
                    for (int b = 0; b < kNumBands; ++b)
                        p.amplitude[(size_t) b] = (1.0 / dist) * dir[(size_t) b] * airA[(size_t) b]
                                                  * px0[(size_t) b] * px1[(size_t) b] * py0[(size_t) b]
                                                  * py1[(size_t) b] * pz0[(size_t) b] * pz1[(size_t) b];
                    paths.push_back (p);
                    ++info.validPaths;
                }
            }
        }
    }
}

// ---- general mesh (Borish) ---------------------------------------------------------------------
struct ImageNode
{
    Vec3 position;
    int parent = -1;
    int surface = -1;
    int order = 0;
};

void generalPaths (const AcousticMesh& mesh, const Speaker& spk, const std::vector<Listener>& listeners,
                   const BandArray& air, double tMax, const IsmPlan& plan,
                   std::vector<std::vector<SoundPath>>& out, IsmInfo& info)
{
    const int maxOrder = plan.order;
    const double rMax = tMax * kSpeedOfSound;
    const Vec3 centre = (mesh.boundsMin + mesh.boundsMax) * 0.5;
    const double radius = 0.5 * length (mesh.boundsMax - mesh.boundsMin);
    const int S = (int) mesh.surfaces.size();

    std::vector<ImageNode> nodes;
    nodes.push_back ({ spk.position, -1, -1, 0 });
    size_t levelStart = 0;

    for (int order = 1; order <= maxOrder; ++order)
    {
        const size_t levelEnd = nodes.size();
        for (size_t ni = levelStart; ni < levelEnd; ++ni)
        {
            const ImageNode parent = nodes[ni];
            for (int si = 0; si < S; ++si)
            {
                if (si == parent.surface) continue;
                if (order > plan.minorOrder && ! plan.minor.empty() && plan.minor[(size_t) si]) continue;
                const Surface& s = mesh.surfaces[(size_t) si];
                const double h = dot (s.normal, parent.position) - s.planeD;
                if (s.twoSided ? std::abs (h) < kEps : h < kEps) continue;   // image must be in front
                const Vec3 img = parent.position - s.normal * (2.0 * h);
                if (length (img - centre) - radius > rMax) continue;           // can never arrive in time
                nodes.push_back ({ img, (int) ni, si, order });
            }
        }
        levelStart = levelEnd;
    }
    info.candidates += (long long) nodes.size();

    const DirectivityTable directivity (spk);

    for (size_t li = 0; li < listeners.size(); ++li)
    {
        const Vec3 Lpos = listeners[li].position;
        auto& paths = out[li];

        for (size_t ni = 0; ni < nodes.size(); ++ni)
        {
            const ImageNode& node = nodes[ni];
            const double dist = length (node.position - Lpos);
            if (dist > rMax || dist < 1e-6) continue;

            // back-trace from the listener through the reflection chain
            Vec3 P = Lpos;
            int prevSurface = -1;
            bool valid = true;
            BandArray refl = bandsFill (1.0);
            int idx = (int) ni;
            // reflection points (listener side first) for the finite-reflector correction
            Vec3 chainPts[16];
            int chainSurf[16];
            int chainLen = 0;
            while (valid && nodes[(size_t) idx].parent >= 0)
            {
                const ImageNode& n = nodes[(size_t) idx];
                const Surface& s = mesh.surfaces[(size_t) n.surface];
                const double hp = dot (s.normal, P) - s.planeD;
                if (s.twoSided ? std::abs (hp) < kEps : hp < kEps) { valid = false; break; }   // P must face the surface
                const Vec3 d = n.position - P;
                const double denom = dot (s.normal, d);
                if (std::abs (denom) < 1e-12) { valid = false; break; }
                const double t = (s.planeD - dot (s.normal, P)) / denom;
                if (t <= 1e-9 || t >= 1.0 - 1e-9) { valid = false; break; }
                const Vec3 Q = P + d * t;
                if (! pointInSurface (mesh, s, Q)) { valid = false; break; }
                if (! segmentClear (mesh, P, Q, n.surface, prevSurface)) { valid = false; break; }
                for (int b = 0; b < kNumBands; ++b) refl[(size_t) b] *= s.specularAmplitude[(size_t) b];
                if (chainLen < 16) { chainPts[chainLen] = Q; chainSurf[chainLen] = n.surface; ++chainLen; }
                prevSurface = n.surface;
                P = Q;
                idx = n.parent;
            }
            if (! valid) continue;
            if (! segmentClear (mesh, P, spk.position, prevSurface, -1)) continue;

            // free-standing reflectors smaller than the Fresnel zone reflect less at low frequencies
            if (chainLen > 0 && plan.finiteReflectors)
            {
                double toListener[16], toSource[16];   // unfolded path length on each side of reflection j
                double acc = 0;
                Vec3 prev = Lpos;
                for (int j = 0; j < chainLen; ++j) { acc += length (chainPts[j] - prev); toListener[j] = acc; prev = chainPts[j]; }
                acc = 0;
                prev = spk.position;
                for (int j = chainLen - 1; j >= 0; --j) { acc += length (chainPts[j] - prev); toSource[j] = acc; prev = chainPts[j]; }
                for (int j = 0; j < chainLen; ++j)
                {
                    const Surface& s = mesh.surfaces[(size_t) chainSurf[j]];
                    if (! s.freeStanding) continue;
                    const Vec3 src = (j + 1 < chainLen) ? chainPts[j + 1] : spk.position;
                    const Vec3 u = normalize (chainPts[j] - src);   // incidence direction
                    const double cu = dot (u, s.axisU), cv = dot (u, s.axisV);
                    const double LeffU = s.extentU * std::sqrt (std::max (0.0, 1.0 - cu * cu));
                    const double LeffV = s.extentV * std::sqrt (std::max (0.0, 1.0 - cv * cv));
                    const BandArray e = finiteReflectorEnergy (LeffU, LeffV, toSource[j], toListener[j]);
                    for (int b = 0; b < kNumBands; ++b) refl[(size_t) b] *= std::sqrt (e[(size_t) b]);
                }
            }

            const BandArray dir = directivity (P - spk.position);   // first leg leaves towards P
            const auto airA = airAmplitude (air, dist);
            SoundPath p;
            p.distanceM = dist;
            p.delayS = dist / kSpeedOfSound;
            p.order = node.order;
            p.imagePosition = node.position;
            p.arrival = normalize (node.position - Lpos);
            for (int j = 0; j < std::min (chainLen, 4); ++j) p.via[(size_t) j] = chainSurf[chainLen - 1 - j];
            for (int b = 0; b < kNumBands; ++b)
                p.amplitude[(size_t) b] = refl[(size_t) b] * dir[(size_t) b] * airA[(size_t) b] / dist;
            paths.push_back (p);
            ++info.validPaths;
        }
    }
}
} // namespace

double shoeboxIsmTime (const AcousticMesh& mesh, const SimSettings& settings)
{
    // keep the lattice below ~40k images: N ~ (4/3) pi r^3 / V
    const double V = std::max (mesh.volume, 1e-3);
    const double rCap = std::cbrt (40000.0 * V * 3.0 / (4.0 * kPi));
    return std::min (settings.shoeboxIsmTimeS, rCap / kSpeedOfSound);
}

BandArray finiteReflectorEnergy (double LeffU, double LeffV, double d1, double d2)
{
    BandArray e = bandsFill (1.0);
    if (d1 <= 0 || d2 <= 0) return e;
    const double aStar = 2.0 * d1 * d2 / (d1 + d2);
    auto factor = [&] (double Leff, double f)
    {
        if (Leff <= 1e-6) return 0.0;
        const double fg = kSpeedOfSound * aStar / (2.0 * Leff * Leff);
        return std::min (1.0, f / fg);
    };
    for (int b = 0; b < kNumBands; ++b)
    {
        double acc = 0;
        for (int k = 0; k < 5; ++k)
        {
            const double f = kBandCentres[(size_t) b] * std::pow (2.0, -0.5 + 0.25 * k);
            acc += factor (LeffU, f) * factor (LeffV, f);
        }
        e[(size_t) b] = acc / 5.0;
    }
    return e;
}

IsmPlan planGeneralIsm (const AcousticMesh& mesh, const SimSettings& settings)
{
    constexpr double kBudget = 200000.0;   // image-tree nodes per speaker (estimate)
    IsmPlan plan;
    plan.minor.assign (mesh.surfaces.size(), 0);
    double M = 0, m = 0;
    for (size_t i = 0; i < mesh.surfaces.size(); ++i)
    {
        const auto& s = mesh.surfaces[i];
        plan.minor[i] = (s.freeStanding && s.area < kMajorSurfaceAreaM2) ? 1 : 0;
        (plan.minor[i] ? m : M) += 1.0;
    }
    // about half of the surfaces face any given image source (the rest are culled)
    auto estimate = [&] (int order, int minorOrder)
    {
        double level = M + m, total = level;
        for (int k = 2; k <= order; ++k)
        {
            level *= 0.5 * (M + (k <= minorOrder ? m : 0.0));
            total += level;
        }
        return total;
    };
    int order = std::max (0, settings.ismOrder);
    while (order > 1 && estimate (order, 1) > kBudget) --order;
    int minorOrder = std::min (1, order);
    while (minorOrder < order && estimate (order, minorOrder + 1) <= kBudget) ++minorOrder;
    if (m == 0) minorOrder = order;
    plan.order = order;
    plan.minorOrder = minorOrder;
    plan.finiteReflectors = settings.finiteReflectors;
    return plan;
}

int effectiveIsmOrder (const AcousticMesh& mesh, const SimSettings& settings)
{
    return planGeneralIsm (mesh, settings).order;
}

std::vector<std::vector<SoundPath>> computeImageSources (const AcousticMesh& mesh, const Speaker& speaker,
                                                         const std::vector<Listener>& listeners,
                                                         const SimSettings& settings, const BandArray& airDbPerM,
                                                         double maxTimeS, IsmInfo* infoOut)
{
    std::vector<std::vector<SoundPath>> out (listeners.size());
    IsmInfo info;
    if (mesh.isShoebox)
    {
        info.shoebox = true;
        info.timeLimitS = std::min (maxTimeS, shoeboxIsmTime (mesh, settings));
        shoeboxPaths (mesh, speaker, listeners, airDbPerM, info.timeLimitS, out, info);
    }
    else
    {
        const IsmPlan plan = planGeneralIsm (mesh, settings);
        info.orderUsed = plan.order;
        info.minorOrderUsed = plan.minorOrder;
        for (auto f : plan.minor) info.minorSurfaces += f ? 1 : 0;
        generalPaths (mesh, speaker, listeners, airDbPerM, maxTimeS, plan, out, info);
    }
    if (infoOut) *infoOut = info;
    return out;
}

HandoffRule handoffFor (const AcousticMesh& mesh, const IsmInfo& info)
{
    HandoffRule r;
    if (mesh.isShoebox)
    {
        r.maxSpecularOrder = 1 << 30;
        r.maxSpecularTime = info.timeLimitS;
    }
    else
    {
        r.maxSpecularOrder = info.orderUsed;
        r.maxSpecularTime = 1e30;
        if (info.minorSurfaces > 0 && info.minorOrderUsed < info.orderUsed)
        {
            r.minorSurface.assign (mesh.surfaces.size(), 0);
            for (size_t i = 0; i < mesh.surfaces.size(); ++i)
                r.minorSurface[i] = (mesh.surfaces[i].freeStanding && mesh.surfaces[i].area < kMajorSurfaceAreaM2) ? 1 : 0;
            r.maxMinorOrder = info.minorOrderUsed;
        }
    }
    return r;
}
} // namespace rc
