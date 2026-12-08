#include "roomcore/IRSynth.h"
#include "roomcore/Analysis.h"
#include "roomcore/Fft.h"
#include "roomcore/Filterbank.h"

#include <cmath>
#include <complex>

namespace rc
{
namespace
{
using cplx = std::complex<double>;

// ---- fractional delay: 32-tap Kaiser-windowed sinc, 512 sub-sample phases ------------------------
constexpr int kTaps = 32, kHalf = 16, kPhases = 512;

double besselI0 (double x)
{
    double sum = 1, term = 1;
    for (int k = 1; k < 30; ++k)
    {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }
    return sum;
}

struct FracDelayTable
{
    std::vector<float> taps;   // [phase][tap]
    FracDelayTable() : taps ((size_t) (kPhases + 1) * kTaps)
    {
        constexpr double beta = 8.0;
        const double i0b = besselI0 (beta);
        for (int p = 0; p <= kPhases; ++p)
        {
            const double frac = (double) p / kPhases;
            double sum = 0;
            double tmp[kTaps];
            for (int k = 0; k < kTaps; ++k)
            {
                const double x = (k - (kHalf - 1)) - frac;          // tap offsets -15..16 relative to floor(pos)
                const double sinc = std::abs (x) < 1e-12 ? 1.0 : std::sin (kPi * x) / (kPi * x);
                const double r = x / kHalf;
                const double w = std::abs (r) >= 1.0 ? 0.0 : besselI0 (beta * std::sqrt (1.0 - r * r)) / i0b;
                tmp[k] = sinc * w;
                sum += tmp[k];
            }
            for (int k = 0; k < kTaps; ++k)
                taps[(size_t) (p * kTaps + k)] = (float) (tmp[k] / sum);
        }
    }
    const float* kernel (double frac) const
    {
        const int p = std::clamp ((int) std::lround (frac * kPhases), 0, kPhases);
        return &taps[(size_t) (p * kTaps)];
    }
};

const FracDelayTable& fracTable()
{
    static const FracDelayTable t;
    return t;
}

// ---- biquad (RBJ) for LR4 crossovers -------------------------------------------------------------
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    static Biquad butter (double fc, double fs, bool highpass, double Q = 0.70710678118)
    {
        const double w0 = 2.0 * kPi * std::clamp (fc, 1.0, 0.49 * fs) / fs;
        const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * Q);
        const double a0 = 1.0 + alpha;
        Biquad q;
        if (highpass) { q.b0 = (1 + cw) / 2; q.b1 = -(1 + cw); q.b2 = (1 + cw) / 2; }
        else          { q.b0 = (1 - cw) / 2; q.b1 = 1 - cw;    q.b2 = (1 - cw) / 2; }
        q.a1 = -2 * cw; q.a2 = 1 - alpha;
        q.b0 /= a0; q.b1 /= a0; q.b2 /= a0; q.a1 /= a0; q.a2 /= a0;
        return q;
    }
    void process (std::vector<float>& x) const
    {
        double z1 = 0, z2 = 0;
        for (auto& s : x)
        {
            const double in = s;
            const double out = b0 * in + z1;
            z1 = b1 * in - a1 * out + z2;
            z2 = b2 * in - a2 * out;
            s = (float) out;
        }
    }
};

/** Samples an LR4 section needs to ring out (about -80 dB after ~2.5 / fc). */
int crossoverTailSamples (const Speaker& spk, double fs)
{
    double fc = 1e9;
    if (spk.highPassHz > 0) fc = std::min (fc, spk.highPassHz);
    if (spk.lowPassHz > 0 && spk.lowPassHz < 0.45 * fs) fc = std::min (fc, spk.lowPassHz);
    return fc < 1e8 ? (int) std::ceil (3.0 / fc * fs) : 0;
}

void applyCrossover (const Speaker& spk, double fs, std::vector<float>& x)
{
    if (x.empty()) return;
    // the IIR response must not be cut off at the end of a short buffer (a direct-sound buffer ends a
    // few samples after the last arrival: truncating the high-pass ringing would leave the bass in)
    x.resize (x.size() + (size_t) crossoverTailSamples (spk, fs), 0.0f);
    if (spk.highPassHz > 0)
    {
        switch (spk.highPassShape)
        {
            case HighPassShape::Crossover:   // LR4 = two cascaded Butterworth 2nd-order sections
            {
                const auto q = Biquad::butter (spk.highPassHz, fs, true);
                q.process (x); q.process (x);
                break;
            }
            case HighPassShape::Vented:      // 4th-order Butterworth (B4 vented-box alignment)
                Biquad::butter (spk.highPassHz, fs, true, 0.54119610).process (x);
                Biquad::butter (spk.highPassHz, fs, true, 1.30656296).process (x);
                break;
            case HighPassShape::Sealed:      // 2nd-order Butterworth (closed box, Qtc = 0.707)
                Biquad::butter (spk.highPassHz, fs, true).process (x);
                break;
        }
    }
    if (spk.lowPassHz > 0 && spk.lowPassHz < 0.45 * fs)
    {
        const auto q = Biquad::butter (spk.lowPassHz, fs, false);
        q.process (x); q.process (x);
    }
}

// ---- coherent path rendering --------------------------------------------------------------------
StereoIR renderPaths (const std::vector<const SoundPath*>& paths, const Listener& listener, double headYaw,
                      ReceiverMode mode, double fs, double extraDelayS, double gainLin,
                      double decayMod /* amplitude decay rate (1/s) applied after tRef */, double tRef)
{
    StereoIR out;
    if (paths.empty()) return out;

    struct Item { double pos[2]; BandArray g[2]; };
    std::vector<Item> items;
    items.reserve (paths.size());
    double maxPos = 0;
    for (auto* p : paths)
    {
        EarGain eg[2];
        receiverResponse (mode, listener.position, headYaw, *p, eg);
        Item it;
        const double env = decayMod != 0.0 ? std::exp (-decayMod * std::max (0.0, p->delayS - tRef)) : 1.0;
        for (int e = 0; e < 2; ++e)
        {
            it.pos[e] = std::max (0.0, (p->delayS + extraDelayS + eg[e].delayOffsetS) * fs);
            for (int b = 0; b < kNumBands; ++b)
                it.g[e][(size_t) b] = p->amplitude[(size_t) b] * eg[e].gain[(size_t) b] * gainLin * env;
            maxPos = std::max (maxPos, it.pos[e]);
        }
        items.push_back (it);
    }

    const int pad = (int) std::ceil (0.08 * fs);
    const int outLen = (int) std::ceil (maxPos) + kHalf + 2;
    const int N = nextPow2 (pad + outLen + pad);
    const auto& table = fracTable();

    // packed[ear][q]: real part = band 2q, imaginary part = band 2q+1
    std::vector<cplx> packed[2][kNumBands / 2];
    for (auto& ear : packed) for (auto& v : ear) v.assign ((size_t) N, cplx (0, 0));

    for (const auto& it : items)
        for (int e = 0; e < 2; ++e)
        {
            const double p = pad + it.pos[e];
            const int base = (int) std::floor (p);
            const float* k = table.kernel (p - base);
            for (int t = 0; t < kTaps; ++t)
            {
                const int idx = base + t - (kHalf - 1);
                if (idx < 0 || idx >= N) continue;
                const double kv = k[t];
                for (int q = 0; q < kNumBands / 2; ++q)
                    packed[e][q][(size_t) idx] += cplx (it.g[e][(size_t) (2 * q)] * kv, it.g[e][(size_t) (2 * q + 1)] * kv);
            }
        }

    Fft fft (N);
    const auto W = bandWeightsForFft (N, fs);
    std::vector<cplx> Y[2] = { std::vector<cplx> ((size_t) N), std::vector<cplx> ((size_t) N) };
    for (int e = 0; e < 2; ++e)
    {
        for (int q = 0; q < kNumBands / 2; ++q)
        {
            auto& Z = packed[e][q];
            fft.forward (Z.data());
            for (int k = 0; k < N; ++k)
            {
                const cplx zk = Z[(size_t) k];
                const cplx zn = std::conj (Z[(size_t) ((N - k) % N)]);
                const cplx A = 0.5 * (zk + zn);
                const cplx B = cplx (0, -0.5) * (zk - zn);
                const int kk = k <= N / 2 ? k : N - k;
                Y[e][(size_t) k] += W[(size_t) (2 * q)][(size_t) kk] * A + W[(size_t) (2 * q + 1)][(size_t) kk] * B;
            }
        }
    }
    // both ears in one inverse FFT: y_L + j y_R
    std::vector<cplx> C ((size_t) N);
    for (int k = 0; k < N; ++k) C[(size_t) k] = Y[0][(size_t) k] + cplx (0, 1) * Y[1][(size_t) k];
    fft.inverse (C.data());

    for (int e = 0; e < 2; ++e) out.ch[(size_t) e].resize ((size_t) outLen);
    for (int n = 0; n < outLen; ++n)
    {
        out.ch[0][(size_t) n] = (float) C[(size_t) (pad + n)].real();
        out.ch[1][(size_t) n] = (float) C[(size_t) (pad + n)].imag();
    }
    return out;
}

/** Band-dependent smoothing of the ray histogram (moving average of about 1/f_c, at least 5 ms) to
    remove Monte-Carlo noise. The envelope of band b must vary much more slowly than the band's
    bandwidth, otherwise the amplitude modulation spreads its energy into neighbouring bands. */
std::vector<BandArray> smoothHistogram (const std::vector<BandArray>& bins, double binW)
{
    std::vector<BandArray> out (bins.size(), bandsFill (0.0));
    for (int b = 0; b < kNumBands; ++b)
    {
        const int half = std::max (2, (int) std::lround (1.0 / (kBandCentres[(size_t) b] * binW)));
        double acc = 0;
        int count = 0;
        // running window sum
        for (int k = 0; k < std::min ((int) bins.size(), half); ++k) { acc += bins[(size_t) k][(size_t) b]; ++count; }
        for (int i = 0; i < (int) bins.size(); ++i)
        {
            const int add = i + half, rem = i - half - 1;
            if (add < (int) bins.size()) { acc += bins[(size_t) add][(size_t) b]; ++count; }
            if (rem >= 0) { acc -= bins[(size_t) rem][(size_t) b]; --count; }
            out[(size_t) i][(size_t) b] = std::max (0.0, acc / std::max (1, count));
        }
    }
    return out;
}

/** Late-tail band filters. The tail is filtered twice (noise bank, then again after the envelope
    modulation), each pass with W^(1/4) of the steep analysis weights, so the cascade's POWER
    response is W_b. The steep weights are amplitude-complementary (sum_b W_b = 1), hence the bands
    are power-complementary: uncorrelated band noises sum to a flat spectrum with no edge notches. */
std::vector<std::vector<double>> lateWeights (int N, double fs)
{
    auto W = bandWeightsForFft (N, fs, true);
    for (auto& band : W)
        for (auto& v : band) v = std::sqrt (std::sqrt (std::max (0.0, v)));
    return W;
}

/** Fraction of a white signal's energy passed by band b when the power response is W_b^p
    (p = 1: whole late cascade, p = 0.5: one W^(1/4) pass). Equals (1/N) sum_k |H_b(k)|^2. */
BandArray bandPowerFraction (double fs, double p)
{
    BandArray r {};
    const int M = 16384;
    for (int b = 0; b < kNumBands; ++b)
    {
        double s = 0;
        for (int k = 0; k <= M; ++k)
        {
            const double w = std::pow (std::max (0.0, analysisBandWeight (b, 0.5 * fs * k / M)), p);
            s += (k == 0 || k == M) ? 0.5 * w : w;
        }
        r[(size_t) b] = s / M;
    }
    return r;
}

/** Late reverberation: octave-band Gaussian noise (Ewert et al. 2025: Gaussian carrier) whose
    per-bin energy is matched to the smoothed ray histogram, then band-filtered AGAIN after the
    modulation so no energy leaks into other bands, and summed. Both ears in one inverse FFT.

    Level calibration: the ray histogram carries, in EVERY band, the energy of a full-band unit
    impulse (rays start with 4 pi / N per band), while the direct sound and image sources are
    full-band (white) impulses split by an amplitude-complementary filterbank. A white impulse puts
    only the fraction beta_b = (1/N) sum |H_b|^2 of its energy into band b (proportional to the
    bandwidth), so the tail target is E_hist * beta_b. Without this factor the tail is pink
    relative to the direct sound: ~+9 dB too much at 63-125 Hz and ~-14 dB too little in the
    5.6-24 kHz band (re 1 kHz). Here the bank noise already has per-sample energy gamma_b
    (one W^(1/4) pass), and the post filter scales it by beta_b / gamma_b. */
StereoIR renderLate (const EnergyHistogram& hist, const std::array<std::array<std::vector<float>, kNumBands>, 2>& noise,
                     double fs, const BandArray& kEnergy, double tDirect, double extraDelayS, double gainLin, int lateLen)
{
    StereoIR out;
    if (hist.bins.empty() || lateLen <= 0) return out;

    const double binW = hist.binWidthS;
    const auto bins = smoothHistogram (hist.bins, binW);
    const int binSamples = std::max (1, (int) std::lround (binW * fs));
    const int pad = (int) std::ceil (0.05 * fs);
    const int shift = (int) std::lround (extraDelayS * fs);
    const int N = nextPow2 (pad + lateLen + shift + pad);
    Fft fft (N);
    const auto W = lateWeights (N, fs);   // steep bands: late tail decays stay per band
    const BandArray bankFraction = bandPowerFraction (fs, 0.5);   // gamma_b: energy fraction of one W^(1/4) pass

    std::vector<cplx> Y[2] = { std::vector<cplx> ((size_t) N), std::vector<cplx> ((size_t) N) };
    std::vector<cplx> Z ((size_t) N);
    std::vector<double> scale (bins.size());
    std::vector<float> mod[2] = { std::vector<float> ((size_t) lateLen), std::vector<float> ((size_t) lateLen) };

    for (int e = 0; e < 2; ++e)
    {
        for (int q = 0; q < kNumBands / 2; ++q)
        {
            for (int half = 0; half < 2; ++half)
            {
                const int b = 2 * q + half;
                const auto& nz = noise[(size_t) e][(size_t) b];
                for (size_t k = 0; k < bins.size(); ++k)
                {
                    const int n0 = (int) k * binSamples, n1 = std::min (lateLen, n0 + binSamples);
                    double en = 0;
                    for (int n = n0; n < n1; ++n) en += (double) nz[(size_t) n] * nz[(size_t) n];
                    const double t = hist.timeOfBin (k);
                    const double eh = t < tDirect ? 0.0
                                    : bins[k][(size_t) b] * bankFraction[(size_t) b] * std::exp (-kEnergy[(size_t) b] * (t - tDirect));
                    scale[k] = en > 0 ? std::sqrt (eh / en) : 0.0;
                }
                auto& m = mod[half];
                for (int n = 0; n < lateLen; ++n)
                {
                    const double x = (double) n / binSamples - 0.5;
                    const int k0 = std::clamp ((int) std::floor (x), 0, (int) scale.size() - 1);
                    const int k1 = std::min (k0 + 1, (int) scale.size() - 1);
                    const double t = std::clamp (x - k0, 0.0, 1.0);
                    m[(size_t) n] = (float) (gainLin * (scale[(size_t) k0] * (1.0 - t) + scale[(size_t) k1] * t) * nz[(size_t) n]);
                }
            }
            std::fill (Z.begin(), Z.end(), cplx (0, 0));
            for (int n = 0; n < lateLen; ++n)
                Z[(size_t) (pad + shift + n)] = cplx (mod[0][(size_t) n], mod[1][(size_t) n]);
            fft.forward (Z.data());
            for (int k = 0; k < N; ++k)
            {
                const cplx zk = Z[(size_t) k];
                const cplx zn = std::conj (Z[(size_t) ((N - k) % N)]);
                const cplx A = 0.5 * (zk + zn);
                const cplx B = cplx (0, -0.5) * (zk - zn);
                const int kk = k <= N / 2 ? k : N - k;
                Y[e][(size_t) k] += W[(size_t) (2 * q)][(size_t) kk] * A + W[(size_t) (2 * q + 1)][(size_t) kk] * B;
            }
        }
    }
    for (int k = 0; k < N; ++k) Z[(size_t) k] = Y[0][(size_t) k] + cplx (0, 1) * Y[1][(size_t) k];
    fft.inverse (Z.data());

    const int len = lateLen + shift;
    out.ch[0].resize ((size_t) len);
    out.ch[1].resize ((size_t) len);
    for (int n = 0; n < len; ++n)
    {
        out.ch[0][(size_t) n] = (float) Z[(size_t) (pad + n)].real();
        out.ch[1][(size_t) n] = (float) Z[(size_t) (pad + n)].imag();
    }
    return out;
}
} // namespace

// ---- noise bank ------------------------------------------------------------------------------
const IRSynthesizer::NoiseBank& IRSynthesizer::noiseFor (double fs, int length, std::uint64_t seed)
{
    std::lock_guard<std::mutex> g (noiseLock);
    if (noise.sampleRate == fs && noise.length >= length && noise.seed == seed)
        return noise;

    const int N = nextPow2 (length + (int) std::ceil (0.1 * fs));
    Fft fft (N);
    const auto W = lateWeights (N, fs);   // first W^(1/4) pass of the late-tail cascade
    noise.sampleRate = fs;
    noise.length = length;
    noise.seed = seed;

    for (int e = 0; e < 2; ++e)
    {
        Rng rng (seed + 1000003ULL * (std::uint64_t) (e + 1));
        std::vector<cplx> X ((size_t) N);
        for (auto& x : X) x = cplx (rng.gaussian(), 0.0);
        fft.forward (X.data());
        std::vector<cplx> Y ((size_t) N);
        for (int b = 0; b < kNumBands; b += 2)
        {
            for (int k = 0; k < N; ++k)
            {
                const int kk = k <= N / 2 ? k : N - k;
                Y[(size_t) k] = X[(size_t) k] * W[(size_t) b][(size_t) kk] + cplx (0, 1) * (X[(size_t) k] * W[(size_t) b + 1][(size_t) kk]);
            }
            fft.inverse (Y.data());
            auto& ba = noise.band[(size_t) e][(size_t) b];
            auto& bb = noise.band[(size_t) e][(size_t) b + 1];
            ba.resize ((size_t) length);
            bb.resize ((size_t) length);
            for (int n = 0; n < length; ++n)
            {
                ba[(size_t) n] = (float) Y[(size_t) n].real();
                bb[(size_t) n] = (float) Y[(size_t) n].imag();
            }
        }
    }
    return noise;
}

// ---- synthesis -------------------------------------------------------------------------------
SynthResult IRSynthesizer::synthesize (const SimulationResult& sim, const RoomModel& model, const SynthParams& params,
                                       const std::atomic<bool>* cancel)
{
    SynthResult res;
    res.sampleRate = params.sampleRate;
    const int S = sim.numSpeakers;
    if (S == 0 || sim.numListeners == 0) return res;

    const int li = std::clamp (params.listener, 0, sim.numListeners - 1);
    const Listener& listener = model.listeners[(size_t) li];
    const double headYaw = listener.yawDeg + params.headYawDeg;
    const double fs = params.sampleRate;
    const double m = std::clamp (params.decayScale, 0.1, 4.0);

    // late-tail length and decay estimate (average over speakers)
    size_t numBins = 0;
    double binW = 0.001;
    BandArray tSum = bandsFill (0.0);
    int tCount = 0;
    for (int s = 0; s < S; ++s)
    {
        const auto& h = sim.pair (s, li).histogram;
        numBins = std::max (numBins, h.bins.size());
        binW = h.binWidthS;
        const BandArray t = histogramT60 (h);
        bool ok = true;
        for (double v : t) ok = ok && v > 0;
        if (ok) { for (int b = 0; b < kNumBands; ++b) tSum[(size_t) b] += t[(size_t) b]; ++tCount; }
    }
    for (int b = 0; b < kNumBands; ++b)
        res.lateT60[(size_t) b] = tCount > 0 ? tSum[(size_t) b] / tCount : sim.eyringT60[(size_t) b];

    const int lateLen = (int) std::ceil ((double) numBins * binW * fs);
    const NoiseBank& nb = noiseFor (fs, std::max (lateLen, 16), params.noiseSeed);

    // decay-scale modification rates (energy): k_b = 13.8155 * (1/(m T) - 1/T)
    BandArray kEnergy {};
    for (int b = 0; b < kNumBands; ++b)
    {
        const double T = std::max (0.01, res.lateT60[(size_t) b]);
        kEnergy[(size_t) b] = 13.8155 * (1.0 / (m * T) - 1.0 / T);
    }
    const double kEarlyAmp = 0.5 * 0.5 * (kEnergy[3] + kEnergy[4]);   // amplitude rate, 500 Hz / 1 kHz

    res.speakers.resize ((size_t) S);
    parallelFor (S, [&] (int s)
    {
        if (cancel && cancel->load()) return;
        const Speaker& spk = model.speakers[(size_t) s];
        const PairResult& pr = sim.pair (s, li);
        const double gainLin = std::pow (10.0, spk.gainDb / 20.0) * (spk.invertPolarity ? -1.0 : 1.0);
        const double extraDelay = std::max (0.0, spk.delayMs) / 1000.0;

        std::vector<const SoundPath*> direct, early;
        double tDirect = 1e30;
        for (auto& p : pr.paths)
        {
            (p.order == 0 ? direct : early).push_back (&p);
            if (p.order == 0) tDirect = std::min (tDirect, p.delayS);
        }
        if (tDirect > 1e29)
            tDirect = length (spk.position - listener.position) / kSpeedOfSound;

        SpeakerIR& out = res.speakers[(size_t) s];
        out.direct = renderPaths (direct, listener, headYaw, params.mode, fs, extraDelay, gainLin, 0.0, 0.0);
        out.early  = renderPaths (early, listener, headYaw, params.mode, fs, extraDelay, gainLin, kEarlyAmp, tDirect);

        out.late = renderLate (pr.histogram, nb.band, fs, kEnergy, tDirect, extraDelay, gainLin, lateLen);

        for (int e = 0; e < 2; ++e)
        {
            applyCrossover (spk, fs, out.direct.ch[(size_t) e]);
            applyCrossover (spk, fs, out.early.ch[(size_t) e]);
            applyCrossover (spk, fs, out.late.ch[(size_t) e]);
        }
    });
    return res;
}

// ---- mixing ------------------------------------------------------------------------------------
size_t TrueStereoIR::length() const
{
    size_t n = 0;
    for (auto& in : ir) for (auto& e : in) n = std::max (n, e.size());
    return n;
}

namespace
{
void accumulate (std::vector<float>& dst, const std::vector<float>& src, double g)
{
    if (g == 0.0 || src.empty()) return;
    if (dst.size() < src.size()) dst.resize (src.size(), 0.0f);
    for (size_t i = 0; i < src.size(); ++i) dst[i] += (float) (g * src[i]);
}

double speakerGain (const MixSettings& mix, size_t s)
{
    return s < mix.speakerGains.size() ? mix.speakerGains[s] : 1.0;
}
} // namespace

TrueStereoIR mixTrueStereo (const SynthResult& synth, const RoomModel& model, const MixSettings& mix)
{
    TrueStereoIR t;
    t.sampleRate = synth.sampleRate;
    for (size_t s = 0; s < synth.speakers.size() && s < model.speakers.size(); ++s)
    {
        const auto routing = model.speakers[s].routing;
        const double gs = speakerGain (mix, s);
        for (int in = 0; in < 2; ++in)
        {
            double w = 0.0;
            switch (routing)
            {
                case SpeakerRouting::Left:  w = in == 0 ? 1.0 : 0.0; break;
                case SpeakerRouting::Right: w = in == 1 ? 1.0 : 0.0; break;
                case SpeakerRouting::Mono:
                case SpeakerRouting::Sub:   w = 0.5; break;
            }
            w *= gs;
            if (w == 0.0) continue;
            const auto& sp = synth.speakers[s];
            for (int e = 0; e < 2; ++e)
            {
                accumulate (t.ir[(size_t) in][(size_t) e], sp.direct.ch[(size_t) e], w * mix.directGain);
                accumulate (t.ir[(size_t) in][(size_t) e], sp.early.ch[(size_t) e],  w * mix.earlyGain);
                accumulate (t.ir[(size_t) in][(size_t) e], sp.late.ch[(size_t) e],   w * mix.lateGain);
            }
        }
    }
    // equalise lengths
    const size_t n = std::max<size_t> (t.length(), 1);
    for (auto& in : t.ir) for (auto& e : in) e.resize (n, 0.0f);
    return t;
}

std::array<std::vector<float>, 2> mixAllSpeakers (const SynthResult& synth, const MixSettings& mix)
{
    std::array<std::vector<float>, 2> out;
    for (size_t s = 0; s < synth.speakers.size(); ++s)
    {
        const double g = speakerGain (mix, s);
        const auto& sp = synth.speakers[s];
        for (int e = 0; e < 2; ++e)
        {
            accumulate (out[(size_t) e], sp.direct.ch[(size_t) e], g * mix.directGain);
            accumulate (out[(size_t) e], sp.early.ch[(size_t) e],  g * mix.earlyGain);
            accumulate (out[(size_t) e], sp.late.ch[(size_t) e],   g * mix.lateGain);
        }
    }
    const size_t n = std::max (out[0].size(), out[1].size());
    out[0].resize (n, 0.0f);
    out[1].resize (n, 0.0f);
    return out;
}

double signalEnergy (const std::vector<float>& x)
{
    double e = 0;
    for (float v : x) e += (double) v * v;
    return e;
}

double normalisationGain (const TrueStereoIR& t)
{
    // Correlated (mono-ish) programme: each ear receives (h_L,e + h_R,e) * x. Music is roughly pink,
    // so use the mean octave-band POWER gain (equal weight per octave, 63 Hz - 8 kHz) rather than
    // the plain IR energy (which assumes white noise and under-weights the bass).
    const size_t n = t.length();
    if (n == 0 || t.sampleRate <= 0) return 1.0;
    const int N = nextPow2 ((int) n);
    Fft fft (N);
    double g = 0;
    int count = 0;
    for (int ear = 0; ear < 2; ++ear)
    {
        std::vector<std::complex<double>> X ((size_t) N);
        const auto& a = t.ir[0][(size_t) ear];
        const auto& b = t.ir[1][(size_t) ear];
        for (size_t i = 0; i < n; ++i)
            X[i] = (i < a.size() ? a[i] : 0.0f) + (i < b.size() ? b[i] : 0.0f);
        fft.forward (X.data());
        for (int band = 0; band < kNumBands; ++band)
        {
            const double f0 = kBandCentres[(size_t) band] / std::sqrt (2.0), f1 = kBandCentres[(size_t) band] * std::sqrt (2.0);
            const int k0 = std::max (1, (int) std::ceil (f0 * N / t.sampleRate));
            const int k1 = std::min (N / 2, (int) std::floor (f1 * N / t.sampleRate));
            if (k1 < k0) continue;
            double p = 0;
            for (int k = k0; k <= k1; ++k) p += std::norm (X[(size_t) k]);
            g += p / (k1 - k0 + 1);
            ++count;
        }
    }
    g /= std::max (1, count);
    return g > 1e-20 ? 1.0 / std::sqrt (g) : 1.0;
}
} // namespace rc
