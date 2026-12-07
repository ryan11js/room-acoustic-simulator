// Headless plugin smoke test: for every factory preset, wait for the engine to deliver an IR,
// process audio, check the output, and snapshot the editor to PNG (layout review).
#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cstdio>

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File shotDir = argc > 1 ? juce::File (juce::String (argv[1])) : juce::File();
    if (shotDir != juce::File()) shotDir.createDirectory();

    int failures = 0;
    auto proc = std::make_unique<AcousticSpaceProcessor>();
    proc->setPlayConfigDetails (2, 2, 48000.0, 512);
    proc->prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc->createEditor());
    editor->setSize (1200, 660);

    const auto presets = acoustics::PresetLibrary::scan();
    for (auto& e : presets)
    {
        if (! e.isFactory) continue;
        proc->loadPreset (e);
        const auto t0 = juce::Time::getMillisecondCounter();
        // run the message loop so the processor's timer pushes settings to the engine
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        while ((proc->getEngine().isBusy() || ! proc->isIrReady()) && juce::Time::getMillisecondCounter() - t0 < 60000)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (600);   // allow the convolution IR swap

        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        juce::Random rng (1);
        double energy = 0;
        bool finite = true;
        for (int block = 0; block < 200; ++block)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                    buf.setSample (c, i, block < 40 ? rng.nextFloat() * 0.2f - 0.1f : 0.0f);
            proc->processBlock (buf, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 512; ++i)
                {
                    const float v = buf.getSample (c, i);
                    finite = finite && std::isfinite (v);
                    energy += (double) v * v;
                }
        }
        const bool ok = proc->isIrReady() && finite && energy > 1e-6;
        failures += ok ? 0 : 1;
        std::printf ("[%s] %-28s %.1f s  energy %.3g  %s\n", ok ? "PASS" : "FAIL", e.name.toRawUTF8(),
                     (juce::Time::getMillisecondCounter() - t0) / 1000.0, energy, proc->getEngine().getStatus().toRawUTF8());

        if (shotDir != juce::File())
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream out (shotDir.getChildFile (acoustics::PresetLibrary::safeFileName (e.name) + ".png"));
            out.setPosition (0);
            out.truncate();
            juce::PNGImageFormat().writeImageToStream (img, out);
        }
    }

    // state round trip
    juce::MemoryBlock state;
    proc->getStateInformation (state);
    auto proc2 = std::make_unique<AcousticSpaceProcessor>();
    proc2->setStateInformation (state.getData(), (int) state.getSize());
    const bool stateOk = proc2->getRoom() != nullptr && proc2->getRoom()->name == proc->getRoom()->name;
    failures += stateOk ? 0 : 1;
    std::printf ("[%s] state round trip (%s)\n", stateOk ? "PASS" : "FAIL", proc2->getRoom() ? proc2->getRoom()->name.c_str() : "null");

    // file player + offline render (44.1 kHz file into a 48 kHz session exercises resampling)
    {
        const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("AcousticSpaceSmoke");
        tmp.createDirectory();
        const auto wav = tmp.getChildFile ("burst.wav");
        std::vector<std::vector<float>> ch (2, std::vector<float> (44100 * 2, 0.0f));
        juce::Random rng (7);
        for (int i = 0; i < 44100 / 2; ++i) { ch[0][(size_t) i] = rng.nextFloat() * 0.4f - 0.2f; ch[1][(size_t) i] = rng.nextFloat() * 0.4f - 0.2f; }
        acoustics::Export::writeWav (wav, ch, 44100.0, 24);

        // drop the file on the editor (switches to the Player tab, loads and starts playback)
        if (auto* dnd = dynamic_cast<juce::FileDragAndDropTarget*> (editor.get()))
            dnd->filesDropped ({ wav.getFullPathName() }, 10, 10);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        double energy = 0;
        for (int block = 0; block < 60; ++block)
        {
            buf.clear();   // silent input: everything audible comes from the player
            proc->processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) energy += (double) buf.getSample (c, i) * buf.getSample (c, i);
        }
        const bool playOk = proc->hasPlayerFile() && proc->isPlayerPlaying() && energy > 1e-3
                            && std::abs (proc->getPlayerLengthSeconds() - 2.0) < 0.01 && proc->getPlayerPositionSeconds() > 0.5;
        failures += playOk ? 0 : 1;
        std::printf ("[%s] file player (dropped 44.1 kHz wav, length %.3f s, pos %.2f s, energy %.3g)\n", playOk ? "PASS" : "FAIL",
                     proc->getPlayerLengthSeconds(), proc->getPlayerPositionSeconds(), energy);
        if (shotDir != juce::File())
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream out (shotDir.getChildFile ("Player tab.png"));
            out.setPosition (0);
            out.truncate();
            juce::PNGImageFormat().writeImageToStream (img, out);
        }
        proc->setPlayerPlaying (false);

        const auto rendered = tmp.getChildFile ("burst - rendered.wav");
        rendered.deleteFile();
        proc->startRender (wav, rendered);
        const auto t0 = juce::Time::getMillisecondCounter();
        while (proc->isRendering() && juce::Time::getMillisecondCounter() - t0 < 60000)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        juce::AudioBuffer<float> back;
        double sr = 0;
        const bool readBack = acoustics::Export::readAudio (rendered, back, sr);
        const bool renderOk = readBack && sr > 0 && back.getNumSamples() > (int) (2.0 * sr) && back.getMagnitude (0, back.getNumSamples()) > 0.01f
                              && proc->getRenderStatus().startsWith ("Saved");
        failures += renderOk ? 0 : 1;
        std::printf ("[%s] offline render -> %s (%.2f s at %.0f Hz): %s\n", renderOk ? "PASS" : "FAIL", rendered.getFileName().toRawUTF8(),
                     readBack ? back.getNumSamples() / sr : 0.0, sr, proc->getRenderStatus().toRawUTF8());
        tmp.deleteRecursively();
    }

    editor.reset();
    proc2.reset();
    proc.reset();
    std::printf ("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
