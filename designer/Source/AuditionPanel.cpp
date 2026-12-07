#include "AuditionPanel.h"

using namespace acoustics::ui;

AuditionPanel::AuditionPanel (RoomDocument& d) : doc (d)
{
    sourceBox.addItemList ({ "Audio file", "White noise", "Pink noise", "Sine", "Sweep 20 Hz - 20 kHz (8 s)" }, 1);
    sourceBox.setSelectedId (3, juce::dontSendNotification);
    sourceType = 2;
    sourceBox.onChange = [this] { sourceType = sourceBox.getSelectedItemIndex(); };
    addAndMakeVisible (sourceBox);

    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load audio", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) loadFile (fc.getResult()); });
    };
    playButton.setClickingTogglesState (true);
    playButton.onClick = [this]
    {
        playing = playButton.getToggleState();
        playButton.setButtonText (playing ? "Stop" : "Play");
    };
    bypass.onClick = [this] { bypassed = bypass.getToggleState(); };
    renderButton.onClick = [this] { renderToFile(); };
    deviceButton.onClick = [this]
    {
        auto* sel = new juce::AudioDeviceSelectorComponent (deviceManager, 0, 0, 2, 2, false, false, true, false);
        sel->setSize (500, 360);
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (sel);
        o.dialogTitle = "Audio device";
        o.dialogBackgroundColour = colours::panel;
        o.useNativeTitleBar = true;
        o.launchAsync();
    };
    for (auto* c : { (juce::Component*) &loadButton, (juce::Component*) &playButton, (juce::Component*) &bypass,
                     (juce::Component*) &renderButton, (juce::Component*) &deviceButton })
        addAndMakeVisible (c);

    freq.setSliderStyle (juce::Slider::LinearBar);
    freq.setRange (20.0, 2000.0, 0.1);
    freq.setSkewFactorFromMidPoint (150.0);
    freq.setValue (60.0, juce::dontSendNotification);
    freq.setTextValueSuffix (" Hz");
    freq.onValueChange = [this] { sineHz = (float) freq.getValue(); };
    level.setSliderStyle (juce::Slider::LinearBar);
    level.setRange (-48.0, 0.0, 0.1);
    level.setValue (-12.0, juce::dontSendNotification);
    level.setTextValueSuffix (" dB");
    level.onValueChange = [this] { gainLin = juce::Decibels::decibelsToGain ((float) level.getValue()); };
    gainLin = juce::Decibels::decibelsToGain (-12.0f);
    freqLabel.setText ("Sine frequency", juce::dontSendNotification);
    levelLabel.setText ("Level", juce::dontSendNotification);
    for (auto* c : { (juce::Component*) &freq, (juce::Component*) &level, (juce::Component*) &freqLabel, (juce::Component*) &levelLabel })
        addAndMakeVisible (c);

    const auto err = deviceManager.initialiseWithDefaultDevices (0, 2);
    statusText = err.isNotEmpty() ? "Audio device error: " + err : juce::String ("Simulate the room, then press Play (use headphones).");
    player.setSource (this);
    deviceManager.addAudioCallback (&player);
}

AuditionPanel::~AuditionPanel()
{
    deviceManager.removeAudioCallback (&player);
    player.setSource (nullptr);
    pool.removeAllJobs (true, 5000);
}

void AuditionPanel::setListener (int l)
{
    if (l == listener) return;
    listener = l;
    rebuildIR();
}

void AuditionPanel::simulationUpdated() { rebuildIR(); }

void AuditionPanel::rebuildIR()
{
    if (! doc.simIsCurrent()) return;
    auto sim = doc.sim;
    auto room = std::make_shared<rc::RoomModel> (doc.room);
    const int l = juce::jlimit (0, juce::jmax (0, (int) room->listeners.size() - 1), listener);
    const double sr = deviceSr;
    const int job = ++jobCounter;
    statusText = "Rendering binaural IR...";
    repaint();
    pool.addJob ([safe = juce::Component::SafePointer<AuditionPanel> (this), sim, room, l, sr, job]
    {
        rc::IRSynthesizer synth;
        rc::SynthParams sp;
        sp.sampleRate = sr;
        sp.listener = l;
        sp.mode = rc::ReceiverMode::Binaural;
        auto ir = rc::mixTrueStereo (synth.synthesize (*sim, *room, sp), *room, {});
        const double norm = rc::normalisationGain (ir);
        juce::MessageManager::callAsync ([safe, ir = std::move (ir), norm, job, room, l]() mutable
        {
            if (safe == nullptr || job != safe->jobCounter.load()) return;
            const int n = (int) ir.length();
            juce::AudioBuffer<float> a (2, n), b (2, n);
            for (int e = 0; e < 2; ++e)
            {
                a.copyFrom (e, 0, ir.ir[0][(size_t) e].data(), n);
                b.copyFrom (e, 0, ir.ir[1][(size_t) e].data(), n);
            }
            a.applyGain ((float) norm);
            b.applyGain ((float) norm);
            using C = juce::dsp::Convolution;
            safe->convL.loadImpulseResponse (std::move (a), ir.sampleRate, C::Stereo::yes, C::Trim::no, C::Normalise::no);
            safe->convR.loadImpulseResponse (std::move (b), ir.sampleRate, C::Stereo::yes, C::Trim::no, C::Normalise::no);
            safe->irReady = true;
            safe->statusText = "Ready: " + juce::String (room->name) + " at '" + juce::String (room->listeners[(size_t) l].name)
                               + "' (binaural, IR " + juce::String (n / ir.sampleRate, 2) + " s)";
            safe->repaint();
        });
    });
}

void AuditionPanel::loadFile (const juce::File& f)
{
    statusText = "Loading " + f.getFileName() + "...";
    repaint();
    const double target = deviceSr;
    pool.addJob ([safe = juce::Component::SafePointer<AuditionPanel> (this), f, target]
    {
        juce::AudioBuffer<float> in;
        double sr = 0;
        if (! acoustics::Export::readAudio (f, in, sr)) return;
        auto out = std::make_shared<juce::AudioBuffer<float>>();
        if (std::abs (sr - target) < 1.0) *out = in;
        else
        {
            const double ratio = sr / target;
            const int n = (int) (in.getNumSamples() / ratio);
            out->setSize (2, n);
            for (int c = 0; c < 2; ++c)
            {
                juce::LagrangeInterpolator interp;
                interp.process (ratio, in.getReadPointer (juce::jmin (c, in.getNumChannels() - 1)), out->getWritePointer (c), n);
            }
        }
        if (out->getNumChannels() == 1) { out->setSize (2, out->getNumSamples(), true); out->copyFrom (1, 0, *out, 0, 0, out->getNumSamples()); }
        juce::MessageManager::callAsync ([safe, out, f]
        {
            if (safe == nullptr) return;
            {
                const juce::SpinLock::ScopedLockType sl (safe->fileLock);
                safe->fileBuffer = out;
                safe->filePos = 0;
            }
            safe->fileName = f.getFileName();
            safe->sourceBox.setSelectedItemIndex (0);
            safe->statusText = "Loaded " + f.getFileName();
            safe->repaint();
        });
    });
}

void AuditionPanel::prepareToPlay (int block, double sr)
{
    const bool srChanged = std::abs (sr - deviceSr) > 1.0;
    deviceSr = sr;
    const juce::dsp::ProcessSpec spec { sr, (juce::uint32) block, 2 };
    convL.prepare (spec);
    convR.prepare (spec);
    wL.setSize (2, block);
    wR.setSize (2, block);
    if (srChanged)
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<AuditionPanel> (this)] { if (safe != nullptr) safe->rebuildIR(); });
}

float AuditionPanel::nextSourceSample (int channel)
{
    switch (sourceType.load())
    {
        case 1: return random.nextFloat() * 2.0f - 1.0f;
        case 2:
        {
            // Paul Kellet's pink noise filter (shared state; channel 1 reuses a fresh sample)
            const float w = random.nextFloat() * 2.0f - 1.0f;
            pink[0] = 0.99886f * pink[0] + w * 0.0555179f;
            pink[1] = 0.99332f * pink[1] + w * 0.0750759f;
            pink[2] = 0.96900f * pink[2] + w * 0.1538520f;
            pink[3] = 0.86650f * pink[3] + w * 0.3104856f;
            pink[4] = 0.55000f * pink[4] + w * 0.5329522f;
            pink[5] = -0.7616f * pink[5] - w * 0.0168980f;
            const float out = (pink[0] + pink[1] + pink[2] + pink[3] + pink[4] + pink[5] + pink[6] + w * 0.5362f) * 0.11f;
            pink[6] = w * 0.115926f;
            return out;
        }
        case 3:
        {
            if (channel == 0) phase += 2.0 * juce::MathConstants<double>::pi * sineHz.load() / deviceSr;
            return (float) std::sin (phase);
        }
        case 4:
        {
            constexpr double T = 8.0, f1 = 20.0, f2 = 20000.0;
            if (channel == 0)
            {
                sweepTime += 1.0 / deviceSr;
                if (sweepTime > T) sweepTime = 0;
                phase += 2.0 * juce::MathConstants<double>::pi * f1 * std::pow (f2 / f1, sweepTime / T) / deviceSr;
            }
            return (float) std::sin (phase) * 0.7f;
        }
        default: return 0.0f;
    }
}

void AuditionPanel::getNextAudioBlock (const juce::AudioSourceChannelInfo& info)
{
    auto* buf = info.buffer;
    const int n = info.numSamples;
    buf->clear (info.startSample, n);
    if (! playing.load() || buf->getNumChannels() < 2) return;
    if (wL.getNumSamples() < n) return;

    const float g = gainLin.load();
    if (sourceType.load() == 0)
    {
        const juce::SpinLock::ScopedTryLockType sl (fileLock);
        if (! sl.isLocked() || fileBuffer == nullptr) return;
        auto& fb = *fileBuffer;
        for (int i = 0; i < n; ++i)
        {
            if (filePos >= fb.getNumSamples()) filePos = 0;
            buf->setSample (0, info.startSample + i, fb.getSample (0, filePos) * g);
            buf->setSample (1, info.startSample + i, fb.getSample (juce::jmin (1, fb.getNumChannels() - 1), filePos) * g);
            ++filePos;
        }
    }
    else
    {
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c)
                buf->setSample (c, info.startSample + i, nextSourceSample (sourceType.load() == 3 || sourceType.load() == 4 ? c : 0) * g);
    }

    if (bypassed.load() || ! irReady.load()) return;

    for (int c = 0; c < 2; ++c)
    {
        wL.copyFrom (c, 0, *buf, 0, info.startSample, n);
        wR.copyFrom (c, 0, *buf, 1, info.startSample, n);
    }
    juce::dsp::AudioBlock<float> bl (wL.getArrayOfWritePointers(), 2, (size_t) n), br (wR.getArrayOfWritePointers(), 2, (size_t) n);
    convL.process (juce::dsp::ProcessContextReplacing<float> (bl));
    convR.process (juce::dsp::ProcessContextReplacing<float> (br));
    for (int c = 0; c < 2; ++c)
    {
        buf->copyFrom (c, info.startSample, wL, c, 0, n);
        buf->addFrom (c, info.startSample, wR, c, 0, n);
    }
}

void AuditionPanel::renderToFile()
{
    if (! doc.simIsCurrent()) { statusText = "Simulate first."; repaint(); return; }
    chooser = std::make_unique<juce::FileChooser> ("Render through the room",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (acoustics::PresetLibrary::safeFileName (juce::String (doc.room.name)) + "_audition.wav"), "*.wav");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& fc)
    {
        const auto out = fc.getResult();
        if (out == juce::File()) return;
        auto sim = doc.sim;
        auto room = std::make_shared<rc::RoomModel> (doc.room);
        std::shared_ptr<juce::AudioBuffer<float>> src;
        {
            const juce::SpinLock::ScopedLockType sl (fileLock);
            src = fileBuffer;
        }
        const int type = sourceType.load();
        const double sr = deviceSr;
        const float hz = sineHz.load();
        const int l = juce::jlimit (0, juce::jmax (0, (int) room->listeners.size() - 1), listener);
        statusText = "Rendering " + out.getFileName() + "...";
        repaint();
        pool.addJob ([safe = juce::Component::SafePointer<AuditionPanel> (this), sim, room, src, type, sr, hz, l, out]
        {
            std::vector<float> L, R;
            if (type == 0 && src != nullptr)
            {
                L.assign (src->getReadPointer (0), src->getReadPointer (0) + src->getNumSamples());
                R.assign (src->getReadPointer (1), src->getReadPointer (1) + src->getNumSamples());
            }
            else
            {
                const int n = (int) (8.0 * sr);
                juce::Random rnd (7);
                double ph = 0;
                for (int i = 0; i < n; ++i)
                {
                    double v = 0;
                    if (type == 3) { ph += 2 * juce::MathConstants<double>::pi * hz / sr; v = std::sin (ph) * 0.5; }
                    else if (type == 4) { const double t = (double) i / sr; ph += 2 * juce::MathConstants<double>::pi * 20.0 * std::pow (1000.0, t / 8.0) / sr; v = std::sin (ph) * 0.5; }
                    else v = (rnd.nextFloat() * 2 - 1) * 0.3;
                    L.push_back ((float) v);
                }
                R = L;
            }
            rc::IRSynthesizer synth;
            rc::SynthParams sp;
            sp.sampleRate = sr;
            sp.listener = l;
            auto ir = rc::mixTrueStereo (synth.synthesize (*sim, *room, sp), *room, {});
            auto wet = rc::convolveTrueStereo (L, R, ir, rc::normalisationGain (ir));
            float peak = 0;
            for (auto& ch : wet) for (float v : ch) peak = std::max (peak, std::abs (v));
            if (peak > 0.95f) for (auto& ch : wet) for (auto& v : ch) v *= 0.95f / peak;
            const bool ok = acoustics::Export::writeWav (out, { wet[0], wet[1] }, sr, 24);
            juce::MessageManager::callAsync ([safe, ok, out]
            {
                if (safe == nullptr) return;
                safe->statusText = ok ? "Wrote " + out.getFullPathName() : "Could not write " + out.getFullPathName();
                safe->repaint();
            });
        });
    });
}

void AuditionPanel::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    auto r = getLocalBounds().reduced (12);
    r.removeFromTop (150);
    g.setColour (colours::accent);
    g.setFont (uiFont (14.0f, true));
    g.drawFittedText (statusText, r.removeFromTop (24), juce::Justification::centredLeft, 1);
    g.setColour (colours::muted);
    g.setFont (uiFont (13.0f));
    g.drawFittedText ("Listening ideas for the paper: put the sub close to a wall (Inspector) and compare a 60 Hz sine with white noise - "
                      "the sine shows a single boundary gain/null, noise shows comb-filter colouration. Switch seats in the Analysis tab. "
                      "Toggle Bypass for an instant dry/room A/B.  " + (fileName.isNotEmpty() ? "File: " + fileName : juce::String()),
                      r.removeFromTop (60), juce::Justification::topLeft, 4);
}

void AuditionPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto row = r.removeFromTop (32);
    sourceBox.setBounds (row.removeFromLeft (260));
    row.removeFromLeft (8);
    loadButton.setBounds (row.removeFromLeft (150));
    row.removeFromLeft (8);
    playButton.setBounds (row.removeFromLeft (90));
    row.removeFromLeft (8);
    bypass.setBounds (row.removeFromLeft (180));
    row.removeFromLeft (8);
    renderButton.setBounds (row.removeFromLeft (150));
    row.removeFromLeft (8);
    deviceButton.setBounds (row.removeFromLeft (130));
    r.removeFromTop (12);
    auto r2 = r.removeFromTop (28);
    freqLabel.setBounds (r2.removeFromLeft (110));
    freq.setBounds (r2.removeFromLeft (400));
    r.removeFromTop (8);
    auto r3 = r.removeFromTop (28);
    levelLabel.setBounds (r3.removeFromLeft (110));
    level.setBounds (r3.removeFromLeft (400));
}
