#include "roomcore/MaterialModels.h"
#include "roomcore/Vec3.h"

#include <cmath>
#include <algorithm>

namespace rc::models
{
namespace
{
const Complex J (0.0, 1.0);

Complex cotC (Complex z) { return std::cos (z) / std::sin (z); }

/** tanh(z)/z with a series fallback near 0. */
Complex tanhOverZ (Complex z)
{
    if (std::abs (z) < 1e-4)
        return 1.0 - z * z / 3.0;
    // tanh overflows for large |Re z|; it tends to +-1.
    if (z.real() > 20.0)  return 1.0 / z;
    if (z.real() < -20.0) return -1.0 / z;
    return std::tanh (z) / z;
}
} // namespace

Complex rigidBackedLayer (Complex Zc, Complex k, double d)
{
    const Complex kd = k * d;
    // For a thick lossy layer (Im kd << 0) cot -> +j, so Zs -> Zc (semi-infinite layer).
    if (kd.imag() < -20.0)
        return Zc;
    return -J * Zc * cotC (kd);
}

Complex delanyBazley (double f, double sigma, double d)
{
    const double X = kRho0 * f / std::max (sigma, 1.0);
    const double w = 2.0 * kPi * f;
    const Complex Zc = kZ0 * Complex (1.0 + 0.0571 * std::pow (X, -0.754), -0.087 * std::pow (X, -0.732));
    const Complex k  = (w / kC0) * Complex (1.0 + 0.0978 * std::pow (X, -0.700), -0.189 * std::pow (X, -0.595));
    return rigidBackedLayer (Zc, k, d);
}

Complex delanyBazleyOnAirGap (double f, double sigma, double d, double gap)
{
    const double X = kRho0 * f / std::max (sigma, 1.0);
    const double w = 2.0 * kPi * f;
    const Complex Zc = kZ0 * Complex (1.0 + 0.0571 * std::pow (X, -0.754), -0.087 * std::pow (X, -0.732));
    const Complex k  = (w / kC0) * Complex (1.0 + 0.0978 * std::pow (X, -0.700), -0.189 * std::pow (X, -0.595));
    if (gap <= 0) return rigidBackedLayer (Zc, k, d);
    const Complex j (0.0, 1.0);
    const Complex Zb = -j * kZ0 / std::tan (w / kC0 * gap);
    const Complex t = std::tan (k * d);
    return Zc * (Zb + j * Zc * t) / (Zc + j * Zb * t);
}

double porosityFromDensity (double rho, double rhoS)
{
    return std::clamp (1.0 - rho / rhoS, 0.01, 0.999);
}

double flowResistivityFromDensity (double rho, double a)
{
    return 7.95e-10 * std::pow (rho, 1.53) / (a * a);
}

Complex attenborough (double f, const AttenboroughParams& p)
{
    constexpr double gamma = 1.401, P0 = 101325.0, Npr = 0.71;
    const double omega = 2.0 * kPi * f;
    const double phi   = porosityFromDensity (p.bulkDensity, p.cellWallDensity);
    const double sigma = flowResistivityFromDensity (p.bulkDensity, p.fibreRadiusM);
    const double q2    = p.tortuosity * p.tortuosity;

    // Smardzewski Eq. (8): beta = sqrt(6 pi f rho0 q^2 / (phi sigma)) = sqrt(3 w rho0 q^2 / (phi sigma))
    const double beta = std::sqrt (6.0 * kPi * f * kRho0 * q2 / (phi * sigma));
    const Complex sqrtJ = std::sqrt (J);

    // Eq. (6): dynamic density. Low-frequency limit gives j*w*rho -> phi*sigma (flow resistance).
    const Complex rho = kRho0 * q2 / (1.0 - tanhOverZ (beta * sqrtJ));

    // Eq. (7): dynamic bulk modulus. Implemented with the physically consistent sign so that
    // K -> P0 (isothermal) at low frequency and K -> gamma*P0 (adiabatic) at high frequency
    // (cf. Allard & Atalla, slit-pore model). The sign as transcribed from the paper gives an
    // unphysical low-frequency limit.
    const Complex K = gamma * P0 / (1.0 + (gamma - 1.0) * tanhOverZ (beta * std::sqrt (Npr * J)));

    // Eqs. (9)-(10)
    Complex k = omega * std::sqrt (rho / K);
    if (k.imag() > 0) k = std::conj (k);              // e^{+jwt}: waves must decay into the layer
    const Complex Zc = std::sqrt (rho * K) / phi;
    return rigidBackedLayer (Zc, k, p.thicknessM);    // Eq. (11)
}

double alphaAtAngle (Complex Zs, double theta)
{
    const double c = std::cos (theta);
    const Complex R = (Zs * c - kZ0) / (Zs * c + kZ0);   // Eq. (12) generalised to oblique incidence
    return std::clamp (1.0 - std::norm (R), 0.0, 1.0);   // Eq. (13)
}

double alphaParis (Complex Zs)
{
    constexpr int N = 90;
    double sum = 0;
    for (int i = 0; i < N; ++i)
    {
        const double th = (i + 0.5) * (kPi / 2.0) / N;
        sum += alphaAtAngle (Zs, th) * std::sin (2.0 * th);
    }
    return sum * (kPi / 2.0) / N;
}

ModelCurve evaluate (const ImpedanceFn& zs, double fMin, double fMax, int points)
{
    ModelCurve c;
    c.frequencies.reserve ((size_t) points);
    for (int i = 0; i < points; ++i)
    {
        const double f = fMin * std::pow (fMax / fMin, (double) i / (points - 1));
        const Complex Z = zs (f);
        c.frequencies.push_back (f);
        c.alphaNormal.push_back (alphaNormal (Z));
        c.alphaRandom.push_back (alphaParis (Z));
    }
    return c;
}

BandArray toBands (const ImpedanceFn& zs, bool randomIncidence)
{
    BandArray b {};
    for (int i = 0; i < kNumBands; ++i)
    {
        double s = 0;
        for (int k = 0; k < 5; ++k)
        {
            const double f = kBandCentres[(size_t) i] * std::pow (2.0, (k - 2) / 5.0);
            const Complex Z = zs (f);
            s += randomIncidence ? alphaParis (Z) : alphaNormal (Z);
        }
        b[(size_t) i] = s / 5.0;
    }
    return b;
}

Material makeModelMaterial (const std::string& id, const std::string& name, const ImpedanceFn& zs,
                            bool randomIncidence, double thicknessMm, double densityKgM3,
                            const std::string& description)
{
    Material m;
    m.id = id;
    m.name = name;
    m.category = "Model";
    m.absorption = toBands (zs, randomIncidence);
    for (auto& v : m.absorption) v = std::round (v * 1000.0) / 1000.0;   // 3 decimals: exact JSON round trip
    m.scattering = scatteringFlat (0.1);
    m.measured.fill (false);
    m.incidence = randomIncidence ? Incidence::Random : Incidence::Normal;
    m.method = MeasurementMethod::Model;
    m.thicknessMm = thicknessMm;
    m.densityKgM3 = densityKgM3;
    m.source = description;
    m.colour = 0xff6ff3ff;
    return m;
}
} // namespace rc::models
