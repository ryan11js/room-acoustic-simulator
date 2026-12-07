#pragma once

#include "roomcore/Material.h"

#include <complex>
#include <functional>
#include <vector>

namespace rc::models
{
/*  Physically based absorption models for rigid-backed porous layers.
    Time convention e^{+j w t}; all impedances in Pa*s/m (Rayl).

    - Delany & Bazley (1970), Applied Acoustics 3(2):105-116: empirical fibrous-absorber model,
      valid roughly for 0.01 < rho0*f/sigma < 1.
    - Attenborough-type rigid-frame model as used by Smardzewski et al. (2015), Holzforschung 69(4),
      Eqs. (4)-(13): porosity and flow resistivity are derived from bulk density alone.
    - Paris formula: random-incidence (statistical) absorption of a locally reacting surface,
      alpha_st = integral_0^{pi/2} alpha(theta) sin(2 theta) d theta. */

using Complex = std::complex<double>;
using ImpedanceFn = std::function<Complex (double frequencyHz)>;

constexpr double kRho0 = 1.204;    // kg/m^3
constexpr double kC0   = 343.0;    // m/s
constexpr double kZ0   = kRho0 * kC0;

/** Surface impedance of a rigid-backed layer: Zs = -j Zc cot(k d). */
Complex rigidBackedLayer (Complex Zc, Complex k, double thicknessM);

/** Delany-Bazley surface impedance for flow resistivity sigma (N s m^-4) and thickness (m). */
Complex delanyBazley (double frequencyHz, double sigma, double thicknessM);

/** Delany-Bazley layer (thickness d) mounted over an air gap in front of a rigid wall, the usual
    way broadband panels and bass traps are installed: Zs = Zc (Zb + j Zc tan kd) / (Zc + j Zb tan kd),
    Zb = -j Z0 cot(k0 gap). */
Complex delanyBazleyOnAirGap (double frequencyHz, double sigma, double thicknessM, double gapM);

struct AttenboroughParams
{
    double bulkDensity   = 220;      // kg/m^3 (panel density)
    double thicknessM    = 0.028;
    double fibreRadiusM  = 13e-6;    // Smardzewski: a = 13 um (after Bies & Hansen)
    double cellWallDensity = 1500;   // kg/m^3, wood substance density
    double tortuosity    = 1.0;      // q; not defined in the paper, 1.0 = straight pores
};

/** Smardzewski Eq. (4): porosity from density. */
double porosityFromDensity (double bulkDensity, double cellWallDensity = 1500.0);
/** Smardzewski Eq. (5) (Bies & Hansen): flow resistivity (N s m^-4) from bulk density. */
double flowResistivityFromDensity (double bulkDensity, double fibreRadiusM = 13e-6);

Complex attenborough (double frequencyHz, const AttenboroughParams& p);

/** Absorption coefficient at incidence angle theta (rad) for a locally reacting surface. */
double alphaAtAngle (Complex Zs, double thetaRad);
inline double alphaNormal (Complex Zs) { return alphaAtAngle (Zs, 0.0); }
/** Paris formula (random incidence, 0..90 deg). */
double alphaParis (Complex Zs);

struct ModelCurve
{
    std::vector<double> frequencies;   // Hz, log-spaced
    std::vector<double> alphaNormal;
    std::vector<double> alphaRandom;
};

/** Evaluate a model on a log-spaced frequency grid. */
ModelCurve evaluate (const ImpedanceFn& zs, double fMin = 50.0, double fMax = 10000.0, int points = 200);

/** Octave-band values (energy average of 5 log-spaced points per band). */
BandArray toBands (const ImpedanceFn& zs, bool randomIncidence);

/** Make a library Material from a model (method = Model). */
Material makeModelMaterial (const std::string& id, const std::string& name, const ImpedanceFn& zs,
                            bool randomIncidence, double thicknessMm, double densityKgM3,
                            const std::string& description);
} // namespace rc::models
