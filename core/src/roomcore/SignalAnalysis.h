#pragma once

#include "roomcore/Analysis.h"
#include "roomcore/Bands.h"

#include <vector>

/** Signal-level analysis used to compare a dry programme with its auralised version
    (spectrograms, long-term spectra, octave-band envelopes, modulation transfer / STI). */
namespace rc
{
using Channels = std::vector<std::vector<float>>;

/** Log-frequency power spectrogram, channels power-averaged. dB re an arbitrary but fixed
    reference (a full-scale sine is about 0 dB), so two calls can be compared directly. */
struct Spectrogram
{
    int frames = 0, rows = 0;
    double hopS = 0, startS = 0;
    std::vector<double> rowHz;
    std::vector<float> db;   // frame-major: db[frame * rows + row]
    float at (int frame, int row) const { return db[(size_t) frame * (size_t) rows + (size_t) row]; }
};

Spectrogram logSpectrogram (const Channels& x, double sampleRate, double startS, double lengthS, int rows = 240,
                            double fMin = 20.0, double fMax = 20000.0, int fftSize = 8192, int hop = 480);

/** Long-term average spectrum (Welch, Hann, 50 % overlap), fractional-octave smoothed, dB. */
Curve averageSpectrumDb (const Channels& x, double sampleRate, double smoothingOctaves = 1.0 / 3.0,
                         double fMin = 20.0, double fMax = 20000.0, int pointsPerOctave = 12, int fftSize = 16384);

/** Octave-band power (linear, channel mean) in short frames: frames x kNumBands. */
struct BandFrames
{
    double hopS = 0;
    std::vector<BandArray> power;
};
BandFrames octaveBandFrames (const Channels& x, double sampleRate, double hopS = 0.01, int fftSize = 4096);

/** How the room changed the programme, per octave band. */
struct DryWetComparison
{
    BandArray levelChangeDb {};      // wet - dry, with the broadband (250 Hz - 4 kHz mean) gain removed
    double broadbandGainDb = 0;      // the removed gain
    BandArray modulationRetained {}; // wet / dry modulation depth of the band intensity envelope (1 = intact)
    BandArray envelopeCorrelation {};// Pearson correlation of the dB envelopes (time aligned)
    double lagS = 0;                 // wet delay used for the alignment
};
DryWetComparison compareDryWet (const BandFrames& dry, const BandFrames& wet);

/** Modulation transfer index per octave band (Houtgast & Steeneken; Schroeder 1981:
    m(F) = |FT{h^2}(F)| / sum h^2) and the noise-free STI (IEC 60268-16, male weights). */
struct SpeechTransmission
{
    BandArray mti {};    // 63 Hz entry is NaN (not part of STI)
    double sti = 0;
};
SpeechTransmission speechTransmission (const std::vector<float>& ir, double sampleRate);

/** Verbal STI rating (IEC 60268-16 Annex: bad / poor / fair / good / excellent). */
const char* stiRating (double sti);
} // namespace rc
