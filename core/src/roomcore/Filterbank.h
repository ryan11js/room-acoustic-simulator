#pragma once

#include "roomcore/Bands.h"

#include <vector>

namespace rc
{
/** Zero-phase octave filterbank. Band b has weight cos^2 on a log2-frequency axis between
    adjacent centres (one octave transition). Weights sum to exactly 1 at every frequency, so a
    path with equal band gains is reconstructed without colouration. Band 0 extends to DC and
    band 7 to Nyquist. */
double bandWeight (int band, double frequencyHz);

/** weights[band][k] for k = 0..fftSize/2 (bin k at k * fs / fftSize). sharp = analysisBandWeight. */
std::vector<std::vector<double>> bandWeightsForFft (int fftSize, double sampleRate, bool sharp = false);

/** Steeper weights for ANALYSIS (ISO 3382-style octave filtering): flat between fc/sqrt2 and
    fc*sqrt2, raised-cosine skirts 1/6 octave wide centred on the band edges. Still sums to 1,
    but adjacent bands overlap by only 1/12 octave, so a loud long low band does not leak into
    the decay estimate of the next band. */
double analysisBandWeight (int band, double frequencyHz);

/** Split a real signal into the 8 octave bands (zero-phase, same length as input).
    sharp = true uses analysisBandWeight (for metrics), false uses bandWeight (synthesis bank). */
std::vector<std::vector<float>> splitIntoBands (const std::vector<float>& x, double sampleRate, bool sharp = false);
} // namespace rc
