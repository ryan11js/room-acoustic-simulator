#pragma once

#include "Document.h"

/** Paper-figure workbench: IR, energy decay, echo density, RT60 (simulated vs Sabine vs Eyring
    vs measured reference), frequency response (omni + both ears), room modes; ISO 3382 metric
    table with JND errors; pin-to-compare and PNG/CSV/WAV export. */
class AnalysisPanel : public juce::Component
{
public:
    explicit AnalysisPanel (RoomDocument& d);
    ~AnalysisPanel() override;

    /** Call when doc.sim or the room changed. */
    void simulationUpdated();
    void roomStructureChanged();
    int getListener() const { return juce::jmax (0, listenerBox.getSelectedItemIndex()); }
    bool hasResult() const { return result != nullptr && ! computing; }
    void setView (int v) { if (v >= 0 && v < viewButtons.size()) { viewButtons[v]->setToggleState (true, juce::dontSendNotification); showView (v); } }
    std::function<void (int)> onListenerChanged;

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Result
    {
        double fs = 48000;
        std::vector<float> omni;
        std::array<std::vector<float>, 2> ears;
        rc::BandMetrics metrics;
        rc::BandArray lateT60 {};
        juce::String label;
    };

    void recompute();
    void showView (int v);
    void refreshPlot();
    void refreshTable();
    void exportWav();

    RoomDocument& doc;
    juce::ComboBox listenerBox, speakerBox;
    juce::OwnedArray<juce::TextButton> viewButtons;
    juce::TextButton pin { "Pin" }, clearPins { "Clear pins" }, pngButton { "PNG" }, csvButton { "CSV" }, wavButton { "IR WAV" };
    acoustics::ui::PlotComponent plot;
    juce::TextEditor table;
    int currentView = 3;

    std::shared_ptr<Result> result;
    std::shared_ptr<const rc::SimulationResult> resultSim;
    juce::ThreadPool pool { 1 };
    std::atomic<int> jobCounter { 0 };
    bool computing = false;
    std::unique_ptr<juce::FileChooser> chooser;
};
