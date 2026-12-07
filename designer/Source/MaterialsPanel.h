#pragma once

#include "Document.h"

/** Material library browser: frequency-response curves (absorption, reflection loss, reflected
    energy) for one or many materials, provenance (source/DOI/incidence/method), and a physical
    model generator (Delany-Bazley; Attenborough after Smardzewski et al. 2015) with Paris
    random-incidence conversion. Generated curves can be saved as custom materials. */
class MaterialsPanel : public juce::Component, private juce::ListBoxModel
{
public:
    explicit MaterialsPanel (RoomDocument& d);
    void libraryChanged();
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void selectedRowsChanged (int lastRow) override;

    void updatePlot();
    void updateInfo();
    std::function<juce::String (double)> valueLabel() const;
    double transform (double alpha) const;
    rc::models::ImpedanceFn currentModel() const;

    RoomDocument& doc;
    juce::ListBox list;
    juce::ComboBox view, modelType;
    acoustics::ui::PlotComponent plot;
    juce::TextEditor info;
    juce::Slider pA, pB, pC;
    juce::Label lA, lB, lC;
    juce::ToggleButton randomIncidence { "Random incidence (Paris)" };
    juce::TextButton saveModel { "Save model as custom material" }, exportPng { "Export PNG" }, exportCsv { "Export CSV" };
    std::unique_ptr<juce::FileChooser> chooser;
};
