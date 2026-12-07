#pragma once

#include "Document.h"

/** Real-time audition through the simulated room (binaural, headphones): an audio file or test
    signals (white / pink noise, sine at f, exponential sweep). The "Bypass" toggle gives instant
    A/B against the dry signal - e.g. a 60 Hz sine vs white noise with the sub near a wall. */
class AuditionPanel : public juce::Component, private juce::AudioSource
{
public:
    explicit AuditionPanel (RoomDocument& d);
    ~AuditionPanel() override;

    void simulationUpdated();
    void setListener (int l);

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
    void releaseResources() override {}
    void getNextAudioBlock (const juce::AudioSourceChannelInfo&) override;

    void rebuildIR();
    void loadFile (const juce::File& f);
    void renderToFile();
    float nextSourceSample (int channel);

    RoomDocument& doc;
    juce::AudioDeviceManager deviceManager;
    juce::AudioSourcePlayer player;

    juce::ComboBox sourceBox;
    juce::TextButton loadButton { "Load audio file..." }, playButton { "Play" }, renderButton { "Render to WAV..." }, deviceButton { "Audio device..." };
    juce::ToggleButton bypass { "Bypass room (dry)" };
    juce::Slider freq, level;
    juce::Label freqLabel, levelLabel;
    juce::String statusText;

    juce::dsp::ConvolutionMessageQueue queue;
    juce::dsp::Convolution convL { juce::dsp::Convolution::NonUniform { 1024 }, queue };
    juce::dsp::Convolution convR { juce::dsp::Convolution::NonUniform { 1024 }, queue };
    std::atomic<bool> irReady { false }, playing { false }, bypassed { false };
    std::atomic<int> sourceType { 0 };
    std::atomic<float> sineHz { 60.0f }, gainLin { 0.25f };

    juce::SpinLock fileLock;
    std::shared_ptr<juce::AudioBuffer<float>> fileBuffer;
    juce::String fileName;
    int filePos = 0;
    double deviceSr = 48000.0;
    double phase = 0, sweepTime = 0;
    float pink[7] {};
    juce::Random random;
    juce::AudioBuffer<float> wL, wR;

    int listener = 0;
    juce::ThreadPool pool { 1 };
    std::atomic<int> jobCounter { 0 };
    std::unique_ptr<juce::FileChooser> chooser;
};
