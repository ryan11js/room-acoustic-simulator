#include "roomcore/Bands.h"

#include <cmath>
#include <algorithm>

namespace rc
{
double interpolateLogFreq (const BandArray& values, double f)
{
    if (f <= kBandCentres.front()) return values.front();
    if (f >= kBandCentres.back())  return values.back();

    const double x = std::log2 (f / kBandCentres[0]);           // 0 .. 7 (bands are one octave apart)
    const int i = std::clamp ((int) std::floor (x), 0, kNumBands - 2);
    const double t = x - i;
    return values[(size_t) i] * (1.0 - t) + values[(size_t) i + 1] * t;
}

double bandMean (const BandArray& values, int first, int last)
{
    double s = 0;
    for (int i = first; i <= last; ++i) s += values[(size_t) i];
    return s / (double) (last - first + 1);
}

int nearestBand (double f)
{
    const double x = std::log2 (std::max (f, 1.0) / kBandCentres[0]);
    return std::clamp ((int) std::lround (x), 0, kNumBands - 1);
}
} // namespace rc
