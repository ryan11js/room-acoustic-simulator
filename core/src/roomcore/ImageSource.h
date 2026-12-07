#pragma once

#include "roomcore/Simulation.h"

namespace rc
{
struct IsmInfo
{
    bool shoebox = false;
    int orderUsed = 0;          // general mesh: order for large surfaces (shell, big furniture faces)
    int minorOrderUsed = 0;     // general mesh: order limit for small free-standing faces
    int minorSurfaces = 0;
    double timeLimitS = 0;      // shoebox lattice
    long long candidates = 0;   // images generated
    long long validPaths = 0;   // over all listeners
};

/** Image-source paths from one speaker to every listener.
    - Shoebox fast path (Allen & Berkley 1979): full lattice up to settings.shoeboxIsmTimeS.
    - General mesh (Borish 1984): image tree up to order N with back-traced validity and
      occlusion checks against the BVH. N is reduced automatically for large meshes.
    Returns paths[listener]. airDbPerM: per-band attenuation. */
std::vector<std::vector<SoundPath>> computeImageSources (const AcousticMesh& mesh, const Speaker& speaker,
                                                         const std::vector<Listener>& listeners,
                                                         const SimSettings& settings, const BandArray& airDbPerM,
                                                         double maxTimeS, IsmInfo* info = nullptr);

/** Handoff rule matching what computeImageSources rendered for this mesh/settings. */
HandoffRule handoffFor (const AcousticMesh& mesh, const IsmInfo& info);

/** Effective shoebox lattice time limit (capped so the image count stays manageable). */
double shoeboxIsmTime (const AcousticMesh& mesh, const SimSettings& settings);
/** Mixed-order plan for the general mesh. Surfaces of the shell and free-standing faces of at
    least kMajorSurfaceAreaM2 are "major" and get the full order; smaller free-standing faces
    (chair backs, monitors, a dresser side) are "minor" and are only used for the first
    minorOrder reflections. Both orders are reduced automatically to keep the image tree small. */
constexpr double kMajorSurfaceAreaM2 = 1.0;
struct IsmPlan
{
    int order = 0, minorOrder = 0;
    std::vector<unsigned char> minor;
    bool finiteReflectors = true;
};
IsmPlan planGeneralIsm (const AcousticMesh& mesh, const SimSettings& settings);
/** General-mesh order (for large surfaces) after automatic reduction. */
int effectiveIsmOrder (const AcousticMesh& mesh, const SimSettings& settings);

/** Finite-reflector diffraction correction (Rindel 1986; see also Vorlaender, Auralization, 2008):
    a free-standing reflector of effective size LeffU x LeffV (its in-plane extents projected
    across the incidence direction) only reflects specularly above f_g = c a* / (2 Leff^2), with
    a* = 2 d1 d2 / (d1 + d2) (unfolded source- and receiver-side path lengths). Below f_g the
    reflected energy falls as f / f_g per dimension (3 dB/octave). Returns the per-band energy
    fraction (averaged over 5 log-spaced frequencies per octave). */
BandArray finiteReflectorEnergy (double LeffU, double LeffV, double d1, double d2);
} // namespace rc
