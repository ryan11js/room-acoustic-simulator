#include "roomcore/Filterbank.h"
#include "roomcore/Fft.h"
#include "roomcore/Vec3.h"

#include <cmath>
#include <complex>

namespace rc
{
double bandWeight (int band, double f)
{
    const double x = f <= 0 ? -1e9 : std::log2 (f / kBandCentres[0]);
    if (band == 0 && x <= 0) return 1.0;
    if (band == kNumBands - 1 && x >= kNumBands - 1) return 1.0;
    const double d = x - band;
    if (std::abs (d) >= 1.0) return 0.0;
    const double c = std::cos (0.5 * kPi * d);
    return c * c;
}

double analysisBandWeight (int band, double f)
{
    const double x = f <= 0 ? -1e9 : std::log2 (f / kBandCentres[0]) - band;   // octaves from centre
    constexpr double edge = 0.5, halfWidth = 1.0 / 12.0;                        // 1/6-octave skirt
    auto rise = [&] (double d)   // 0 below (edge - halfWidth), 1 above (edge + halfWidth) measured inward
    {
        const double t = std::clamp ((d + halfWidth) / (2.0 * halfWidth), 0.0, 1.0);
        return std::sin (0.5 * kPi * t) * std::sin (0.5 * kPi * t);
    };
    double w = 1.0;
    if (band > 0)             w *= rise (x + edge);      // lower skirt
    if (band < kNumBands - 1) w *= rise (edge - x);      // upper skirt
    return w;
}

std::vector<std::vector<double>> bandWeightsForFft (int fftSize, double sr, bool sharp)
{
    std::vector<std::vector<double>> w ((size_t) kNumBands, std::vector<double> ((size_t) fftSize / 2 + 1));
    for (int k = 0; k <= fftSize / 2; ++k)
    {
        const double f = (double) k * sr / fftSize;
        for (int b = 0; b < kNumBands; ++b)
            w[(size_t) b][(size_t) k] = sharp ? analysisBandWeight (b, f) : bandWeight (b, f);
    }
    return w;
}

std::vector<std::vector<float>> splitIntoBands (const std::vector<float>& x, double sr, bool sharp)
{
    const int pad = (int) std::ceil (0.1 * sr);   // room for zero-phase ringing at both ends
    const int N = nextPow2 ((int) x.size() + 2 * pad);
    Fft fft (N);
    std::vector<std::complex<double>> X ((size_t) N);
    for (size_t i = 0; i < x.size(); ++i) X[(size_t) pad + i] = x[i];
    fft.forward (X.data());

    std::vector<std::vector<double>> W ((size_t) kNumBands, std::vector<double> ((size_t) N / 2 + 1));
    for (int k = 0; k <= N / 2; ++k)
        for (int b = 0; b < kNumBands; ++b)
            W[(size_t) b][(size_t) k] = sharp ? analysisBandWeight (b, (double) k * sr / N) : bandWeight (b, (double) k * sr / N);
    std::vector<std::vector<float>> out ((size_t) kNumBands, std::vector<float> (x.size()));
    std::vector<std::complex<double>> Y ((size_t) N);

    // two real bands per inverse FFT: y_a + j y_b = IFFT (W_a X + j W_b X)
    for (int b = 0; b < kNumBands; b += 2)
    {
        for (int k = 0; k < N; ++k)
        {
            const int kk = k <= N / 2 ? k : N - k;
            const double wa = W[(size_t) b][(size_t) kk], wb = W[(size_t) b + 1][(size_t) kk];
            Y[(size_t) k] = X[(size_t) k] * wa + std::complex<double> (0, 1) * (X[(size_t) k] * wb);
        }
        fft.inverse (Y.data());
        for (size_t i = 0; i < x.size(); ++i)
        {
            out[(size_t) b][i]     = (float) Y[(size_t) pad + i].real();
            out[(size_t) b + 1][i] = (float) Y[(size_t) pad + i].imag();
        }
    }
    return out;
}
} // namespace rc
