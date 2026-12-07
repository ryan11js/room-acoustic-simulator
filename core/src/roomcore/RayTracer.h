#pragma once

#include "roomcore/Simulation.h"

namespace rc
{
struct RayTraceInfo
{
    long long rays = 0;
    long long leaked = 0;          // rays that hit a surface from its non-air side (open/leaky mesh)
    long long escaped = 0;         // rays that left the geometry entirely
    double meanReflections = 0;
};

/** Stochastic ray tracing (Krokstad et al. 1968) with on-off scattering
    (Autio et al. 2021: Lambertian with probability s, otherwise specular), per-band energy,
    receiver spheres with the chord-length estimator (free field: exactly 1/d^2), and the
    image-source handoff rule. Returns one histogram per listener. */
std::vector<EnergyHistogram> traceRays (const AcousticMesh& mesh, const Speaker& speaker,
                                        const std::vector<Listener>& listeners, const SimSettings& settings,
                                        const BandArray& airDbPerM, double maxTimeS, double receiverRadiusM,
                                        const HandoffRule& rule, RayTraceInfo* info = nullptr,
                                        const std::atomic<bool>* cancel = nullptr);

/** Automatic receiver radius: 0.1 * V^(1/3), clamped to [0.08, 0.5] m. */
double autoReceiverRadius (double volume);
} // namespace rc
