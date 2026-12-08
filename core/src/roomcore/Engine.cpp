#include "roomcore/Engine.h"
#include "roomcore/AirAbsorption.h"
#include "roomcore/Analysis.h"

#include <chrono>

namespace rc
{
std::shared_ptr<SimulationResult> simulateRoom (const RoomModel& model, const SimSettings* overrideSettings,
                                                const std::atomic<bool>* cancel, const ProgressFn& progress)
{
    const auto start = std::chrono::steady_clock::now();
    const SimSettings settings = overrideSettings ? *overrideSettings : model.settings;

    auto result = std::make_shared<SimulationResult>();
    auto& R = *result;
    if (progress) progress (0.0, "Building acoustic mesh");

    R.mesh = buildAcousticMesh (model.scene, model.materials);
    R.warnings = R.mesh.warnings;
    R.numSpeakers = (int) model.speakers.size();
    R.numListeners = (int) model.listeners.size();
    R.airDbPerM = airAttenuationBands (settings.temperatureC, settings.humidityPct);
    R.sabineT60 = sabineT60 (R.mesh, R.airDbPerM);
    R.eyringT60 = eyringT60 (R.mesh, R.airDbPerM);
    R.schroederFrequency = schroederFrequency (0.5 * (R.eyringT60[3] + R.eyringT60[4]), R.mesh.volume);

    if (settings.maxTimeS > 0)
        R.maxTimeS = settings.maxTimeS;
    else
    {
        double longest = 0;
        for (double t : R.eyringT60) longest = std::max (longest, t);
        R.maxTimeS = std::clamp (1.6 * longest, 0.3, 4.0);
    }
    R.receiverRadiusM = settings.receiverRadiusM > 0 ? settings.receiverRadiusM : autoReceiverRadius (R.mesh.volume);

    for (auto& s : model.speakers)
    {
        if (! R.mesh.isInsideAir (s.position))
            R.warnings.push_back ("Speaker '" + s.name + "' is not inside the room air volume.");
        // a face right behind the driver, facing the same way, is the speaker's own baffle: the
        // directivity model already contains it, and as geometry it adds a ~0.1 ms "echo" of the
        // direct sound and shadows the wall behind the speaker
        for (auto& f : R.mesh.surfaces)
        {
            if (! f.freeStanding) continue;
            const double h = dot (f.normal, s.position) - f.planeD;
            if (h <= 0 || h > 0.05 || dot (f.normal, s.aim()) < 0.5) continue;
            const Vec3 foot = s.position - f.normal * h;
            bool inside = false;
            for (int ti : f.triangles)
            {
                const Triangle& t = R.mesh.triangles[(size_t) ti];
                const Vec3 c0 = cross (t.v1 - t.v0, foot - t.v0), c1 = cross (t.v2 - t.v1, foot - t.v1), c2 = cross (t.v0 - t.v2, foot - t.v2);
                const double d0 = dot (c0, f.normal), d1 = dot (c1, f.normal), d2 = dot (c2, f.normal);
                if ((d0 >= 0 && d1 >= 0 && d2 >= 0) || (d0 <= 0 && d1 <= 0 && d2 <= 0)) { inside = true; break; }
            }
            if (inside)
            {
                R.warnings.push_back ("Speaker '" + s.name + "' sits on the face '" + f.name + "': do not model a speaker's own "
                                      "cabinet as an obstacle (its baffle is part of the directivity model).");
                break;
            }
        }
    }
    for (auto& l : model.listeners)
        if (! R.mesh.isInsideAir (l.position))
            R.warnings.push_back ("Listener '" + l.name + "' is not inside the room air volume.");

    R.pairs.resize ((size_t) (R.numSpeakers * R.numListeners));
    if (R.numSpeakers == 0 || R.numListeners == 0)
        return result;

    // ---- image sources: independent per speaker -> parallel ----
    std::vector<IsmInfo> ismInfos ((size_t) R.numSpeakers);
    std::vector<std::vector<std::vector<SoundPath>>> ism ((size_t) R.numSpeakers);
    if (progress) progress (0.05, "Image sources");
    parallelFor (R.numSpeakers, [&] (int s)
    {
        if (cancel && cancel->load()) return;
        ism[(size_t) s] = computeImageSources (R.mesh, model.speakers[(size_t) s], model.listeners, settings,
                                               R.airDbPerM, R.maxTimeS, &ismInfos[(size_t) s]);
    });
    R.ism = ismInfos.front();
    const HandoffRule rule = handoffFor (R.mesh, R.ism);

    for (int s = 0; s < R.numSpeakers; ++s)
        for (int l = 0; l < R.numListeners; ++l)
        {
            auto& paths = ism[(size_t) s][(size_t) l];
            R.totalPaths += (long long) paths.size();
            R.pairs[(size_t) (s * R.numListeners + l)].paths = std::move (paths);
        }

    // ---- ray tracing: each call is internally parallel ----
    for (int s = 0; s < R.numSpeakers; ++s)
    {
        if (cancel && cancel->load()) break;
        if (progress) progress (0.15 + 0.85 * s / R.numSpeakers, "Ray tracing: " + model.speakers[(size_t) s].name);
        SimSettings perSpeaker = settings;
        perSpeaker.seed = settings.seed + (std::uint64_t) s * 1000003ULL;
        RayTraceInfo info;
        auto hists = traceRays (R.mesh, model.speakers[(size_t) s], model.listeners, perSpeaker, R.airDbPerM,
                                R.maxTimeS, R.receiverRadiusM, rule, &info, cancel);
        for (int l = 0; l < R.numListeners; ++l)
            R.pairs[(size_t) (s * R.numListeners + l)].histogram = std::move (hists[(size_t) l]);
        R.rays.rays += info.rays;
        R.rays.leaked += info.leaked;
        R.rays.escaped += info.escaped;
        R.rays.meanReflections += info.meanReflections / R.numSpeakers;
    }

    if (R.rays.rays > 0 && R.rays.leaked + R.rays.escaped > R.rays.rays / 100)
        R.warnings.push_back ("More than 1% of rays leaked/escaped: check that the shell is closed and normals face the air.");

    R.computeSeconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    if (progress) progress (1.0, "Done");
    return result;
}
} // namespace rc
