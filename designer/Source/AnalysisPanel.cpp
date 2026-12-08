#include "AnalysisPanel.h"

using namespace acoustics::ui;

namespace
{
juce::String s (const std::string& x) { return juce::String::fromUTF8 (x.c_str()); }
const char* kViews[] = { "IR", "Energy decay", "Echo density", "RT60", "Response", "Modes" };

/** Downsample a signal for plotting: keep the extreme value per bucket. */
void decimate (const std::vector<float>& x, double fs, double tMax, std::vector<double>& tx, std::vector<double>& ty, int points = 2500)
{
    const size_t n = std::min (x.size(), (size_t) (tMax * fs));
    const size_t step = std::max<size_t> (1, n / (size_t) points);
    for (size_t i = 0; i < n; i += step)
    {
        float best = 0;
        for (size_t k = i; k < std::min (n, i + step); ++k) if (std::abs (x[k]) > std::abs (best)) best = x[k];
        tx.push_back ((double) i / fs);
        ty.push_back (best);
    }
}
} // namespace

AnalysisPanel::AnalysisPanel (RoomDocument& d) : doc (d)
{
    listenerBox.onChange = [this] { if (onListenerChanged) onListenerChanged (getListener()); recompute(); };
    speakerBox.onChange = [this] { recompute(); };
    addAndMakeVisible (listenerBox);
    addAndMakeVisible (speakerBox);
    for (int i = 0; i < 6; ++i)
    {
        auto* b = viewButtons.add (new juce::TextButton (kViews[i]));
        b->setClickingTogglesState (true);
        b->setRadioGroupId (501);
        b->onClick = [this, i] { showView (i); };
        addAndMakeVisible (b);
    }
    viewButtons[currentView]->setToggleState (true, juce::dontSendNotification);
    pin.onClick = [this] { plot.pinCurrent(); };
    clearPins.onClick = [this] { plot.clearPinned(); };
    auto saveTo = [this] (const juce::String& ext, std::function<void (const juce::File&)> fn)
    {
        const auto name = acoustics::PresetLibrary::safeFileName (juce::String (doc.room.name)) + "_" + kViews[currentView] + "." + ext;
        chooser = std::make_unique<juce::FileChooser> ("Export", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (name), "*." + ext);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [fn] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) fn (fc.getResult()); });
    };
    pngButton.onClick = [this, saveTo] { saveTo ("png", [this] (const juce::File& f) { plot.exportPng (f); }); };
    csvButton.onClick = [this, saveTo] { saveTo ("csv", [this] (const juce::File& f) { plot.exportCsv (f); }); };
    wavButton.onClick = [this] { exportWav(); };
    for (auto* b : { &pin, &clearPins, &pngButton, &csvButton, &wavButton }) addAndMakeVisible (b);
    addAndMakeVisible (plot);
    table.setMultiLine (true);
    table.setReadOnly (true);
    table.setFont (juce::Font (juce::FontOptions ("Consolas", 12.0f, juce::Font::plain)));
    addAndMakeVisible (table);
    roomStructureChanged();
}

AnalysisPanel::~AnalysisPanel() { pool.removeAllJobs (true, 5000); }

void AnalysisPanel::roomStructureChanged()
{
    const int l = listenerBox.getSelectedItemIndex(), sp = speakerBox.getSelectedItemIndex();
    listenerBox.clear (juce::dontSendNotification);
    for (int i = 0; i < (int) doc.room.listeners.size(); ++i) listenerBox.addItem (s (doc.room.listeners[(size_t) i].name), i + 1);
    listenerBox.setSelectedItemIndex (juce::jlimit (0, juce::jmax (0, listenerBox.getNumItems() - 1), l), juce::dontSendNotification);
    speakerBox.clear (juce::dontSendNotification);
    speakerBox.addItem ("All speakers", 1);
    for (int i = 0; i < (int) doc.room.speakers.size(); ++i) speakerBox.addItem (s (doc.room.speakers[(size_t) i].name), i + 2);
    speakerBox.setSelectedItemIndex (juce::jlimit (0, speakerBox.getNumItems() - 1, sp), juce::dontSendNotification);
}

void AnalysisPanel::simulationUpdated()
{
    roomStructureChanged();
    recompute();
}

void AnalysisPanel::recompute()
{
    if (! doc.simIsCurrent()) { refreshTable(); return; }
    auto sim = doc.sim;
    auto room = std::make_shared<rc::RoomModel> (doc.room);
    const int listener = getListener();
    const int speaker = speakerBox.getSelectedItemIndex() - 1;
    const int job = ++jobCounter;
    computing = true;
    refreshTable();

    pool.addJob ([safe = juce::Component::SafePointer<AnalysisPanel> (this), sim, room, listener, speaker, job]
    {
        auto res = std::make_shared<Result>();
        rc::IRSynthesizer synth;
        rc::SynthParams sp;
        sp.sampleRate = 48000;
        sp.listener = listener;
        rc::MixSettings mix;
        for (int i = 0; i < (int) room->speakers.size(); ++i) mix.speakerGains.push_back (speaker < 0 || speaker == i ? 1.0 : 0.0);
        sp.mode = rc::ReceiverMode::Omni;
        const auto omni = synth.synthesize (*sim, *room, sp);
        res->omni = rc::mixAllSpeakers (omni, mix)[0];
        res->lateT60 = omni.lateT60;
        sp.mode = rc::ReceiverMode::Binaural;
        res->ears = rc::mixAllSpeakers (synth.synthesize (*sim, *room, sp), mix);
        res->metrics = rc::computeMetrics (res->omni, sp.sampleRate);
        res->fs = sp.sampleRate;
        res->label = (listener < (int) room->listeners.size() ? s (room->listeners[(size_t) listener].name) : juce::String())
                     + (speaker < 0 ? juce::String (", all speakers") : ", " + s (room->speakers[(size_t) speaker].name));
        juce::MessageManager::callAsync ([safe, res, sim, job]
        {
            if (safe == nullptr || job != safe->jobCounter.load()) return;
            safe->result = res;
            safe->resultSim = sim;
            safe->computing = false;
            safe->refreshPlot();
            safe->refreshTable();
        });
    });
}

void AnalysisPanel::showView (int v)
{
    currentView = v;
    refreshPlot();
}

void AnalysisPanel::refreshPlot()
{
    plot.clearSeries();
    plot.setCategories ({});
    plot.setNote ({});
    if (result == nullptr || resultSim == nullptr) { plot.setTitle ("Run a simulation (toolbar)"); return; }
    const auto& r = *result;
    const auto& sim = *resultSim;
    double tEnd = 0.1;
    for (double t : r.lateT60) tEnd = std::max (tEnd, t);
    tEnd = std::min (tEnd * 1.2, (double) r.omni.size() / r.fs);

    switch (currentView)
    {
        case 0:
        {
            plot.setTitle ("Impulse response (omni) - " + r.label);
            plot.setLogX (false);
            plot.setXRange (0, std::min (tEnd, 0.6));
            plot.setAutoY (true, 0.01);
            plot.setAxisLabels ("Time [s]", "Pressure re 1 m");
            PlotComponent::Series sr;
            sr.name = "omni";
            sr.width = 1.0f;
            decimate (r.omni, r.fs, std::min (tEnd, 0.6), sr.x, sr.y);
            plot.addSeries (sr);
            break;
        }
        case 1:
        {
            plot.setTitle ("Energy decay curves (Schroeder integration, octave bands) - " + r.label);
            plot.setLogX (false);
            plot.setXRange (0, tEnd);
            plot.setYRange (-70, 0);
            plot.setAxisLabels ("Time [s]", "dB");
            const auto bands = rc::splitIntoBands (r.omni, r.fs, true);
            for (int b = 1; b < 7; ++b)
            {
                const auto edc = rc::edcCurve (bands[(size_t) b], r.fs, 1500);
                PlotComponent::Series sr;
                sr.name = juce::String (rc::kBandLabels[(size_t) b]) + " Hz";
                sr.colour = colours::series (b - 1);
                sr.x = edc.x;
                sr.y = edc.y;
                plot.addSeries (sr);
            }
            break;
        }
        case 2:
        {
            plot.setTitle ("Normalised echo density (Abel & Huang; 25 ms window as in Ewert et al. 2025)");
            plot.setLogX (false);
            plot.setXRange (0, std::min (tEnd, 0.5));
            plot.setYRange (0, 1.3);
            plot.setAxisLabels ("Time [s]", "echo density");
            const auto ed = rc::echoDensityProfile (r.omni, r.fs);
            PlotComponent::Series sr;
            sr.name = "simulated (Gaussian late carrier)";
            sr.x = ed.x;
            sr.y = ed.y;
            plot.addSeries (sr);
            plot.setNote ("1.0 = Gaussian-like (fully diffuse). Early part < 1 = sparse specular reflections.");
            break;
        }
        case 3:
        {
            plot.setTitle ("Reverberation time per octave band");
            juce::StringArray cats;
            for (auto* l : rc::kBandLabels) cats.add (l);
            plot.setCategories (cats);
            plot.setAutoY (true, 0.1);
            plot.setAxisLabels ("Octave band [Hz]", "T [s]");
            auto add = [&] (const juce::String& name, const rc::BandArray& v, int colour)
            {
                PlotComponent::Series sr;
                sr.name = name;
                sr.colour = colours::series (colour);
                for (int b = 0; b < rc::kNumBands; ++b) { sr.x.push_back (b); sr.y.push_back (v[(size_t) b]); }
                plot.addSeries (sr);
            };
            add ("T20 (simulated IR)", r.metrics.t20, 0);
            add ("T30 (simulated IR)", r.metrics.t30, 6);
            add ("Sabine", sim.sabineT60, 1);
            add ("Eyring", sim.eyringT60, 2);
            for (auto& ref : doc.room.references)
            {
                rc::BandArray v;
                v.fill (std::nan (""));
                for (size_t i = 0; i < ref.frequencies.size(); ++i) v[(size_t) rc::nearestBand (ref.frequencies[i])] = ref.values[i];
                add ("Measured " + s (ref.metric) + " (reference)", v, 3);
            }
            break;
        }
        case 4:
        {
            plot.setTitle ("Frequency response at the listener (1/12-octave smoothed) - " + r.label);
            plot.setLogX (true);
            plot.setXRange (20, 20000);
            plot.setAutoY (true, 20);
            plot.setAxisLabels ("Frequency [Hz]", "dB");
            const auto o = rc::magnitudeResponseDb (r.omni, r.fs, 20, 20000, 48, 1.0 / 12.0);
            const auto L = rc::magnitudeResponseDb (r.ears[0], r.fs, 20, 20000, 48, 1.0 / 12.0);
            const auto R = rc::magnitudeResponseDb (r.ears[1], r.fs, 20, 20000, 48, 1.0 / 12.0);
            PlotComponent::Series so { "omni (head centre)", o.x, o.y, colours::accent, 2.0f };
            PlotComponent::Series sl { "left ear", L.x, L.y, colours::series (1), 1.2f };
            PlotComponent::Series sR { "right ear", R.x, R.y, colours::series (2), 1.2f };
            plot.addSeries (so);
            plot.addSeries (sl);
            plot.addSeries (sR);
            plot.setNote ("Schroeder frequency " + juce::String ((int) sim.schroederFrequency) + " Hz: below it the response is modal.");
            break;
        }
        case 5:
        {
            plot.setTitle ("Low-frequency response and room modes");
            plot.setLogX (true);
            plot.setXRange (20, 400);
            plot.setAutoY (true, 20);
            plot.setAxisLabels ("Frequency [Hz]", "dB");
            const auto o = rc::magnitudeResponseDb (r.omni, r.fs, 20, 400, 96, 0.0);
            PlotComponent::Series so { "omni response (unsmoothed)", o.x, o.y, colours::accent, 1.6f };
            plot.addSeries (so);
            double top = -1e9;
            for (double v : o.y) top = std::max (top, v);
            if (sim.mesh.isShoebox)
            {
                const auto ext = sim.mesh.boundsMax - sim.mesh.boundsMin;
                const auto modes = rc::shoeboxModes (ext.x, ext.y, ext.z, 400);
                for (int k = 0; k < 3; ++k)
                {
                    const char* kind[] = { "axial", "tangential", "oblique" };
                    PlotComponent::Series m;
                    m.name = juce::String (kind[k]) + " modes";
                    m.colour = colours::series (k + 1);
                    m.markers = true;
                    m.line = false;
                    for (auto& md : modes)
                        if (juce::String (md.kind) == kind[k]) { m.x.push_back (md.frequency); m.y.push_back (top + 3 + 2 * k); }
                    plot.addSeries (m);
                }
                plot.setNote ("Analytic rectangular-room modes (markers) vs simulated response.");
            }
            else plot.setNote ("Non-rectangular room: analytic modes unavailable (an FDTD low-frequency solver is a planned extension).");
            break;
        }
        default: break;
    }
}

void AnalysisPanel::refreshTable()
{
    juce::String t;
    if (! doc.simIsCurrent())
    {
        table.setText (doc.sim == nullptr ? "No simulation yet - press Simulate." : "Room edited since the last simulation - press Simulate.", false);
        return;
    }
    const auto& sim = *doc.sim;
    t << doc.room.name << "   V = " << acoustics::Units::volume (sim.mesh.volume) << ",  S = " << acoustics::Units::area (sim.mesh.totalArea) << "\n";
    t << (sim.mesh.isShoebox ? juce::String ("Shoebox lattice ISM")
                         : "General ISM order " + juce::String (sim.ism.orderUsed)
                           + (sim.ism.minorSurfaces > 0 ? " (small faces " + juce::String (sim.ism.minorOrderUsed) + ")" : juce::String())) << ", "
      << sim.totalPaths << " paths, " << sim.rays.rays << " rays (" << juce::String (sim.rays.meanReflections, 1) << " refl. avg), "
      << juce::String (sim.computeSeconds, 2) << " s\n";
    t << "Schroeder frequency " << (int) sim.schroederFrequency << " Hz, receiver radius " << acoustics::Units::small (sim.receiverRadiusM) << "\n";
    for (auto& w : sim.warnings) t << "WARNING: " << s (w) << "\n";
    if (computing) t << "\n(computing impulse responses...)\n";
    if (result != nullptr)
    {
        const auto& m = result->metrics;
        rc::BandArray ref;
        ref.fill (std::nan (""));
        for (auto& rr : doc.room.references)
            if (rr.metric == "T20")
                for (size_t i = 0; i < rr.frequencies.size(); ++i) ref[(size_t) rc::nearestBand (rr.frequencies[i])] = rr.values[i];
        t << "\n" << result->label << "\n";
        t << "band   T20   T30   EDT   C80  D50  Sabin Eyrng refT20 errJND\n";
        auto f = [] (double v, int w, int d) { return std::isfinite (v) ? juce::String (v, d).paddedLeft (' ', w) : juce::String ("-").paddedLeft (' ', w); };
        for (int b = 0; b < rc::kNumBands; ++b)
        {
            const double jnd = std::isfinite (ref[(size_t) b]) ? rc::jndError (rc::Metric::T20, m.t20[(size_t) b], ref[(size_t) b]) : std::nan ("");
            t << juce::String (rc::kBandLabels[(size_t) b]).paddedRight (' ', 4) << f (m.t20[(size_t) b], 6, 3) << f (m.t30[(size_t) b], 6, 3)
              << f (m.edt[(size_t) b], 6, 3) << f (m.c80[(size_t) b], 6, 1) << f (m.d50[(size_t) b], 5, 2) << f (sim.sabineT60[(size_t) b], 6, 3)
              << f (sim.eyringT60[(size_t) b], 6, 3) << f (ref[(size_t) b], 7, 3) << f (jnd, 7, 1) << "\n";
        }
        t << "JND: 5 % for decay times (ISO 3382-1); error = (sim - ref) / JND (Autio et al. 2021).\n";
        for (auto& rr : doc.room.references) t << "Reference: " << s (rr.citation) << "\n";
    }
    table.setText (t, false);
}

void AnalysisPanel::exportWav()
{
    if (result == nullptr) return;
    auto res = result;
    const auto name = acoustics::PresetLibrary::safeFileName (juce::String (doc.room.name)) + "_IR.wav";
    chooser = std::make_unique<juce::FileChooser> ("Export IR (writes _omni and _binaural files)",
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (name), "*.wav");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode, [res] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == juce::File()) return;
        const auto stem = f.getFileNameWithoutExtension();
        acoustics::Export::writeWav (f.getSiblingFile (stem + "_omni.wav"), { res->omni }, res->fs, 24);
        acoustics::Export::writeWav (f.getSiblingFile (stem + "_binaural.wav"), { res->ears[0], res->ears[1] }, res->fs, 24);
    });
}

void AnalysisPanel::paint (juce::Graphics& g) { g.fillAll (colours::background); }

void AnalysisPanel::resized()
{
    auto r = getLocalBounds().reduced (6);
    auto top = r.removeFromTop (30);
    listenerBox.setBounds (top.removeFromLeft (200));
    top.removeFromLeft (6);
    speakerBox.setBounds (top.removeFromLeft (200));
    top.removeFromLeft (10);
    for (auto* b : viewButtons) { b->setBounds (top.removeFromLeft (98)); top.removeFromLeft (3); }
    for (auto* b : { &wavButton, &csvButton, &pngButton, &clearPins, &pin })
    {
        b->setBounds (top.removeFromRight (b == &clearPins ? 86 : 64));
        top.removeFromRight (3);
    }
    r.removeFromTop (6);
    table.setBounds (r.removeFromRight (540));
    r.removeFromRight (6);
    plot.setBounds (r);
}
