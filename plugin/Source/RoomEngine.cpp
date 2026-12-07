#include "RoomEngine.h"

RoomEngine::RoomEngine() : juce::Thread ("Acoustic Space engine") {}

void RoomEngine::start()
{
    if (! stopped.load() && ! isThreadRunning())
        startThread (juce::Thread::Priority::low);
}

RoomEngine::~RoomEngine() { stop(); }

void RoomEngine::stop()
{
    stopped = true;
    cancel = true;
    signalThreadShouldExit();
    notify();
    stopThread (30000);
}

void RoomEngine::setRoom (std::shared_ptr<const rc::RoomModel> r)
{
    {
        const juce::ScopedLock sl (lock);
        pendingRoom = std::move (r);
        roomDirty = true;
    }
    cancel = true;   // abort a simulation of the previous room
    notify();
}

void RoomEngine::setSettings (const Settings& s)
{
    {
        const juce::ScopedLock sl (lock);
        pendingSettings = s;
        settingsDirty = true;
    }
    notify();
}

juce::String RoomEngine::getStatus() const
{
    const juce::SpinLock::ScopedLockType sl (infoLock);
    return status;
}

rc::BandArray RoomEngine::getLateT60() const
{
    const juce::SpinLock::ScopedLockType sl (infoLock);
    return lateT60;
}

void RoomEngine::setStatus (const juce::String& s)
{
    const juce::SpinLock::ScopedLockType sl (infoLock);
    status = s;
}

void RoomEngine::run()
{
    while (! threadShouldExit())
    {
        wait (200);
        if (threadShouldExit()) break;

        bool newRoom = false, newSettings = false;
        {
            const juce::ScopedLock sl (lock);
            newRoom = roomDirty;
            newSettings = settingsDirty;
        }
        if (! newRoom && ! newSettings) continue;

        // debounce: let knob drags settle (~120 ms) before doing heavy work
        if (! newRoom) wait (120);

        Settings s;
        std::shared_ptr<const rc::RoomModel> r;
        {
            const juce::ScopedLock sl (lock);
            if (roomDirty) { r = pendingRoom; roomDirty = false; }
            s = pendingSettings;
            settingsDirty = false;
        }

        busy = true;
        if (r != nullptr)
        {
            cancel = false;
            room = r;
            setStatus ("Simulating " + juce::String (room->name) + "...");
            progress = 0.0f;
            auto result = rc::simulateRoom (*room, nullptr, &cancel, [this] (double f, const std::string&) { progress = (float) f; });
            if (cancel.load() || threadShouldExit())
            {
                busy = false;
                continue;   // a newer room is pending
            }
            sim = result;
            haveSynth = false;
            normValid = false;
            schroeder = sim->schroederFrequency;
            volume = sim->mesh.volume;
        }
        if (sim == nullptr || room == nullptr) { busy = false; continue; }

        if (! haveSynth || ! s.synthEquals (applied))
        {
            setStatus ("Rendering impulse responses...");
            rc::SynthParams sp;
            sp.sampleRate = s.sampleRate;
            sp.listener = juce::jlimit (0, juce::jmax (0, sim->numListeners - 1), s.seat);
            sp.headYawDeg = s.headYawDeg;
            sp.mode = s.mode;
            sp.decayScale = s.decayScale;
            synthResult = synth.synthesize (*sim, *room, sp, &cancel);
            if (threadShouldExit() || cancel.load()) { busy = false; haveSynth = false; continue; }
            haveSynth = true;
            {
                const juce::SpinLock::ScopedLockType sl (infoLock);
                lateT60 = synthResult.lateT60;
            }
        }
        applied = s;

        if (! normValid)
        {
            // one loudness normalisation per room (unity levels, all speakers) so seat and level
            // changes stay audible as real level differences
            norm = rc::normalisationGain (rc::mixTrueStereo (synthResult, *room, {}));
            normValid = true;
        }

        rc::MixSettings mix;
        mix.directGain = juce::Decibels::decibelsToGain (s.directDb, -60.0);
        mix.earlyGain = juce::Decibels::decibelsToGain (s.earlyDb, -60.0);
        mix.lateGain = juce::Decibels::decibelsToGain (s.lateDb, -60.0);
        mix.speakerGains = s.speakerGains;
        auto ir = rc::mixTrueStereo (synthResult, *room, mix);
        irSeconds = (double) ir.length() / s.sampleRate;
        if (threadShouldExit()) break;
        if (onNewIR) onNewIR (std::move (ir), norm);

        setStatus (juce::String (room->name) + "  |  " + juce::String ((int) room->speakers.size()) + " speakers, "
                   + juce::String ((int) room->listeners.size()) + " seats  |  IR " + juce::String (irSeconds.load(), 2) + " s");
        progress = 1.0f;
        busy = false;
    }
}
