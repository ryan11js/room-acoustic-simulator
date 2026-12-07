#include "roomcore/AirAbsorption.h"

#include <cmath>

namespace rc
{
double airAttenuationDbPerM (double f, double tempC, double rh, double pKPa)
{
    const double T = tempC + 273.15;
    const double T0 = 293.15, T01 = 273.16;
    const double pr = 101.325;
    const double pa = pKPa;

    const double psatRatio = std::pow (10.0, -6.8346 * std::pow (T01 / T, 1.261) + 4.6151);
    const double h = rh * psatRatio * (pr / pa);   // molar concentration of water vapour (%)

    const double frO = (pa / pr) * (24.0 + 4.04e4 * h * (0.02 + h) / (0.391 + h));
    const double frN = (pa / pr) * std::pow (T / T0, -0.5)
                       * (9.0 + 280.0 * h * std::exp (-4.170 * (std::pow (T / T0, -1.0 / 3.0) - 1.0)));

    const double f2 = f * f;
    const double alpha = 8.686 * f2
        * (1.84e-11 * (pr / pa) * std::sqrt (T / T0)
           + std::pow (T / T0, -2.5)
                 * (0.01275 * std::exp (-2239.1 / T) / (frO + f2 / frO)
                    + 0.1068 * std::exp (-3352.0 / T) / (frN + f2 / frN)));
    return alpha;
}

BandArray airAttenuationBands (double tempC, double rh)
{
    BandArray b {};
    for (int i = 0; i < kNumBands; ++i)
        b[(size_t) i] = airAttenuationDbPerM (kBandCentres[(size_t) i], tempC, rh);
    return b;
}
} // namespace rc
