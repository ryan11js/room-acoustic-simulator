#include "roomcore/Analysis.h"
#include "roomcore/AirAbsorption.h"
#include "roomcore/Fft.h"
#include "roomcore/Filterbank.h"

#include <cmath>
#include <complex>
#include <limits>

namespace rc
{
namespace
{
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

/** Least-squares slope (dB/s) of y(t) between the first crossings of fromDb and toDb. */
double fitSlope (const std::vector<double>& db, double dt, double fromDb, double toDb, bool& ok)
{
    ok = false;
    int i0 = -1, i1 = -1;
    for (int i = 0; i < (int) db.size(); ++i)
    {
        if (i0 < 0 && db[(size_t) i] <= fromDb) i0 = i;
        if (db[(size_t) i] <= toDb) { i1 = i; break; }
    }
    if (i0 < 0 || i1 < 0 || i1 - i0 < 3) return 0;
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    const int n = i1 - i0 + 1;
    for (int i = i0; i <= i1; ++i)
    {
        const double x = i * dt, y = db[(size_t) i];
        sx += x; sy += y; sxx += x * x; sxy += x * y;
    }
    const double den = n * sxx - sx * sx;
    if (std::abs (den) < 1e-30) return 0;
    ok = true;
    return (n * sxy - sx * sy) / den;
}
} // namespace

std::vector<double> schroederDb (const std::vector<float>& x, int start)
{
    std::vector<double> out;
    if ((int) x.size() <= start) return out;
    out.resize (x.size() - (size_t) start);
    double acc = 0;
    for (int i = (int) x.size() - 1; i >= start; --i)
    {
        acc += (double) x[(size_t) i] * x[(size_t) i];
        out[(size_t) (i - start)] = acc;
    }
    const double e0 = out.front() > 0 ? out.front() : 1.0;
    for (auto& v : out) v = 10.0 * std::log10 (std::max (v / e0, 1e-30));
    return out;
}

double decayFromEdc (const std::vector<double>& edcDb, double fs, double fromDb, double toDb)
{
    bool ok;
    const double slope = fitSlope (edcDb, 1.0 / fs, fromDb, toDb, ok);
    if (! ok || slope >= 0) return kNaN;
    return -60.0 / slope;
}

BandMetrics computeMetrics (const std::vector<float>& ir, double fs)
{
    BandMetrics m;
    m.t20.fill (kNaN); m.t30.fill (kNaN); m.edt.fill (kNaN); m.c80.fill (kNaN); m.d50.fill (kNaN);
    if (ir.size() < 16) return m;

    double peak = 0;
    for (float v : ir) peak = std::max (peak, (double) v * v);
    int onset = 0;
    for (int i = 0; i < (int) ir.size(); ++i)
        if ((double) ir[(size_t) i] * ir[(size_t) i] >= peak * 0.01) { onset = i; break; }
    m.onsetSample = onset;

    const auto bands = splitIntoBands (ir, fs, true);
    const int n50 = (int) std::lround (0.05 * fs), n80 = (int) std::lround (0.08 * fs);
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto& x = bands[(size_t) b];
        const auto edc = schroederDb (x, onset);
        m.t20[(size_t) b] = decayFromEdc (edc, fs, -5.0, -25.0);
        m.t30[(size_t) b] = decayFromEdc (edc, fs, -5.0, -35.0);
        m.edt[(size_t) b] = decayFromEdc (edc, fs, 0.0, -10.0);

        double e50 = 0, e80 = 0, eAll = 0;
        for (int i = onset; i < (int) x.size(); ++i)
        {
            const double e = (double) x[(size_t) i] * x[(size_t) i];
            eAll += e;
            if (i - onset < n50) e50 += e;
            if (i - onset < n80) e80 += e;
        }
        if (eAll > 0)
        {
            m.d50[(size_t) b] = e50 / eAll;
            if (eAll - e80 > 0) m.c80[(size_t) b] = 10.0 * std::log10 (e80 / (eAll - e80));
        }
    }
    return m;
}

BandArray histogramT60 (const EnergyHistogram& h)
{
    BandArray t {};
    const double dt = h.binWidthS;
    for (int b = 0; b < kNumBands; ++b)
    {
        std::vector<double> edc (h.bins.size());
        double acc = 0;
        for (int i = (int) h.bins.size() - 1; i >= 0; --i)
        {
            acc += h.bins[(size_t) i][(size_t) b];
            edc[(size_t) i] = acc;
        }
        if (edc.empty() || edc.front() <= 0) { t[(size_t) b] = 0; continue; }
        // start at the first bin with energy
        size_t first = 0;
        while (first < h.bins.size() && h.bins[first][(size_t) b] <= 0) ++first;
        std::vector<double> db;
        for (size_t i = first; i < edc.size(); ++i)
            db.push_back (10.0 * std::log10 (std::max (edc[i] / edc[first], 1e-30)));
        bool ok;
        double slope = fitSlope (db, dt, -5.0, -35.0, ok);
        if (! ok) slope = fitSlope (db, dt, -5.0, -20.0, ok);
        t[(size_t) b] = (ok && slope < 0) ? -60.0 / slope : 0.0;
    }
    return t;
}

namespace
{
void absorptionTotals (const AcousticMesh& mesh, int band, double& S, double& A)
{
    S = 0; A = 0;
    for (auto& s : mesh.surfaces)
    {
        const double area = s.twoSided ? 2.0 * s.area : s.area;
        S += area;
        A += area * std::clamp (s.absorption[(size_t) band], 0.0, 1.0);
    }
}
} // namespace

BandArray sabineT60 (const AcousticMesh& mesh, const BandArray& air)
{
    BandArray t {};
    const double V = mesh.volume;
    for (int b = 0; b < kNumBands; ++b)
    {
        double S, A;
        absorptionTotals (mesh, b, S, A);
        const double mAir = dbPerMToEnergyCoeff (air[(size_t) b]);
        const double den = A + 4.0 * mAir * V;
        t[(size_t) b] = den > 0 ? 0.161 * V / den : 0.0;
    }
    return t;
}

BandArray eyringT60 (const AcousticMesh& mesh, const BandArray& air)
{
    BandArray t {};
    const double V = mesh.volume;
    for (int b = 0; b < kNumBands; ++b)
    {
        double S, A;
        absorptionTotals (mesh, b, S, A);
        const double abar = S > 0 ? std::clamp (A / S, 0.0, 0.9999) : 0.0;
        const double mAir = dbPerMToEnergyCoeff (air[(size_t) b]);
        const double den = -S * std::log (1.0 - abar) + 4.0 * mAir * V;
        t[(size_t) b] = den > 0 ? 0.161 * V / den : 0.0;
    }
    return t;
}

double schroederFrequency (double t60, double volume)
{
    if (volume <= 0 || t60 <= 0) return 0;
    return 2000.0 * std::sqrt (t60 / volume);
}

std::vector<RoomMode> shoeboxModes (double Lx, double Ly, double Lz, double fMax)
{
    std::vector<RoomMode> modes;
    const double c = kSpeedOfSound;
    const int nxMax = (int) (2.0 * fMax * Lx / c) + 1, nyMax = (int) (2.0 * fMax * Ly / c) + 1, nzMax = (int) (2.0 * fMax * Lz / c) + 1;
    for (int nx = 0; nx <= nxMax; ++nx)
        for (int ny = 0; ny <= nyMax; ++ny)
            for (int nz = 0; nz <= nzMax; ++nz)
            {
                if (nx + ny + nz == 0) continue;
                const double f = 0.5 * c * std::sqrt ((nx / Lx) * (nx / Lx) + (ny / Ly) * (ny / Ly) + (nz / Lz) * (nz / Lz));
                if (f > fMax) continue;
                const int nonzero = (nx > 0) + (ny > 0) + (nz > 0);
                modes.push_back ({ f, nx, ny, nz, nonzero == 1 ? "axial" : (nonzero == 2 ? "tangential" : "oblique") });
            }
    std::sort (modes.begin(), modes.end(), [] (const RoomMode& a, const RoomMode& b) { return a.frequency < b.frequency; });
    return modes;
}

Curve echoDensityProfile (const std::vector<float>& ir, double fs, double windowS, double hopS)
{
    Curve c;
    const int win = std::max (8, (int) std::lround (windowS * fs));
    const int hop = std::max (1, (int) std::lround (hopS * fs));
    std::vector<double> w ((size_t) win);
    double wSum = 0;
    for (int i = 0; i < win; ++i) { w[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / win); wSum += w[(size_t) i]; }
    const double erfcNorm = 1.0 / std::erfc (1.0 / std::sqrt (2.0));

    for (int start = 0; start + win <= (int) ir.size(); start += hop)
    {
        double e = 0;
        for (int i = 0; i < win; ++i) e += w[(size_t) i] * ir[(size_t) (start + i)] * ir[(size_t) (start + i)];
        const double sigma = std::sqrt (e / wSum);
        double count = 0;
        for (int i = 0; i < win; ++i)
            if (std::abs (ir[(size_t) (start + i)]) > sigma) count += w[(size_t) i];
        c.x.push_back ((start + 0.5 * win) / fs);
        c.y.push_back (erfcNorm * count / wSum);
    }
    return c;
}

Curve magnitudeResponseDb (const std::vector<float>& ir, double fs, double fMin, double fMax, int ppo, double smoothOct)
{
    Curve c;
    if (ir.empty()) return c;
    const int N = nextPow2 (std::max ((int) ir.size(), 1 << 15));
    Fft fft (N);
    std::vector<std::complex<double>> X ((size_t) N);
    for (size_t i = 0; i < ir.size(); ++i) X[i] = ir[i];
    fft.forward (X.data());
    std::vector<double> power ((size_t) N / 2 + 1);
    for (int k = 0; k <= N / 2; ++k) power[(size_t) k] = std::norm (X[(size_t) k]);

    fMax = std::min (fMax, 0.5 * fs);
    const int points = (int) std::ceil (std::log2 (fMax / fMin) * ppo) + 1;
    for (int i = 0; i < points; ++i)
    {
        const double f = fMin * std::pow (2.0, (double) i / ppo);
        double p;
        if (smoothOct > 0)
        {
            const double f0 = f * std::pow (2.0, -smoothOct / 2), f1 = f * std::pow (2.0, smoothOct / 2);
            const int k0 = std::max (0, (int) std::floor (f0 * N / fs)), k1 = std::min (N / 2, (int) std::ceil (f1 * N / fs));
            double acc = 0;
            for (int k = k0; k <= k1; ++k) acc += power[(size_t) k];
            p = acc / std::max (1, k1 - k0 + 1);
        }
        else
        {
            const double kf = f * N / fs;
            const int k0 = std::clamp ((int) kf, 0, N / 2 - 1);
            const double t = kf - k0;
            p = power[(size_t) k0] * (1 - t) + power[(size_t) k0 + 1] * t;
        }
        c.x.push_back (f);
        c.y.push_back (10.0 * std::log10 (std::max (p, 1e-20)));
    }
    return c;
}

Curve edcCurve (const std::vector<float>& ir, double fs, int maxPoints)
{
    Curve c;
    const auto db = schroederDb (ir, 0);
    if (db.empty()) return c;
    const int step = std::max (1, (int) db.size() / std::max (1, maxPoints));
    for (size_t i = 0; i < db.size(); i += (size_t) step)
    {
        c.x.push_back ((double) i / fs);
        c.y.push_back (db[i]);
    }
    return c;
}

double jndOf (Metric m, double reference)
{
    switch (m)
    {
        case Metric::T20: case Metric::T30: case Metric::EDT: return 0.05 * std::abs (reference);
        case Metric::C80: return 1.0;
        case Metric::D50: return 0.05;
    }
    return 1.0;
}

double jndError (Metric m, double sim, double ref)
{
    const double j = jndOf (m, ref);
    return j > 0 ? (sim - ref) / j : kNaN;
}
} // namespace rc
