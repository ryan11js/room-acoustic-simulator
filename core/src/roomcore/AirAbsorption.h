#pragma once

#include "roomcore/Bands.h"

namespace rc
{
/** Atmospheric absorption per ISO 9613-1 (pure-tone formula), in dB per metre. */
double airAttenuationDbPerM (double frequencyHz, double temperatureC = 20.0, double humidityPct = 50.0,
                             double pressureKPa = 101.325);

/** Per-band attenuation (dB/m) evaluated at the band centres. */
BandArray airAttenuationBands (double temperatureC = 20.0, double humidityPct = 50.0);

/** Energy attenuation coefficient m (1/m) as used in Sabine/Eyring "4 m V". */
inline double dbPerMToEnergyCoeff (double dbPerM) { return dbPerM / 4.342944819; }
} // namespace rc
