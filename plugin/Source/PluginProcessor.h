#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <acoustic_ui/acoustic_ui.h>
#include "RoomEngine.h"

/** Acoustic Space: hear a stereo mix as played through the speakers of a simulated room and
    received at a chosen seat. Rooms are edited in the Room Designer; the plugin only loads them. */
class AcousticSpaceProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    AcousticSpaceProcessor();
    ~AcousticSpaceProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Acoustic Space"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- room / seat / speakers (message thread) ----
    void loadRoom (const rc::RoomModel& room, const juce::String& presetName);
    bool loadPreset (const acoustics::PresetLibrary::Entry& e);
    std::shared_ptr<const rc::RoomModel> getRoom() const;
    juce::String getPresetName() const { return presetName; }

    int getSeat() const { return seat.load(); }
    void setSeat (int s) { seat = s; }

    struct SpeakerState { bool mute = false, solo = false; double levelDb = 0; };
    std::vector<SpeakerState> getSpeakerStates() const;
    void setSpeakerState (int index, const SpeakerState& s);

    RoomEngine& getEngine() { return engine; }
    bool isIrReady() const { return irReady.load(); }

    // ---- file player (Player tab; replaces the input while playing - mainly for the Standalone app) ----
    bool loadPlayerFile (const juce::File& f, juce::String& error);   // message thread
    bool hasPlayerFile() const;
    juce::String getPlayerFileName() const;
    double getPlayerLengthSeconds() const;
    double getPlayerPositionSeconds() const;
    void setPlayerPositionSeconds (double s);
    void setPlayerPlaying (bool b)       { playerPlaying = b; }
    bool isPlayerPlaying() const         { return playerPlaying.load(); }
    void setPlayerLoop (bool b)          { playerLoop = b; }
    bool getPlayerLoop() const           { return playerLoop.load(); }
    /** A/B: true = hear the dry signal (room bypassed, smoothed). */
    void setRoomBypassed (bool b)        { roomBypassed = b; }
    bool isRoomBypassed() const          { return roomBypassed.load(); }

    // ---- offline render: an audio file through the current room, seat, speakers and knobs ----
    bool startRender (const juce::File& in, const juce::File& out);   // false if one is already running
    bool isRendering() const;
    float getRenderProgress() const      { return renderProgress.load(); }
    juce::String getRenderStatus() const;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    struct PlayerBuffer
    {
        juce::AudioBuffer<float> audio;   // resampled to the device rate at load time
        double sampleRate = 0;
        juce::File file;
    };
    class RenderJob;
    void renderOffline (const juce::File& in, const juce::File& out);   // runs on the render thread
    void setRenderStatus (const juce::String& s);

    void timerCallback() override;
    /** Start the engine thread and settings timer on first real use (prepareToPlay / editor). */
    void ensureRunning();
    RoomEngine::Settings currentSettings() const;
    void installIR (rc::TrueStereoIR&& ir, double norm);

    RoomEngine engine;
    mutable juce::SpinLock roomLock;
    std::shared_ptr<const rc::RoomModel> room;
    juce::String presetName;
    std::atomic<int> seat { 0 };
    mutable juce::CriticalSection speakerLock;
    std::vector<SpeakerState> speakers;
    RoomEngine::Settings lastSent;
    bool settingsSentOnce = false;

    double sampleRate = 48000;
    std::atomic<bool> irReady { false };
    juce::dsp::ConvolutionMessageQueue convQueue;
    juce::dsp::Convolution convL { juce::dsp::Convolution::NonUniform { 512 }, convQueue };
    juce::dsp::Convolution convR { juce::dsp::Convolution::NonUniform { 512 }, convQueue };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> predelay { 48000 };
    juce::dsp::StateVariableTPTFilter<float> lowCut, highCut;
    juce::AudioBuffer<float> dry, wetL, wetR;
    juce::SmoothedValue<float> mixSmoothed, outSmoothed;

    std::atomic<float>* pMix = nullptr;
    std::atomic<float>* pPredelay = nullptr;
    std::atomic<float>* pLowCut = nullptr;
    std::atomic<float>* pHighCut = nullptr;
    std::atomic<float>* pOut = nullptr;

    mutable juce::SpinLock playerLock;         // the audio thread only try-locks it
    std::shared_ptr<PlayerBuffer> player;
    std::atomic<double> playerPos { 0.0 };     // in player samples (fractional if the device rate changed)
    std::atomic<bool> playerPlaying { false }, playerLoop { true }, roomBypassed { false };

    mutable juce::CriticalSection irLock;      // last installed IR, for offline rendering
    std::shared_ptr<const rc::TrueStereoIR> lastIR;
    double lastNorm = 1.0;

    std::unique_ptr<RenderJob> renderJob;
    std::atomic<float> renderProgress { 0.0f };
    mutable juce::CriticalSection renderStatusLock;
    juce::String renderStatus;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcousticSpaceProcessor)
};
