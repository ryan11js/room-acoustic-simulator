#pragma once

#include "roomcore/Engine.h"
#include "roomcore/Receiver.h"

#include <array>
#include <mutex>

namespace rc
{
struct SynthParams
{
    double sampleRate = 48000;
    int listener = 0;
    double headYawDeg = 0;          // added to the listener's own yaw
    ReceiverMode mode = ReceiverMode::Binaural;
    double decayScale = 1.0;        // multiplies the reverberation time of early + late parts
    std::uint64_t noiseSeed = 777;
};

struct StereoIR
{
    std::array<std::vector<float>, 2> ch;
    size_t length() const { return std::max (ch[0].size(), ch[1].size()); }
};

/** Per-speaker impulse responses at the two output channels, split into components so the
    plugin can rebalance direct/early/late and speakers without re-synthesis. */
struct SpeakerIR
{
    StereoIR direct;   // order-0 path (coherent)
    StereoIR early;    // image-source reflections (coherent)
    StereoIR late;     // ray-traced energy rendered on a Gaussian-noise carrier (Ewert et al. 2025)
};

struct SynthResult
{
    double sampleRate = 0;
    std::vector<SpeakerIR> speakers;
    BandArray lateT60 {};           // decay time per band estimated from the ray histograms
};

/** Turns sample-rate-independent simulation results into impulse responses:
    - paths -> per-band impulse buffers with 32-tap Kaiser-windowed-sinc fractional delays,
      one zero-phase FFT filterbank pass (bands sum to 1);
    - receiver (binaural head / ORTF / omni) applied per path and per band;
    - histograms -> octave-band Gaussian noise with per-bin energy matching;
    - per-speaker gain, delay, polarity and LR4 crossovers. */
class IRSynthesizer
{
public:
    SynthResult synthesize (const SimulationResult& sim, const RoomModel& model, const SynthParams& params,
                            const std::atomic<bool>* cancel = nullptr);

private:
    struct NoiseBank
    {
        double sampleRate = 0;
        int length = 0;
        std::uint64_t seed = 0;
        std::array<std::array<std::vector<float>, kNumBands>, 2> band;
    };
    const NoiseBank& noiseFor (double sampleRate, int length, std::uint64_t seed);

    NoiseBank noise;
    std::mutex noiseLock;
};

struct MixSettings
{
    double directGain = 1, earlyGain = 1, lateGain = 1;
    std::vector<double> speakerGains;   // linear, after mute/solo; empty = all 1
};

/** ir[input][ear]: true-stereo IR set (input 0 = L, 1 = R). Mono/Sub speakers get 0.5 L + 0.5 R. */
struct TrueStereoIR
{
    double sampleRate = 0;
    std::array<std::array<std::vector<float>, 2>, 2> ir;
    size_t length() const;
};

TrueStereoIR mixTrueStereo (const SynthResult& synth, const RoomModel& model, const MixSettings& mix);

/** Same signal into every speaker (for analysis): returns the two output channels. */
std::array<std::vector<float>, 2> mixAllSpeakers (const SynthResult& synth, const MixSettings& mix);

/** Gain that brings a true-stereo set to roughly unity loudness for a correlated stereo input. */
double normalisationGain (const TrueStereoIR& t);

double signalEnergy (const std::vector<float>& x);
} // namespace rc
