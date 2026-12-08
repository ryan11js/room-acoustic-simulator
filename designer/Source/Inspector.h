#pragma once

#include "Properties.h"

/** Numeric property editor for the current selection (room, solid, face, speaker, listener). */
class Inspector : public juce::Component
{
public:
    explicit Inspector (RoomDocument& d);
    ~Inspector() override;

    void setSelection (const Pick& p);
    void rebuild();
    void setActiveListener (int l) { activeListener = l; }

    /** After a property edit (geometry/material/speaker values changed). */
    std::function<void()> onEdited;
    /** After a structural change (add/delete) - the new selection. */
    std::function<void (const Pick&)> onStructureChanged;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void addRoomProperties (juce::Array<juce::PropertyComponent*>&);
    void addSolidProperties (juce::Array<juce::PropertyComponent*>&);
    void addFaceProperties (juce::Array<juce::PropertyComponent*>&);
    void addSpeakerProperties (juce::Array<juce::PropertyComponent*>&);
    void addListenerProperties (juce::Array<juce::PropertyComponent*>&);
    void updatePreview();
    void edited();
    void structureChanged (const Pick& p);

    RoomDocument& doc;
    Pick sel;
    int activeListener = 0;
    juce::String heading;
    juce::PropertyPanel panel;
    acoustics::ui::PlotComponent preview;
    bool showPreview = false;
    int unitsListener = 0;
};
