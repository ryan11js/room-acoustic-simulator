#pragma once

#include "roomcore/ImageSource.h"
#include "roomcore/RayTracer.h"

#include <functional>
#include <memory>

namespace rc
{
struct PairResult
{
    std::vector<SoundPath> paths;   // coherent image-source paths (incl. direct sound)
    EnergyHistogram histogram;      // incoherent ray-traced energy (diffuse + high order)
};

/** Everything the simulators produce for a room. Independent of sample rate and of the
    receiver model, so seat/head/receiver changes only need re-synthesis (IRSynth). */
struct SimulationResult
{
    AcousticMesh mesh;
    int numSpeakers = 0, numListeners = 0;
    std::vector<PairResult> pairs;            // index = speaker * numListeners + listener

    double maxTimeS = 0;
    double receiverRadiusM = 0;
    BandArray airDbPerM {};
    BandArray sabineT60 {}, eyringT60 {};
    double schroederFrequency = 0;

    IsmInfo ism;                              // of the first speaker (representative)
    long long totalPaths = 0;
    RayTraceInfo rays;                        // accumulated over speakers
    double computeSeconds = 0;
    std::vector<std::string> warnings;

    const PairResult& pair (int speaker, int listener) const
    {
        return pairs[(size_t) (speaker * numListeners + listener)];
    }
};

using ProgressFn = std::function<void (double fraction, const std::string& stage)>;

/** Run image sources + ray tracing for every speaker/listener pair of the room.
    settingsOverride (optional) replaces model.settings. Cancelable. */
std::shared_ptr<SimulationResult> simulateRoom (const RoomModel& model,
                                                const SimSettings* settingsOverride = nullptr,
                                                const std::atomic<bool>* cancel = nullptr,
                                                const ProgressFn& progress = {});
} // namespace rc
