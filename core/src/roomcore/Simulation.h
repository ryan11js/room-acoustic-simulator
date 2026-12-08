#pragma once

#include "roomcore/Room.h"

#include <atomic>
#include <cstdint>
#include <random>
#include <thread>
#include <vector>

namespace rc
{
/** One coherent (specular) propagation path from a speaker to a listener's head centre. */
struct SoundPath
{
    double delayS = 0;           // propagation time = distance / c
    double distanceM = 0;
    BandArray amplitude {};      // pressure amplitude re 1 m: 1/r * reflections * directivity * air
    Vec3 arrival;                // unit vector from listener TOWARD the (image) source, world frame
    Vec3 imagePosition;          // image-source position (for exact capsule distances)
    int order = 0;               // number of reflections (0 = direct sound)
    std::array<int, 4> via { -1, -1, -1, -1 };   // mesh surfaces hit, source side first (general ISM, first 4)
};

/** Energy (squared-pressure) arrivals per 1 ms bin and octave band, for one listener. */
struct EnergyHistogram
{
    double binWidthS = 0.001;
    std::vector<BandArray> bins;
    double timeOfBin (size_t i) const { return (double (i) + 0.5) * binWidthS; }
};

/** Specular-only ray contributions with (order <= maxSpecularOrder AND time <= maxSpecularTime)
    are already rendered coherently by the image-source method and must not be counted again. */
struct HandoffRule
{
    int maxSpecularOrder = 0;
    double maxSpecularTime = 0;
    // mixed-order ISM: small free-standing surfaces only take part in the first maxMinorOrder
    // reflections (counted from the source); a specular ray that hits one later is NOT covered
    std::vector<unsigned char> minorSurface;   // per mesh surface (empty = none)
    int maxMinorOrder = 1 << 30;
};

/** Small, fast RNG (xoshiro256+), deterministic per seed. */
class Rng
{
public:
    explicit Rng (std::uint64_t seed)
    {
        for (auto& v : s)
        {
            seed += 0x9e3779b97f4a7c15ULL;
            std::uint64_t z = seed;
            z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
            z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
            v = z ^ (z >> 31);
        }
    }
    std::uint64_t next()
    {
        const std::uint64_t result = s[0] + s[3];
        const std::uint64_t t = s[1] << 17;
        s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3];
        s[2] ^= t;
        s[3] = (s[3] << 45) | (s[3] >> 19);
        return result;
    }
    double uniform() { return (double) (next() >> 11) * (1.0 / 9007199254740992.0); }
    double gaussian()
    {
        // Box-Muller
        double u1 = uniform();
        if (u1 < 1e-300) u1 = 1e-300;
        const double u2 = uniform();
        return std::sqrt (-2.0 * std::log (u1)) * std::cos (2.0 * kPi * u2);
    }
private:
    std::uint64_t s[4];
};

/** Run fn(i) for i in [0, n) on all hardware threads. */
template <typename Fn>
void parallelFor (int n, Fn&& fn)
{
    const int threads = std::max (1, std::min (n, (int) std::thread::hardware_concurrency()));
    if (threads <= 1) { for (int i = 0; i < n; ++i) fn (i); return; }
    std::atomic<int> next { 0 };
    std::vector<std::thread> pool;
    pool.reserve ((size_t) threads);
    for (int t = 0; t < threads; ++t)
        pool.emplace_back ([&] { for (int i = next++; i < n; i = next++) fn (i); });
    for (auto& th : pool) th.join();
}
} // namespace rc
