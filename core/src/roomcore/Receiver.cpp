#include "roomcore/Receiver.h"

#include <cmath>

namespace rc
{
const char* toString (ReceiverMode m)
{
    switch (m)
    {
        case ReceiverMode::Binaural: return "Binaural";
        case ReceiverMode::Ortf:     return "ORTF";
        case ReceiverMode::Omni:     return "Omni";
    }
    return "?";
}

double brownDudaDelay (double theta)
{
    const double ac = kHeadRadius / kSpeedOfSound;
    theta = std::abs (theta);
    return theta < kPi / 2 ? -ac * std::cos (theta) : ac * (theta - kPi / 2);
}

double brownDudaShadow (double f, double theta)
{
    constexpr double amin = 0.1, thetaMin = 150.0 * kPi / 180.0;
    const double alpha = (1.0 + amin / 2.0) + (1.0 - amin / 2.0) * std::cos (std::abs (theta) / thetaMin * kPi);
    const double w = 2.0 * kPi * f, w0 = kSpeedOfSound / kHeadRadius;
    const double x = w / (2.0 * w0);
    return std::sqrt ((1.0 + alpha * alpha * x * x) / (1.0 + x * x));
}

namespace
{
/** Band-averaged |H|^2 of the head shadow at angle theta. */
double shadowBandPower (int band, double theta)
{
    double e = 0;
    for (int k = 0; k < 5; ++k)
    {
        const double f = kBandCentres[(size_t) band] * std::pow (2.0, (k - 2) / 5.0);
        const double h = brownDudaShadow (f, theta);
        e += h * h;
    }
    return e / 5.0;
}

struct DiffuseFieldTable
{
    BandArray binauralPower {};
    DiffuseFieldTable()
    {
        // average over a uniform sphere of directions: weight sin(theta)/2 over theta in [0, pi]
        constexpr int N = 360;
        for (int b = 0; b < kNumBands; ++b)
        {
            double acc = 0;
            for (int i = 0; i < N; ++i)
            {
                const double th = (i + 0.5) * kPi / N;
                acc += shadowBandPower (b, th) * 0.5 * std::sin (th) * (kPi / N);
            }
            binauralPower[(size_t) b] = acc;
        }
    }
};

const DiffuseFieldTable& diffuseField()
{
    static const DiffuseFieldTable t;
    return t;
}
} // namespace

void receiverResponse (ReceiverMode mode, const Vec3& headPos, double headYawDeg, const SoundPath& path, EarGain out[2])
{
    switch (mode)
    {
        case ReceiverMode::Omni:
        {
            for (int e = 0; e < 2; ++e) { out[e].delayOffsetS = 0; out[e].gain = bandsFill (1.0); }
            return;
        }
        case ReceiverMode::Binaural:
        {
            const auto& df = diffuseField();
            const double earAz[2] = { headYawDeg + 100.0, headYawDeg - 100.0 };   // left ear is +az (left)
            for (int e = 0; e < 2; ++e)
            {
                const Vec3 axis = dirFromAzEl (earAz[e], 0.0);
                const double theta = std::acos (std::clamp (dot (path.arrival, axis), -1.0, 1.0));
                out[e].delayOffsetS = brownDudaDelay (theta);
                for (int b = 0; b < kNumBands; ++b)
                    out[e].gain[(size_t) b] = std::sqrt (shadowBandPower (b, theta) / df.binauralPower[(size_t) b]);
            }
            return;
        }
        case ReceiverMode::Ortf:
        {
            constexpr double halfSpacing = 0.085, aimDeg = 55.0;
            const double norm = 1.0 / std::sqrt (1.0 / 3.0);   // cardioid diffuse-field power = 1/3
            const double side[2] = { 90.0, -90.0 };
            const double aim[2] = { aimDeg, -aimDeg };
            for (int e = 0; e < 2; ++e)
            {
                const Vec3 capsule = headPos + dirFromAzEl (headYawDeg + side[e], 0.0) * halfSpacing;
                const double dHead = length (path.imagePosition - headPos);
                const double dCap = length (path.imagePosition - capsule);
                out[e].delayOffsetS = (dCap - dHead) / kSpeedOfSound;
                const double c = dot (path.arrival, dirFromAzEl (headYawDeg + aim[e], 0.0));
                out[e].gain = bandsFill (0.5 * (1.0 + c) * norm);
            }
            return;
        }
    }
}
} // namespace rc
