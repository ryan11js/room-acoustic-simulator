#include "roomcore/Fft.h"
#include "roomcore/Vec3.h"

namespace rc
{
int nextPow2 (int v)
{
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}

Fft::Fft (int size) : n (nextPow2 (std::max (2, size)))
{
    int bits = 0;
    while ((1 << bits) < n) ++bits;
    rev.resize ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        int r = 0;
        for (int b = 0; b < bits; ++b)
            if (i & (1 << b)) r |= 1 << (bits - 1 - b);
        rev[(size_t) i] = r;
    }
    twiddle.resize ((size_t) n / 2);
    for (int k = 0; k < n / 2; ++k)
        twiddle[(size_t) k] = std::polar (1.0, -2.0 * kPi * k / n);
}

void Fft::transform (std::complex<double>* x, bool inv) const
{
    for (int i = 0; i < n; ++i)
        if (i < rev[(size_t) i]) std::swap (x[i], x[rev[(size_t) i]]);

    for (int len = 2; len <= n; len <<= 1)
    {
        const int half = len / 2, step = n / len;
        for (int i = 0; i < n; i += len)
        {
            for (int k = 0; k < half; ++k)
            {
                std::complex<double> w = twiddle[(size_t) (k * step)];
                if (inv) w = std::conj (w);
                const std::complex<double> u = x[i + k];
                const std::complex<double> v = x[i + k + half] * w;
                x[i + k] = u + v;
                x[i + k + half] = u - v;
            }
        }
    }
    if (inv)
    {
        const double s = 1.0 / n;
        for (int i = 0; i < n; ++i) x[i] *= s;
    }
}

void Fft::forward (std::complex<double>* data) const { transform (data, false); }
void Fft::inverse (std::complex<double>* data) const { transform (data, true); }
} // namespace rc
