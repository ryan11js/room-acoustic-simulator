#include "roomcore/SignalAnalysis.h"
#include "roomcore/Fft.h"
#include "roomcore/Filterbank.h"
#include "roomcore/Vec3.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <numeric>

namespace rc
{
namespace
{
std::vector<double> hann (int n)
{
    std::vector<double> w ((size_t) n);
    for (int i = 0; i < n; ++i) w[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * i / n);
    return w;
}

/** Windowed power spectrum of one frame (all channels power-summed), one-sided, scaled so a
    full-scale sine reads ~1. Samples outside the signal are zero. */
void framePower (const Channels& x, long long begin, const std::vector<double>& win, const Fft& fft,
                 std::vector<std::complex<double>>& buf, std::vector<double>& P)
{
    const int N = fft.size();
    std::fill (P.begin(), P.end(), 0.0);
    double wsum = 0;
    for (double w : win) wsum += w;
    const double scale = 4.0 / (wsum * wsum) / (double) std::max<size_t> (1, x.size());
    for (auto& ch : x)
    {
        const long long len = (long long) ch.size();
        for (int i = 0; i < N; ++i)
        {
            const long long s = begin + i;
            buf[(size_t) i] = (s >= 0 && s < len) ? ch[(size_t) s] * win[(size_t) i] : 0.0;
        }
        fft.forward (buf.data());
        for (int k = 0; k <= N / 2; ++k) P[(size_t) k] += std::norm (buf[(size_t) k]) * scale;
    }
}

double toDb (double p) { return 10.0 * std::log10 (std::max (p, 1e-20)); }
} // namespace

// ---------------------------------------------------------------------------------------------
Spectrogram logSpectrogram (const Channels& x, double fs, double startS, double lengthS, int rows, double fMin,
                            double fMax, int fftSize, int hop)
{
    Spectrogram s;
    s.rows = rows;
    s.hopS = hop / fs;
    s.startS = startS;
    if (x.empty() || x[0].empty() || rows < 2) return s;
    fMax = std::min (fMax, 0.5 * fs);
    s.frames = std::max (0, (int) (lengthS * fs / hop));
    s.rowHz.resize ((size_t) rows);
    const double octaves = std::log2 (fMax / fMin);
    const double halfRow = 0.5 * octaves / (rows - 1);
    std::vector<int> lo ((size_t) rows), hi ((size_t) rows);
    for (int r = 0; r < rows; ++r)
    {
        const double f = fMin * std::pow (2.0, octaves * r / (rows - 1));
        s.rowHz[(size_t) r] = f;
        int a = (int) std::ceil (f * std::pow (2.0, -halfRow) * fftSize / fs);
        int b = (int) std::floor (f * std::pow (2.0, halfRow) * fftSize / fs);
        if (b < a) a = b = (int) std::lround (f * fftSize / fs);
        lo[(size_t) r] = std::clamp (a, 0, fftSize / 2);
        hi[(size_t) r] = std::clamp (b, 0, fftSize / 2);
    }

    const Fft fft (fftSize);
    const auto win = hann (fftSize);
    std::vector<std::complex<double>> buf ((size_t) fftSize);
    std::vector<double> P ((size_t) fftSize / 2 + 1);
    s.db.resize ((size_t) s.frames * (size_t) rows);
    const long long first = (long long) std::llround (startS * fs);
    for (int fr = 0; fr < s.frames; ++fr)
    {
        framePower (x, first + (long long) fr * hop - fftSize / 2, win, fft, buf, P);
        for (int r = 0; r < rows; ++r)
        {
            double sum = 0;
            for (int k = lo[(size_t) r]; k <= hi[(size_t) r]; ++k) sum += P[(size_t) k];
            s.db[(size_t) fr * (size_t) rows + (size_t) r] = (float) toDb (sum / (hi[(size_t) r] - lo[(size_t) r] + 1));
        }
    }
    return s;
}

// ---------------------------------------------------------------------------------------------
Curve averageSpectrumDb (const Channels& x, double fs, double smoothingOctaves, double fMin, double fMax,
                         int pointsPerOctave, int fftSize)
{
    Curve c;
    if (x.empty() || x[0].empty()) return c;
    fMax = std::min (fMax, 0.5 * fs);
    const Fft fft (fftSize);
    const auto win = hann (fftSize);
    std::vector<std::complex<double>> buf ((size_t) fftSize);
    std::vector<double> P ((size_t) fftSize / 2 + 1), acc ((size_t) fftSize / 2 + 1, 0.0);
    const long long len = (long long) x[0].size();
    int count = 0;
    for (long long b = 0; b + fftSize <= len || count == 0; b += fftSize / 2)
    {
        framePower (x, b, win, fft, buf, P);
        for (size_t k = 0; k < P.size(); ++k) acc[k] += P[k];
        ++count;
        if (b + fftSize >= len) break;
    }
    for (auto& v : acc) v /= count;

    for (double f = fMin; f <= fMax * 1.0001; f *= std::pow (2.0, 1.0 / pointsPerOctave))
    {
        int a = (int) std::ceil (f * std::pow (2.0, -0.5 * smoothingOctaves) * fftSize / fs);
        int b = (int) std::floor (f * std::pow (2.0, 0.5 * smoothingOctaves) * fftSize / fs);
        if (b < a) a = b = (int) std::lround (f * fftSize / fs);
        a = std::clamp (a, 1, fftSize / 2);
        b = std::clamp (b, 1, fftSize / 2);
        double sum = 0;
        for (int k = a; k <= b; ++k) sum += acc[(size_t) k];
        c.x.push_back (f);
        c.y.push_back (toDb (sum / (b - a + 1)));
    }
    return c;
}

// ---------------------------------------------------------------------------------------------
BandFrames octaveBandFrames (const Channels& x, double fs, double hopS, int fftSize)
{
    BandFrames out;
    out.hopS = hopS;
    if (x.empty() || x[0].empty()) return out;
    const int hop = std::max (1, (int) std::lround (hopS * fs));
    const int frames = (int) (x[0].size() / (size_t) hop);
    const Fft fft (fftSize);
    const auto win = hann (fftSize);
    const auto W = bandWeightsForFft (fftSize, fs, true);
    std::vector<std::complex<double>> buf ((size_t) fftSize);
    std::vector<double> P ((size_t) fftSize / 2 + 1);
    out.power.resize ((size_t) frames);
    for (int fr = 0; fr < frames; ++fr)
    {
        framePower (x, (long long) fr * hop - fftSize / 2, win, fft, buf, P);
        BandArray e {};
        for (int b = 0; b < kNumBands; ++b)
        {
            double sum = 0;
            for (size_t k = 1; k < P.size(); ++k) sum += P[k] * W[(size_t) b][k] * W[(size_t) b][k];
            e[(size_t) b] = sum;
        }
        out.power[(size_t) fr] = e;
    }
    return out;
}

// ---------------------------------------------------------------------------------------------
DryWetComparison compareDryWet (const BandFrames& dry, const BandFrames& wet)
{
    DryWetComparison r;
    const int nd = (int) dry.power.size(), nw = (int) wet.power.size();
    if (nd < 10 || nw < 10) return r;

    // broadband dB envelopes -> lag (0..150 ms) maximising their correlation
    auto broadband = [] (const BandFrames& f, int i)
    {
        double s = 0;
        for (double v : f.power[(size_t) i]) s += v;
        return toDb (s);
    };
    auto pearson = [] (const std::vector<double>& a, const std::vector<double>& b)
    {
        const size_t n = std::min (a.size(), b.size());
        if (n < 3) return 0.0;
        double ma = 0, mb = 0;
        for (size_t i = 0; i < n; ++i) { ma += a[i]; mb += b[i]; }
        ma /= n; mb /= n;
        double sab = 0, saa = 0, sbb = 0;
        for (size_t i = 0; i < n; ++i) { sab += (a[i] - ma) * (b[i] - mb); saa += (a[i] - ma) * (a[i] - ma); sbb += (b[i] - mb) * (b[i] - mb); }
        return (saa > 0 && sbb > 0) ? sab / std::sqrt (saa * sbb) : 0.0;
    };
    const int maxLag = std::max (1, (int) std::lround (0.15 / dry.hopS));
    int lag = 0;
    {
        double best = -2;
        for (int L = 0; L <= maxLag; ++L)
        {
            std::vector<double> a, b;
            for (int i = 0; i < nd && i + L < nw; ++i) { a.push_back (broadband (dry, i)); b.push_back (broadband (wet, i + L)); }
            const double c = pearson (a, b);
            if (c > best) { best = c; lag = L; }
        }
    }
    r.lagS = lag * dry.hopS;
    const int n = std::min (nd, nw - lag);

    for (int b = 0; b < kNumBands; ++b)
    {
        double md = 0, mw = 0;
        std::vector<double> ed, ew;
        for (int i = 0; i < n; ++i)
        {
            const double pd = dry.power[(size_t) i][(size_t) b], pw = wet.power[(size_t) (i + lag)][(size_t) b];
            md += pd; mw += pw;
            ed.push_back (pd); ew.push_back (pw);
        }
        md /= n; mw /= n;
        r.levelChangeDb[(size_t) b] = toDb (mw) - toDb (md);

        // modulation depth = coefficient of variation of the intensity envelope (frames where the dry
        // band is within 50 dB of its mean, so digital silence does not dominate)
        auto cv = [&] (const std::vector<double>& e, double mean)
        {
            double s = 0;
            int k = 0;
            for (int i = 0; i < n; ++i)
                if (ed[(size_t) i] > md * 1e-5) { s += (e[(size_t) i] - mean) * (e[(size_t) i] - mean); ++k; }
            return (k > 1 && mean > 0) ? std::sqrt (s / k) / mean : 0.0;
        };
        const double cd = cv (ed, md), cw = cv (ew, mw);
        r.modulationRetained[(size_t) b] = cd > 0 ? cw / cd : std::numeric_limits<double>::quiet_NaN();

        std::vector<double> dd, dw;
        for (int i = 0; i < n; ++i) { dd.push_back (toDb (ed[(size_t) i])); dw.push_back (toDb (ew[(size_t) i])); }
        r.envelopeCorrelation[(size_t) b] = pearson (dd, dw);
    }
    double g = 0;
    for (int b = 2; b <= 6; ++b) g += r.levelChangeDb[(size_t) b];
    g /= 5.0;
    r.broadbandGainDb = g;
    for (auto& v : r.levelChangeDb) v -= g;
    return r;
}

// ---------------------------------------------------------------------------------------------
SpeechTransmission speechTransmission (const std::vector<float>& ir, double fs)
{
    SpeechTransmission st;
    st.mti[0] = std::numeric_limits<double>::quiet_NaN();
    if (ir.empty()) return st;
    const auto bands = splitIntoBands (ir, fs, true);
    static const double modF[14] = { 0.63, 0.8, 1.0, 1.25, 1.6, 2.0, 2.5, 3.15, 4.0, 5.0, 6.3, 8.0, 10.0, 12.5 };
    for (int b = 1; b < kNumBands; ++b)
    {
        const auto& h = bands[(size_t) b];
        double total = 0;
        for (float v : h) total += (double) v * v;
        if (total <= 0) { st.mti[(size_t) b] = 0; continue; }
        double tiSum = 0;
        for (double F : modF)
        {
            std::complex<double> acc = 0;
            const double w = 2.0 * kPi * F / fs;
            for (size_t i = 0; i < h.size(); ++i)
            {
                const double e = (double) h[i] * h[i];
                if (e > 0) acc += e * std::polar (1.0, -w * (double) i);
            }
            const double m = std::clamp (std::abs (acc) / total, 1e-6, 1.0 - 1e-6);
            const double snr = std::clamp (10.0 * std::log10 (m / (1.0 - m)), -15.0, 15.0);
            tiSum += (snr + 15.0) / 30.0;
        }
        st.mti[(size_t) b] = tiSum / 14.0;
    }
    // IEC 60268-16:2011 male weights, octave bands 125 Hz .. 8 kHz
    static const double alpha[7] = { 0.085, 0.127, 0.230, 0.233, 0.309, 0.224, 0.173 };
    static const double beta[6] = { 0.085, 0.078, 0.065, 0.011, 0.047, 0.095 };
    double sti = 0;
    for (int k = 0; k < 7; ++k) sti += alpha[k] * st.mti[(size_t) k + 1];
    for (int k = 0; k < 6; ++k) sti -= beta[k] * std::sqrt (st.mti[(size_t) k + 1] * st.mti[(size_t) k + 2]);
    st.sti = std::clamp (sti, 0.0, 1.0);
    return st;
}

const char* stiRating (double sti)
{
    if (sti < 0.30) return "bad";
    if (sti < 0.45) return "poor";
    if (sti < 0.60) return "fair";
    if (sti < 0.75) return "good";
    return "excellent";
}
} // namespace rc
