#pragma once

#include "PluginProcessor.h"

/** Valhalla-Room-like layout with a Fruity-Reeverb-like 3D view:
      header   : title, preset < >, seat
      left     : read-only 3D room (speakers, seats, materials)
      middle   : MIX PREDELAY DECAY LO CUT HI CUT | DIRECT EARLY LATE bars
      right    : [SPEAKERS] mute/solo/level per speaker   [LISTENER] head yaw, receiver, output, RT60
                 [PLAYER] audio-file player (replaces the input), room/dry A-B, render a file to disk
      footer   : room description + engine status
    Audio files can be dropped anywhere on the window. */
class AcousticSpaceEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit AcousticSpaceEditor (AcousticSpaceProcessor&);
    ~AcousticSpaceEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    static constexpr int kW = 1200, kH = 660;
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;

    class Content;
    class SpeakerRow;
    class ListenerPanel;
    class PlayerPanel;

    void timerCallback() override;
    void refreshFromRoom();
    void rebuildPresetList();
    void selectPresetIndex (int index);

    AcousticSpaceProcessor& proc;
    acoustics::ui::ElectricBlueLookAndFeel lnf;
    std::unique_ptr<Content> content;
    std::shared_ptr<const rc::RoomModel> shownRoom;
    std::vector<acoustics::PresetLibrary::Entry> presets;
    std::vector<bool> lastSpeakerOn;
    int lastSeat = -1;
    float lastYaw = 1e9f;
    juce::String lastStatus;
    bool wasBusy = true;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcousticSpaceEditor)
};
