#include "roomcore/Material.h"
#include "roomcore/MaterialModels.h"

#include <array>

namespace rc
{
const char* toString (Incidence i)
{
    return i == Incidence::Normal ? "normal incidence" : "random incidence";
}

const char* toString (MeasurementMethod m)
{
    switch (m)
    {
        case MeasurementMethod::Handbook:      return "handbook";
        case MeasurementMethod::ImpedanceTube: return "impedance tube (ISO 10534-2)";
        case MeasurementMethod::InSitu:        return "in-situ calibrated";
        case MeasurementMethod::Model:         return "physical model";
        case MeasurementMethod::Estimate:      return "estimate";
        case MeasurementMethod::Custom:        return "custom";
    }
    return "?";
}

BandArray scatteringHardSmooth() { return { 0.05, 0.05, 0.05, 0.05, 0.13, 0.10, 0.25, 0.25 }; }
BandArray scatteringFurniture()  { return { 0.10, 0.10, 0.20, 0.30, 0.40, 0.50, 0.60, 0.60 }; }
BandArray scatteringFlat (double s) { return bandsFill (s); }

namespace
{
const char* kMerli  = "Merli F., Bouzit S., Taha Y., Buratti C. (2023). Thermal and Acoustic Performance of Gypsum "
                      "Plasters Mixed with Different Additives. Applied Sciences 13(18):10480.";
const char* kMerliDoi = "10.3390/app131810480";

const char* kAutio  = "Autio H., Vardaxis N.-G., Bard Hagberg D. (2021). The Influence of Different Scattering "
                      "Algorithms on Room Acoustic Simulations in Rectangular Rooms. Buildings 11(9):414.";
const char* kAutioDoi = "10.3390/buildings11090414";

const char* kSmard  = "Smardzewski J., Kamisinski T., Dziurka D., Mirski R., Majewski A., Flach A., Pilch A. (2015). "
                      "Sound absorption of wood-based materials. Holzforschung 69(4):431-439.";
const char* kSmardDoi = "10.1515/hf-2014-0114";

const char* kHandbook = "Typical published table value (e.g. Everest & Pohlmann, Master Handbook of Acoustics; "
                        "Vorlaender, Auralization, App. A). VERIFY against the original table before citing.";
const char* kEstimate = "Engineering estimate - no published source. Replace with measured data if available.";

/** Build a material from 6 octave values (125..4k Hz). 63 Hz and 8 kHz are extrapolated by
    holding the nearest measured band and flagged as not measured. */
Material make6 (const char* id, const char* name, const char* category,
                std::array<double, 6> a125to4k, BandArray scattering,
                Incidence inc, MeasurementMethod method, double thicknessMm, double density,
                const char* source, const char* doi, const char* notes, std::uint32_t colour)
{
    Material m;
    m.id = id; m.name = name; m.category = category;
    m.absorption[0] = a125to4k[0];
    for (int i = 0; i < 6; ++i) m.absorption[(size_t) i + 1] = a125to4k[(size_t) i];
    m.absorption[7] = a125to4k[5];
    m.measured = { false, true, true, true, true, true, true, false };
    m.scattering = scattering;
    m.incidence = inc; m.method = method;
    m.thicknessMm = thicknessMm; m.densityKgM3 = density;
    m.source = source; m.doi = doi; m.notes = notes; m.colour = colour;
    return m;
}

std::vector<Material> buildLibrary()
{
    using I = Incidence; using M = MeasurementMethod;
    const auto hard = scatteringHardSmooth();
    const auto furn = scatteringFurniture();
    std::vector<Material> v;

    // ---- Research data: Merli et al. 2023 (gypsum plaster, ISO 10534-2 normal incidence) -----------
    const char* merliNote = "Octave means of the Fig. 2 absorption curves (100 Hz-5 kHz). 125 Hz band is unreliable "
                            "(tube noise below ~300 Hz); 4 kHz band truncated at 5 kHz. 'PS' = Safi gypsum plaster.";
    v.push_back (make6 ("gypsum_plaster_ps100", "Gypsum plaster (PS100)", "Plaster",
                        { 0.03, 0.04, 0.05, 0.05, 0.06, 0.09 }, hard, I::Normal, M::ImpedanceTube, 50, 920,
                        kMerli, kMerliDoi, merliNote, 0xffd9d2c5));
    v.push_back (make6 ("gypsum_plaster_sand", "Gypsum plaster + 20% sand", "Plaster",
                        { 0.08, 0.08, 0.15, 0.22, 0.15, 0.22 }, hard, I::Normal, M::ImpedanceTube, 46, 1189,
                        kMerli, kMerliDoi, "Mineral filler: absorption peak ~0.26 near 900 Hz. Octave means of Fig. 2.", 0xffcabf9f));
    v.push_back (make6 ("gypsum_plaster_cement", "Gypsum plaster + 20% cement", "Plaster",
                        { 0.07, 0.05, 0.10, 0.23, 0.13, 0.18 }, hard, I::Normal, M::ImpedanceTube, 43, 1278,
                        kMerli, kMerliDoi, "Mineral filler: absorption peak ~0.27 near 1050 Hz. Octave means of Fig. 2.", 0xffa9a9a9));
    v.push_back (make6 ("gypsum_plaster_palm", "Gypsum plaster + 20% palm fibre", "Plaster",
                        { 0.04, 0.06, 0.08, 0.12, 0.22, 0.34 }, hard, I::Normal, M::ImpedanceTube, 51, 999,
                        kMerli, kMerliDoi, "Bio-based filler: rising HF absorption (0.50 at 5 kHz). Octave means of Fig. 2.", 0xffc9b48a));

    // ---- Research data: Autio et al. 2021 (random incidence, calibrated in a 95 m^3 lab room) --------
    const char* autioNote = "125-500 Hz fitted with Meissner's modal method, 1-4 kHz tuned in ray tracer; authors note "
                            "LF values include transmission through walls. Scattering: on-off algorithm, Table 3.";
    v.push_back (make6 ("tiled_wall_autio", "Tiled wall (calibrated)", "Masonry",
                        { 0.0734, 0.056, 0.0453, 0.04, 0.045, 0.045 }, hard, I::Random, M::InSitu, 0, 0,
                        kAutio, kAutioDoi, autioNote, 0xffe0eef2));
    v.push_back (make6 ("concrete_floor_autio", "Concrete floor (calibrated)", "Masonry",
                        { 0.0596, 0.0453, 0.0453, 0.045, 0.045, 0.045 }, hard, I::Random, M::InSitu, 0, 0,
                        kAutio, kAutioDoi, autioNote, 0xff8d9093));
    v.push_back (make6 ("concrete_ceiling_autio", "Concrete slab ceiling (calibrated)", "Masonry",
                        { 0.0665, 0.0631, 0.0453, 0.04, 0.04, 0.04 }, hard, I::Random, M::InSitu, 0, 0,
                        kAutio, kAutioDoi, autioNote, 0xff9ea2a6));
    v.push_back (make6 ("porous_absorber_autio", "Porous ceiling absorber", "Porous",
                        { 0.25, 0.80, 0.95, 0.95, 0.95, 0.95 }, scatteringFlat (0.1), I::Random, M::Handbook, 0, 0,
                        kAutio, kAutioDoi, "Manufacturer data as reported in Autio et al. (2021) Table 1; scattering 0.1.", 0xff3f5f7a));

    // ---- Research data: Smardzewski et al. 2015 (wood-based panels, ISO 10534-2 normal incidence) ----
    v.push_back (make6 ("wood_tube_particleboard", "Tube particle board (T17)", "Wood",
                        { 0.06, 0.24, 0.56, 0.64, 0.50, 0.36 }, hard, I::Normal, M::ImpedanceTube, 28.0, 220,
                        kSmard, kSmardDoi, "Values stated in the text (p.436). Porosity 0.85, flow resistivity 18 kNs/m^4 (Table 2).", 0xffb08b5b));
    v.push_back (make6 ("wood_dendrolight", "DendroLight pine core (T14)", "Wood",
                        { 0.04, 0.03, 0.05, 0.28, 0.56, 0.64 }, hard, I::Normal, M::ImpedanceTube, 22.3, 270,
                        kSmard, kSmardDoi, "125 Hz-2 kHz read from Fig. 4a (approx.); 4 kHz = 0.64 stated in text.", 0xffc9a36b));
    v.push_back (make6 ("wood_particleboard", "Particle board (T10)", "Wood",
                        { 0.04, 0.06, 0.06, 0.09, 0.14, 0.14 }, hard, I::Normal, M::ImpedanceTube, 16.0, 481,
                        kSmard, kSmardDoi, "125-500 Hz stated in text; 1-4 kHz = midpoint of the T09-T13 range in Fig. 4a (approx.).", 0xffa88a62));
    v.push_back (make6 ("wood_mdf_osb", "MDF / OSB / plywood (T09-T13)", "Wood",
                        { 0.03, 0.04, 0.04, 0.09, 0.14, 0.14 }, hard, I::Normal, M::ImpedanceTube, 18.0, 558,
                        kSmard, kSmardDoi, "Midpoints of the group ranges read from Fig. 4a (approx.); individual curves not separable.", 0xff9b7b55));

    // ---- Handbook values (random incidence) - fill gaps, flagged for verification ---------------------
    v.push_back (make6 ("glass_window", "Window glass", "Glass", { 0.35, 0.25, 0.18, 0.12, 0.07, 0.04 }, hard,
                        I::Random, M::Handbook, 4, 2500, kHandbook, "", "Large-pane glass: LF absorption from panel resonance.", 0xff7fd6ff));
    v.push_back (make6 ("glass_laminated", "Laminated glass (windshield)", "Glass", { 0.18, 0.06, 0.04, 0.03, 0.02, 0.02 }, hard,
                        I::Random, M::Handbook, 6, 2500, kHandbook, "", "Heavy plate glass values used as a proxy.", 0xff5fb8e6));
    v.push_back (make6 ("concrete_painted", "Concrete block, painted", "Masonry", { 0.10, 0.05, 0.06, 0.07, 0.09, 0.08 }, hard,
                        I::Random, M::Handbook, 0, 0, kHandbook, "", "", 0xffb5b8ba));
    v.push_back (make6 ("brick_unglazed", "Brick, unglazed", "Masonry", { 0.03, 0.03, 0.03, 0.04, 0.05, 0.07 }, hard,
                        I::Random, M::Handbook, 0, 0, kHandbook, "", "", 0xffa5573f));
    v.push_back (make6 ("brick_painted", "Brick, painted", "Masonry", { 0.01, 0.01, 0.02, 0.02, 0.02, 0.03 }, hard,
                        I::Random, M::Handbook, 0, 0, kHandbook, "", "", 0xffc77d63));
    v.push_back (make6 ("drywall_studs", "Drywall 12.5 mm on studs", "Plaster", { 0.29, 0.10, 0.05, 0.04, 0.07, 0.09 }, hard,
                        I::Random, M::Handbook, 12.5, 0, kHandbook, "", "LF absorption from panel (membrane) resonance.", 0xffeeeeee));
    v.push_back (make6 ("plywood_panel", "Plywood panel 10 mm", "Wood", { 0.28, 0.22, 0.17, 0.09, 0.10, 0.11 }, hard,
                        I::Random, M::Handbook, 10, 0, kHandbook, "", "Panel over air gap: LF resonance absorption.", 0xffc49a6c));
    v.push_back (make6 ("wood_floor", "Wood floor on joists", "Wood", { 0.15, 0.11, 0.10, 0.07, 0.06, 0.07 }, hard,
                        I::Random, M::Handbook, 0, 0, kHandbook, "", "", 0xff8b5a2b));
    v.push_back (make6 ("carpet_heavy", "Heavy carpet on concrete", "Fabric", { 0.02, 0.06, 0.14, 0.37, 0.60, 0.65 }, scatteringFlat (0.1),
                        I::Random, M::Handbook, 0, 0, kHandbook, "", "", 0xff5b4a6e));
    v.push_back (make6 ("carpet_on_pad", "Carpet on foam underlay", "Fabric", { 0.08, 0.24, 0.57, 0.69, 0.71, 0.73 }, scatteringFlat (0.1),
                        I::Random, M::Handbook, 0, 0, kHandbook, "", "", 0xff6e5a84));
    v.push_back (make6 ("curtain_heavy", "Heavy curtain, draped", "Fabric", { 0.14, 0.35, 0.55, 0.72, 0.70, 0.65 }, furn,
                        I::Random, M::Handbook, 0, 0, kHandbook, "", "Draped to half area.", 0xff7a2e3b));
    v.push_back (make6 ("foam_50mm", "Acoustic foam 50 mm", "Porous", { 0.10, 0.28, 0.68, 0.93, 0.95, 0.95 }, scatteringFlat (0.1),
                        I::Random, M::Handbook, 50, 30, kHandbook, "", "Open-cell PU foam, typical manufacturer data.", 0xff2f3b4a));
    v.push_back (make6 ("foam_100mm", "Acoustic foam 100 mm", "Porous", { 0.25, 0.62, 0.95, 0.98, 0.97, 0.95 }, scatteringFlat (0.1),
                        I::Random, M::Handbook, 100, 30, kHandbook, "", "Open-cell PU foam, typical manufacturer data.", 0xff26303c));
    v.push_back (make6 ("mineral_wool_50mm", "Mineral wool panel 50 mm", "Porous", { 0.18, 0.80, 0.99, 0.99, 0.99, 0.98 }, scatteringFlat (0.1),
                        I::Random, M::Handbook, 50, 48, kHandbook, "", "Sabine coefficients > 1 clipped to 0.99.", 0xffd6c27a));
    v.push_back (make6 ("ceramic_tile", "Ceramic tile, glazed", "Masonry", { 0.01, 0.01, 0.01, 0.02, 0.02, 0.02 }, hard,
                        I::Random, M::Handbook, 0, 0, kHandbook, "", "", 0xfff4f7f8));
    v.push_back (make6 ("marble", "Marble / polished stone", "Masonry", { 0.01, 0.01, 0.01, 0.01, 0.02, 0.02 }, hard,
                        I::Random, M::Handbook, 0, 0, kHandbook, "", "", 0xffe8e4dc));
    v.push_back (make6 ("seat_fabric", "Upholstered seat, fabric", "Fabric", { 0.19, 0.37, 0.56, 0.67, 0.61, 0.59 }, furn,
                        I::Random, M::Handbook, 0, 0, kHandbook, "", "Auditorium 'unoccupied upholstered seat' values used per m^2 of seat surface.", 0xff4a4f5a));

    // classroom / bathroom surfaces
    v.push_back (make6 ("ceiling_tile_mineral", "Drop ceiling, mineral-fibre tile", "Porous", { 0.30, 0.32, 0.52, 0.72, 0.78, 0.75 }, scatteringFlat (0.15),
                        I::Random, M::Handbook, 16, 300, kHandbook, "",
                        "15-16 mm lay-in tile on a suspended grid with a plenum (E-400 type mounting), NRC ~0.55-0.60.", 0xffd9dcd6));
    v.push_back (make6 ("vinyl_tile_floor", "Vinyl tile on concrete", "Polymer", { 0.02, 0.03, 0.03, 0.03, 0.03, 0.02 }, hard,
                        I::Random, M::Handbook, 3, 0, kHandbook, "", "VCT / linoleum glued to a slab.", 0xff8f8a80));
    v.push_back (make6 ("wood_door", "Solid wood door", "Wood", { 0.14, 0.10, 0.06, 0.08, 0.10, 0.10 }, hard,
                        I::Random, M::Handbook, 40, 0, kHandbook, "", "", 0xff9a6b3f));
    v.push_back (make6 ("towel_terry", "Towels, terry cloth (hanging)", "Fabric", { 0.04, 0.10, 0.30, 0.55, 0.70, 0.75 }, furn,
                        I::Random, M::Estimate, 6, 0, kEstimate, "", "Light draped fabric values per m^2 of towel surface (both sides modelled).", 0xffe9e0c9));

    // ---- Estimates (classroom furniture) ------------------------------------------------------------
    v.push_back (make6 ("chalkboard", "Chalkboard on sliding frame", "Masonry", { 0.10, 0.07, 0.05, 0.04, 0.04, 0.04 }, hard,
                        I::Random, M::Estimate, 20, 0, kEstimate, "", "Hard board on a frame: small LF panel absorption.", 0xff2f5240));
    v.push_back (make6 ("laminate_tabletop", "Table top, laminated wood", "Wood", { 0.10, 0.08, 0.06, 0.05, 0.05, 0.05 }, furn,
                        I::Random, M::Estimate, 28, 650, kEstimate, "", "Free-standing small objects: furniture scattering (edge diffraction).", 0xffb88a58));
    v.push_back (make6 ("plastic_chair", "Plastic chair shell (polypropylene)", "Polymer", { 0.03, 0.04, 0.04, 0.05, 0.05, 0.05 }, furn,
                        I::Random, M::Estimate, 4, 900, kEstimate, "", "", 0xff3d4f6e));
    v.push_back (make6 ("carpet_thin_glued", "Thin commercial carpet, glued to concrete", "Fabric", { 0.02, 0.04, 0.08, 0.20, 0.35, 0.40 }, scatteringFlat (0.1),
                        I::Random, M::Handbook, 6, 0, kHandbook, "",
                        "Low-pile loop carpet glued straight to the slab (no pad): hard underneath, absorbs only at high "
                        "frequencies.", 0xff5b6470));
    v.push_back (make6 ("projection_screen", "Pull-down projection screen (matte vinyl)", "Polymer", { 0.10, 0.10, 0.08, 0.06, 0.05, 0.05 }, hard,
                        I::Random, M::Estimate, 1, 0, kEstimate, "",
                        "Thin vinyl sheet a few cm in front of the wall: nearly transparent below ~500 Hz, so at low "
                        "frequencies it stands in for the board behind it (transmission is not modelled).", 0xffeceff1));
    v.push_back (make6 ("piano_case", "Upright piano case (wood)", "Wood", { 0.20, 0.15, 0.10, 0.08, 0.07, 0.07 }, furn,
                        I::Random, M::Estimate, 20, 0, kEstimate, "", "Wood panels and a resonant soundboard: some LF absorption.", 0xff3b2a20));
    v.push_back (make6 ("person_seated", "Seated person (box model)", "People", { 0.08, 0.13, 0.21, 0.24, 0.26, 0.26 }, furn,
                        I::Random, M::Estimate, 0, 0, kEstimate, "",
                        "Per m^2 of a 4-box body model (thighs, torso, head, shins, ~1.9 m^2 of box surface): one seated "
                        "student in light clothing then adds ~0.15 / 0.25 / 0.4 / 0.45 / 0.5 / 0.5 m^2 Sabine (125 Hz - 4 kHz), "
                        "the usual range of per-person absorption tables.", 0xffd8a47f));

    // bedroom furnishings
    v.push_back (make6 ("laminate_floor", "Laminate / vinyl plank, floating", "Wood", { 0.08, 0.06, 0.05, 0.05, 0.05, 0.05 }, hard,
                        I::Random, M::Estimate, 8, 850, kEstimate, "",
                        "8 mm click planks on a thin foam underlay: slight LF panel absorption, hard above. "
                        "Covers 'wood-look' laminate and LVP alike (acoustically near-identical).", 0xff8e9096));
    v.push_back (make6 ("bed_mattress", "Bed (mattress + duvet/bedding)", "Fabric", { 0.20, 0.40, 0.65, 0.75, 0.80, 0.80 }, furn,
                        I::Random, M::Estimate, 250, 0, kEstimate, "",
                        "Thick porous layer (foam/fibre + textile). Close to upholstered-seat values; per m^2 of bed surface.", 0xff5d6a8c));
    v.push_back (make6 ("clothes_hanging", "Hanging clothes / filled fabric bags", "Fabric", { 0.15, 0.35, 0.60, 0.75, 0.80, 0.80 }, furn,
                        I::Random, M::Estimate, 400, 0, kEstimate, "",
                        "Deep, loosely packed textile: behaves like heavy drapery. Per m^2 of the bounding box face.", 0xff6f5d7e));
    v.push_back (make6 ("window_blackout_curtain", "Small window + thin blackout curtain", "Glass", { 0.15, 0.14, 0.18, 0.22, 0.26, 0.28 }, hard,
                        I::Random, M::Estimate, 0, 0, kEstimate, "",
                        "Composite: small (stiff) pane behind a single-layer blackout curtain a few cm in front of it. "
                        "Sound passes the thin curtain both ways, so it is lumped into one surface (transmission is not "
                        "modelled; a separate curtain sheet would wrongly hide the glass).", 0xff3c4a63));
    v.push_back (make6 ("appliance_metal", "Painted sheet metal (appliance)", "Metal", { 0.10, 0.06, 0.04, 0.03, 0.03, 0.03 }, furn,
                        I::Random, M::Estimate, 1, 7800, kEstimate, "",
                        "Washer, dryer, mini fridge: thin panels give a little LF absorption; hard above.", 0xffc9ccd1));

    // ---- Physics-model materials (Delany-Bazley over an air gap, Paris random incidence) ------------
    {
        auto trap = models::makeModelMaterial ("bass_trap_corner", "Corner bass trap (mineral wool 300 mm + gap) [model]",
            [] (double f) { return models::delanyBazleyOnAirGap (f, 8000.0, 0.30, 0.25); }, true, 300, 40,
            "Delany & Bazley (1970) model, sigma 8 kN s/m^4, 300 mm over a 250 mm air gap (corner 'superchunk'), Paris random incidence.");
        trap.category = "Porous";
        trap.colour = 0xff6b5d3f;
        v.push_back (trap);
        auto panel = models::makeModelMaterial ("broadband_panel_gap", "Broadband panel (mineral wool 100 mm + 100 mm gap) [model]",
            [] (double f) { return models::delanyBazleyOnAirGap (f, 10000.0, 0.10, 0.10); }, true, 100, 48,
            "Delany & Bazley (1970) model, sigma 10 kN s/m^4, 100 mm over a 100 mm air gap, Paris random incidence.");
        panel.category = "Porous";
        panel.colour = 0xff8c7a52;
        v.push_back (panel);
    }

    // ---- Estimates (car interior trim) - no published source, replace if data found ----------------
    // Scattering uses the furniture/clutter profile: a flat-faced cabin model omits curvature, armrests,
    // handles and gaps, so higher scattering compensates for the geometric simplification.
    v.push_back (make6 ("seat_leather", "Leather seat", "Fabric", { 0.10, 0.14, 0.18, 0.22, 0.25, 0.25 }, furn,
                        I::Random, M::Estimate, 0, 0, kEstimate, "", "", 0xff3a2a22));
    v.push_back (make6 ("plastic_hard", "Hard plastic / polymer trim", "Polymer", { 0.03, 0.04, 0.05, 0.05, 0.06, 0.07 }, furn,
                        I::Random, M::Estimate, 3, 1100, kEstimate, "", "Dashboard, console, pillar trim.", 0xff2b2d31));
    v.push_back (make6 ("headliner_felt", "Car headliner (felt on foam)", "Fabric", { 0.05, 0.15, 0.35, 0.55, 0.70, 0.75 }, furn,
                        I::Random, M::Estimate, 8, 0, kEstimate, "", "", 0xffbdb7ad));
    v.push_back (make6 ("door_panel", "Car door panel (trim over steel)", "Polymer", { 0.10, 0.08, 0.06, 0.05, 0.05, 0.05 }, furn,
                        I::Random, M::Estimate, 0, 0, kEstimate, "", "", 0xff3c3f44));
    v.push_back (make6 ("car_carpet", "Car floor carpet", "Fabric", { 0.05, 0.12, 0.30, 0.50, 0.65, 0.70 }, furn,
                        I::Random, M::Estimate, 0, 0, kEstimate, "", "", 0xff34363b));
    return v;
}
} // namespace

const std::vector<Material>& builtInMaterials()
{
    static const std::vector<Material> lib = buildLibrary();
    return lib;
}

const Material* findBuiltInMaterial (const std::string& id)
{
    for (auto& m : builtInMaterials())
        if (m.id == id)
            return &m;
    return nullptr;
}
} // namespace rc
