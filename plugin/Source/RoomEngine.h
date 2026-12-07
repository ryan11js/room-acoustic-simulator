#pragma once

#include <acoustic_model/acoustic_model.h>

/** Background worker: simulates the room (image sources + ray tracing) when a preset is loaded,
    re-synthesises impulse responses when seat / head yaw / receiver / decay change, and re-mixes
    when levels or speaker mutes change. Never touches the audio thread; results are handed to
    onNewIR (called on the worker thread). */
class RoomEngine : private juce::Thread
{
public:
    struct Settings
    {
        double sampleRate = 48000;
        int seat = 0;
        double headYawDeg = 0;
        rc::ReceiverMode mode = rc::ReceiverMode::Binaural;
        double decayScale = 1.0;
        double directDb = 0, earlyDb = 0, lateDb = 0;
        std::vector<double> speakerGains;   // linear, mute/solo resolved

        bool synthEquals (const Settings& o) const
        {
            return sampleRate == o.sampleRate && seat == o.seat && headYawDeg == o.headYawDeg && mode == o.mode
                && decayScale == o.decayScale;
        }
        bool mixEquals (const Settings& o) const
        {
            return directDb == o.directDb && earlyDb == o.earlyDb && lateDb == o.lateDb && speakerGains == o.speakerGains;
        }
    };

    RoomEngine();
    ~RoomEngine() override;

    /** Stop the worker (blocks until it has exited). Call before destroying anything onNewIR touches. */
    void stop();
    /** Starts the worker thread (idempotent). Deferred until a host prepares the plugin or opens its
        editor: hosts and the VST3 manifest helper create and destroy instances in quick succession,
        and a thread started in the constructor raced the DLL unload (intermittent crash). */
    void start();

    void setRoom (std::shared_ptr<const rc::RoomModel> room);
    void setSettings (const Settings& s);

    /** (true-stereo IR, loudness normalisation gain) - called on the worker thread. */
    std::function<void (rc::TrueStereoIR&&, double)> onNewIR;

    bool isBusy() const              { return busy.load(); }
    float getProgress() const        { return progress.load(); }
    juce::String getStatus() const;
    rc::BandArray getLateT60() const;
    double getSchroederFrequency() const { return schroeder.load(); }
    double getVolume() const         { return volume.load(); }
    double getIrSeconds() const      { return irSeconds.load(); }

private:
    void run() override;
    void setStatus (const juce::String& s);

    juce::CriticalSection lock;
    std::shared_ptr<const rc::RoomModel> pendingRoom;
    bool roomDirty = false;
    Settings pendingSettings;
    bool settingsDirty = false;

    // worker-thread state
    std::shared_ptr<const rc::RoomModel> room;
    std::shared_ptr<rc::SimulationResult> sim;
    rc::IRSynthesizer synth;
    rc::SynthResult synthResult;
    Settings applied;
    bool haveSynth = false;
    double norm = 1.0;
    bool normValid = false;

    std::atomic<bool> cancel { false }, busy { false }, stopped { false };
    std::atomic<float> progress { 0.0f };
    std::atomic<double> schroeder { 0 }, volume { 0 }, irSeconds { 0 };
    juce::String status;
    rc::BandArray lateT60 {};
    mutable juce::SpinLock infoLock;
};
