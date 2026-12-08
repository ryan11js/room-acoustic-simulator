// roomcli - command-line renderer for Acoustic Space rooms (paper figures + verification)
//
//   roomcli list
//   roomcli export-factory <dir>
//   roomcli render <preset name | file.room> [--out DIR] [--quality draft|normal|high] [--sr 48000]
//   roomcli materials [--out DIR]
//   roomcli sbir [--out DIR]
//   roomcli paths <preset|file> [--seat N|name] [--top 20]     direct sound (ITD/ILD) + strongest reflections
//   roomcli sweep [--out sweep.wav]                             test signal for an in-room measurement
//   roomcli measure <recording> --preset <room> [--seat N]      measured vs simulated seat
//   roomcli demo [--music FILE] [--out output] [--seconds 60] [--quality draft|normal|high] [--format flac|wav]
//                [--segment 20] [--segment-len 10] [--no-analysis] [--only "Preset name"]
#include "DemoFigures.h"
#include "Measurement.h"

#include <roomcore/AirAbsorption.h>
#include <cstdio>

using namespace rc;

namespace
{
juce::String arg (const juce::StringArray& a, const juce::String& key, const juce::String& def)
{
    const int i = a.indexOf (key);
    return (i >= 0 && i + 1 < a.size()) ? a[i + 1] : def;
}

juce::File outDir (const juce::StringArray& a)
{
    auto d = juce::File::getCurrentWorkingDirectory().getChildFile (arg (a, "--out", "roomcli-out"));
    d.createDirectory();
    return d;
}

bool loadRoom (const juce::String& nameOrFile, RoomModel& room)
{
    for (auto& n : factoryPresetNames())
        if (nameOrFile.equalsIgnoreCase (juce::String (n)))
        {
            room = makeFactoryPreset (n);
            return true;
        }
    juce::String err;
    const juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (nameOrFile);
    if (acoustics::RoomJson::load (f, room, err)) return true;
    std::printf ("Cannot load '%s': %s\n", nameOrFile.toRawUTF8(), err.toRawUTF8());
    return false;
}

SimQuality qualityFrom (const juce::String& q)
{
    if (q.equalsIgnoreCase ("high")) return SimQuality::High;
    if (q.equalsIgnoreCase ("normal")) return SimQuality::Normal;
    return SimQuality::Draft;
}

std::vector<double> toVec (const BandArray& b) { return std::vector<double> (b.begin(), b.end()); }

// ---------------------------------------------------------------------------------------------
int cmdRender (const juce::StringArray& a)
{
    if (a.size() < 2) { std::printf ("usage: roomcli render <preset|file> [--out DIR] [--quality q] [--sr N]\n"); return 1; }
    RoomModel room;
    if (! loadRoom (a[1], room)) return 1;
    const double sr = arg (a, "--sr", "48000").getDoubleValue();
    SimSettings st = room.settings;
    if (a.contains ("--quality")) st.rayCount = rayCountFor (qualityFrom (arg (a, "--quality", "draft")));
    juce::String suffix;
    if (a.contains ("--scattering"))
    {
        // sensitivity experiment: override the scattering coefficient of every face
        const double s = arg (a, "--scattering", "0.1").getDoubleValue();
        for (auto& solid : room.scene.solids)
            for (auto& f : solid.faces) f.scatteringOverride = s;
        suffix = "_s" + juce::String (s, 2);
        std::printf ("Scattering override: s = %.2f on all faces\n", s);
    }
    const auto dir = outDir (a).getChildFile (acoustics::PresetLibrary::safeFileName (room.name) + suffix);
    dir.createDirectory();

    std::printf ("Simulating '%s' (%d rays/speaker)...\n", room.name.c_str(), st.rayCount);
    auto sim = simulateRoom (room, &st, nullptr, [] (double f, const std::string& s) { std::printf ("  %3.0f%%  %s\n", f * 100, s.c_str()); });
    for (auto& w : sim->warnings) std::printf ("  WARNING: %s\n", w.c_str());
    std::printf ("  volume %.2f m^3, area %.2f m^2, %s, %lld paths, %.2f s, max time %.2f s, receiver r %.2f m\n",
                 sim->mesh.volume, sim->mesh.totalArea, sim->mesh.isShoebox ? "shoebox lattice" : "general ISM",
                 sim->totalPaths, sim->computeSeconds, sim->maxTimeS, sim->receiverRadiusM);
    std::printf ("  rays: mean reflections %.1f, leaked %lld, escaped %lld\n", sim->rays.meanReflections, sim->rays.leaked, sim->rays.escaped);
    std::printf ("  Schroeder frequency %.0f Hz\n", sim->schroederFrequency);

    IRSynthesizer synth;
    for (int li = 0; li < sim->numListeners; ++li)
    {
        const auto& lname = room.listeners[(size_t) li].name;
        const auto base = acoustics::PresetLibrary::safeFileName (juce::String (lname));

        SynthParams sp;
        sp.sampleRate = sr;
        sp.listener = li;
        sp.mode = ReceiverMode::Binaural;
        const auto bin = synth.synthesize (*sim, room, sp);
        const auto binOut = mixAllSpeakers (bin, {});
        acoustics::Export::writeWav (dir.getChildFile (base + "_binaural.wav"), { binOut[0], binOut[1] }, sr, 24, true);

        sp.mode = ReceiverMode::Omni;
        const auto omni = synth.synthesize (*sim, room, sp);
        const auto omniOut = mixAllSpeakers (omni, {});
        acoustics::Export::writeWav (dir.getChildFile (base + "_omni.wav"), { omniOut[0] }, sr, 24, true);

        const auto met = computeMetrics (omniOut[0], sr);
        // reference curve (if any) at octave centres
        std::vector<double> ref (kNumBands, std::nan ("")), jnd (kNumBands, std::nan (""));
        for (auto& rcurve : room.references)
            if (rcurve.metric == "T20")
                for (size_t i = 0; i < rcurve.frequencies.size(); ++i)
                {
                    const int b = nearestBand (rcurve.frequencies[i]);
                    ref[(size_t) b] = rcurve.values[i];
                    jnd[(size_t) b] = jndError (Metric::T20, met.t20[(size_t) b], rcurve.values[i]);
                }

        acoustics::Export::writeCsv (dir.getChildFile (base + "_metrics.csv"),
            { "band_hz", "T20_s", "T30_s", "EDT_s", "C80_dB", "D50", "Sabine_s", "Eyring_s", "histogram_T_s", "ref_T20_s", "T20_error_JND" },
            { std::vector<double> (kBandCentres.begin(), kBandCentres.end()), toVec (met.t20), toVec (met.t30), toVec (met.edt),
              toVec (met.c80), toVec (met.d50), toVec (sim->sabineT60), toVec (sim->eyringT60), toVec (omni.lateT60), ref, jnd });

        const auto edc = edcCurve (omniOut[0], sr, 3000);
        acoustics::Export::writeCsv (dir.getChildFile (base + "_edc.csv"), { "time_s", "edc_db" }, { edc.x, edc.y });
        const auto ed = echoDensityProfile (omniOut[0], sr);
        acoustics::Export::writeCsv (dir.getChildFile (base + "_echo_density.csv"), { "time_s", "normalised_echo_density" }, { ed.x, ed.y });
        const auto magL = magnitudeResponseDb (binOut[0], sr, 20, 20000, 48, 1.0 / 12.0);
        const auto magR = magnitudeResponseDb (binOut[1], sr, 20, 20000, 48, 1.0 / 12.0);
        const auto magO = magnitudeResponseDb (omniOut[0], sr, 20, 20000, 48, 1.0 / 12.0);
        acoustics::Export::writeCsv (dir.getChildFile (base + "_response.csv"), { "freq_hz", "omni_db", "left_ear_db", "right_ear_db" },
                                     { magO.x, magO.y, magL.y, magR.y });

        std::printf ("\n  Listener '%s'\n  band    T20    T30    EDT    C80    Sabine Eyring  ref   errJND\n", lname.c_str());
        for (int b = 0; b < kNumBands; ++b)
            std::printf ("  %-5s %6.3f %6.3f %6.3f %6.1f  %6.3f %6.3f %6.3f %6.1f\n", kBandLabels[(size_t) b],
                         met.t20[(size_t) b], met.t30[(size_t) b], met.edt[(size_t) b], met.c80[(size_t) b],
                         sim->sabineT60[(size_t) b], sim->eyringT60[(size_t) b], ref[(size_t) b], jnd[(size_t) b]);
    }
    std::printf ("\nWrote results to %s\n", dir.getFullPathName().toRawUTF8());
    return 0;
}

// ---------------------------------------------------------------------------------------------
// demo: render a music file through every factory preset and every listener seat (binaural).
juce::File findMusic (const juce::StringArray& a)
{
    if (a.contains ("--music"))
        return juce::File::getCurrentWorkingDirectory().getChildFile (arg (a, "--music", ""));
    for (auto* name : { "test_music.mp3", "test_music.wav", "test_music.flac" })
    {
        auto f = juce::File::getCurrentWorkingDirectory().getChildFile (name);
        if (f.existsAsFile()) return f;
    }
    return {};
}

int cmdDemo (const juce::StringArray& a)
{
    const juce::ScopedJuceInitialiser_GUI gui;   // fonts for the analysis figures
    const auto music = findMusic (a);
    juce::AudioBuffer<float> buf;
    double sr = 0;
    if (! music.existsAsFile() || ! acoustics::Export::readAudio (music, buf, sr))
    {
        std::printf ("Cannot read music file '%s' (use --music <file>)\n", music.getFullPathName().toRawUTF8());
        return 1;
    }
    const double seconds = arg (a, "--seconds", "60").getDoubleValue();
    const int len = seconds > 0 ? juce::jmin (buf.getNumSamples(), (int) (seconds * sr)) : buf.getNumSamples();
    std::vector<float> inL (buf.getReadPointer (0), buf.getReadPointer (0) + len);
    std::vector<float> inR (buf.getReadPointer (buf.getNumChannels() > 1 ? 1 : 0), buf.getReadPointer (buf.getNumChannels() > 1 ? 1 : 0) + len);
    // short fades so excerpts do not click
    const int fade = juce::jmin (len / 4, (int) (0.05 * sr));
    for (int i = 0; i < fade; ++i)
    {
        const float g = (float) i / fade;
        inL[(size_t) i] *= g; inR[(size_t) i] *= g;
        inL[(size_t) (len - 1 - i)] *= g; inR[(size_t) (len - 1 - i)] *= g;
    }

    const auto out = juce::File::getCurrentWorkingDirectory().getChildFile (arg (a, "--out", "output"));
    out.createDirectory();
    const juce::String ext = arg (a, "--format", "flac");
    const bool analyse = ! a.contains ("--no-analysis");
    const juce::String only = arg (a, "--only", "");
    const double lenS = len / sr;
    const double segLen = juce::jmin (arg (a, "--segment-len", "10").getDoubleValue(), lenS);
    const double segStart = juce::jlimit (0.0, juce::jmax (0.0, lenS - segLen), arg (a, "--segment", "20").getDoubleValue());
    std::printf ("Music: %s (%.1f s used, %.0f Hz)\nOutput: %s\n", music.getFileName().toRawUTF8(), lenS, sr,
                 out.getFullPathName().toRawUTF8());
    acoustics::Export::writeAudio (out.getChildFile ("00 - Dry reference." + ext), { inL, inR }, sr, 16);

    demofig::DryAnalysis dry;
    if (analyse)
    {
        const Channels d { inL, inR };
        dry.spec = logSpectrogram (d, sr, segStart, segLen);
        dry.ltas = averageSpectrumDb (d, sr);
        dry.frames = octaveBandFrames (d, sr);
        demofig::savePng (demofig::drySpectrogramFigure (dry, "Dry reference, " + juce::String (segStart, 0) + "-" + juce::String (segStart + segLen, 0) + " s"),
                          out.getChildFile ("00 - Dry reference spectrogram.png"));
    }

    juce::String index = "preset,listener,file,receiver,T20_1k_s,Eyring_1k_s,schroeder_hz,peak_scale_db\n";
    juce::String csv = "preset,listener,quantity";
    for (auto* l : kBandLabels) csv << "," << l;
    csv << ",STI,broadband_gain_db,lag_ms\n";
    std::vector<demofig::SeatAnalysis> summary;

    IRSynthesizer synth;
    int presetNo = 0;
    for (auto& name : factoryPresetNames())
    {
        ++presetNo;
        if (only.isNotEmpty() && ! only.equalsIgnoreCase (juce::String (name))) continue;
        RoomModel room = makeFactoryPreset (name);
        SimSettings st = room.settings;
        if (a.contains ("--quality")) st.rayCount = rayCountFor (qualityFrom (arg (a, "--quality", "draft")));
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto sim = simulateRoom (room, &st);
        const auto folder = out.getChildFile (juce::String (presetNo).paddedLeft ('0', 2) + " - " + acoustics::PresetLibrary::safeFileName (name));
        folder.createDirectory();

        // synthesise every seat first (the synthesiser is not re-entrant), then convolve in parallel
        std::vector<TrueStereoIR> irs;
        std::vector<std::vector<float>> omniIrs;
        std::vector<double> t20;
        for (int li = 0; li < sim->numListeners; ++li)
        {
            SynthParams sp;
            sp.sampleRate = sr;
            sp.listener = li;
            sp.mode = ReceiverMode::Binaural;
            const auto res = synth.synthesize (*sim, room, sp);
            irs.push_back (mixTrueStereo (res, room, {}));
            sp.mode = ReceiverMode::Omni;
            omniIrs.push_back (mixAllSpeakers (synth.synthesize (*sim, room, sp), {})[0]);
            t20.push_back (computeMetrics (omniIrs.back(), sr).t20[4]);
        }
        // one loudness normalisation per preset (from the first seat) keeps seat-to-seat level differences
        const double norm = irs.empty() ? 1.0 : normalisationGain (irs.front());

        std::vector<std::array<std::vector<float>, 2>> wet (irs.size());
        parallelFor ((int) irs.size(), [&] (int i) { wet[(size_t) i] = convolveTrueStereo (inL, inR, irs[(size_t) i], norm); });

        std::vector<juce::String> fileBase;
        for (size_t li = 0; li < wet.size(); ++li)
        {
            auto& w = wet[li];
            float peak = 0;
            for (auto& ch : w) for (float v : ch) peak = std::max (peak, std::abs (v));
            double scaleDb = 0;
            if (peak > 0.95f)
            {
                const float g = 0.95f / peak;
                for (auto& ch : w) for (auto& v : ch) v *= g;
                scaleDb = juce::Decibels::gainToDecibels ((double) g);
            }
            const auto& lname = room.listeners[li].name;
            fileBase.push_back (juce::String ((int) li + 1) + " - " + acoustics::PresetLibrary::safeFileName (juce::String (lname)));
            const juce::String fname = fileBase.back() + " (binaural)." + ext;
            acoustics::Export::writeAudio (folder.getChildFile (fname), { w[0], w[1] }, sr, 16);
            index << "\"" << name << "\",\"" << lname << "\",\"" << folder.getFileName() << "/" << fname << "\",binaural,"
                  << juce::String (t20[li], 3) << "," << juce::String (sim->eyringT60[4], 3) << ","
                  << juce::String (sim->schroederFrequency, 0) << "," << juce::String (scaleDb, 1) << "\n";
        }

        if (analyse)
        {
            std::vector<demofig::SeatAnalysis> seats (wet.size());
            parallelFor ((int) wet.size(), [&] (int i)
            {
                auto& s = seats[(size_t) i];
                const Channels w { wet[(size_t) i][0], wet[(size_t) i][1] };
                s.room = juce::String (name);
                s.seat = juce::String (room.listeners[(size_t) i].name);
                s.segStartS = segStart;
                s.segLenS = segLen;
                s.wetSpec = logSpectrogram (w, sr, segStart, segLen + 0.2);
                s.ltasWet = averageSpectrumDb (w, sr);
                s.wetFrames = octaveBandFrames (w, sr);
                s.cmp = compareDryWet (dry.frames, s.wetFrames);
                s.speech = speechTransmission (omniIrs[(size_t) i], sr);
                s.metrics = computeMetrics (omniIrs[(size_t) i], sr);
                s.irResponse = magnitudeResponseDb (omniIrs[(size_t) i], sr, 20, 20000, 24, 1.0 / 6.0);
            });
            for (size_t i = 0; i < seats.size(); ++i)
            {
                auto& s = seats[i];
                demofig::savePng (demofig::seatFigure (dry, s), folder.getChildFile (fileBase[i] + " - analysis.png"));
                auto row = [&] (const char* q, const BandArray& v, int decimals)
                {
                    csv << "\"" << s.room << "\",\"" << s.seat << "\"," << q;
                    for (double x : v) csv << "," << (std::isfinite (x) ? juce::String (x, decimals) : juce::String());
                    csv << "," << juce::String (s.speech.sti, 3) << "," << juce::String (s.cmp.broadbandGainDb, 2) << ","
                        << juce::String (s.cmp.lagS * 1000.0, 0) << "\n";
                };
                row ("tonal_change_db", s.cmp.levelChangeDb, 2);
                row ("modulation_kept", s.cmp.modulationRetained, 3);
                row ("envelope_correlation", s.cmp.envelopeCorrelation, 3);
                row ("mti_ir", s.speech.mti, 3);
                row ("t20_s", s.metrics.t20, 3);
                row ("edt_s", s.metrics.edt, 3);
                row ("c80_db", s.metrics.c80, 2);
                // keep the summary light: drop the big per-seat buffers
                s.wetSpec = {};
                s.wetFrames = {};
                summary.push_back (std::move (s));
            }
        }
        std::printf ("  %-28s %d seats  T20(1k) %.3f s  (%.1f s)\n", name.c_str(), (int) wet.size(),
                     t20.empty() ? 0.0 : t20.front(), (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0);
        for (auto& s : summary)
            if (s.room == juce::String (name))
            {
                std::printf ("      %-22s tonal 63/125/1k/8k %+5.1f %+5.1f %+5.1f %+5.1f dB | mod kept 125/1k %3.0f%% %3.0f%% | STI %.2f\n",
                             s.seat.toRawUTF8(), s.cmp.levelChangeDb[0], s.cmp.levelChangeDb[1], s.cmp.levelChangeDb[4], s.cmp.levelChangeDb[7],
                             100 * s.cmp.modulationRetained[1], 100 * s.cmp.modulationRetained[4], s.speech.sti);
            }
    }
    out.getChildFile ("index.csv").replaceWithText (index);
    if (analyse)
    {
        out.getChildFile ("analysis.csv").replaceWithText (csv);
        demofig::savePng (demofig::summaryFigure (summary), out.getChildFile ("00 - Summary.png"));
    }
    out.getChildFile ("README.txt").replaceWithText (
        "Acoustic Space demo renders\n"
        "===========================\n"
        "Source: " + music.getFileName() + " (first " + juce::String (lenS, 1) + " s; use --seconds 0 for the full track)\n\n"
        "Each folder is one factory room preset; each file is the music played through that room's speakers\n"
        "and heard at one listener seat with the binaural (Brown & Duda spherical head) receiver - use headphones.\n"
        "Levels are loudness-normalised once per preset, so seat-to-seat level differences are preserved;\n"
        "files whose peak exceeded -0.4 dBFS were scaled down (see peak_scale_db in index.csv).\n"
        "'00 - Dry reference' is the unprocessed excerpt for A/B comparison.\n\n"
        "Analysis (per seat '<seat> - analysis.png', all seats in '00 - Summary.png' and analysis.csv):\n"
        "  - spectrograms of a " + juce::String (segLen, 0) + " s segment (from " + juce::String (segStart, 0) + " s): dry, through the room, and the difference\n"
        "    (orange = energy the room added: reverberation filling gaps, boundary/modal boost; cyan = removed)\n"
        "  - octave-band power vs time for 125 Hz and 2 kHz (dry vs room): smoothing of the envelope = smear\n"
        "  - long-term spectrum and per-octave tonal change (broadband gain removed)\n"
        "  - modulation kept: how much of the music's band envelope fluctuation survives (100% = untouched);\n"
        "    MTI/STI: modulation transfer from the omni IR (Houtgast & Steeneken; IEC 60268-16, noise-free)\n");
    std::printf ("Wrote %s\n", out.getFullPathName().toRawUTF8());
    return 0;
}

// ---------------------------------------------------------------------------------------------
int cmdMaterials (const juce::StringArray& a)
{
    const auto dir = outDir (a);
    const auto& lib = builtInMaterials();

    // band table
    juce::String t = "id,name,category,method,incidence,thickness_mm,density_kg_m3";
    for (auto* l : kBandLabels) t << ",a" << l;
    t << ",doi,source\n";
    for (auto& m : lib)
    {
        t << m.id << ",\"" << m.name << "\"," << m.category << "," << toString (m.method) << "," << toString (m.incidence)
          << "," << m.thicknessMm << "," << m.densityKgM3;
        for (int b = 0; b < kNumBands; ++b) t << "," << juce::String (m.absorption[(size_t) b], 4) << (m.measured[(size_t) b] ? "" : "*");
        t << "," << m.doi << ",\"" << juce::String (m.source).replace ("\"", "'") << "\"\n";
    }
    dir.getChildFile ("materials_bands.csv").replaceWithText (t);

    // interpolated curves (1/12 octave) for plotting
    std::vector<std::vector<double>> cols;
    juce::StringArray header { "freq_hz" };
    std::vector<double> freqs;
    for (double f = 50; f <= 10000; f *= std::pow (2.0, 1.0 / 12.0)) freqs.push_back (f);
    cols.push_back (freqs);
    for (auto& m : lib)
    {
        header.add (m.id);
        std::vector<double> c;
        for (double f : freqs) c.push_back (interpolateLogFreq (m.absorption, f));
        cols.push_back (c);
    }
    acoustics::Export::writeCsv (dir.getChildFile ("material_curves.csv"), header, cols);

    // physics models vs measured (Smardzewski T17)
    models::AttenboroughParams t17;   // 220 kg/m^3, 28 mm
    const auto att = models::evaluate ([&] (double f) { return models::attenborough (f, t17); }, 50, 10000, 160);
    const auto db1 = models::evaluate ([] (double f) { return models::delanyBazley (f, 10000.0, 0.05); }, 50, 10000, 160);
    const auto db2 = models::evaluate ([] (double f) { return models::delanyBazley (f, 10000.0, 0.10); }, 50, 10000, 160);
    acoustics::Export::writeCsv (dir.getChildFile ("model_curves.csv"),
        { "freq_hz", "attenborough_T17_normal", "attenborough_T17_random", "delany_bazley_50mm_normal", "delany_bazley_50mm_random",
          "delany_bazley_100mm_normal", "delany_bazley_100mm_random" },
        { att.frequencies, att.alphaNormal, att.alphaRandom, db1.alphaNormal, db1.alphaRandom, db2.alphaNormal, db2.alphaRandom });

    std::printf ("Wrote materials_bands.csv, material_curves.csv, model_curves.csv to %s\n", dir.getFullPathName().toRawUTF8());
    std::printf ("Attenborough T17 (normal incidence) at band centres vs measured:\n");
    const auto* meas = findBuiltInMaterial ("wood_tube_particleboard");
    for (int b = 1; b < 7; ++b)
        std::printf ("  %5s Hz  model %.2f   measured %.2f\n", kBandLabels[(size_t) b],
                     models::alphaNormal (models::attenborough (kBandCentres[(size_t) b], t17)), meas->absorption[(size_t) b]);
    return 0;
}

// ---------------------------------------------------------------------------------------------
// Speaker-boundary interference (SBIR) experiments.
//  A) half-space: one rigid wall, everything else anechoic, raw omni driver at distance d from the
//     wall, listener 3 m further along the wall normal -> first notch exactly at c/(4d) and +6 dB
//     (pressure doubling) boundary gain as f -> 0 when d << wavelength (here 20 log10(1 + r/(r+2d))).
//  B) studio: the factory studio's subwoofer moved to distance d from the front wall, crossover
//     removed so the notch is visible; all other walls and room modes interact with it.
namespace
{
double findNotch (const Curve& mag, double fLo, double fHi)
{
    double best = 1e9, fBest = 0;
    for (size_t i = 0; i < mag.x.size(); ++i)
        if (mag.x[i] >= fLo && mag.x[i] <= fHi && mag.y[i] < best) { best = mag.y[i]; fBest = mag.x[i]; }
    return fBest;
}
}

int cmdSbir (const juce::StringArray& a)
{
    const auto dir = outDir (a);
    const double ds[] = { 0.15, 0.30, 0.60, 1.00, 1.50 };
    IRSynthesizer synth;

    // ---- A) half-space ----
    {
        std::vector<std::vector<double>> cols;
        juce::StringArray header { "freq_hz" };
        std::printf ("A) Half-space (one rigid wall), listener 3 m in front of the source:\n");
        std::printf ("   d [m]   predicted c/(4d) [Hz]   simulated notch [Hz]   LF gain [dB] (theory)\n");
        for (double d : ds)
        {
            RoomModel m;
            Material absorber; absorber.id = "absorber"; absorber.absorption = bandsFill (1.0); absorber.scattering = bandsFill (0.0);
            Material rigid;    rigid.id = "rigid";       rigid.absorption = bandsFill (0.0);    rigid.scattering = bandsFill (0.0);
            m.materials = { absorber, rigid };
            m.scene.solids.push_back (makeBox ("Half space", SolidRole::Shell, { 0, 0, 0 }, { 40, 40, 40 },
                                               { "absorber", "absorber", "absorber", "absorber", "rigid", "absorber" }));
            Speaker spk;
            spk.id = "src"; spk.name = "Raw driver"; spk.radiusM = 0.0005; spk.position = { 20, d, 20 };
            m.speakers = { spk };
            Listener l; l.position = { 20, d + 3.0, 20 };
            m.listeners = { l };
            m.settings.rayCount = 0;
            m.settings.maxTimeS = 0.3;
            auto sim = simulateRoom (m);
            SynthParams sp;
            sp.mode = ReceiverMode::Omni;
            const auto out = mixAllSpeakers (synth.synthesize (*sim, m, sp), {});
            const auto mag = magnitudeResponseDb (out[0], 48000.0, 20, 2000, 96);
            if (cols.empty()) cols.push_back (mag.x);
            cols.push_back (mag.y);
            header.add ("halfspace_d_" + juce::String (d, 2) + "m");
            const double pred = kSpeedOfSound / (4 * d);
            const double notch = findNotch (mag, pred * 0.6, pred * 1.4);
            const double lf = mag.y[0] - 20.0 * std::log10 (1.0 / 3.0);
            const double theory = 20.0 * std::log10 (1.0 + 3.0 / (3.0 + 2.0 * d));
            std::printf ("   %4.2f    %8.1f                 %8.1f              %+5.2f (%+5.2f)\n", d, pred, notch, lf, theory);
        }
        acoustics::Export::writeCsv (dir.getChildFile ("sbir_halfspace.csv"), header, cols);
    }

    // ---- B) studio ----
    {
        RoomModel base = makeFactoryPreset ("Recording Studio");
        std::vector<std::vector<double>> cols;
        juce::StringArray header { "freq_hz" };
        std::printf ("B) Studio: subwoofer (crossover removed) moved away from the front wall, response at the mix position\n");
        for (double d : ds)
        {
            RoomModel m = base;
            for (auto& sp : m.speakers)
                if (sp.type == SpeakerType::Subwoofer) { sp.position.y = 5.0 - d; sp.lowPassHz = 0; sp.highPassHz = 0; }
            SimSettings st = m.settings;
            st.rayCount = 20000;
            auto sim = simulateRoom (m, &st);
            SynthParams sp;
            sp.mode = ReceiverMode::Omni;
            MixSettings mix;
            for (auto& s : m.speakers) mix.speakerGains.push_back (s.type == SpeakerType::Subwoofer ? 1.0 : 0.0);
            const auto out = mixAllSpeakers (synth.synthesize (*sim, m, sp), mix);
            const auto mag = magnitudeResponseDb (out[0], 48000.0, 20, 1000, 96, 1.0 / 24.0);
            if (cols.empty()) cols.push_back (mag.x);
            cols.push_back (mag.y);
            header.add ("studio_d_" + juce::String (d, 2) + "m");
            const double pred = kSpeedOfSound / (4 * d);
            std::printf ("   d = %.2f m: c/(4d) = %5.0f Hz, deepest dip within +-40%% at %5.0f Hz\n", d, pred, findNotch (mag, pred * 0.6, pred * 1.4));
        }
        acoustics::Export::writeCsv (dir.getChildFile ("sbir_studio_sub_distance.csv"), header, cols);
    }
    std::printf ("Wrote sbir_halfspace.csv and sbir_studio_sub_distance.csv to %s\n", dir.getFullPathName().toRawUTF8());
    return 0;
}

// ---------------------------------------------------------------------------------------------
// paths: what one seat actually receives - the direct sound of every speaker (distance, angle,
// per-ear delay and level = ITD / ILD), the strongest early reflections (via which surfaces), and
// the direct / early / late energy split per octave (omni), i.e. where "clarity" comes from.
int cmdPaths (const juce::StringArray& a)
{
    if (a.size() < 2) { std::printf ("usage: roomcli paths <preset|file> [--seat N|name] [--top 20] [--quality q]\n"); return 1; }
    RoomModel room;
    if (! loadRoom (a[1], room)) return 1;
    SimSettings st = room.settings;
    if (a.contains ("--quality")) st.rayCount = rayCountFor (qualityFrom (arg (a, "--quality", "draft")));
    if (a.contains ("--scattering"))
        for (auto& solid : room.scene.solids)
            for (auto& f : solid.faces) f.scatteringOverride = arg (a, "--scattering", "0.1").getDoubleValue();
    auto sim = simulateRoom (room, &st);
    for (auto& w : sim->warnings) std::printf ("WARNING: %s\n", w.c_str());
    int li = 0;
    const auto seatArg = arg (a, "--seat", "1");
    if (seatArg.containsOnly ("0123456789")) li = juce::jlimit (0, sim->numListeners - 1, seatArg.getIntValue() - 1);
    else
        for (int i = 0; i < sim->numListeners; ++i)
            if (juce::String (room.listeners[(size_t) i].name).containsIgnoreCase (seatArg)) { li = i; break; }
    const int top = arg (a, "--top", "20").getIntValue();
    const auto& L = room.listeners[(size_t) li];
    std::printf ("%s - seat '%s' at (%.2f, %.2f, %.2f) m, facing %.0f deg\n", room.name.c_str(), L.name.c_str(),
                 L.position.x, L.position.y, L.position.z, L.yawDeg);
    {
        const auto plan = planGeneralIsm (sim->mesh, st);
        int minor = 0;
        for (auto f : plan.minor) minor += f ? 1 : 0;
        std::printf ("%d solids (%d obstacles), %d surfaces: %d large (ISM order %d), %d small (order %d)\n",
                     (int) room.scene.solids.size(), (int) room.scene.solids.size() - 1, (int) sim->mesh.surfaces.size(),
                     (int) sim->mesh.surfaces.size() - minor, plan.order, minor, plan.minorOrder);
    }

    auto surfName = [&] (int s) { return s >= 0 && s < (int) sim->mesh.surfaces.size() ? sim->mesh.surfaces[(size_t) s].name : std::string ("?"); };
    auto db = [] (double x) { return x > 1e-12 ? 20.0 * std::log10 (x) : -240.0; };
    const int show[4] = { 1, 4, 6, 7 };   // 125 Hz, 1 kHz, 4 kHz, 8 kHz

    for (int s = 0; s < sim->numSpeakers; ++s)
    {
        const auto& spk = room.speakers[(size_t) s];
        const auto& pr = sim->pair (s, li);
        const SoundPath* direct = nullptr;
        for (auto& p : pr.paths) if (p.order == 0) direct = &p;
        std::printf ("\n== %s (%s)\n", spk.name.c_str(), toString (spk.routing));
        if (direct == nullptr) { std::printf ("   direct sound BLOCKED\n"); }
        double refAmp = 0;
        if (direct != nullptr)
        {
            double az, el;
            azElFromDir (direct->arrival, az, el);
            double rel = std::fmod (az - L.yawDeg + 540.0, 360.0) - 180.0;
            const double offAxis = radToDeg (std::acos (std::clamp (dot (normalize (L.position - spk.position), spk.aim()), -1.0, 1.0)));
            EarGain eg[2];
            receiverResponse (ReceiverMode::Binaural, L.position, L.yawDeg, *direct, eg);
            refAmp = direct->amplitude[4];
            std::printf ("   direct: %.3f m, %.3f ms, from az %+.1f el %+.1f deg (re head), %.1f deg off the speaker axis\n",
                         direct->distanceM, direct->delayS * 1000, rel, el, offAxis);
            std::printf ("   level re 1 m on-axis   125 %+5.1f  1k %+5.1f  4k %+5.1f  8k %+5.1f dB\n",
                         db (direct->amplitude[1]), db (direct->amplitude[4]), db (direct->amplitude[6]), db (direct->amplitude[7]));
            std::printf ("   ears: ITD (L-R) %+.3f ms;  ILD L-R  125 %+5.1f  1k %+5.1f  4k %+5.1f  8k %+5.1f dB\n",
                         (eg[0].delayOffsetS - eg[1].delayOffsetS) * 1000,
                         db (eg[0].gain[1] / eg[1].gain[1]), db (eg[0].gain[4] / eg[1].gain[4]),
                         db (eg[0].gain[6] / eg[1].gain[6]), db (eg[0].gain[7] / eg[1].gain[7]));
            std::printf ("   ear gain re diffuse field: L 1k %+5.1f 8k %+5.1f | R 1k %+5.1f 8k %+5.1f dB\n",
                         db (eg[0].gain[4]), db (eg[0].gain[7]), db (eg[1].gain[4]), db (eg[1].gain[7]));
        }
        std::vector<const SoundPath*> early;
        for (auto& p : pr.paths) if (p.order > 0) early.push_back (&p);
        std::sort (early.begin(), early.end(), [] (auto* x, auto* y) { return x->amplitude[4] > y->amplitude[4]; });
        std::printf ("   strongest reflections (%d of %d):  delay re direct, level re direct at 125 / 1k / 4k / 8k\n",
                     std::min (top, (int) early.size()), (int) early.size());
        for (int i = 0; i < std::min (top, (int) early.size()); ++i)
        {
            const auto* p = early[(size_t) i];
            std::string via;
            for (int v : p->via) if (v >= 0) via += (via.empty() ? "" : " > ") + surfName (v);
            const double t0 = direct ? direct->delayS : 0.0;
            const double r0 = refAmp > 0 ? refAmp : 1.0;
            std::printf ("   %+7.2f ms  o%d ", (p->delayS - t0) * 1000, p->order);
            for (int b : show) std::printf (" %+6.1f", db (p->amplitude[(size_t) b] / (direct ? direct->amplitude[(size_t) b] : r0)));
            std::printf ("   %s\n", via.c_str());
        }
    }

    // energy split at the seat, first speaker alone (omni receiver; with two speakers an omni at the
    // exact centre would show their comb filter instead of the room)
    IRSynthesizer synth;
    SynthParams sp;
    sp.listener = li;
    sp.mode = ReceiverMode::Omni;
    const auto res = synth.synthesize (*sim, room, sp);
    MixSettings dOnly; dOnly.earlyGain = 0; dOnly.lateGain = 0;
    MixSettings eOnly; eOnly.directGain = 0; eOnly.lateGain = 0;
    MixSettings lOnly; lOnly.directGain = 0; lOnly.earlyGain = 0;
    for (auto* m : { &dOnly, &eOnly, &lOnly })
        for (int s = 0; s < sim->numSpeakers; ++s) m->speakerGains.push_back (s == 0 ? 1.0 : 0.0);
    auto d = mixAllSpeakers (res, dOnly)[0], e = mixAllSpeakers (res, eOnly)[0], l = mixAllSpeakers (res, lOnly)[0];
    const size_t n = std::max ({ d.size(), e.size(), l.size() });
    for (auto* x : { &d, &e, &l }) x->resize (n, 0.0f);   // same FFT resolution for all three
    auto bandEnergy = [&] (const std::vector<float>& x)
    {
        BandArray out {};
        const auto bands = splitIntoBands (x, sp.sampleRate);
        for (int b = 0; b < kNumBands; ++b) out[(size_t) b] = signalEnergy (bands[(size_t) b]);
        return out;
    };
    const auto Ed = bandEnergy (d), Ee = bandEnergy (e), El = bandEnergy (l);
    std::printf ("\nEnergy at the seat from '%s' alone (omni), dB re its direct sound:\n"
                 "  band   early   late   direct-to-reflected\n", room.speakers.front().name.c_str());
    for (int b = 0; b < kNumBands; ++b)
    {
        auto r = [&] (double x) { return Ed[(size_t) b] > 0 && x > 0 ? 10.0 * std::log10 (x / Ed[(size_t) b]) : -99.0; };
        std::printf ("  %-5s %+6.1f %+6.1f   %+6.1f\n", kBandLabels[(size_t) b], r (Ee[(size_t) b]), r (El[(size_t) b]),
                     -r (Ee[(size_t) b] + El[(size_t) b]));
    }
    return 0;
}
} // namespace

int main (int argc, char* argv[])
{
    juce::StringArray a;
    for (int i = 1; i < argc; ++i) a.add (juce::String::fromUTF8 (argv[i]));

    if (a.isEmpty() || a[0] == "help" || a[0] == "--help")
    {
        std::printf ("roomcli list | export-factory <dir> | render <preset|file> [--out DIR] [--quality draft|normal|high] [--sr N]\n"
                     "        | materials [--out DIR] | sbir [--out DIR]\n"
                     "        | paths <preset|file> [--seat N|name] [--top 20] [--scattering s]\n"
                     "        | sweep [--out sweep_L_R_both.wav]\n"
                     "        | measure <recording> --preset <room> [--seat N|name] [--out DIR] [--quality q]\n"
                     "        | demo [--music test_music.mp3] [--out output] [--seconds 60|0=full] [--quality q] [--format flac|wav]\n");
        return 0;
    }
    if (a[0] == "list")
    {
        for (auto& n : factoryPresetNames()) std::printf ("%s\n", n.c_str());
        return 0;
    }
    if (a[0] == "export-factory")
    {
        const auto dir = juce::File::getCurrentWorkingDirectory().getChildFile (a.size() > 1 ? a[1] : "presets");
        for (auto& m : makeAllFactoryPresets())
        {
            juce::String err;
            const auto f = dir.getChildFile (acoustics::PresetLibrary::safeFileName (m.name) + ".room");
            std::printf ("%s %s\n", acoustics::RoomJson::save (m, f, err) ? "wrote" : "FAILED", f.getFullPathName().toRawUTF8());
        }
        return 0;
    }
    if (a[0] == "render") return cmdRender (a);
    if (a[0] == "materials") return cmdMaterials (a);
    if (a[0] == "sbir") return cmdSbir (a);
    if (a[0] == "paths") return cmdPaths (a);
    if (a[0] == "sweep") return measure::cmdSweep (a);
    if (a[0] == "measure") return measure::cmdMeasure (a);
    if (a[0] == "demo") return cmdDemo (a);
    std::printf ("Unknown command '%s'\n", a[0].toRawUTF8());
    return 1;
}
