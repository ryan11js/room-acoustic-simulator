#include "roomcore/Convolver.h"
#include "roomcore/Fft.h"

#include <complex>

namespace rc
{
std::array<std::vector<float>, 2> convolveTrueStereo (const std::vector<float>& inL, const std::vector<float>& inR,
                                                      const TrueStereoIR& ir, double gain, const std::atomic<bool>* cancel)
{
    using cplx = std::complex<double>;
    std::array<std::vector<float>, 2> out;
    const size_t L = std::max<size_t> (1, ir.length());
    const size_t X = std::max (inL.size(), inR.size());
    if (X == 0) return out;

    const int N = nextPow2 ((int) std::max<size_t> (2 * L, 1 << 16));
    const int B = N - (int) L + 1;   // new input samples per block
    Fft fft (N);

    // H1 = FFT(h_L,left + j h_L,right), H2 = FFT(h_R,left + j h_R,right)
    std::vector<cplx> H1 ((size_t) N), H2 ((size_t) N);
    for (size_t n = 0; n < L; ++n)
    {
        auto at = [&] (int in, int ear) { const auto& v = ir.ir[(size_t) in][(size_t) ear]; return n < v.size() ? (double) v[n] : 0.0; };
        H1[n] = cplx (at (0, 0), at (0, 1)) * gain;
        H2[n] = cplx (at (1, 0), at (1, 1)) * gain;
    }
    fft.forward (H1.data());
    fft.forward (H2.data());

    out[0].assign (X + L - 1, 0.0f);
    out[1].assign (X + L - 1, 0.0f);
    std::vector<cplx> Z ((size_t) N), Y ((size_t) N);

    for (size_t start = 0; start < X; start += (size_t) B)
    {
        if (cancel && cancel->load()) break;
        std::fill (Z.begin(), Z.end(), cplx (0, 0));
        const size_t count = std::min ((size_t) B, X - start);
        for (size_t i = 0; i < count; ++i)
        {
            const double l = start + i < inL.size() ? inL[start + i] : 0.0;
            const double r = start + i < inR.size() ? inR[start + i] : 0.0;
            Z[i] = cplx (l, r);
        }
        fft.forward (Z.data());
        for (int k = 0; k < N; ++k)
        {
            const cplx zk = Z[(size_t) k];
            const cplx zn = std::conj (Z[(size_t) ((N - k) % N)]);
            const cplx XL = 0.5 * (zk + zn);
            const cplx XR = cplx (0, -0.5) * (zk - zn);
            Y[(size_t) k] = XL * H1[(size_t) k] + XR * H2[(size_t) k];
        }
        fft.inverse (Y.data());
        const size_t produced = std::min ((size_t) N, out[0].size() - start);
        for (size_t i = 0; i < produced; ++i)
        {
            out[0][start + i] += (float) Y[i].real();
            out[1][start + i] += (float) Y[i].imag();
        }
    }
    return out;
}
} // namespace rc
