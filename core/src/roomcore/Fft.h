#pragma once

#include <complex>
#include <vector>

namespace rc
{
int nextPow2 (int n);

/** Iterative radix-2 complex FFT (size must be a power of two). */
class Fft
{
public:
    explicit Fft (int size);
    int size() const { return n; }
    /** X[k] = sum_n x[n] e^{-j 2 pi k n / N}, in place. */
    void forward (std::complex<double>* data) const;
    /** Inverse including the 1/N factor, in place. */
    void inverse (std::complex<double>* data) const;

private:
    void transform (std::complex<double>* data, bool inv) const;
    int n;
    std::vector<int> rev;
    std::vector<std::complex<double>> twiddle;
};
} // namespace rc
