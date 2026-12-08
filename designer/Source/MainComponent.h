#pragma once

#include "Document.h"
#include "Inspector.h"
#include "MaterialsPanel.h"
#include "AnalysisPanel.h"
#include "AuditionPanel.h"

/** Room Designer main window: toolbar | scene tree | 3D viewport | inspector, with
    Materials / Analysis / Audition tabs underneath. Geometry tools (push/pull, vertex drag,
    primitives, floor-plan extrude) are the next milestone; this pass edits numerically. */
class MainComponent : public juce::Component, private juce::ChangeListener, private juce::Timer
{
public:
    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool confirmDiscard();

    // automation hooks (used by --screenshot)
    bool isIdle() const { return doc.simIsCurrent() && analysis != nullptr && analysis->hasResult(); }
    void showTab (int i) { tabs.setCurrentTabIndex (i); }
    void setAnalysisView (int v) { analysis->setView (v); }
    void selectForDemo (const Pick& p) { select (p); }
    void loadTemplate (const juce::String& n) { doc.dirty = false; newFromTemplate (n); }
    std::function<void (const juce::String&)> onTitleChanged;

private:
    class SimThread;
    class TreeItem;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    void select (const Pick& p);
    void rebuildTree();
    void startSimulation();
    void simulationFinished (std::shared_ptr<rc::SimulationResult> result, int version);

    void newFromTemplate (const juce::String& name);
    void openRoom();
    void saveRoom (bool saveAs);

    acoustics::ui::ElectricBlueLookAndFeel lnf;
    RoomDocument doc;

    juce::TextButton newButton { "New" }, openButton { "Open..." }, saveButton { "Save" }, saveAsButton { "Save as..." };
    juce::ComboBox templateBox, qualityBox;
    juce::TextButton simulateButton { "Simulate" };
    juce::TextButton settingsButton { "Settings" };
    void showSettingsMenu();
    juce::String simStatus;
    float simProgress = 0;

    juce::TreeView tree;
    std::unique_ptr<juce::TreeViewItem> treeRoot;
    acoustics::ui::RoomViewport viewport;
    Inspector inspector;
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    MaterialsPanel* materials = nullptr;
    AnalysisPanel* analysis = nullptr;
    AuditionPanel* audition = nullptr;

    std::unique_ptr<SimThread> simThread;
    int lastStructureHash = -1;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::StretchableLayoutManager vLayout;
    std::unique_ptr<juce::StretchableLayoutResizerBar> vBar;
};
