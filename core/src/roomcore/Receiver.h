#pragma once

#include "roomcore/Simulation.h"

namespace rc
{
enum class ReceiverMode { Binaural, Ortf, Omni };
const char* toString (ReceiverMode);

/** Response of one output channel (ear or capsule) to one path. */
struct EarGain
{
    double delayOffsetS = 0;   // relative to arrival at the head centre
    BandArray gain {};
};

/** Brown & Duda (1998) spherical-head model, head radius 8.75 cm, ears at +-100 deg azimuth.
    - delay: Woodworth/Brown-Duda form, T(theta) = -(a/c) cos(theta) (theta < 90 deg),
             (a/c)(theta - pi/2) otherwise, theta = angle between source and ear axis;
    - head shadow: |H| = |1 + j alpha w/(2 w0)| / |1 + j w/(2 w0)|, w0 = c/a,
             alpha(theta) = (1 + amin/2) + (1 - amin/2) cos(pi theta / theta_min), amin = 0.1, theta_min = 150 deg.
    Gains are diffuse-field equalised (late reverb passes with unit gain).
    ORTF: two cardioids 17 cm apart aimed +-55 deg, diffuse-field normalised.
    Omni: unit gain at the head centre on both channels.
    Channel 0 = left, 1 = right. headYawDeg = total head yaw (listener yaw + plugin rotation). */
void receiverResponse (ReceiverMode mode, const Vec3& headPos, double headYawDeg, const SoundPath& path, EarGain out[2]);

constexpr double kHeadRadius = 0.0875;

/** Brown-Duda arrival-time offset of one ear for a source at angle theta (rad) from that ear's axis. */
double brownDudaDelay (double thetaRad);
/** Brown-Duda head-shadow magnitude at frequency f for angle theta (rad) from the ear axis. */
double brownDudaShadow (double frequencyHz, double thetaRad);
} // namespace rc
