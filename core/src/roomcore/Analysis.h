#pragma once

#include "roomcore/Geometry.h"
#include "roomcore/Simulation.h"

#include <vector>

namespace rc
{
/** ISO 3382-1 style room-acoustic parameters per octave band. NaN where not computable. */
struct BandMetrics
{
    BandArray t20 {}, t30 {}, edt {}, c80 {}, d50 {};
    int onsetSample = 0;
};

/** Metrics from an impulse response (onset = first sample within 20 dB of the peak). */
BandMetrics computeMetrics (const std::vector<float>& ir, double sampleRate);

/** Schroeder backward integration (Schroeder 1965), normalised, in dB. */
std::vector<double> schroederDb (const std::vector<float>& x, int start = 0);

/** Decay time (s, extrapolated to -60 dB) from a linear fit of an EDC between two levels. */
double decayFromEdc (const std::vector<double>& edcDb, double sampleRate, double fromDb, double toDb);

/** Decay time per band from a ray-tracing energy histogram (fit -5..-35 dB, or as available). */
BandArray histogramT60 (const EnergyHistogram& h);

/** Classical predictions (with air absorption 4mV). Panels count both sides. */
BandArray sabineT60 (const AcousticMesh& mesh, const BandArray& airDbPerM);
BandArray eyringT60 (const AcousticMesh& mesh, const BandArray& airDbPerM);

/** Schroeder frequency 2000 sqrt(T/V) (Schroeder 1996). */
double schroederFrequency (double t60, double volume);

struct RoomMode
{
    double frequency = 0;
    int nx = 0, ny = 0, nz = 0;
    const char* kind = "";   // axial / tangential / oblique
};
std::vector<RoomMode> shoeboxModes (double Lx, double Ly, double Lz, double fMax);

struct Curve
{
    std::vector<double> x, y;
};

/** Normalised echo density (Abel & Huang 2006) over a sliding window (Ewert et al. 2025 used 25 ms). */
Curve echoDensityProfile (const std::vector<float>& ir, double sampleRate, double windowS = 0.025, double hopS = 0.001);

/** Magnitude response in dB on a log-frequency grid, optional fractional-octave smoothing. */
Curve magnitudeResponseDb (const std::vector<float>& ir, double sampleRate, double fMin = 20.0, double fMax = 20000.0,
                           int pointsPerOctave = 48, double smoothingOctaves = 0.0);

/** Energy decay curve (dB) vs time (s), decimated to about maxPoints points. */
Curve edcCurve (const std::vector<float>& ir, double sampleRate, int maxPoints = 2000);

enum class Metric { T20, T30, EDT, C80, D50 };
/** Just-noticeable difference per ISO 3382-1 Annex A: 5% for decay times, 1 dB C80, 0.05 D50. */
double jndOf (Metric m, double reference);
/** Error in JND units (Autio et al. 2021, Eq. 3): (sim - ref) / JND. */
double jndError (Metric m, double simulated, double reference);
} // namespace rc
