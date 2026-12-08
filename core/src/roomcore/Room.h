#pragma once

#include "roomcore/Geometry.h"
#include "roomcore/Material.h"

#include <cstdint>
#include <string>
#include <vector>

namespace rc
{
enum class SpeakerType { Tweeter, Midrange, FullRange, Woofer, Subwoofer };
enum class SpeakerRouting { Left, Right, Mono, Sub };   // which plugin input feeds the driver
/** Shape of the low cut at highPassHz. A crossover to a subwoofer is LR4 (-6 dB at f, sums flat with
    an LR4 low-pass). A speaker's own bass roll-off is the box alignment: vented = 4th-order
    Butterworth (B4, 24 dB/oct), sealed = 2nd-order Butterworth (12 dB/oct), both -3 dB at f. */
enum class HighPassShape { Crossover, Vented, Sealed };

const char* toString (SpeakerType);
const char* toString (SpeakerRouting);
const char* toString (HighPassShape);

struct Speaker
{
    std::string id, name;
    SpeakerType type = SpeakerType::FullRange;
    Vec3 position;
    double yawDeg = 0, pitchDeg = 0;   // aim direction (azimuth/elevation convention, see Vec3.h)
    double gainDb = 0;
    double delayMs = 0;
    bool invertPolarity = false;
    SpeakerRouting routing = SpeakerRouting::Mono;
    double highPassHz = 0;             // 0 = off
    HighPassShape highPassShape = HighPassShape::Crossover;
    double lowPassHz = 0;              // 0 = off (LR4)
    double radiusM = 0;                // effective piston radius, 0 = type default
    double coaxTweeterRadiusM = 0;     // > 0: coaxial / whizzer tweeter radiates above coaxCrossoverHz
    double coaxCrossoverHz = 3000;

    Vec3 aim() const { return dirFromAzEl (yawDeg, pitchDeg); }
    double effectiveRadius() const;
};

/** Typical piston radius per driver type (m). */
double defaultDriverRadius (SpeakerType);
/** Sets crossover defaults for a driver type (tweeter HP 3 kHz, sub LP 80 Hz, ...). */
void applySpeakerTypeDefaults (Speaker&);

/** Per-band amplitude directivity of a baffled piston, |2 J1(ka sin t)/(ka sin t)|, averaged
    (energy) over 5 log-spaced frequencies per band. Rear hemisphere uses a heuristic
    attenuation that tends to 1 as ka -> 0. directionWorld need not be normalised. */
BandArray speakerDirectivity (const Speaker&, const Vec3& directionWorld);

/** Tabulated speakerDirectivity (0.5 degree steps, linear interpolation) for hot loops. */
class DirectivityTable
{
public:
    explicit DirectivityTable (const Speaker& s);
    BandArray operator() (const Vec3& directionWorld) const;
private:
    Vec3 aim;
    std::vector<BandArray> table;   // index = theta in half degrees, 0..360
};

struct Listener
{
    std::string id, name;
    Vec3 position;          // centre of the head
    double yawDeg = 0;      // facing direction (0 = +Y)
};

/** Measured reference data attached to a preset, for validation plots (e.g. car T20). */
struct ReferenceCurve
{
    std::string metric;     // "T20", "T30", "EDT", ...
    std::string label;      // legend text
    std::string citation;
    std::vector<double> frequencies, values;
};

enum class SimQuality { Draft, Normal, High };
int rayCountFor (SimQuality);

struct SimSettings
{
    int ismOrder = 3;                // general-mesh image-source order (auto-reduced for big meshes)
    bool finiteReflectors = true;    // diffraction loss of small free-standing reflectors (Rindel 1986)
    double shoeboxIsmTimeS = 0.5;    // lattice image sources up to this time (shoebox fast path)
    int rayCount = 20000;            // per speaker
    double maxTimeS = 0;             // 0 = auto (1.6 x longest Eyring T60, capped)
    double receiverRadiusM = 0;      // 0 = auto
    double temperatureC = 20;
    double humidityPct = 50;
    std::uint64_t seed = 12345;
};

struct RoomModel
{
    std::string name, description;
    Scene scene;
    std::vector<Material> materials;     // self-contained copy of every material used
    std::vector<Speaker> speakers;
    std::vector<Listener> listeners;
    SimSettings settings;
    std::vector<ReferenceCurve> references;

    const Material* findMaterial (const std::string& id) const;
};

/** Copy any built-in material referenced by a face but missing from model.materials. */
void syncMaterialsFromLibrary (RoomModel&);
} // namespace rc
