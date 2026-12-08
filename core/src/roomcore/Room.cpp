#include "roomcore/Room.h"

#include <cmath>
#include <set>

namespace rc
{
const char* toString (SpeakerType t)
{
    switch (t)
    {
        case SpeakerType::Tweeter:   return "Tweeter";
        case SpeakerType::Midrange:  return "Midrange";
        case SpeakerType::FullRange: return "Full-range";
        case SpeakerType::Woofer:    return "Woofer";
        case SpeakerType::Subwoofer: return "Subwoofer";
    }
    return "?";
}

const char* toString (SpeakerRouting r)
{
    switch (r)
    {
        case SpeakerRouting::Left:  return "L";
        case SpeakerRouting::Right: return "R";
        case SpeakerRouting::Mono:  return "Mono";
        case SpeakerRouting::Sub:   return "Sub";
    }
    return "?";
}

const char* toString (HighPassShape s)
{
    switch (s)
    {
        case HighPassShape::Crossover: return "LR4 crossover";
        case HighPassShape::Vented:    return "Vented box (24 dB/oct)";
        case HighPassShape::Sealed:    return "Sealed box (12 dB/oct)";
    }
    return "?";
}

double defaultDriverRadius (SpeakerType t)
{
    switch (t)
    {
        case SpeakerType::Tweeter:   return 0.013;
        case SpeakerType::Midrange:  return 0.035;
        case SpeakerType::FullRange: return 0.05;
        case SpeakerType::Woofer:    return 0.08;
        case SpeakerType::Subwoofer: return 0.13;
    }
    return 0.05;
}

double Speaker::effectiveRadius() const { return radiusM > 0 ? radiusM : defaultDriverRadius (type); }

void applySpeakerTypeDefaults (Speaker& s)
{
    switch (s.type)
    {
        case SpeakerType::Tweeter:   s.highPassHz = 3000; s.lowPassHz = 0;    break;
        case SpeakerType::Midrange:  s.highPassHz = 300;  s.lowPassHz = 3000; break;
        case SpeakerType::FullRange: s.highPassHz = 60;   s.lowPassHz = 0;    break;
        case SpeakerType::Woofer:    s.highPassHz = 50;   s.lowPassHz = 3000; break;
        case SpeakerType::Subwoofer: s.highPassHz = 25;   s.lowPassHz = 80;   s.routing = SpeakerRouting::Sub; break;
    }
}

BandArray speakerDirectivity (const Speaker& spk, const Vec3& dir)
{
    const Vec3 u = normalize (dir);
    const double cosT = std::clamp (dot (u, spk.aim()), -1.0, 1.0);
    const double theta = std::acos (cosT);
    const double a = spk.effectiveRadius();
    const double aTw = spk.coaxTweeterRadiusM;

    auto piston = [] (double x)
    {
        if (std::abs (x) < 1e-6) return 1.0;
        return std::abs (2.0 * std::cyl_bessel_j (1.0, x) / x);
    };

    BandArray out {};
    for (int b = 0; b < kNumBands; ++b)
    {
        double e = 0;
        for (int k = 0; k < 5; ++k)
        {
            const double f = kBandCentres[(size_t) b] * std::pow (2.0, (k - 2) / 5.0);
            auto pattern = [&] (double radius)
            {
                const double ka = 2.0 * kPi * f / kSpeedOfSound * radius;
                if (theta <= kPi / 2) return piston (ka * std::sin (theta));
                // heuristic rear radiation: fade from the 90-degree value towards a rear level that is
                // ~1 for small ka (omnidirectional) and falls as the driver beams.
                const double side = piston (ka);
                const double rear = side / std::sqrt (1.0 + 4.0 * ka * ka);
                const double w = (theta - kPi / 2) / (kPi / 2);
                return side * (1.0 - w) + rear * w;
            };
            const double dw = pattern (a);
            if (aTw > 0)
            {
                // coaxial: the cone radiates below the internal crossover, the small tweeter above it
                // (4th-order power-complementary split)
                const double r4 = std::pow (f / std::max (1.0, spk.coaxCrossoverHz), 4.0);
                const double wt = r4 / (1.0 + r4);
                const double dt = pattern (aTw);
                e += (1.0 - wt) * dw * dw + wt * dt * dt;
            }
            else
            {
                e += dw * dw;
            }
        }
        out[(size_t) b] = std::sqrt (e / 5.0);
    }
    return out;
}

DirectivityTable::DirectivityTable (const Speaker& s) : aim (s.aim())
{
    table.resize (361);
    for (int i = 0; i <= 360; ++i)
    {
        // build a direction at angle theta from the aim axis
        const double th = degToRad (i * 0.5);
        Vec3 perp = std::abs (aim.z) < 0.9 ? normalize (cross (aim, Vec3 { 0, 0, 1 })) : normalize (cross (aim, Vec3 { 1, 0, 0 }));
        table[(size_t) i] = speakerDirectivity (s, aim * std::cos (th) + perp * std::sin (th));
    }
}

BandArray DirectivityTable::operator() (const Vec3& dir) const
{
    const double c = std::clamp (dot (normalize (dir), aim), -1.0, 1.0);
    const double x = radToDeg (std::acos (c)) * 2.0;
    const int i = std::clamp ((int) x, 0, 359);
    const double t = std::clamp (x - i, 0.0, 1.0);
    BandArray out {};
    for (int b = 0; b < kNumBands; ++b)
        out[(size_t) b] = table[(size_t) i][(size_t) b] * (1.0 - t) + table[(size_t) i + 1][(size_t) b] * t;
    return out;
}

int rayCountFor (SimQuality q)
{
    switch (q)
    {
        case SimQuality::Draft:  return 20000;
        case SimQuality::Normal: return 100000;
        case SimQuality::High:   return 500000;
    }
    return 20000;
}

const Material* RoomModel::findMaterial (const std::string& id) const
{
    for (auto& m : materials)
        if (m.id == id) return &m;
    return nullptr;
}

void syncMaterialsFromLibrary (RoomModel& model)
{
    std::set<std::string> have;
    for (auto& m : model.materials) have.insert (m.id);
    for (auto& solid : model.scene.solids)
        for (auto& f : solid.faces)
            if (! f.materialId.empty() && ! have.count (f.materialId))
                if (auto* lib = findBuiltInMaterial (f.materialId))
                {
                    model.materials.push_back (*lib);
                    have.insert (f.materialId);
                }
}
} // namespace rc
