#include "roomcore/RayTracer.h"

#include <cmath>
#include <mutex>

namespace rc
{
double autoReceiverRadius (double volume)
{
    return std::clamp (0.1 * std::cbrt (std::max (volume, 1e-3)), 0.08, 0.5);
}

namespace
{
Vec3 uniformSphere (Rng& rng)
{
    const double z = 2.0 * rng.uniform() - 1.0;
    const double phi = 2.0 * kPi * rng.uniform();
    const double r = std::sqrt (std::max (0.0, 1.0 - z * z));
    return { r * std::cos (phi), r * std::sin (phi), z };
}

/** Cosine-weighted (Lambert) direction in the hemisphere around n. */
Vec3 lambert (const Vec3& n, Rng& rng)
{
    const double u1 = rng.uniform(), u2 = rng.uniform();
    const double r = std::sqrt (u1);
    const double phi = 2.0 * kPi * u2;
    const Vec3 t = std::abs (n.x) < 0.9 ? normalize (cross (n, Vec3 { 1, 0, 0 })) : normalize (cross (n, Vec3 { 0, 1, 0 }));
    const Vec3 b = cross (n, t);
    return normalize (t * (r * std::cos (phi)) + b * (r * std::sin (phi)) + n * std::sqrt (std::max (0.0, 1.0 - u1)));
}
} // namespace

std::vector<EnergyHistogram> traceRays (const AcousticMesh& mesh, const Speaker& speaker,
                                        const std::vector<Listener>& listeners, const SimSettings& settings,
                                        const BandArray& airDbPerM, double maxTimeS, double rr,
                                        const HandoffRule& rule, RayTraceInfo* infoOut,
                                        const std::atomic<bool>* cancel)
{
    const size_t numBins = (size_t) std::ceil (maxTimeS / 0.001) + 1;
    const size_t L = listeners.size();
    std::vector<EnergyHistogram> result (L);
    for (auto& h : result) h.bins.assign (numBins, bandsFill (0.0));
    if (L == 0 || settings.rayCount <= 0) return result;

    const int N = settings.rayCount;
    const double maxDist = maxTimeS * kSpeedOfSound;
    const double vSphere = 4.0 / 3.0 * kPi * rr * rr * rr;
    const DirectivityTable directivity (speaker);

    BandArray airEnergyPerM {};
    for (int b = 0; b < kNumBands; ++b)
        airEnergyPerM[(size_t) b] = airDbPerM[(size_t) b] / 4.342944819;

    const int batches = std::max (1, std::min (256, N / 500));
    std::mutex mergeLock;
    long long leaked = 0, escaped = 0, totalRefl = 0;

    parallelFor (batches, [&] (int batch)
    {
        const int first = (int) ((long long) N * batch / batches);
        const int last  = (int) ((long long) N * (batch + 1) / batches);
        Rng rng (settings.seed * 7919ULL + (std::uint64_t) batch * 104729ULL + 17ULL);

        std::vector<std::vector<BandArray>> local (L, std::vector<BandArray> (numBins, bandsFill (0.0)));
        long long myLeaked = 0, myEscaped = 0, myRefl = 0;

        for (int r = first; r < last; ++r)
        {
            if (cancel && cancel->load (std::memory_order_relaxed)) break;

            Vec3 dir = uniformSphere (rng);
            const BandArray D = directivity (dir);
            BandArray E {};
            double e0 = 0;
            for (int b = 0; b < kNumBands; ++b)
            {
                E[(size_t) b] = (4.0 * kPi / N) * D[(size_t) b] * D[(size_t) b];
                e0 = std::max (e0, E[(size_t) b]);
            }
            if (e0 <= 0) continue;

            Vec3 pos = speaker.position;
            double travelled = 0;
            int order = 0;
            bool diffuse = false;
            bool ismCovered = true;   // false once a specular path leaves what the mixed-order ISM rendered

            for (int bounce = 0; bounce < 10000; ++bounce)
            {
                RayHit hit;
                const bool didHit = mesh.bvh.intersect (pos, dir, 1e-7, maxDist - travelled, hit);
                const double segLen = didHit ? hit.t : (maxDist - travelled);

                // ---- receiver detection along this segment ----
                for (size_t li = 0; li < L; ++li)
                {
                    const Vec3 oc = pos - listeners[li].position;
                    const double bq = dot (oc, dir);
                    const double cq = dot (oc, oc) - rr * rr;
                    const double disc = bq * bq - cq;
                    if (disc <= 0) continue;
                    const double sq = std::sqrt (disc);
                    const double t0 = std::max (0.0, -bq - sq), t1 = std::min (segLen, -bq + sq);
                    if (t1 <= t0) continue;
                    const double tMid = travelled + 0.5 * (t0 + t1);
                    const double time = tMid / kSpeedOfSound;
                    const bool counts = diffuse || ! ismCovered || order > rule.maxSpecularOrder || time > rule.maxSpecularTime;
                    if (! counts) continue;
                    const size_t bin = (size_t) (time / 0.001);
                    if (bin >= numBins) continue;
                    const double w = (t1 - t0) / vSphere;
                    auto& dst = local[li][bin];
                    for (int b = 0; b < kNumBands; ++b)
                        dst[(size_t) b] += E[(size_t) b] * w * std::exp (-airEnergyPerM[(size_t) b] * tMid);
                }

                if (! didHit) { if (travelled + segLen < maxDist - 1e-6) ++myEscaped; break; }

                travelled += hit.t;
                pos = pos + dir * hit.t;
                if (travelled >= maxDist) break;

                const Triangle& tri = mesh.bvh.triangles()[(size_t) hit.triangle];   // BVH index space
                const Surface& s = mesh.surfaces[(size_t) tri.surface];
                Vec3 n = s.normal;
                if (dot (dir, n) > 0)
                {
                    if (s.twoSided) n = -n;
                    else { ++myLeaked; break; }
                }

                double sbar = 0;
                for (int b = 0; b < kNumBands; ++b)
                {
                    E[(size_t) b] *= (1.0 - s.absorption[(size_t) b]);
                    sbar += s.scattering[(size_t) b];
                }
                sbar /= kNumBands;

                if (rng.uniform() < sbar)
                {
                    for (int b = 0; b < kNumBands; ++b) E[(size_t) b] *= s.scattering[(size_t) b] / sbar;
                    dir = lambert (n, rng);
                    diffuse = true;
                }
                else
                {
                    const double inv = 1.0 / std::max (1e-12, 1.0 - sbar);
                    for (int b = 0; b < kNumBands; ++b) E[(size_t) b] *= (1.0 - s.scattering[(size_t) b]) * inv;
                    dir = normalize (reflectDir (dir, n));
                }
                ++order;
                ++myRefl;
                if (! rule.minorSurface.empty() && rule.minorSurface[(size_t) tri.surface] && order > rule.maxMinorOrder)
                    ismCovered = false;
                pos = pos + n * 1e-7;

                double emax = 0;
                for (int b = 0; b < kNumBands; ++b) emax = std::max (emax, E[(size_t) b]);
                if (emax < e0 * 1e-6)
                {
                    // Russian roulette keeps the estimate unbiased
                    if (rng.uniform() < 0.1) { for (auto& e : E) e *= 10.0; }
                    else break;
                }
            }
        }

        std::lock_guard<std::mutex> g (mergeLock);
        for (size_t li = 0; li < L; ++li)
            for (size_t k = 0; k < numBins; ++k)
                for (int b = 0; b < kNumBands; ++b)
                    result[li].bins[k][(size_t) b] += local[li][k][(size_t) b];
        leaked += myLeaked;
        escaped += myEscaped;
        totalRefl += myRefl;
    });

    if (infoOut)
    {
        infoOut->rays = N;
        infoOut->leaked = leaked;
        infoOut->escaped = escaped;
        infoOut->meanReflections = (double) totalRefl / std::max (1, N);
    }
    return result;
}
} // namespace rc
