#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::NormalisableRange<float> freqRange (float lo, float hi)
{
    juce::NormalisableRange<float> r (lo, hi);
    r.setSkewForCentre (std::sqrt (lo * hi));
    return r;
}

/** Band-limited resampling of a whole buffer (Lagrange). */
void resampleBuffer (const juce::AudioBuffer<float>& in, double inSr, double outSr, juce::AudioBuffer<float>& out)
{
    if (inSr <= 0 || outSr <= 0 || std::abs (inSr - outSr) < 1e-6) { out.makeCopyOf (in); return; }
    const double ratio = inSr / outSr;
    const int outLen = juce::jmax (0, (int) std::floor ((in.getNumSamples() - 4) / ratio));
    out.setSize (in.getNumChannels(), outLen);
    for (int c = 0; c < in.getNumChannels(); ++c)
    {
        juce::LagrangeInterpolator li;
        li.process (ratio, in.getReadPointer (c), out.getWritePointer (c), outLen);
    }
}
} // namespace

/** Background thread for "Render to file". Owned by the processor so closing the editor is safe. */
class AcousticSpaceProcessor::RenderJob : public juce::Thread
{
public:
    RenderJob (AcousticSpaceProcessor& p, juce::File i, juce::File o) : juce::Thread ("Acoustic Space render"), proc (p), in (i), out (o) {}
    ~RenderJob() override { stopThread (60000); }
    void run() override { proc.renderOffline (in, out); }
private:
    AcousticSpaceProcessor& proc;
    juce::File in, out;
};

juce::AudioProcessorValueTreeState::ParameterLayout AcousticSpaceProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " %"; });
    auto ms  = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " ms"; });
    auto hz  = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 1000 ? String (v / 1000, 1) + " kHz" : String ((int) v) + " Hz"; });
    auto db  = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v <= -59.9f ? String ("-inf dB") : String (v, 1) + " dB"; });
    auto x   = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " x"; });
    auto deg = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String ((int) std::round (v)) + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0")); });

    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0, 100), 100.0f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "predelay", 1 }, "Predelay", NormalisableRange<float> (0, 250, 0.1f, 0.5f), 0.0f, ms));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "decay", 1 }, "Decay", NormalisableRange<float> (0.5f, 1.5f), 1.0f, x));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "lowcut", 1 }, "Lo Cut", freqRange (20, 1000), 20.0f, hz));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "highcut", 1 }, "Hi Cut", freqRange (1000, 20000), 20000.0f, hz));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "direct", 1 }, "Direct", NormalisableRange<float> (-60, 6, 0.1f, 2.0f), 0.0f, db));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "early", 1 }, "Early", NormalisableRange<float> (-60, 6, 0.1f, 2.0f), 0.0f, db));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "late", 1 }, "Late", NormalisableRange<float> (-60, 6, 0.1f, 2.0f), 0.0f, db));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "headyaw", 1 }, "Head Yaw", NormalisableRange<float> (-180, 180, 1.0f), 0.0f, deg));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "receiver", 1 }, "Receiver", StringArray { "Binaural", "ORTF", "Omni" }, 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24, 12, 0.1f), 0.0f, db));
    return { p.begin(), p.end() };
}

AcousticSpaceProcessor::AcousticSpaceProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    pMix = apvts.getRawParameterValue ("mix");
    pPredelay = apvts.getRawParameterValue ("predelay");
    pLowCut = apvts.getRawParameterValue ("lowcut");
    pHighCut = apvts.getRawParameterValue ("highcut");
    pOut = apvts.getRawParameterValue ("output");

    engine.onNewIR = [this] (rc::TrueStereoIR&& ir, double norm) { installIR (std::move (ir), norm); };
    loadRoom (rc::makeFactoryPreset ("Recording Studio"), "Recording Studio");
    // no threads or timers here: see ensureRunning()
}

AcousticSpaceProcessor::~AcousticSpaceProcessor()
{
    stopTimer();
    renderJob.reset();       // waits for a running render
    engine.stop();            // worker must be gone before the convolvers it feeds are destroyed
    engine.onNewIR = nullptr;
}

bool AcousticSpaceProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();
    return out == juce::AudioChannelSet::stereo() && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

void AcousticSpaceProcessor::ensureRunning()
{
    engine.start();
    if (! isTimerRunning()) startTimerHz (20);
}

void AcousticSpaceProcessor::prepareToPlay (double sr, int block)
{
    ensureRunning();
    sampleRate = sr;
    const juce::dsp::ProcessSpec spec { sr, (juce::uint32) block, 2 };
    convL.prepare (spec);
    convR.prepare (spec);
    predelay.setMaximumDelayInSamples ((int) (0.3 * sr) + 8);
    predelay.prepare (spec);
    lowCut.prepare (spec);
    highCut.prepare (spec);
    lowCut.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    highCut.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    dry.setSize (2, block);
    wetL.setSize (2, block);
    wetR.setSize (2, block);
    mixSmoothed.reset (sr, 0.05);
    outSmoothed.reset (sr, 0.05);
    mixSmoothed.setCurrentAndTargetValue (pMix->load() / 100.0f);
    outSmoothed.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    settingsSentOnce = false;   // sample rate may have changed -> re-synthesise
    timerCallback();
}

void AcousticSpaceProcessor::installIR (rc::TrueStereoIR&& ir, double norm)
{
    const int n = (int) ir.length();
    if (n == 0) return;
    juce::AudioBuffer<float> a (2, n), b (2, n);
    for (int ear = 0; ear < 2; ++ear)
    {
        a.copyFrom (ear, 0, ir.ir[0][(size_t) ear].data(), n);
        b.copyFrom (ear, 0, ir.ir[1][(size_t) ear].data(), n);
    }
    {
        const juce::ScopedLock sl (irLock);
        lastIR = std::make_shared<const rc::TrueStereoIR> (ir);   // copy kept for offline rendering
        lastNorm = norm;
    }
    a.applyGain ((float) norm);
    b.applyGain ((float) norm);
    using C = juce::dsp::Convolution;
    convL.loadImpulseResponse (std::move (a), ir.sampleRate, C::Stereo::yes, C::Trim::no, C::Normalise::no);
    convR.loadImpulseResponse (std::move (b), ir.sampleRate, C::Stereo::yes, C::Trim::no, C::Normalise::no);
    irReady = true;
}

void AcousticSpaceProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels();
    if (inCh == 1 && buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);
    if (dry.getNumSamples() < n) { dry.setSize (2, n, false, false, true); wetL.setSize (2, n, false, false, true); wetR.setSize (2, n, false, false, true); }

    // file player replaces the input while it plays
    if (playerPlaying.load())
    {
        const juce::SpinLock::ScopedTryLockType tl (playerLock);
        if (tl.isLocked() && player != nullptr && player->audio.getNumSamples() > 1)
        {
            const auto& a = player->audio;
            const int len = a.getNumSamples();
            const int chs = a.getNumChannels();
            const double step = player->sampleRate / sampleRate;   // 1 unless the device rate changed after loading
            double pos = playerPos.load();
            for (int i = 0; i < n; ++i)
            {
                if (pos >= len - 1)
                {
                    if (playerLoop.load()) pos = 0.0;
                    else
                    {
                        playerPlaying = false;
                        pos = 0.0;
                        for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.clear (c, i, n - i);
                        break;
                    }
                }
                const int i0 = (int) pos;
                const float t = (float) (pos - i0);
                for (int c = 0; c < juce::jmin (2, buffer.getNumChannels()); ++c)
                {
                    const float* src = a.getReadPointer (juce::jmin (c, chs - 1));
                    buffer.setSample (c, i, src[i0] + t * (src[i0 + 1] - src[i0]));
                }
                pos += step;
            }
            playerPos = pos;
        }
    }

    for (int c = 0; c < 2; ++c) dry.copyFrom (c, 0, buffer, c, 0, n);

    // true stereo: L input feeds convolver L (IR {L->left ear, L->right ear}), same for R
    for (int c = 0; c < 2; ++c)
    {
        wetL.copyFrom (c, 0, buffer, 0, 0, n);
        wetR.copyFrom (c, 0, buffer, 1, 0, n);
    }
    {
        juce::dsp::AudioBlock<float> bl (wetL.getArrayOfWritePointers(), 2, (size_t) n);
        juce::dsp::AudioBlock<float> br (wetR.getArrayOfWritePointers(), 2, (size_t) n);
        convL.process (juce::dsp::ProcessContextReplacing<float> (bl));
        convR.process (juce::dsp::ProcessContextReplacing<float> (br));
    }
    const bool ready = irReady.load();
    for (int c = 0; c < 2; ++c)
    {
        if (ready) wetL.addFrom (c, 0, wetR, c, 0, n);
        else wetL.clear (c, 0, n);
    }

    // predelay + tone on the wet signal
    predelay.setDelay ((float) (pPredelay->load() * 0.001 * sampleRate));
    lowCut.setCutoffFrequency (pLowCut->load());
    highCut.setCutoffFrequency (juce::jmin (pHighCut->load(), (float) (0.45 * sampleRate)));
    {
        juce::dsp::AudioBlock<float> w (wetL.getArrayOfWritePointers(), 2, (size_t) n);
        juce::dsp::ProcessContextReplacing<float> ctx (w);
        predelay.process (ctx);   // always run so the delay line keeps its history
        if (pLowCut->load() > 20.5f) lowCut.process (ctx);
        if (pHighCut->load() < 19900.0f) highCut.process (ctx);
    }

    mixSmoothed.setTargetValue (roomBypassed.load() ? 0.0f : pMix->load() / 100.0f);
    outSmoothed.setTargetValue (juce::Decibels::decibelsToGain (pOut->load()));
    auto* oL = buffer.getWritePointer (0);
    auto* oR = buffer.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        const float m = mixSmoothed.getNextValue(), g = outSmoothed.getNextValue();
        oL[i] = g * ((1.0f - m) * dry.getSample (0, i) + m * wetL.getSample (0, i));
        oR[i] = g * ((1.0f - m) * dry.getSample (1, i) + m * wetL.getSample (1, i));
    }
}

// ---- room / settings -------------------------------------------------------------------------
void AcousticSpaceProcessor::loadRoom (const rc::RoomModel& r, const juce::String& name)
{
    auto shared = std::make_shared<const rc::RoomModel> (r);
    {
        const juce::SpinLock::ScopedLockType sl (roomLock);
        room = shared;
        presetName = name;
    }
    {
        const juce::ScopedLock sl (speakerLock);
        speakers.assign (r.speakers.size(), {});
    }
    if (seat.load() >= (int) r.listeners.size()) seat = 0;
    engine.setRoom (shared);
    settingsSentOnce = false;
}

bool AcousticSpaceProcessor::loadPreset (const acoustics::PresetLibrary::Entry& e)
{
    rc::RoomModel r;
    juce::String err;
    if (! acoustics::PresetLibrary::load (e, r, err)) return false;
    seat = 0;
    loadRoom (r, e.name);
    return true;
}

std::shared_ptr<const rc::RoomModel> AcousticSpaceProcessor::getRoom() const
{
    const juce::SpinLock::ScopedLockType sl (roomLock);
    return room;
}

std::vector<AcousticSpaceProcessor::SpeakerState> AcousticSpaceProcessor::getSpeakerStates() const
{
    const juce::ScopedLock sl (speakerLock);
    return speakers;
}

void AcousticSpaceProcessor::setSpeakerState (int index, const SpeakerState& s)
{
    const juce::ScopedLock sl (speakerLock);
    if (index >= 0 && index < (int) speakers.size()) speakers[(size_t) index] = s;
}

RoomEngine::Settings AcousticSpaceProcessor::currentSettings() const
{
    RoomEngine::Settings s;
    s.sampleRate = sampleRate;
    s.seat = seat.load();
    s.headYawDeg = std::round (apvts.getRawParameterValue ("headyaw")->load());
    s.mode = (rc::ReceiverMode) juce::jlimit (0, 2, (int) apvts.getRawParameterValue ("receiver")->load());
    s.decayScale = std::round (apvts.getRawParameterValue ("decay")->load() * 100.0) / 100.0;
    s.directDb = std::round (apvts.getRawParameterValue ("direct")->load() * 2.0) / 2.0;
    s.earlyDb = std::round (apvts.getRawParameterValue ("early")->load() * 2.0) / 2.0;
    s.lateDb = std::round (apvts.getRawParameterValue ("late")->load() * 2.0) / 2.0;
    const juce::ScopedLock sl (speakerLock);
    bool anySolo = false;
    for (auto& sp : speakers) anySolo = anySolo || sp.solo;
    for (auto& sp : speakers)
    {
        const bool audible = anySolo ? sp.solo : ! sp.mute;
        s.speakerGains.push_back (audible ? juce::Decibels::decibelsToGain (sp.levelDb, -60.0) : 0.0);
    }
    return s;
}

void AcousticSpaceProcessor::timerCallback()
{
    const auto s = currentSettings();
    if (! settingsSentOnce || ! s.synthEquals (lastSent) || ! s.mixEquals (lastSent))
    {
        engine.setSettings (s);
        lastSent = s;
        settingsSentOnce = true;
    }
}

// ---- state -------------------------------------------------------------------------------------
void AcousticSpaceProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    juce::ValueTree roomTree ("ROOM");
    if (auto r = getRoom())
    {
        roomTree.setProperty ("preset", presetName, nullptr);
        roomTree.setProperty ("json", acoustics::RoomJson::toString (*r), nullptr);
    }
    roomTree.setProperty ("seat", seat.load(), nullptr);
    juce::ValueTree spk ("SPEAKERS");
    for (auto& s : getSpeakerStates())
    {
        juce::ValueTree t ("S");
        t.setProperty ("mute", s.mute, nullptr);
        t.setProperty ("solo", s.solo, nullptr);
        t.setProperty ("level", s.levelDb, nullptr);
        spk.appendChild (t, nullptr);
    }
    roomTree.appendChild (spk, nullptr);
    state.removeChild (state.getChildWithName ("ROOM"), nullptr);
    state.appendChild (roomTree, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void AcousticSpaceProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.isValid()) return;
    auto roomTree = state.getChildWithName ("ROOM");
    state.removeChild (roomTree, nullptr);
    apvts.replaceState (state);

    if (roomTree.isValid())
    {
        rc::RoomModel r;
        juce::String err;
        if (acoustics::RoomJson::fromString (roomTree.getProperty ("json").toString(), r, err))
        {
            loadRoom (r, roomTree.getProperty ("preset").toString());
            seat = juce::jlimit (0, juce::jmax (0, (int) r.listeners.size() - 1), (int) roomTree.getProperty ("seat"));
            auto spk = roomTree.getChildWithName ("SPEAKERS");
            for (int i = 0; i < spk.getNumChildren() && i < (int) r.speakers.size(); ++i)
            {
                auto t = spk.getChild (i);
                setSpeakerState (i, { (bool) t.getProperty ("mute"), (bool) t.getProperty ("solo"), (double) t.getProperty ("level") });
            }
        }
    }
    settingsSentOnce = false;
}

// ---- file player ----------------------------------------------------------------------------------
bool AcousticSpaceProcessor::loadPlayerFile (const juce::File& f, juce::String& error)
{
    juce::AudioBuffer<float> raw;
    double sr = 0;
    if (! acoustics::Export::readAudio (f, raw, sr) || raw.getNumSamples() < 2)
    {
        error = "Cannot read " + f.getFileName() + " (wav, aiff, flac, ogg, mp3).";
        return false;
    }
    auto pb = std::make_shared<PlayerBuffer>();
    pb->file = f;
    pb->sampleRate = sampleRate;
    resampleBuffer (raw, sr, sampleRate, pb->audio);
    playerPlaying = false;
    {
        const juce::SpinLock::ScopedLockType sl (playerLock);
        std::swap (player, pb);
        playerPos = 0.0;
    }
    return true;   // the previous buffer (now in pb) is released here, on the message thread
}

bool AcousticSpaceProcessor::hasPlayerFile() const
{
    const juce::SpinLock::ScopedLockType sl (playerLock);
    return player != nullptr;
}

juce::String AcousticSpaceProcessor::getPlayerFileName() const
{
    const juce::SpinLock::ScopedLockType sl (playerLock);
    return player != nullptr ? player->file.getFileName() : juce::String();
}

double AcousticSpaceProcessor::getPlayerLengthSeconds() const
{
    const juce::SpinLock::ScopedLockType sl (playerLock);
    return player != nullptr && player->sampleRate > 0 ? player->audio.getNumSamples() / player->sampleRate : 0.0;
}

double AcousticSpaceProcessor::getPlayerPositionSeconds() const
{
    const juce::SpinLock::ScopedLockType sl (playerLock);
    return player != nullptr && player->sampleRate > 0 ? playerPos.load() / player->sampleRate : 0.0;
}

void AcousticSpaceProcessor::setPlayerPositionSeconds (double s)
{
    const juce::SpinLock::ScopedLockType sl (playerLock);
    if (player != nullptr)
        playerPos = juce::jlimit (0.0, (double) juce::jmax (0, player->audio.getNumSamples() - 2), s * player->sampleRate);
}

// ---- offline render ---------------------------------------------------------------------------------
bool AcousticSpaceProcessor::isRendering() const { return renderJob != nullptr && renderJob->isThreadRunning(); }

juce::String AcousticSpaceProcessor::getRenderStatus() const
{
    const juce::ScopedLock sl (renderStatusLock);
    return renderStatus;
}

void AcousticSpaceProcessor::setRenderStatus (const juce::String& st)
{
    const juce::ScopedLock sl (renderStatusLock);
    renderStatus = st;
}

bool AcousticSpaceProcessor::startRender (const juce::File& in, const juce::File& out)
{
    if (isRendering()) return false;
    renderJob = std::make_unique<RenderJob> (*this, in, out);
    renderProgress = 0.0f;
    setRenderStatus ("Rendering " + in.getFileName() + "...");
    renderJob->startThread();
    return true;
}

void AcousticSpaceProcessor::renderOffline (const juce::File& in, const juce::File& out)
{
    std::shared_ptr<const rc::TrueStereoIR> ir;
    double norm = 1.0;
    {
        const juce::ScopedLock sl (irLock);
        ir = lastIR;
        norm = lastNorm;
    }
    if (ir == nullptr || ir->length() == 0) { setRenderStatus ("The room is still simulating - try again in a moment."); return; }

    juce::AudioBuffer<float> raw, buf;
    double sr = 0;
    if (! acoustics::Export::readAudio (in, raw, sr)) { setRenderStatus ("Cannot read " + in.getFileName()); return; }
    const double fs = ir->sampleRate;
    resampleBuffer (raw, sr, fs, buf);
    const int n = buf.getNumSamples();
    const int rCh = buf.getNumChannels() > 1 ? 1 : 0;
    std::vector<float> L (buf.getReadPointer (0), buf.getReadPointer (0) + n);
    std::vector<float> R (buf.getReadPointer (rCh), buf.getReadPointer (rCh) + n);
    renderProgress = 0.15f;

    // same chain as processBlock: true-stereo room -> predelay -> lo/hi cut on the wet path -> mix -> output
    auto wet = rc::convolveTrueStereo (L, R, *ir, norm);
    renderProgress = 0.8f;
    const int pre = (int) std::lround (pPredelay->load() * 0.001 * fs);
    const int total = (int) wet[0].size() + pre;
    std::vector<std::vector<float>> outCh (2, std::vector<float> ((size_t) total, 0.0f));
    {
        juce::AudioBuffer<float> w (2, total);
        w.clear();
        for (int c = 0; c < 2; ++c) w.copyFrom (c, pre, wet[(size_t) c].data(), (int) wet[(size_t) c].size());
        juce::dsp::StateVariableTPTFilter<float> lc, hc;
        const juce::dsp::ProcessSpec spec { fs, 4096, 2 };
        lc.prepare (spec);
        hc.prepare (spec);
        lc.setType (juce::dsp::StateVariableTPTFilterType::highpass);
        hc.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
        lc.setCutoffFrequency (pLowCut->load());
        hc.setCutoffFrequency (juce::jmin (pHighCut->load(), (float) (0.45 * fs)));
        for (int start = 0; start < total; start += 4096)
        {
            const int len = juce::jmin (4096, total - start);
            juce::dsp::AudioBlock<float> blk (w.getArrayOfWritePointers(), 2, (size_t) start, (size_t) len);
            juce::dsp::ProcessContextReplacing<float> ctx (blk);
            if (pLowCut->load() > 20.5f) lc.process (ctx);
            if (pHighCut->load() < 19900.0f) hc.process (ctx);
        }
        const float m = pMix->load() / 100.0f;
        const float g = juce::Decibels::decibelsToGain (pOut->load());
        for (int c = 0; c < 2; ++c)
        {
            const auto& d = c == 0 ? L : R;
            auto* o = outCh[(size_t) c].data();
            const float* wp = w.getReadPointer (c);
            for (int i = 0; i < total; ++i)
                o[i] = g * ((1.0f - m) * (i < n ? d[(size_t) i] : 0.0f) + m * wp[i]);
        }
    }
    float peak = 0;
    for (auto& ch : outCh) for (float v : ch) peak = juce::jmax (peak, std::abs (v));
    juce::String note;
    if (peak > 0.97f)
    {
        const float k = 0.97f / peak;
        for (auto& ch : outCh) for (auto& v : ch) v *= k;
        note = "  (scaled " + juce::String (juce::Decibels::gainToDecibels (k), 1) + " dB to avoid clipping)";
    }
    renderProgress = 0.9f;
    if (! acoustics::Export::writeAudio (out, outCh, fs, 24)) { setRenderStatus ("Could not write " + out.getFullPathName()); return; }
    renderProgress = 1.0f;
    setRenderStatus ("Saved " + out.getFileName() + note);
}

juce::AudioProcessorEditor* AcousticSpaceProcessor::createEditor()
{
    ensureRunning();
    return new AcousticSpaceEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AcousticSpaceProcessor(); }
