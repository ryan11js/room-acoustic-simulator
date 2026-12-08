#include "roomcore/PresetFactory.h"

#include <algorithm>
#include <cstdint>

namespace rc
{
void aimSpeakerAt (Speaker& s, const Vec3& target)
{
    double az, el;
    azElFromDir (target - s.position, az, el);
    s.yawDeg = az;
    s.pitchDeg = el;
}

Vec3 relativeToHead (const Vec3& head, double azDeg, double elDeg, double r)
{
    return head + dirFromAzEl (azDeg, elDeg) * r;
}

namespace
{
Speaker makeSpeaker (const std::string& id, const std::string& name, SpeakerType type, SpeakerRouting routing, Vec3 pos)
{
    Speaker s;
    s.id = id;
    s.name = name;
    s.type = type;
    s.position = pos;
    applySpeakerTypeDefaults (s);
    s.routing = routing;
    return s;
}

Listener makeListener (const std::string& id, const std::string& name, Vec3 pos, double yaw = 0)
{
    Listener l;
    l.id = id;
    l.name = name;
    l.position = pos;
    l.yawDeg = yaw;
    return l;
}

using Profile = std::vector<std::pair<double, double>>;

/** Car seat (cushion + reclined back) as an L-shaped prism. yFront = front edge of the cushion. */
Solid makeCarSeat (const std::string& name, double x0, double x1, double yBack, double depth, double cushionZ,
                   double backTopZ, const std::string& material)
{
    const double yFront = yBack + depth;
    const Profile p { { yBack + 0.10, 0.12 }, { yFront, 0.12 }, { yFront, cushionZ }, { yBack + 0.17, cushionZ },
                      { yBack + 0.05, backTopZ }, { yBack - 0.10, backTopZ } };
    std::vector<ExtrusionEdge> e (p.size(), ExtrusionEdge { "Upholstery", material });
    return makeExtrusionX (name, SolidRole::Obstacle, p, x0, x1, e,
                           { CapPart { { 0, 1, 2, 3, 4, 5 }, "Side", material } },
                           { CapPart { { 0, 1, 2, 3, 4, 5 }, "Side", material } });
}


/** Box-shaped room (x 0..W, y 0..D, z 0..H) whose walls are split into horizontal strips at the
    given heights, so a wall can be e.g. tile below 1.2 m and painted drywall above, or a window band.
    Built as an X-extrusion: back (y = 0) and front (y = D) walls are profile edges, left (x = 0) and
    right (x = W) walls are split end caps. Strip materials are listed bottom -> top. */
struct WallStrips
{
    std::string name;
    std::vector<std::string> materials;   // one per strip (the last one repeats if fewer are given)
};

Solid stripedRoom (const std::string& name, double W, double D, double H, const std::vector<double>& splits,
                   const std::string& floorMat, const std::string& ceilingMat,
                   const WallStrips& back, const WallStrips& front, const WallStrips& left, const WallStrips& right)
{
    // profile (y, z): along the floor to the front, up the front wall, back along the ceiling, down the back wall
    Profile p { { 0.0, 0.0 }, { D, 0.0 } };
    for (double z : splits) p.push_back ({ D, z });
    p.push_back ({ D, H });
    p.push_back ({ 0.0, H });
    for (auto it = splits.rbegin(); it != splits.rend(); ++it) p.push_back ({ 0.0, *it });
    const int strips = (int) splits.size() + 1;
    auto stripName = [&] (const WallStrips& w, int i) -> std::string
    {
        if (strips == 1) return w.name;
        if (strips == 2) return w.name + (i == 0 ? " (lower)" : " (upper)");
        if (strips == 3) return w.name + (i == 0 ? " (lower)" : i == 1 ? " (middle)" : " (upper)");
        return w.name + " (strip " + std::to_string (i + 1) + ")";
    };
    auto mat = [] (const WallStrips& w, int i) { return w.materials[(size_t) std::min (i, (int) w.materials.size() - 1)]; };

    std::vector<ExtrusionEdge> e;
    e.push_back ({ "Floor", floorMat });
    for (int i = 0; i < strips; ++i) e.push_back ({ stripName (front, i), mat (front, i) });
    e.push_back ({ "Ceiling", ceilingMat });
    for (int i = strips - 1; i >= 0; --i) e.push_back ({ stripName (back, i), mat (back, i) });

    // profile indices: front wall bottom..top = 1 .. strips + 1, back wall top..bottom = strips + 2 .. last, then 0
    const int last = (int) p.size() - 1;
    auto capParts = [&] (const WallStrips& w)
    {
        std::vector<CapPart> parts;
        for (int i = 0; i < strips; ++i)
        {
            const int fb = 1 + i, ft = 2 + i;                  // front-side bottom / top
            const int bb = (i == 0) ? 0 : last - (i - 1);      // back-side bottom
            const int bt = last - i;                           // back-side top
            parts.push_back ({ { bb, fb, ft, bt }, stripName (w, i), mat (w, i) });
        }
        return parts;
    };
    return makeExtrusionX (name, SolidRole::Shell, p, 0.0, W, e, capParts (left), capParts (right));
}

Solid obstacleBox (const std::string& name, Vec3 a, Vec3 b, const std::string& material)
{
    return makeBox (name, SolidRole::Obstacle, a, b, { material, material, material, material, material, material });
}

// ---------------------------------------------------------------------------------------------
RoomModel recordingStudio()
{
    RoomModel m;
    m.name = "Recording Studio";
    m.description = "Properly treated control room 6.0 x 5.0 x 3.0 m: 100 mm broadband panels on 100 mm air gaps "
                    "(side/front walls, ceiling cloud), a deep 300 mm absorber across the back wall, floor-to-ceiling "
                    "corner bass traps at the front, wood floor. Absorption is generated with the Delany-Bazley "
                    "model. 2-way monitors in an equilateral triangle + sub 0.3 m from the front wall.";
    m.scene.solids.push_back (makeBox ("Control room", SolidRole::Shell, { 0, 0, 0 }, { 6.0, 5.0, 3.0 },
        { "wood_floor", "broadband_panel_gap", "broadband_panel_gap", "broadband_panel_gap", "bass_trap_corner", "broadband_panel_gap" }));
    // front-corner bass traps (1 mm clear of the walls so their faces never coincide with the shell)
    m.scene.solids.push_back (obstacleBox ("Bass trap front-left", { 0.001, 4.40, 0.001 }, { 0.60, 4.999, 2.999 }, "bass_trap_corner"));
    m.scene.solids.push_back (obstacleBox ("Bass trap front-right", { 5.40, 4.40, 0.001 }, { 5.999, 4.999, 2.999 }, "bass_trap_corner"));

    const Vec3 mix { 3.0, 2.0, 1.2 };
    auto L = makeSpeaker ("mon_l", "Monitor L", SpeakerType::FullRange, SpeakerRouting::Left, { 2.1, 3.56, 1.2 });
    auto R = makeSpeaker ("mon_r", "Monitor R", SpeakerType::FullRange, SpeakerRouting::Right, { 3.9, 3.56, 1.2 });
    for (auto* s : { &L, &R })
    {
        s->radiusM = 0.065;            // 6.5" woofer ...
        s->coaxTweeterRadiusM = 0.013; // ... + 1" dome above 2.5 kHz (2-way monitor; same axis is close enough)
        s->coaxCrossoverHz = 2500;
        s->highPassHz = 80;
        aimSpeakerAt (*s, mix);
    }
    auto sub = makeSpeaker ("sub", "Subwoofer", SpeakerType::Subwoofer, SpeakerRouting::Sub, { 3.0, 4.7, 0.25 });
    aimSpeakerAt (sub, mix);
    m.speakers = { L, R, sub };

    m.listeners = { makeListener ("mix", "Mix position", mix), makeListener ("couch", "Couch", { 3.0, 0.8, 1.0 }) };
    return m;
}

RoomModel foamRoom()
{
    RoomModel m;
    m.name = "Foam-Treated Room (no bass traps)";
    m.description = "The classic mistake: the same 6.0 x 5.0 x 3.0 m control room covered in thin foam and "
                    "50 mm panels but with NO bass trapping. Mids and highs are dead (T ~0.06 s) while 63-125 Hz "
                    "rings for ~0.8 s: boomy, muddy bass. Compare with 'Recording Studio'.";
    m.scene.solids.push_back (makeBox ("Control room", SolidRole::Shell, { 0, 0, 0 }, { 6.0, 5.0, 3.0 },
        { "wood_floor", "porous_absorber_autio", "foam_50mm", "foam_50mm", "mineral_wool_50mm", "mineral_wool_50mm" }));

    const Vec3 mix { 3.0, 2.0, 1.2 };
    auto L = makeSpeaker ("mon_l", "Monitor L", SpeakerType::FullRange, SpeakerRouting::Left, { 2.1, 3.56, 1.2 });
    auto R = makeSpeaker ("mon_r", "Monitor R", SpeakerType::FullRange, SpeakerRouting::Right, { 3.9, 3.56, 1.2 });
    for (auto* s : { &L, &R }) { s->radiusM = 0.065; s->highPassHz = 80; aimSpeakerAt (*s, mix); }
    auto sub = makeSpeaker ("sub", "Subwoofer", SpeakerType::Subwoofer, SpeakerRouting::Sub, { 3.0, 4.7, 0.25 });
    aimSpeakerAt (sub, mix);
    m.speakers = { L, R, sub };

    m.listeners = { makeListener ("mix", "Mix position", mix), makeListener ("couch", "Couch", { 3.0, 0.8, 1.0 }) };
    return m;
}

// ---------------------------------------------------------------------------------------------
Solid sedanShell()
{
    // side profile (y forward, z up); x = width
    const Profile p { { -1.10, 0.00 }, { -1.10, 0.75 }, { -1.35, 0.75 }, { -0.85, 1.17 },
                      { 0.65, 1.17 },  { 1.25, 0.80 },  { 1.45, 0.75 },  { 1.45, 0.00 } };
    const std::vector<ExtrusionEdge> e {
        { "Rear bulkhead", "seat_fabric" }, { "Parcel shelf", "car_carpet" }, { "Rear window", "glass_window" },
        { "Headliner", "headliner_felt" },  { "Windshield", "glass_laminated" }, { "Cowl", "plastic_hard" },
        { "Firewall / footwell", "car_carpet" }, { "Floor", "car_carpet" } };
    const std::vector<CapPart> left  { { { 0, 1, 6, 7 }, "Left doors", "door_panel" },
                                       { { 1, 2, 3, 4, 5, 6 }, "Left windows", "glass_window" } };
    const std::vector<CapPart> right { { { 0, 1, 6, 7 }, "Right doors", "door_panel" },
                                       { { 1, 2, 3, 4, 5, 6 }, "Right windows", "glass_window" } };
    return makeExtrusionX ("Cabin", SolidRole::Shell, p, -0.72, 0.72, e, left, right);
}

Solid carDashboard (double x0, double x1)
{
    const Profile p { { 0.90, 0.45 }, { 1.42, 0.45 }, { 1.42, 0.72 }, { 1.10, 0.76 }, { 0.90, 0.70 } };
    std::vector<ExtrusionEdge> e (p.size(), ExtrusionEdge { "Dashboard", "plastic_hard" });
    return makeExtrusionX ("Dashboard", SolidRole::Obstacle, p, x0, x1, e, {}, {});
}

RoomModel smallCar()
{
    RoomModel m;
    m.name = "Small Car";
    m.description = "Compact sedan cabin (~3.5 m^3): laminated windshield, glass side/rear windows, fabric seats, "
                    "felt headliner, plastic dash. Dash tweeters, door woofers, rear-deck 6x9s and a footwell sub.";
    m.scene.solids.push_back (sedanShell());
    m.scene.solids.push_back (makeCarSeat ("Driver seat", -0.62, -0.12, -0.05, 0.60, 0.40, 1.02, "seat_fabric"));
    m.scene.solids.push_back (makeCarSeat ("Passenger seat", 0.12, 0.62, -0.05, 0.60, 0.40, 1.02, "seat_fabric"));
    {
        const Profile p { { -1.02, 0.10 }, { -0.42, 0.10 }, { -0.42, 0.38 }, { -0.85, 0.38 }, { -0.93, 0.68 }, { -1.02, 0.68 } };
        std::vector<ExtrusionEdge> e (p.size(), ExtrusionEdge { "Upholstery", "seat_fabric" });
        m.scene.solids.push_back (makeExtrusionX ("Rear bench", SolidRole::Obstacle, p, -0.68, 0.68, e, {}, {}));
    }
    m.scene.solids.push_back (carDashboard (-0.70, 0.70));
    m.scene.solids.push_back (makeBox ("Centre console", SolidRole::Obstacle, { -0.10, 0.20, 0.02 }, { 0.10, 0.90, 0.35 },
                              { "plastic_hard", "plastic_hard", "plastic_hard", "plastic_hard", "plastic_hard", "plastic_hard" }));

    const Vec3 driver { -0.37, 0.18, 0.98 }, passenger { 0.37, 0.18, 0.98 };
    const Vec3 cabinCentre { 0.0, -0.20, 0.95 };

    auto twL = makeSpeaker ("tw_l", "Dash tweeter L", SpeakerType::Tweeter, SpeakerRouting::Left, { -0.60, 1.20, 0.79 });
    auto twR = makeSpeaker ("tw_r", "Dash tweeter R", SpeakerType::Tweeter, SpeakerRouting::Right, { 0.60, 1.20, 0.79 });
    aimSpeakerAt (twL, passenger);
    aimSpeakerAt (twR, driver);
    auto wfL = makeSpeaker ("door_l", "Front door woofer L", SpeakerType::Woofer, SpeakerRouting::Left, { -0.70, 0.75, 0.30 });
    auto wfR = makeSpeaker ("door_r", "Front door woofer R", SpeakerType::Woofer, SpeakerRouting::Right, { 0.70, 0.75, 0.30 });
    wfL.yawDeg = -90; wfR.yawDeg = 90;   // aim across the cabin
    auto rdL = makeSpeaker ("deck_l", "Rear deck L", SpeakerType::FullRange, SpeakerRouting::Left, { -0.45, -1.20, 0.78 });
    auto rdR = makeSpeaker ("deck_r", "Rear deck R", SpeakerType::FullRange, SpeakerRouting::Right, { 0.45, -1.20, 0.78 });
    for (auto* s : { &rdL, &rdR })   // 6x9 coaxials on the parcel shelf
    {
        s->yawDeg = 0; s->pitchDeg = 45; s->radiusM = 0.07;
        s->coaxTweeterRadiusM = 0.012; s->coaxCrossoverHz = 3500;
    }
    auto sub = makeSpeaker ("sub", "Subwoofer (rear footwell)", SpeakerType::Subwoofer, SpeakerRouting::Sub, { 0.0, -0.30, 0.18 });
    aimSpeakerAt (sub, cabinCentre);
    m.speakers = { twL, twR, wfL, wfR, rdL, rdR, sub };

    m.listeners = { makeListener ("driver", "Driver", driver), makeListener ("passenger", "Passenger", passenger),
                    makeListener ("rear_l", "Rear-L", { -0.37, -0.78, 0.95 }), makeListener ("rear_r", "Rear-R", { 0.37, -0.78, 0.95 }) };
    m.settings.receiverRadiusM = 0.1;   // small cabin: keep the receiver sphere clear of the roof and seats
    return m;
}

// ---------------------------------------------------------------------------------------------
RoomModel compactMpv()
{
    RoomModel m;
    m.name = "Compact MPV (validation)";
    m.description = "Validation cabin after D'Andrea Fonseca et al. (2021): MPV with the trunk open to the cabin "
                    "(~3.7 m long), empty except a carpeted box at the back. Four factory 6\" door speakers placed "
                    "from Table II (az/el/radius re: driver's head). Compare simulated T20 with the measured curve.";

    const Profile p { { -2.25, 0.00 }, { -2.25, 0.75 }, { -2.20, 1.18 }, { 0.75, 1.20 },
                      { 1.30, 0.84 },  { 1.45, 0.75 },  { 1.45, 0.00 } };
    const std::vector<ExtrusionEdge> e {
        { "Tailgate trim", "plastic_hard" }, { "Tailgate glass", "glass_window" }, { "Headliner", "headliner_felt" },
        { "Windshield", "glass_laminated" }, { "Cowl", "plastic_hard" }, { "Firewall / footwell", "car_carpet" },
        { "Floor", "car_carpet" } };
    const std::vector<CapPart> left  { { { 0, 1, 5, 6 }, "Left doors", "door_panel" }, { { 1, 2, 3, 4, 5 }, "Left windows", "glass_window" } };
    const std::vector<CapPart> right { { { 0, 1, 5, 6 }, "Right doors", "door_panel" }, { { 1, 2, 3, 4, 5 }, "Right windows", "glass_window" } };
    m.scene.solids.push_back (makeExtrusionX ("Cabin", SolidRole::Shell, p, -0.76, 0.70, e, left, right));

    m.scene.solids.push_back (makeCarSeat ("Driver seat", -0.62, -0.12, -0.03, 0.60, 0.40, 1.08, "seat_fabric"));
    m.scene.solids.push_back (makeCarSeat ("Passenger seat", 0.06, 0.56, -0.03, 0.60, 0.40, 1.08, "seat_fabric"));
    {
        const Profile b { { -1.08, 0.10 }, { -0.45, 0.10 }, { -0.45, 0.40 }, { -0.88, 0.40 }, { -0.98, 0.95 }, { -1.08, 0.95 } };
        std::vector<ExtrusionEdge> be (b.size(), ExtrusionEdge { "Upholstery", "seat_fabric" });
        m.scene.solids.push_back (makeExtrusionX ("2nd-row bench", SolidRole::Obstacle, b, -0.72, 0.66, be, {}, {}));
    }
    m.scene.solids.push_back (carDashboard (-0.74, 0.68));
    m.scene.solids.push_back (makeBox ("Carpeted box", SolidRole::Obstacle, { -0.50, -2.15, 0.02 }, { 0.50, -1.55, 0.45 },
                              { "car_carpet", "car_carpet", "car_carpet", "car_carpet", "car_carpet", "car_carpet" }));

    const Vec3 head { -0.37, 0.20, 1.05 };
    struct Row { const char* id; const char* name; double az, el, r; SpeakerRouting routing; double aimYaw; };
    const Row rows[] = { { "fl", "FL door (6\")", 32.53, -47.47, 1.02, SpeakerRouting::Left, -90 },
                         { "fr", "FR door (6\")", 298.91, -32.01, 1.41, SpeakerRouting::Right, 90 },
                         { "rl", "RL door (6\")", 143.50, -50.30, 0.97, SpeakerRouting::Left, -90 },
                         { "rr", "RR door (6\")", 244.54, -32.82, 1.38, SpeakerRouting::Right, 90 } };
    for (auto& r : rows)
    {
        auto s = makeSpeaker (r.id, r.name, SpeakerType::FullRange, r.routing, relativeToHead (head, r.az, r.el, r.r));
        s.radiusM = 0.065;
        s.coaxTweeterRadiusM = 0.012;   // factory 6" coaxial (cone + small tweeter on the same axis)
        s.coaxCrossoverHz = 3500;
        s.yawDeg = r.aimYaw;
        m.speakers.push_back (s);
    }
    m.listeners = { makeListener ("driver", "Driver (measured)", head),
                    makeListener ("passenger", "Passenger", { 0.31, 0.20, 1.05 }),
                    makeListener ("row2_l", "2nd row L", { -0.37, -0.78, 1.02 }),
                    makeListener ("row2_r", "2nd row R", { 0.31, -0.78, 1.02 }) };

    ReferenceCurve ref;
    ref.metric = "T20";
    ref.label = "Measured T20 (octave means of 1/3-oct data)";
    ref.citation = "D'Andrea Fonseca W., Ramos de Mello F., Rocha Carvalho D., Mareze P. H., Silva O. M. (2021). "
                   "Measurement of car cabin binaural impulse responses and auralization via convolution. "
                   "I3DA 2021, IEEE. doi:10.1109/I3DA48870.2021.9610834 (Fig. 12; bands below 200 Hz not measured).";
    ref.frequencies = { 250, 500, 1000, 2000, 4000, 8000 };
    ref.values = { 0.135, 0.084, 0.072, 0.067, 0.063, 0.057 };
    m.references.push_back (ref);
    m.settings.receiverRadiusM = 0.1;
    return m;
}

// ---------------------------------------------------------------------------------------------
RoomModel labRoom()
{
    RoomModel m;
    m.name = "Lab Room (validation)";
    m.description = "95 m^3 hard rectangular room after Autio et al. (2021), case A: tiled walls, concrete floor and "
                    "slab ceiling with their calibrated absorption (Table 1) and on-off scattering (Table 3). "
                    "Dimensions are assumed (5.6 x 6.3 x 2.7 m); omni source.";
    m.scene.solids.push_back (makeBox ("Lab room", SolidRole::Shell, { 0, 0, 0 }, { 5.6, 6.3, 2.7 },
        { "concrete_floor_autio", "concrete_ceiling_autio", "tiled_wall_autio", "tiled_wall_autio", "tiled_wall_autio", "tiled_wall_autio" }));
    auto src = makeSpeaker ("omni", "Omni source", SpeakerType::FullRange, SpeakerRouting::Mono, { 1.6, 1.8, 1.5 });
    src.radiusM = 0.005;
    src.highPassHz = 0;
    m.speakers = { src };
    m.listeners = { makeListener ("r1", "Receiver 1", { 3.8, 4.1, 1.2 }), makeListener ("r2", "Receiver 2", { 4.4, 2.2, 1.2 }, 90) };
    m.settings.rayCount = 60000;   // Autio: ~60k rays keep a hard room within 1 JND
    return m;
}

// ---------------------------------------------------------------------------------------------
RoomModel livingRoom()
{
    RoomModel m;
    m.name = "Living Room";
    m.description = "5.0 x 6.0 x 2.6 m living room: drywall, gypsum-plaster ceiling, wood floor with a rug, glass "
                    "patio wall, fabric sofa. TV soundbar L/R and a corner subwoofer (boundary gain).";
    m.scene.solids.push_back (makeBox ("Room", SolidRole::Shell, { 0, 0, 0 }, { 5.0, 6.0, 2.6 },
        { "wood_floor", "gypsum_plaster_ps100", "drywall_studs", "drywall_studs", "glass_window", "drywall_studs" }));
    {
        const Profile p { { 0.75, 0.10 }, { 1.65, 0.10 }, { 1.65, 0.45 }, { 0.95, 0.45 }, { 0.95, 0.85 }, { 0.75, 0.85 } };
        std::vector<ExtrusionEdge> e (p.size(), ExtrusionEdge { "Upholstery", "seat_fabric" });
        m.scene.solids.push_back (makeExtrusionX ("Sofa", SolidRole::Obstacle, p, 1.3, 3.7, e, {}, {}));
    }
    m.scene.solids.push_back (makeBox ("Rug", SolidRole::Obstacle, { 1.2, 1.9, 0.005 }, { 3.8, 4.2, 0.02 },
        { "carpet_on_pad", "carpet_on_pad", "carpet_on_pad", "carpet_on_pad", "carpet_on_pad", "carpet_on_pad" }));
    m.scene.solids.push_back (makeBox ("Coffee table", SolidRole::Obstacle, { 2.0, 2.4, 0.35 }, { 3.0, 3.0, 0.42 },
        { "plywood_panel", "plywood_panel", "plywood_panel", "plywood_panel", "plywood_panel", "plywood_panel" }));

    const Vec3 sofa { 2.5, 1.35, 1.05 };
    auto L = makeSpeaker ("sb_l", "Soundbar L", SpeakerType::FullRange, SpeakerRouting::Left, { 2.1, 5.75, 0.70 });
    auto R = makeSpeaker ("sb_r", "Soundbar R", SpeakerType::FullRange, SpeakerRouting::Right, { 2.9, 5.75, 0.70 });
    for (auto* s : { &L, &R })   // 2.5" mid drivers + small dome tweeters (approximated as coaxial)
    {
        s->radiusM = 0.03; s->coaxTweeterRadiusM = 0.01; s->coaxCrossoverHz = 4000;
        s->highPassHz = 100; aimSpeakerAt (*s, sofa);
    }
    auto sub = makeSpeaker ("sub", "Subwoofer (corner)", SpeakerType::Subwoofer, SpeakerRouting::Sub, { 0.35, 5.65, 0.25 });
    sub.lowPassHz = 100;
    aimSpeakerAt (sub, sofa);
    m.speakers = { L, R, sub };
    m.listeners = { makeListener ("sofa_c", "Sofa centre", sofa), makeListener ("sofa_l", "Sofa left", { 1.7, 1.35, 1.05 }),
                    makeListener ("standing", "Standing (back)", { 4.0, 0.6, 1.65 }) };
    return m;
}

// ---------------------------------------------------------------------------------------------
RoomModel tiledBathroom()
{
    RoomModel m;
    m.name = "Tiled Bathroom";
    m.description = "Typical 2.5 x 2.0 x 2.4 m bathroom: tile to 1.2 m (to the ceiling around the tub), painted drywall "
                    "above and on the ceiling, enamel tub, vanity, toilet, wood door, towels and a bath mat. A phone "
                    "speaker lies face-up on the sink. Furnished rooms like this ring for about 1 s, not the 2-3 s of "
                    "an all-tile shell. The shower curtain is not modelled (no sound transmission yet).";
    m.scene.solids.push_back (stripedRoom ("Bathroom", 2.5, 2.0, 2.4, { 1.2 }, "ceramic_tile", "drywall_studs",
        { "Back wall",  { "ceramic_tile", "drywall_studs" } },
        { "Front wall", { "ceramic_tile", "drywall_studs" } },
        { "Shower wall", { "ceramic_tile", "ceramic_tile" } },
        { "Door wall",  { "ceramic_tile", "drywall_studs" } }));
    m.scene.solids.push_back (obstacleBox ("Bathtub", { 0.001, 0.001, 0.001 }, { 0.75, 1.65, 0.55 }, "ceramic_tile"));
    m.scene.solids.push_back (obstacleBox ("Vanity + sink", { 1.40, 1.50, 0.001 }, { 2.30, 1.999, 0.85 }, "plywood_panel"));
    m.scene.solids.push_back (obstacleBox ("Toilet", { 0.90, 1.35, 0.001 }, { 1.28, 1.999, 0.75 }, "ceramic_tile"));
    m.scene.solids.push_back (obstacleBox ("Door", { 2.455, 0.25, 0.001 }, { 2.499, 1.05, 2.03 }, "wood_door"));
    m.scene.solids.push_back (obstacleBox ("Towels", { 1.00, 0.001, 0.95 }, { 2.20, 0.06, 1.65 }, "towel_terry"));
    m.scene.solids.push_back (obstacleBox ("Bath mat", { 0.85, 0.45, 0.001 }, { 1.55, 1.05, 0.015 }, "carpet_heavy"));

    auto phone = makeSpeaker ("phone", "Phone speaker (sink)", SpeakerType::FullRange, SpeakerRouting::Mono, { 1.85, 1.72, 0.88 });
    phone.radiusM = 0.01;
    phone.highPassHz = 250;
    const Vec3 shower { 0.38, 0.85, 1.72 };
    aimSpeakerAt (phone, shower);
    phone.pitchDeg = 60;   // lying face-up on the sink
    m.speakers = { phone };
    m.listeners = { makeListener ("shower", "In the shower", shower, -90),
                    makeListener ("sink", "At the sink", { 1.85, 1.10, 1.60 }, 0),
                    makeListener ("door", "At the door", { 2.10, 0.65, 1.60 }, 90) };
    return m;
}

// ---------------------------------------------------------------------------------------------
/** Small deterministic random generator for preset layouts (same layout on every build). */
struct LayoutRng
{
    std::uint32_t state;
    double uniform() { state = state * 1664525u + 1013904223u; return (state >> 8) * (1.0 / 16777216.0); }
    double range (double lo, double hi) { return lo + (hi - lo) * uniform(); }
};

/** Ryder Hall 237 from the measured sketch (all plan dimensions in inches).
    Plan coordinates: x from the window wall to the right, y from the board (front) wall towards the
    back. World: X = x, Y = 240 in - y (seated students face +Y), Z up.
    occupied = 75 % of the 36 chairs taken: 26 seated students (box bodies) + the listener. */
RoomModel classroom (bool occupied)
{
    constexpr double in = 0.0254;
    constexpr double Dy = 240.0;                  // 20 ft side walls; the back wall is 30 ft (360 in)
    const double H = 108.0 * in;                  // drop ceiling
    auto P = [&] (double x, double y) { return std::pair<double, double> { x * in, (Dy - y) * in }; };
    auto at = [&] (double x, double y, double zIn) { return Vec3 { x * in, (Dy - y) * in, zIn * in }; };
    // box from a plan rectangle and heights, all in inches
    auto planBox = [&] (const std::string& name, double x0, double y0, double x1, double y1, double z0, double z1, const std::string& mat)
    {
        return obstacleBox (name, at (x0, y1, z0), at (x1, y0, z1), mat);
    };

    RoomModel m;
    m.name = occupied ? "Classroom (Ryder 237, 75% occupied)" : "Classroom (Ryder 237)";
    m.description = std::string (occupied ? "Ryder Hall 237 with 75% of the chairs taken (27 of 36: 26 seated students + you). "
                                          : "Ryder Hall 237, empty. ")
        + "Measured: 30 x 20 ft (9.14 x 6.10 m), 108 in (2.74 m) drop ceiling of mineral-fibre tiles, thin carpet glued to "
          "the slab, window band along the left wall (36 in sill to the ceiling, 9 in deep reveal), 20 x 10 in column in "
          "the back wall, 190 in chalkboard (3 in deep) with a 96 x 60 in pull-down screen in front, two 18 x 12 x 12 in "
          "JBL speakers above the screen corners aimed at the class, 12 tables (6 ft x 18 in) in 4 rows with 3 chairs "
          "each, upright piano, teacher table with a computer, a recessed back door and a flush side door. Assumed: "
          "painted block walls, board 48 in tall, 8 in door recess, speakers = 8 in two-way (vented, -3 dB at 65 Hz).";

    // ---- shell: front wall, right wall, back wall with the column, window wall
    const std::vector<std::pair<double, double>> plan {
        P (0, 0), P (360, 0), P (360, 240), P (190, 240), P (190, 230), P (170, 230), P (170, 240), P (0, 240) };
    const std::string wall = "concrete_painted";
    const std::vector<ExtrusionEdge> walls {
        { "Front wall (board)", wall }, { "Right wall", wall }, { "Back wall (right)", wall }, { "Column side", wall },
        { "Column face", wall }, { "Column side", wall }, { "Back wall (left)", wall }, { "Window wall", wall } };
    std::vector<WallNiche> niches;
    {
        WallNiche win;   // window band: 10 in from the front and back walls, 36 in sill up to the ceiling
        win.edge = 7; win.offset = 10.0 * in; win.width = 220.0 * in; win.bottomZ = 36.0 * in; win.depth = 9.0 * in;
        win.name = "Windows"; win.backMaterial = "glass_window"; win.sideMaterial = wall; win.sillMaterial = wall;
        niches.push_back (win);
        WallNiche back;  // back door (x 22-58 in) in an 8 in recess; edge 6 runs from x = 170 towards x = 0
        back.edge = 6; back.offset = (170.0 - 58.0) * in; back.width = 36.0 * in; back.topZ = 84.0 * in; back.depth = 8.0 * in;
        back.name = "Back door (recessed)"; back.backMaterial = "wood_door"; back.sideMaterial = wall; back.sillMaterial = wall;
        niches.push_back (back);
        WallNiche side;  // side door flush with the right wall, 4 in from the back corner
        side.edge = 1; side.offset = 200.0 * in; side.width = 36.0 * in; side.topZ = 84.0 * in; side.depth = 0.0;
        side.name = "Side door (flush)"; side.backMaterial = "wood_door";
        niches.push_back (side);
    }
    m.scene.solids.push_back (makeExtrusionZ ("Classroom", SolidRole::Shell, plan, 0.0, H, walls,
                                              { "Floor (thin carpet on slab)", "carpet_thin_glued" },
                                              { "Drop ceiling", "ceiling_tile_mineral" }, niches));

    // ---- front of the room
    m.scene.solids.push_back (planBox ("Chalkboard (47 + 96 + 47 in)", 85, 0.05, 275, 3.0, 34, 82, "chalkboard"));
    m.scene.solids.push_back (planBox ("Projection screen (pulled down)", 132, 4.0, 228, 4.75, 44, 104, "projection_screen"));
    m.scene.solids.push_back (planBox ("Teacher table", 296, 10, 356, 40, 29, 30, "laminate_tabletop"));
    m.scene.solids.push_back (planBox ("Teacher monitor", 315, 14, 337, 15.5, 34, 48, "plastic_hard"));
    m.scene.solids.push_back (planBox ("Teacher computer (tower)", 346, 16, 354, 34, 0.1, 17, "appliance_metal"));
    // upright piano against the right wall, keyboard towards the room: shallow upper case + keyboard shelf
    m.scene.solids.push_back (planBox ("Piano case", 345, 88, 358, 146, 0.1, 48, "piano_case"));
    m.scene.solids.push_back (planBox ("Piano keyboard", 336, 89, 344.9, 145, 25, 30, "piano_case"));

    // ---- 4 rows x 3 tables (72 x 18 in, 1 in wood top at 28 in), from 36 in off the window wall
    const double rowY[4] = { 64, 103, 142, 181 };   // front edge of each row
    const char* rowName[4] = { "Row 1 (front)", "Row 2", "Row 3", "Row 4 (back)" };
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 3; ++c)
        {
            const double x0 = 36.0 + c * 72.5;
            m.scene.solids.push_back (planBox (std::string (rowName[r]) + " table " + std::to_string (c + 1),
                                               x0, rowY[r], x0 + 72.0, rowY[r] + 18.0, 28, 29, "laminate_tabletop"));
        }

    // ---- 36 chairs, 3 per table, scattered a little (position and angle); the listener seats stay straight
    struct Seat { double x, y, yaw; bool listener; };
    std::vector<Seat> seats;
    LayoutRng rng { 237u };
    auto isListenerSeat = [] (int r, int c, int k)
    {
        return (r == 0 && c == 1 && k == 1) || (r == 1 && c == 0 && k == 0) || (r == 3 && c == 1 && k == 1) || (r == 3 && c == 2 && k == 2);
    };
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 3; ++c)
            for (int k = 0; k < 3; ++k)
            {
                const double x = 36.0 + c * 72.5 + 12.0 + 24.0 * k, y = rowY[r] + 29.0;   // seat centre
                const double dx = rng.range (-3, 3), dy = rng.range (-3, 6), yaw = rng.range (-15, 15);
                if (isListenerSeat (r, c, k)) seats.push_back ({ x, y, 0.0, true });
                else seats.push_back ({ x + dx, y + dy, yaw, false });
            }
    // which chairs are taken: 26 of the 32 non-listener chairs (+ the listener = 27 of 36 = 75 %)
    std::vector<int> candidates;
    for (int i = 0; i < (int) seats.size(); ++i) if (! seats[(size_t) i].listener) candidates.push_back (i);
    for (int i = (int) candidates.size() - 1; i > 0; --i)
        std::swap (candidates[(size_t) i], candidates[(size_t) std::min (i, (int) (rng.uniform() * (i + 1)))]);
    std::vector<bool> taken (seats.size(), false);
    if (occupied)
        for (int i = 0; i < 26; ++i) taken[(size_t) candidates[(size_t) i]] = true;

    for (size_t i = 0; i < seats.size(); ++i)
    {
        const auto& st = seats[i];
        const std::string nm = "Chair " + std::to_string (i + 1);
        const Vec3 pivot = at (st.x, st.y, 0);
        std::vector<Solid> parts;
        // 16 x 16 in perforated plastic back (the 18 x 18 in mesh seat is acoustically open: omitted)
        parts.push_back (planBox (nm + " back", st.x - 8, st.y + 9, st.x + 8, st.y + 10, 20, 36, "plastic_chair"));
        if (taken[i])
        {
            const std::string p = "Student " + std::to_string (i + 1), body = "person_seated";
            parts.push_back (planBox (p + " thighs", st.x - 7, st.y - 12, st.x + 7, st.y + 6, 18.3, 24, body));
            parts.push_back (planBox (p + " shins", st.x - 6, st.y - 13, st.x + 6, st.y - 9, 0.3, 18.2, body));
            parts.push_back (planBox (p + " torso", st.x - 7.5, st.y - 3, st.x + 7.5, st.y + 6, 24.3, 41, body));
            parts.push_back (planBox (p + " head", st.x - 3.5, st.y - 2, st.x + 3.5, st.y + 5, 41.5, 50.5, body));
        }
        for (auto& sol : parts)
        {
            if (st.yaw != 0) rotateSolidZ (sol, pivot, st.yaw);
            m.scene.solids.push_back (sol);
        }
    }

    // ---- two JBL speakers at the top corners of the screen, 18 in wide (landscape), aimed at the class
    const Vec3 classCentre = at (144, 150, 46);
    auto L = makeSpeaker ("spk_l", "JBL L (above board)", SpeakerType::FullRange, SpeakerRouting::Left, at (113, 14, 99));
    auto R = makeSpeaker ("spk_r", "JBL R (above board)", SpeakerType::FullRange, SpeakerRouting::Right, at (247, 14, 99));
    for (auto* s : { &L, &R })
    {
        s->radiusM = 0.085;               // 8 in woofer (assumed for an 18 x 12 x 12 in two-way box)
        s->coaxTweeterRadiusM = 0.0127;   // 1 in dome beside it (treated as on the same axis)
        s->coaxCrossoverHz = 2000;
        s->highPassHz = 65;
        s->highPassShape = HighPassShape::Vented;
        aimSpeakerAt (*s, classCentre);
    }
    m.speakers = { L, R };

    auto ear = [&] (const Seat& st) { return at (st.x, st.y + 1.5, 46); };   // seated ear height 46 in (1.17 m)
    auto seatOf = [&] (int r, int c, int k) { return seats[(size_t) (r * 9 + c * 3 + k)]; };
    m.listeners = { makeListener ("front_c", "Front row, centre", ear (seatOf (0, 1, 1))),
                    makeListener ("mid_win", "Middle row, window side", ear (seatOf (1, 0, 0))),
                    makeListener ("back_c", "Back row, centre", ear (seatOf (3, 1, 1))),
                    makeListener ("back_door", "Back row, door side", ear (seatOf (3, 2, 2))),
                    makeListener ("teacher", "Instructor at the board", at (180, 36, 65), 180) };
    return m;
}

// ---------------------------------------------------------------------------------------------
/** Furnished bedroom from the user's hand-drawn floor plan (room_pic.png, all measurements in inches).
    Plan coordinates: x from the bed wall to the right, y from the desk wall DOWN the drawing.
    World: X = x, Y = 261 in - y (so the listener at the desk faces +Y), Z up. */
RoomModel bedroom()
{
    constexpr double in = 0.0254;
    constexpr double Yspan = 261.0;   // desk wall (y = 0) to the far corner of the entry (y = 261)
    const double H = 80.0 * in;       // 80 in ceiling (as measured)
    auto P = [&] (double x, double y) { return std::pair<double, double> { x * in, (Yspan - y) * in }; };
    auto at = [&] (double x, double y, double zM) { return Vec3 { x * in, (Yspan - y) * in, zM }; };
    // box from plan rectangle (inches) and heights (metres)
    auto planBox = [&] (const std::string& name, double x0, double y0, double x1, double y1, double z0, double z1,
                        const std::array<std::string, 6>& mats)
    {
        return makeBox (name, SolidRole::Obstacle, at (x0, y1, z0), at (x1, y0, z1), mats);
    };
    auto all = [] (const std::string& id) { return std::array<std::string, 6> { id, id, id, id, id, id }; };
    auto yawToward = [] (const Vec3& from, const Vec3& to) { double az, el; azElFromDir (to - from, az, el); return az; };

    RoomModel m;
    m.name = "Bedroom (desk setup)";
    m.description = "Basement bedroom from a hand-drawn plan: 154 x 240 in (3.9 x 6.1 m), 80 in (2.03 m) ceiling, laundry/"
                    "closet alcove and an entry by the (closed) bathroom. Two window wells (26 x 22 in, 20 in deep) at the "
                    "top of the desk wall: blackout curtain on the left, AC unit + blocking panel on the right. Drywall, "
                    "floating laminate/vinyl-plank floor, rug, full bed (10 in mattress, comforter, weighted blanket, "
                    "pillows, bags of linens underneath), clothes rack and closet, washer/dryer, mini fridge. Mackie CR3 "
                    "speakers (2017) flat on a 30 in desk with two monitors between them.";

    // ---- shell: floor plan traced clockwise in the drawing, doors are their own (full-height) wall segments
    const std::vector<std::pair<double, double>> plan {
        P (0, 0),       // A  bed wall / desk wall corner
        P (154, 0),     // B  desk wall
        P (154, 60),    // C  right wall
        P (150, 60),    // D  4 in step in
        P (150, 120),   // E
        P (154, 120),   // F  4 in step back out
        P (154, 190),   // G  closet end wall
        P (64, 190),    // H  bathroom wall behind the closet / washer alcove
        P (64, 220),    //    bathroom wall (entry side)
        P (64, 250),    //    bathroom door (closed)
        P (64, 261),    // I
        P (50, 256.4),  //    entry wall (slanted)
        P (18, 245.9),  //    door to the outside hallway
        P (0, 240),     // J
        P (0, 208),     //    door to the hallway
    };
    const std::string dw = "drywall_studs", door = "wood_door";
    const std::vector<ExtrusionEdge> walls {
        { "Desk wall", dw }, { "Right wall (desk end)", dw }, { "Right wall jog", dw }, { "Right wall (fridge)", dw },
        { "Right wall jog 2", dw }, { "Closet end wall", dw }, { "Bathroom wall (closet back)", dw },
        { "Bathroom wall (entry)", dw }, { "Bathroom door", door }, { "Bathroom wall (corner)", dw },
        { "Entry wall", dw }, { "Door to outside hallway", door }, { "Entry wall (left)", dw },
        { "Door to hallway", door }, { "Bed wall", dw } };
    // basement window wells in the desk wall (edge 0): 26 in wide, 22 in down from the ceiling, 20 in deep
    const double wellBottom = H - 22.0 * in;
    const std::vector<WallNiche> wells {
        { 0, 26.0 * in, 26.0 * in, wellBottom, 20.0 * in, "Left window well (blackout curtain)", "window_blackout_curtain", dw, dw },
        { 0, 102.0 * in, 26.0 * in, wellBottom, 20.0 * in, "Right window well (blocked, AC unit)", "plywood_panel", dw, dw } };
    m.scene.solids.push_back (makeExtrusionZ ("Bedroom", SolidRole::Shell, plan, 0.0, H, walls,
                                              { "Floor", "laminate_floor" }, { "Ceiling", dw }, wells));
    // window AC unit sitting on the right well's sill, its back against the blocking panel (plan y < 0 = inside the well)
    m.scene.solids.push_back (planBox ("Window AC unit", 105.5, -19.5, 124.5, -4.0, wellBottom + 0.002, wellBottom + 14.0 * in,
                                       all ("appliance_metal")));

    // ---- furniture (plan rectangles in inches, heights in metres; small gaps keep faces off the walls)
    const std::string wood = "laminate_tabletop";
    m.scene.solids.push_back (planBox ("Mini dresser", 9, 0.5, 33, 16, 0.001, 0.76, all (wood)));
    m.scene.solids.push_back (planBox ("Clothing hamper", 45, 0.5, 69, 14, 0.001, 0.66, all ("clothes_hanging")));
    m.scene.solids.push_back (planBox ("Desk top", 84, 2, 147, 32, 30.0 * in - 0.025, 30.0 * in, all (wood)));
    m.scene.solids.push_back (planBox ("Metal trash bin", 143, 36, 152, 45, 0.001, 0.36, all ("appliance_metal")));
    m.scene.solids.push_back (planBox ("Mini fridge", 128, 61, 149.5, 80, 0.001, 0.84, all ("appliance_metal")));
    // two monitors in a shallow V (17 deg each, from the desk inset), 21 x 12.5 in screens
    for (int side = 0; side < 2; ++side)
    {
        const double cx = side == 0 ? 104.6 : 124.4, cy = 8.3;
        Solid mon = planBox (side == 0 ? "Monitor L" : "Monitor R", cx - 10.5, cy - 0.75, cx + 10.5, cy + 0.75,
                             30.0 * in + 0.10, 30.0 * in + 0.10 + 12.5 * in, all ("plastic_hard"));
        rotateSolidZ (mon, at (cx, cy, 0), side == 0 ? 17.0 : -17.0);
        m.scene.solids.push_back (mon);
    }
    // office chair (the listener sits on it): fabric seat + back, below/behind the head
    m.scene.solids.push_back (planBox ("Desk chair seat", 106, 41, 126, 60, 0.44, 0.52, all ("seat_fabric")));
    m.scene.solids.push_back (planBox ("Desk chair back", 107, 59, 125, 62, 0.58, 1.00, all ("seat_fabric")));
    // full-size bed (head against the bed wall): 9 in frame with IKEA bags of linens underneath, 10 in mattress,
    // sheets + comforter + weighted blanket (~2 in), pillows at the head
    const std::string bags = "clothes_hanging", bedTop = "bed_mattress";
    m.scene.solids.push_back (planBox ("Bed frame + bags of linens underneath", 0.5, 40, 80.5, 94, 0.001, 9.0 * in,
                                       { wood, wood, bags, bags, bags, bags }));
    m.scene.solids.push_back (planBox ("Mattress + bedding", 0.5, 40, 80.5, 94, 9.0 * in + 0.002, 21.0 * in, all (bedTop)));
    m.scene.solids.push_back (planBox ("Pillows", 1.0, 42, 21.0, 92, 21.0 * in + 0.002, 21.0 * in + 0.12, all (bedTop)));
    m.scene.solids.push_back (planBox ("Rug", 6, 94.5, 94, 126, 0.001, 0.012, all ("carpet_heavy")));
    m.scene.solids.push_back (planBox ("Clothing rack", 0.5, 141, 18, 195, 0.30, 1.55, all ("clothes_hanging")));
    // laundry / closet alcove (open to the room, no curtain)
    m.scene.solids.push_back (planBox ("Washer / dryer stack", 68, 161, 95, 189.5, 0.001, 1.93, all ("appliance_metal")));
    m.scene.solids.push_back (planBox ("Clothes in closet", 98, 170, 140, 189.5, 0.60, 1.70, all ("clothes_hanging")));
    m.scene.solids.push_back (planBox ("IKEA bag stack", 140.5, 162, 153.5, 189.5, 0.001, 1.20, all ("clothes_hanging")));

    // ---- Mackie CR3 (2017) desktop monitors, flat on the desk, toed in at the listener (inset drawing).
    // Published: 3 in woofer, 0.75 in silk-dome tweeter, 80 Hz - 20 kHz, cabinet ~8.6 x 5.5 x 6.5 in (H x W x D).
    // Assumed: crossover ~3 kHz, acoustic centre ~5 in above the desk (between woofer and tweeter).
    const Vec3 ear = at (116, 44, 1.17);    // seated ear height
    const double deskTop = 30.0 * in;
    auto L = makeSpeaker ("spk_l", "Mackie CR3 L", SpeakerType::FullRange, SpeakerRouting::Left, at (91, 11, deskTop + 0.13));
    auto R = makeSpeaker ("spk_r", "Mackie CR3 R", SpeakerType::FullRange, SpeakerRouting::Right, at (139, 11, deskTop + 0.13));
    for (auto* s : { &L, &R })
    {
        s->radiusM = 0.032;              // 3 in woofer (effective cone radius)
        s->coaxTweeterRadiusM = 0.0095;  // 0.75 in dome
        s->coaxCrossoverHz = 3000;
        s->highPassHz = 80;              // rated low-frequency limit, taken as the -3 dB point
        s->highPassShape = HighPassShape::Vented;   // ported box (assumed): 24 dB/oct below 80 Hz
        aimSpeakerAt (*s, ear);
        s->pitchDeg = 0;                 // sitting flat on the desk: tweeter axis horizontal, below ear height
        // The cabinet is NOT modelled as an obstacle: its baffle is already part of the speaker's
        // directivity (flat on axis, omnidirectional at low frequencies). As geometry it would add a
        // 0.06 ms "echo" of the direct sound (+4 dB mid boost) and shadow the wall behind the speaker.
    }
    m.speakers = { L, R };

    const Vec3 deskCentre = at (115, 11, 0.95);
    auto facing = [&] (const Vec3& p) { return yawToward (p, deskCentre); };
    const Vec3 bed = at (70, 72, 1.24), centre = at (100, 125, 1.60), washer = at (60, 150, 1.60), entry = at (30, 225, 1.60);
    m.listeners = { makeListener ("desk", "Desk chair (mix position)", ear, 0),
                    makeListener ("bed", "Sitting on the bed", bed, facing (bed)),
                    makeListener ("centre", "Standing, room centre", centre, facing (centre)),
                    makeListener ("closet", "Standing by the closet", washer, facing (washer)),
                    makeListener ("entry", "Entry, by the doors", entry, facing (entry)) };
    m.settings.receiverRadiusM = 0.12;   // small furnished room: keep the receiver sphere clear of the desk and chair
    return m;
}
} // namespace

std::vector<std::string> factoryPresetNames()
{
    return { "Recording Studio", "Small Car", "Compact MPV (validation)", "Living Room", "Tiled Bathroom", "Lab Room (validation)",
             "Classroom (Ryder 237)", "Classroom (Ryder 237, 75% occupied)", "Foam-Treated Room (no bass traps)",
             "Bedroom (desk setup)" };
}

RoomModel makeFactoryPreset (const std::string& name)
{
    RoomModel m;
    if (name == "Recording Studio") m = recordingStudio();
    else if (name == "Small Car") m = smallCar();
    else if (name == "Compact MPV (validation)") m = compactMpv();
    else if (name == "Living Room") m = livingRoom();
    else if (name == "Tiled Bathroom") m = tiledBathroom();
    else if (name == "Lab Room (validation)") m = labRoom();
    else if (name == "Classroom (Ryder 237)") m = classroom (false);
    else if (name == "Classroom (Ryder 237, 75% occupied)") m = classroom (true);
    else if (name == "Bedroom (desk setup)") m = bedroom();
    else if (name == "Foam-Treated Room (no bass traps)") m = foamRoom();
    else return m;
    syncMaterialsFromLibrary (m);
    return m;
}

std::vector<RoomModel> makeAllFactoryPresets()
{
    std::vector<RoomModel> all;
    for (auto& n : factoryPresetNames()) all.push_back (makeFactoryPreset (n));
    return all;
}
} // namespace rc
