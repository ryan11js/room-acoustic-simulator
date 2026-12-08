// Core physics tests for Acoustic Space. Plain checks, no framework.
#include <acoustic_model/acoustic_model.h>

#include <roomcore/Filterbank.h>
#include <roomcore/Receiver.h>
#include <roomcore/AirAbsorption.h>
#include <roomcore/Fft.h>
#include <roomcore/SignalAnalysis.h>

#include <cstdio>
#include <set>

using namespace rc;

namespace
{
int gChecks = 0, gFailures = 0;

void check (bool ok, const std::string& name, const std::string& detail = {})
{
    ++gChecks;
    if (! ok) ++gFailures;
    std::printf ("  [%s] %s%s%s\n", ok ? "PASS" : "FAIL", name.c_str(), detail.empty() ? "" : "  -- ", detail.c_str());
}

std::string fmt (const char* f, double a, double b = 0, double c = 0)
{
    char buf[256];
    std::snprintf (buf, sizeof (buf), f, a, b, c);
    return buf;
}

Material flatMaterial (const std::string& id, double alpha, double scattering)
{
    Material m;
    m.id = id;
    m.name = id;
    m.absorption = bandsFill (alpha);
    m.scattering = bandsFill (scattering);
    return m;
}

Speaker omniSpeaker (Vec3 pos)
{
    Speaker s;
    s.id = "omni";
    s.name = "omni";
    s.type = SpeakerType::FullRange;
    s.radiusM = 0.0005;
    s.position = pos;
    return s;
}

std::array<std::string, 6> six (const std::string& id) { return { id, id, id, id, id, id }; }

// ---------------------------------------------------------------------------------------------
void testFilterbank()
{
    std::printf ("Filterbank\n");
    double worst = 0;
    for (double f = 1.0; f < 24000.0; f *= 1.01)
    {
        double s = 0;
        for (int b = 0; b < kNumBands; ++b) s += bandWeight (b, f);
        worst = std::max (worst, std::abs (s - 1.0));
    }
    check (worst < 1e-12, "band weights sum to 1", fmt ("max |sum-1| = %.2e", worst));
    double worstA = 0;
    for (double f = 1.0; f < 24000.0; f *= 1.01)
    {
        double s = 0;
        for (int b = 0; b < kNumBands; ++b) s += analysisBandWeight (b, f);
        worstA = std::max (worstA, std::abs (s - 1.0));
    }
    check (worstA < 1e-12, "analysis (sharp) band weights sum to 1", fmt ("max |sum-1| = %.2e", worstA));
    check (analysisBandWeight (4, 500.0) < 1e-12 && analysisBandWeight (4, 1000.0) == 1.0,
           "analysis 1 kHz band rejects 500 Hz, passes 1 kHz");

    std::vector<float> x (8000, 0.0f);
    x[1000] = 1.0f;
    const auto bands = splitIntoBands (x, 48000.0);
    double err = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        double s = 0;
        for (auto& b : bands) s += b[i];
        err = std::max (err, std::abs (s - x[i]));
    }
    check (err < 1e-4, "band split reconstructs an impulse", fmt ("max error %.2e", err));
}

// ---------------------------------------------------------------------------------------------
void testFreeFieldRays()
{
    std::printf ("Ray tracer free field\n");
    RoomModel m;
    m.materials = { flatMaterial ("absorber", 1.0, 0.0) };
    m.scene.solids.push_back (makeBox ("Anechoic", SolidRole::Shell, { -30, -30, -30 }, { 30, 30, 30 }, six ("absorber")));
    const auto mesh = buildAcousticMesh (m.scene, m.materials);

    const Speaker spk = omniSpeaker ({ 0, 0, 0 });
    Listener l;
    l.position = { 0, 2.0, 0 };
    SimSettings st;
    st.rayCount = 300000;
    const HandoffRule countAll { -1, -1.0 };
    const auto h = traceRays (mesh, spk, { l }, st, bandsFill (0.0), 0.2, 0.3, countAll);
    double e = 0;
    for (auto& bin : h[0].bins) e += bin[4];
    check (std::abs (e / 0.25 - 1.0) < 0.03, "chord-length estimator gives 1/d^2", fmt ("E = %.4f (expected 0.2500)", e));
}

// ---------------------------------------------------------------------------------------------
void testShoeboxIsm()
{
    std::printf ("Image sources\n");
    std::vector<Material> mats { flatMaterial ("rigid", 0.0, 0.0) };
    Scene box;
    box.solids.push_back (makeBox ("Box", SolidRole::Shell, { 0, 0, 0 }, { 5, 4, 3 }, six ("rigid")));
    const auto mesh1 = buildAcousticMesh (box, mats);
    check (mesh1.isShoebox, "axis-aligned box detected as shoebox");
    check (std::abs (mesh1.volume - 60.0) < 1e-9, "shoebox volume", fmt ("V = %.6f", mesh1.volume));

    const Speaker spk = omniSpeaker ({ 1.2, 1.5, 1.1 });
    Listener l;
    l.position = { 3.7, 2.6, 1.9 };
    SimSettings st;
    st.ismOrder = 2;
    const auto lattice = computeImageSources (mesh1, spk, { l }, st, bandsFill (0.0), 0.2);

    std::vector<double> latticeDelays;
    for (auto& p : lattice[0])
        if (p.order <= 2) latticeDelays.push_back (p.delayS);
    check (latticeDelays.size() == 25, "lattice: 1 + 6 + 18 paths up to order 2", fmt ("%.0f paths", (double) latticeDelays.size()));

    const double d = length (l.position - spk.position);
    double directAmp = 0;
    for (auto& p : lattice[0]) if (p.order == 0) directAmp = p.amplitude[4];
    // tiny piston radius -> directivity ~1 - 1e-5; no air absorption in this test
    check (std::abs (directAmp * d - 1.0) < 1e-4, "direct amplitude is 1/r", fmt ("A*r = %.8f", directAmp * d));

    // general (Borish) path on the same box, made non-shoebox by a tiny obstacle in a corner
    Scene box2 = box;
    box2.solids.push_back (makeBox ("Tiny", SolidRole::Obstacle, { 4.90, 3.90, 2.90 }, { 4.95, 3.95, 2.95 }, six ("rigid")));
    const auto mesh2 = buildAcousticMesh (box2, mats);
    check (! mesh2.isShoebox, "box + obstacle uses the general image-source method");
    const auto general = computeImageSources (mesh2, spk, { l }, st, bandsFill (0.0), 0.2);
    int matched = 0;
    for (double t : latticeDelays)
        for (auto& p : general[0])
            if (std::abs (p.delayS - t) < 1e-9) { ++matched; break; }
    check (matched == 25, "general ISM reproduces all lattice paths (order <= 2)", fmt ("%.0f / 25 matched", (double) matched));
}

// ---------------------------------------------------------------------------------------------
void testEyringVsRays()
{
    std::printf ("Diffuse shoebox decay\n");
    std::vector<Material> mats { flatMaterial ("wall", 0.2, 0.6) };
    Scene sc;
    sc.solids.push_back (makeBox ("Room", SolidRole::Shell, { 0, 0, 0 }, { 6, 5, 4 }, six ("wall")));
    const auto mesh = buildAcousticMesh (sc, mats);
    const Speaker spk = omniSpeaker ({ 1.5, 1.5, 1.5 });
    Listener l;
    l.position = { 4.0, 3.5, 2.2 };
    SimSettings st;
    st.rayCount = 60000;
    const HandoffRule countAll { -1, -1.0 };
    RayTraceInfo info;
    const auto h = traceRays (mesh, spk, { l }, st, bandsFill (0.0), 2.0, 0.4, countAll, &info);
    if (std::getenv ("ROOM_DEBUG"))
        std::printf ("    rays %lld leaked %lld escaped %lld meanRefl %.1f\n", info.rays, info.leaked, info.escaped, info.meanReflections);
    if (std::getenv ("ROOM_DEBUG"))
        for (size_t k = 0; k < h[0].bins.size(); k += 50)
        {
            double e = 0;
            for (size_t j = k; j < std::min (h[0].bins.size(), k + 50); ++j) e += h[0].bins[j][4];
            std::printf ("    t=%.3f  E=%.3e\n", k * 0.001, e);
        }
    const double tRay = histogramT60 (h[0])[4];
    const double tEyring = eyringT60 (mesh, bandsFill (0.0))[4];
    check (std::abs (tRay / tEyring - 1.0) < 0.15, "ray-traced T60 within 15% of Eyring",
           fmt ("ray %.3f s, Eyring %.3f s, Sabine %.3f s", tRay, tEyring, sabineT60 (mesh, bandsFill (0.0))[4]));
}

// ---------------------------------------------------------------------------------------------
void testBinaural()
{
    std::printf ("Binaural head model\n");
    SoundPath p;
    p.arrival = dirFromAzEl (90.0, 0.0);   // source on the left
    p.imagePosition = p.arrival * 2.0;
    p.distanceM = 2.0;
    EarGain eg[2];
    receiverResponse (ReceiverMode::Binaural, { 0, 0, 0 }, 0.0, p, eg);
    const double itd = eg[1].delayOffsetS - eg[0].delayOffsetS;
    check (itd > 0.55e-3 && itd < 0.70e-3, "ITD for a source at 90 degrees", fmt ("ITD = %.3f ms", itd * 1e3));
    check (eg[0].gain[6] > 2.0 * eg[1].gain[6], "ILD at 4 kHz favours the near ear",
           fmt ("near %.2f, far %.2f", eg[0].gain[6], eg[1].gain[6]));
    check (std::abs (eg[0].gain[0] / eg[1].gain[0] - 1.0) < 0.1, "no ILD at 63 Hz (head is small vs wavelength)");
}

// ---------------------------------------------------------------------------------------------
void testSbir()
{
    std::printf ("Speaker-boundary interference\n");
    RoomModel m;
    m.materials = { flatMaterial ("absorber", 1.0, 0.0), flatMaterial ("rigid", 0.0, 0.0) };
    // 40 m box, everything absorbing except the wall at y = 0
    m.scene.solids.push_back (makeBox ("Half space", SolidRole::Shell, { 0, 0, 0 }, { 40, 40, 40 },
                                       { "absorber", "absorber", "absorber", "absorber", "rigid", "absorber" }));
    m.speakers = { omniSpeaker ({ 20, 0.5, 20 }) };
    Listener l;
    l.position = { 20, 3.5, 20 };
    m.listeners = { l };
    m.settings.rayCount = 0;
    m.settings.maxTimeS = 0.3;

    auto sim = simulateRoom (m);
    IRSynthesizer synth;
    SynthParams sp;
    sp.mode = ReceiverMode::Omni;
    const auto res = synth.synthesize (*sim, m, sp);
    const auto out = mixAllSpeakers (res, {});
    const auto mag = magnitudeResponseDb (out[0], 48000.0, 20.0, 400.0, 96);
    double fMin = 0, vMin = 1e9, v30 = 0;
    for (size_t i = 0; i < mag.x.size(); ++i)
    {
        if (mag.x[i] > 100 && mag.x[i] < 250 && mag.y[i] < vMin) { vMin = mag.y[i]; fMin = mag.x[i]; }
        if (v30 == 0 && mag.x[i] >= 30) v30 = mag.y[i];
    }
    check (std::abs (fMin - 171.5) < 8.0, "first notch at c/(4d) for d = 0.5 m", fmt ("notch at %.1f Hz (expected 171.5)", fMin));
    const double gain = v30 - 20.0 * std::log10 (1.0 / 3.0);
    check (std::abs (gain - 4.86) < 0.6, "low-frequency boundary gain (in-phase reflection)", fmt ("+%.2f dB at 30 Hz (expected +4.86)", gain));
}

// ---------------------------------------------------------------------------------------------
void testSynthDecay()
{
    std::printf ("Synthesised IR decay\n");
    RoomModel m;
    m.materials = { flatMaterial ("wall", 0.1, 0.3) };
    m.scene.solids.push_back (makeBox ("Room", SolidRole::Shell, { 0, 0, 0 }, { 4.0, 3.0, 2.6 }, six ("wall")));
    m.speakers = { omniSpeaker ({ 1.0, 1.0, 1.2 }) };
    Listener l;
    l.position = { 2.8, 2.1, 1.5 };
    m.listeners = { l };
    m.settings.rayCount = 40000;

    auto sim = simulateRoom (m);
    IRSynthesizer synth;
    SynthParams sp;
    sp.mode = ReceiverMode::Omni;
    const auto res = synth.synthesize (*sim, m, sp);
    const auto out = mixAllSpeakers (res, {});
    const auto metrics = computeMetrics (out[0], 48000.0);
    const double t30 = metrics.t30[4], target = res.lateT60[4];
    check (std::abs (t30 / target - 1.0) < 0.12, "IR T30 (1 kHz) matches histogram decay",
           fmt ("IR %.3f s, histogram %.3f s, Eyring %.3f s", t30, target, sim->eyringT60[4]));

    // decay scale: 1.5x longer
    sp.decayScale = 1.5;
    const auto res2 = synth.synthesize (*sim, m, sp);
    const auto m2 = computeMetrics (mixAllSpeakers (res2, {})[0], 48000.0);
    check (std::abs (m2.t30[4] / (1.5 * t30) - 1.0) < 0.15, "decay scale 1.5x lengthens T30", fmt ("%.3f s vs %.3f s", m2.t30[4], 1.5 * t30));
}

// ---------------------------------------------------------------------------------------------
/** The late tail must have the same spectral balance as the direct sound: an equal-energy-per-band
    histogram (what rays deliver for a frequency-independent room) must give a WHITE tail. A missing
    bandwidth factor once made the tail pink (+9 dB at 125 Hz, -14 dB at 8 kHz re 1 kHz). */
void testTailSpectrum()
{
    std::printf ("Late-tail spectral balance\n");
    RoomModel m;
    m.materials = { flatMaterial ("wall", 0.1, 0.3) };
    m.scene.solids.push_back (makeBox ("Room", SolidRole::Shell, { 0, 0, 0 }, { 4.0, 3.0, 2.6 }, six ("wall")));
    m.speakers = { omniSpeaker ({ 1.0, 1.0, 1.2 }) };
    Listener l;
    l.position = { 2.8, 2.1, 1.5 };
    m.listeners = { l };
    m.settings.rayCount = 40000;
    auto sim = simulateRoom (m);
    IRSynthesizer synth;
    SynthParams sp;
    sp.mode = ReceiverMode::Omni;
    const auto res = synth.synthesize (*sim, m, sp);
    const auto& late = res.speakers[0].late.ch[0];
    const auto& hist = sim->pair (0, 0).histogram;
    BandArray eh {};
    for (auto& bin : hist.bins) for (int b = 0; b < kNumBands; ++b) eh[(size_t) b] += bin[(size_t) b];

    const int N = nextPow2 ((int) late.size());
    Fft fft (N);
    std::vector<std::complex<double>> X ((size_t) N);
    for (size_t i = 0; i < late.size(); ++i) X[i] = late[i];
    fft.forward (X.data());
    BandArray dev {};
    double ref = 0;
    for (int b = 1; b < kNumBands; ++b)
    {
        const double fc = kBandCentres[(size_t) b];
        const int k0 = (int) (fc * std::pow (2.0, -0.3) * N / 48000.0), k1 = (int) (fc * std::pow (2.0, 0.3) * N / 48000.0);
        double p = 0;
        for (int k = k0; k <= k1; ++k) p += std::norm (X[(size_t) k]);
        p /= (k1 - k0 + 1);
        dev[(size_t) b] = 10.0 * std::log10 (p / eh[(size_t) b]);
        if (b == 4) ref = dev[(size_t) b];
    }
    double worst = 0;
    juce::String detail;
    for (int b = 1; b < kNumBands; ++b)
    {
        dev[(size_t) b] -= ref;
        worst = std::max (worst, std::abs (dev[(size_t) b]));
        detail << kBandLabels[(size_t) b] << " " << juce::String (dev[(size_t) b], 1) << "  ";
    }
    check (worst < 2.5, "late tail density / histogram energy flat 125 Hz-8 kHz (re 1 kHz, +-2.5 dB)", (detail + "dB").toStdString());

    // and the whole IR: a frequency-independent room must not tilt the long-term spectrum
    const auto ir = mixAllSpeakers (res, {})[0];
    const auto resp = magnitudeResponseDb (ir, 48000.0, 100, 10000, 12, 1.0);
    double lo = 1e9, hi = -1e9;
    for (double y : resp.y) { lo = std::min (lo, y); hi = std::max (hi, y); }
    check (hi - lo < 6.0, "frequency-independent room: octave-smoothed IR response within 6 dB (100 Hz-10 kHz)",
           fmt ("spread %.1f dB", hi - lo));
}

// ---------------------------------------------------------------------------------------------
void testMaterialModels()
{
    std::printf ("Material models\n");
    const double sigma = models::flowResistivityFromDensity (220.0);
    check (std::abs (sigma / 18000.0 - 1.0) < 0.03, "Smardzewski Eq.5: T17 flow resistivity", fmt ("sigma = %.0f N s/m^4 (table: 18 k)", sigma));
    const double phi = models::porosityFromDensity (220.0);
    check (std::abs (phi - 0.85) < 0.01, "Smardzewski Eq.4: T17 porosity", fmt ("phi = %.3f (table: 0.85)", phi));

    bool rising = true, inRange = true;
    double prev = -1;
    for (double f : { 250.0, 500.0, 1000.0, 2000.0 })
    {
        const double a = models::alphaNormal (models::delanyBazley (f, 10000.0, 0.05));
        inRange = inRange && a >= 0 && a <= 1;
        rising = rising && a > prev;
        prev = a;
    }
    check (rising && inRange, "Delany-Bazley alpha rises with frequency (sigma 10k, 50 mm)");
    const double thin = models::alphaNormal (models::delanyBazley (500.0, 10000.0, 0.05));
    const double thick = models::alphaNormal (models::delanyBazley (500.0, 10000.0, 0.10));
    check (thick > thin, "thicker porous layer absorbs more at 500 Hz", fmt ("50 mm %.2f, 100 mm %.2f", thin, thick));

    models::AttenboroughParams ap;   // T17 defaults
    bool ok = true;
    for (int b = 0; b < kNumBands; ++b)
    {
        const double a = models::alphaNormal (models::attenborough (kBandCentres[(size_t) b], ap));
        ok = ok && std::isfinite (a) && a >= 0 && a <= 1;
    }
    check (ok, "Attenborough model gives alpha in [0,1] for T17 parameters");

    const double rigid = models::alphaParis (models::Complex (1e9, 0));
    check (rigid < 1e-3, "Paris: rigid surface absorbs nothing", fmt ("alpha = %.2e", rigid));
}

// ---------------------------------------------------------------------------------------------
void testPresets()
{
    std::printf ("Factory presets\n");
    for (auto& name : factoryPresetNames())
    {
        const RoomModel m = makeFactoryPreset (name);
        const auto mesh = buildAcousticMesh (m.scene, m.materials);
        std::string warn = mesh.warnings.empty() ? "" : mesh.warnings.front();
        check (mesh.warnings.empty(), name + ": geometry valid (watertight, materials found)", warn);

        bool inside = true;
        std::string who;
        for (auto& s : m.speakers) if (! mesh.isInsideAir (s.position)) { inside = false; who = s.name; }
        for (auto& l : m.listeners) if (! mesh.isInsideAir (l.position)) { inside = false; who = l.name; }
        const auto ey = eyringT60 (mesh, airAttenuationBands());
        check (inside, name + ": speakers and listeners inside the air volume",
               inside ? fmt ("V = %.2f m^3, Eyring T(1k) = %.3f s", mesh.volume, ey[4]) : who);

        // JSON round trip
        rc::RoomModel back;
        juce::String err;
        const bool parsed = acoustics::RoomJson::fromString (acoustics::RoomJson::toString (m), back, err);
        bool same = parsed && back.scene.solids.size() == m.scene.solids.size() && back.speakers.size() == m.speakers.size()
                    && back.listeners.size() == m.listeners.size() && back.materials.size() == m.materials.size()
                    && back.references.size() == m.references.size();
        if (same)
        {
            for (size_t i = 0; i < m.speakers.size(); ++i)
                same = same && length (back.speakers[i].position - m.speakers[i].position) < 1e-9
                       && back.speakers[i].routing == m.speakers[i].routing && back.speakers[i].type == m.speakers[i].type;
            for (size_t i = 0; i < m.materials.size(); ++i)
                same = same && back.materials[i].absorption == m.materials[i].absorption && back.materials[i].doi == m.materials[i].doi;
            for (size_t i = 0; i < m.scene.solids.size(); ++i)
                same = same && back.scene.solids[i].faces.size() == m.scene.solids[i].faces.size();
        }
        check (same, name + ": JSON round trip", err.toStdString());
    }
}

// ---------------------------------------------------------------------------------------------
void testDetailedGeometry()
{
    std::printf ("Floor-plan rooms, small reflectors, mixed-order ISM\n");
    std::vector<Material> mats { flatMaterial ("wall", 0.1, 0.0), flatMaterial ("obj", 0.1, 0.0) };

    // L-shaped room: 4 x 3 m with a 2 x 1 m notch, 2.5 m high
    const std::vector<std::pair<double, double>> plan { { 0, 0 }, { 4, 0 }, { 4, 2 }, { 2, 2 }, { 2, 3 }, { 0, 3 } };
    Scene sc;
    sc.solids.push_back (makeExtrusionZ ("L room", SolidRole::Shell, plan, 0.0, 2.5, std::vector<ExtrusionEdge> (6, { "Wall", "wall" }),
                                         { "Floor", "wall" }, { "Ceiling", "wall" }));
    const auto mesh = buildAcousticMesh (sc, mats);
    check (mesh.warnings.empty() && std::abs (mesh.volume - 10.0 * 2.5) < 1e-9, "L-shaped floor-plan extrusion: watertight, V = area x H",
           fmt ("V = %.4f m3 (expected 25)", mesh.volume));
    check (mesh.isInsideAir ({ 1.0, 2.5, 1.0 }) && ! mesh.isInsideAir ({ 3.0, 2.5, 1.0 }), "point in the notch is outside the air volume");

    const std::vector<WallNiche> niche { { 0, 1.0, 0.6, 2.0, 0.5, "Well", "wall", "wall", "wall" } };
    Scene scN;
    scN.solids.push_back (makeExtrusionZ ("L room + well", SolidRole::Shell, plan, 0.0, 2.5,
                                          std::vector<ExtrusionEdge> (6, { "Wall", "wall" }), { "Floor", "wall" }, { "Ceiling", "wall" }, niche));
    const auto meshN = buildAcousticMesh (scN, mats);
    check (meshN.warnings.empty() && std::abs (meshN.volume - (25.0 + 0.6 * 0.5 * 0.5)) < 1e-9, "window well (niche to the ceiling): watertight, adds its volume",
           fmt ("V = %.4f m3 (expected 25.15)", meshN.volume));
    check (meshN.isInsideAir ({ 1.3, -0.25, 2.3 }) && ! meshN.isInsideAir ({ 1.3, -0.25, 1.5 }), "air inside the well, solid wall below it");

    Solid b = makeBox ("Turned box", SolidRole::Obstacle, { 1, 1, 0 }, { 2, 1.5, 1 }, six ("obj"));
    rotateSolidZ (b, { 1.5, 1.25, 0 }, 30.0);
    check (isWatertight (b) && std::abs (signedVolume (b) - 0.5) < 1e-9, "rotated obstacle keeps its volume and topology");

    // finite reflector: a 2 m panel 1 m from source and receiver passes 1 kHz; a 0.3 m one loses the bass
    const auto big = finiteReflectorEnergy (2.0, 2.0, 1.0, 1.0), small = finiteReflectorEnergy (0.3, 0.3, 1.0, 1.0);
    bool monotonic = true;
    for (int k = 1; k < kNumBands; ++k) monotonic = monotonic && small[(size_t) k] >= small[(size_t) k - 1] - 1e-12;
    check (big[4] > 0.999 && small[7] > 0.999 && small[1] < 0.01 && monotonic, "finite-reflector loss: 3 dB/oct per dimension below f_g",
           fmt ("0.3 m panel: %.4f at 125 Hz, %.3f at 1 kHz, %.3f at 8 kHz", small[1], small[4], small[7]));

    // mixed-order ISM handoff: a box full of small cubes. ISM + rays (with handoff) must carry the
    // same early energy as rays alone. Diffraction loss disabled so both methods model the same physics.
    Scene room;
    room.solids.push_back (makeBox ("Room", SolidRole::Shell, { 0, 0, 0 }, { 5, 4, 3 }, six ("wall")));
    Rng rng (7);
    for (int k = 0; k < 40; ++k)
    {
        const Vec3 c { 0.6 + 3.8 * rng.uniform(), 0.6 + 2.8 * rng.uniform(), 0.4 + 2.2 * rng.uniform() };
        if (length (c - Vec3 { 1.2, 1.1, 1.4 }) < 0.6 || length (c - Vec3 { 3.6, 2.8, 1.6 }) < 0.6) continue;
        room.solids.push_back (makeBox ("Cube " + std::to_string (k), SolidRole::Obstacle, c - Vec3 { 0.15, 0.15, 0.15 },
                                        c + Vec3 { 0.15, 0.15, 0.15 }, six ("obj")));
    }
    const auto m2 = buildAcousticMesh (room, mats);
    SimSettings st;
    st.rayCount = 200000;
    st.finiteReflectors = false;
    const auto ismPlan = planGeneralIsm (m2, st);
    check (ismPlan.order == 3 && ismPlan.minorOrder >= 1 && ismPlan.minorOrder < 3, "detailed room keeps order 3 on large surfaces",
           fmt ("order %.0f, small-face order %.0f", ismPlan.order, ismPlan.minorOrder));
    const Speaker spk = omniSpeaker ({ 1.2, 1.1, 1.4 });
    Listener l;
    l.position = { 3.6, 2.8, 1.6 };
    IsmInfo ii;
    const double tWin = 0.040;
    const auto paths = computeImageSources (m2, spk, { l }, st, bandsFill (0.0), tWin, &ii);
    const auto rule = handoffFor (m2, ii);
    const auto hSplit = traceRays (m2, spk, { l }, st, bandsFill (0.0), tWin, 0.3, rule);
    const HandoffRule countAll { -1, -1.0 };
    const auto hAll = traceRays (m2, spk, { l }, st, bandsFill (0.0), tWin, 0.3, countAll);
    double eIsm = 0, eSplit = 0, eAll = 0;
    for (auto& p : paths[0]) if (p.delayS < tWin) eIsm += p.amplitude[5] * p.amplitude[5];
    for (size_t k = 0; k < hSplit[0].bins.size() && hSplit[0].timeOfBin (k) < tWin; ++k) eSplit += hSplit[0].bins[k][5];
    for (size_t k = 0; k < hAll[0].bins.size() && hAll[0].timeOfBin (k) < tWin; ++k) eAll += hAll[0].bins[k][5];
    const double ratio = (eIsm + eSplit) / eAll;
    check (std::abs (ratio - 1.0) < 0.12, "mixed-order handoff: ISM + rays = rays alone (first 40 ms)",
           fmt ("(ISM %.4f + rays %.4f) / all-rays %.4f", eIsm, eSplit, eAll) + fmt (" = %.3f", ratio));
}

// ---------------------------------------------------------------------------------------------
/** The direct sound must carry the speaker's full low-cut response. Its buffer ends a few samples
    after the arrival; cutting the IIR ringing off there once left a -5 dB shelf below ~500 Hz
    instead of the high-pass. */
void testSpeakerLowCut()
{
    std::printf ("Speaker low cut and cabinet check\n");
    RoomModel m;
    m.materials = { flatMaterial ("absorber", 1.0, 0.0) };
    m.scene.solids.push_back (makeBox ("Free field", SolidRole::Shell, { 0, 0, 0 }, { 40, 40, 40 }, six ("absorber")));
    Speaker s = omniSpeaker ({ 20, 18, 20 });
    s.highPassHz = 80;
    Listener l;
    l.position = { 20, 20, 20 };
    m.listeners = { l };
    m.settings.rayCount = 0;
    m.settings.maxTimeS = 0.3;
    IRSynthesizer synth;
    SynthParams sp;
    sp.mode = ReceiverMode::Omni;
    MixSettings directOnly;
    directOnly.earlyGain = 0;
    directOnly.lateGain = 0;
    auto level = [] (const Curve& c, double f)
    {
        size_t best = 0;
        for (size_t i = 0; i < c.x.size(); ++i)
            if (std::abs (std::log (c.x[i] / f)) < std::abs (std::log (c.x[best] / f))) best = i;
        return c.y[best];
    };
    for (auto shape : { HighPassShape::Crossover, HighPassShape::Vented })
    {
        s.highPassShape = shape;
        m.speakers = { s };
        auto sim = simulateRoom (m);
        const auto out = mixAllSpeakers (synth.synthesize (*sim, m, sp), directOnly);
        const auto mag = magnitudeResponseDb (out[0], 48000.0, 20.0, 2000.0, 96);
        const double ref = level (mag, 1000.0);
        const double g40 = level (mag, 40.0) - ref, g80 = level (mag, 80.0) - ref, g250 = level (mag, 250.0) - ref;
        const bool lr4 = shape == HighPassShape::Crossover;
        const double e40 = lr4 ? -24.6 : -24.1, e80 = lr4 ? -6.0 : -3.0;
        check (std::abs (g40 - e40) < 1.5 && std::abs (g80 - e80) < 0.7 && std::abs (g250) < 0.5,
               std::string ("direct sound has the full ") + (lr4 ? "LR4 crossover" : "vented-box (B4)") + " low cut",
               fmt ("40 Hz %+.1f, 80 Hz %+.1f, 250 Hz %+.2f dB re 1 kHz", g40, g80, g250));
    }

    // a speaker placed on the front face of a box (its "cabinet") is flagged
    m.scene.solids.push_back (makeBox ("Cabinet", SolidRole::Obstacle, { 19.9, 17.7, 19.85 }, { 20.1, 17.99, 20.15 }, six ("absorber")));
    s.yawDeg = 0;   // aim +Y, away from the box
    m.speakers = { s };
    auto sim = simulateRoom (m);
    bool warned = false;
    for (auto& w : sim->warnings) warned = warned || w.find ("own cabinet") != std::string::npos;
    check (warned, "speaker sitting on a box face gets the 'own cabinet' warning");
}

// ---------------------------------------------------------------------------------------------
void testClassroom()
{
    std::printf ("Ryder 237 classroom\n");
    const RoomModel empty = makeFactoryPreset ("Classroom (Ryder 237)");
    const RoomModel full = makeFactoryPreset ("Classroom (Ryder 237, 75% occupied)");
    Scene shell;
    shell.solids.push_back (empty.scene.solids.front());
    const auto ms = buildAcousticMesh (shell, empty.materials);
    constexpr double in = 0.0254;
    // 30 x 20 ft x 108 in + window reveal (220 x 9 x 72 in) + back-door recess (36 x 8 x 84 in) - column (20 x 10 x 108 in)
    const double expected = (360.0 * 240 * 108 + 220.0 * 9 * 72 + 36.0 * 8 * 84 - 20.0 * 10 * 108) * in * in * in;
    check (ms.warnings.empty() && std::abs (ms.volume - expected) < 1e-6,
           "shell with window reveal, door recess, flush door and column is watertight",
           fmt ("V = %.4f m3 (expected %.4f)", ms.volume, expected));
    check (ms.isInsideAir ({ 40 * in, -4 * in, 40 * in }) && ! ms.isInsideAir ({ 40 * in, -4 * in, 95 * in }),
           "air in the door recess, solid wall above the door head");
    check (ms.isInsideAir ({ -4.5 * in, 120 * in, 70 * in }) && ! ms.isInsideAir ({ -4.5 * in, 120 * in, 20 * in }),
           "air in the window reveal, solid wall below the sill");
    int heads = 0;
    for (auto& s : full.scene.solids) heads += s.name.find (" head") != std::string::npos && s.name.rfind ("Student", 0) == 0;
    int emptyHeads = 0;
    for (auto& s : empty.scene.solids) emptyHeads += s.name.rfind ("Student", 0) == 0;
    check (heads == 26 && emptyHeads == 0, "75% occupied: 26 seated students + the listener = 27 of 36 chairs", fmt ("%.0f students", heads));
    const auto mf = buildAcousticMesh (full.scene, full.materials);
    bool listenersFree = true;
    for (auto& l : full.listeners) listenersFree = listenersFree && mf.isInsideAir (l.position);
    check (mf.warnings.empty() && listenersFree, "occupied room: closed mesh, every listener in free air");
}

void testUnitParsing()
{
    std::printf ("Typed lengths with units\n");
    using U = acoustics::Units;
    struct Case { const char* text; double metres; };
    const Case cases[] = { { "12' 6\"", 3.81 }, { "12 ft 6 in", 3.81 }, { "150 in", 3.81 }, { "150\"", 3.81 },
                           { "3.81 m", 3.81 }, { "381 cm", 3.81 }, { "3810 mm", 3.81 }, { "9 feet", 2.7432 } };
    bool ok = true;
    std::string bad;
    for (auto& c : cases)
    {
        double m = 0;
        if (! U::parseLength (c.text, false, m) || std::abs (m - c.metres) > 1e-9) { ok = false; bad += std::string (c.text) + " "; }
    }
    double dummy = 0;
    check (ok && ! U::parseLength ("abc", false, dummy) && ! U::parseLength ("3 parsecs", false, dummy),
           "12'6\", 150 in, 3.81 m, 381 cm ... all parse to the same length", bad);
}

} // namespace

int main()
{
    std::printf ("Acoustic Space core tests\n\n");
    testFilterbank();
    testFreeFieldRays();
    testShoeboxIsm();
    testEyringVsRays();
    testBinaural();
    testSbir();
    testSynthDecay();
    testTailSpectrum();
    testMaterialModels();
    testPresets();
    testDetailedGeometry();
    testSpeakerLowCut();
    testClassroom();
    testUnitParsing();
    std::printf ("\n%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
