#pragma once

#include <array>
#include <string>
#include <vector>

namespace rc
{
constexpr int kNumBands = 8;
using BandArray = std::array<double, kNumBands>;

/** Octave-band centre frequencies (Hz). 63 Hz band is nominally 62.5. */
constexpr BandArray kBandCentres { 62.5, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0 };
constexpr std::array<const char*, kNumBands> kBandLabels { "63", "125", "250", "500", "1k", "2k", "4k", "8k" };

constexpr double kSpeedOfSound = 343.0;   // m/s at ~20 degC
constexpr double kAirDensity   = 1.204;   // kg/m^3 at ~20 degC

inline BandArray bandsFill (double v) { BandArray b; b.fill (v); return b; }
inline std::vector<double> toVector (const BandArray& b) { return std::vector<double> (b.begin(), b.end()); }

/** Linear interpolation of band values on a log2-frequency axis; clamped beyond the end bands. */
double interpolateLogFreq (const BandArray& values, double frequencyHz);

/** Mean of the bands [first, last] inclusive. */
double bandMean (const BandArray& values, int first = 0, int last = kNumBands - 1);

/** Index of the band whose centre is nearest (in log-frequency) to f. */
int nearestBand (double frequencyHz);
} // namespace rc
