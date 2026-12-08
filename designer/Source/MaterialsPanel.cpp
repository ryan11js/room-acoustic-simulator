#include "MaterialsPanel.h"

using namespace acoustics::ui;

namespace
{
juce::String s (const std::string& x) { return juce::String::fromUTF8 (x.c_str()); }
}

MaterialsPanel::MaterialsPanel (RoomDocument& d) : doc (d)
{
    list.setModel (this);
    list.setMultipleSelectionEnabled (true);
    list.setRowHeight (30);
    list.setColour (juce::ListBox::backgroundColourId, colours::panel);
    addAndMakeVisible (list);

    view.addItemList ({ "Absorption coefficient alpha", "Reflection loss 10 log10(1 - alpha) [dB]", "Reflected energy [%]" }, 1);
    view.setSelectedId (1, juce::dontSendNotification);
    view.onChange = [this] { updatePlot(); };
    addAndMakeVisible (view);

    plot.setLogX (true);
    plot.setXRange (50, 10000);
    addAndMakeVisible (plot);

    info.setMultiLine (true);
    info.setReadOnly (true);
    info.setScrollbarsShown (true);
    info.setFont (uiFont (13.0f));
    addAndMakeVisible (info);

    modelType.addItemList ({ "Model: off", "Delany-Bazley (fibrous layer)", "Attenborough (Smardzewski 2015, wood/porous)" }, 1);
    modelType.setSelectedId (1, juce::dontSendNotification);
    modelType.onChange = [this] { updatePlot(); resized(); };
    addAndMakeVisible (modelType);

    auto setup = [this] (juce::Slider& sl, juce::Label& lb, const juce::String& name, double lo, double hi, double def, double skewMid)
    {
        sl.setSliderStyle (juce::Slider::LinearBar);
        sl.setRange (lo, hi, 0.0);
        if (skewMid > 0) sl.setSkewFactorFromMidPoint (skewMid);
        sl.setValue (def, juce::dontSendNotification);
        sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
        sl.onValueChange = [this] { updatePlot(); };
        lb.setText (name, juce::dontSendNotification);
        lb.setFont (uiFont (12.0f));
        lb.setColour (juce::Label::textColourId, colours::muted);
        addAndMakeVisible (sl);
        addAndMakeVisible (lb);
    };
    setup (pA, lA, "sigma [N s/m^4]", 1000, 100000, 10000, 10000);
    setup (pB, lB, "thickness [mm]", 5, 200, 50, 40);
    setup (pC, lC, "fibre radius [um]", 3, 40, 13, 0);
    pA.setNumDecimalPlacesToDisplay (0);
    pB.setNumDecimalPlacesToDisplay (1);
    pC.setNumDecimalPlacesToDisplay (1);
    randomIncidence.setToggleState (true, juce::dontSendNotification);
    randomIncidence.onClick = [this] { updatePlot(); };
    addAndMakeVisible (randomIncidence);

    saveModel.onClick = [this]
    {
        if (modelType.getSelectedId() <= 1) return;
        const bool rnd = randomIncidence.getToggleState();
        const bool db = modelType.getSelectedId() == 2;
        const juce::String name = db ? "DB layer " + juce::String ((int) pB.getValue()) + " mm, sigma " + juce::String ((int) pA.getValue())
                                     : "Attenborough " + juce::String ((int) pA.getValue()) + " kg/m3, " + juce::String ((int) pB.getValue()) + " mm";
        const juce::String desc = db ? "Delany & Bazley (1970) Applied Acoustics 3(2):105-116; rigid backing"
                                     : "Attenborough-type model as in Smardzewski et al. (2015) Holzforschung 69(4), Eqs. 4-13; rigid backing";
        auto m = rc::models::makeModelMaterial ("custom_" + std::to_string (juce::Time::currentTimeMillis()), name.toStdString(),
                                                currentModel(), rnd, pB.getValue(), db ? 0.0 : pA.getValue(),
                                                (desc + (rnd ? " (Paris random incidence)" : " (normal incidence)")).toStdString());
        auto user = acoustics::PresetLibrary::loadUserMaterials();
        user.push_back (m);
        acoustics::PresetLibrary::saveUserMaterials (user);
        doc.rebuildLibrary();
        libraryChanged();
    };
    exportPng.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Export plot", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("materials.png"), "*.png");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) plot.exportPng (fc.getResult()); });
    };
    exportCsv.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Export curves", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("materials.csv"), "*.csv");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) plot.exportCsv (fc.getResult()); });
    };
    for (auto* b : { &saveModel, &exportPng, &exportCsv }) addAndMakeVisible (b);

    libraryChanged();
}

void MaterialsPanel::libraryChanged()
{
    list.updateContent();
    if (list.getNumSelectedRows() == 0 && getNumRows() > 0) list.selectRow (0);
    updatePlot();
    repaint();
}

int MaterialsPanel::getNumRows() { return (int) doc.library.size(); }

void MaterialsPanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) doc.library.size()) return;
    const auto& m = doc.library[(size_t) row];
    if (selected)
    {
        g.setColour (colours::accentDim.withAlpha (0.35f));
        g.fillRect (0, 0, w, h);
    }
    g.setColour (juce::Colour (m.colour));
    g.fillRoundedRectangle (6.0f, 7.0f, 16.0f, (float) h - 14.0f, 3.0f);
    g.setColour (colours::text);
    g.setFont (uiFont (13.0f, selected));
    g.drawText (s (m.name), 30, 0, w - 140, h, juce::Justification::centredLeft);
    g.setColour (m.method == rc::MeasurementMethod::Estimate || m.method == rc::MeasurementMethod::Handbook ? colours::muted : colours::accent);
    g.setFont (uiFont (10.5f));
    juce::String badge = m.method == rc::MeasurementMethod::ImpedanceTube ? "TUBE" : m.method == rc::MeasurementMethod::InSitu ? "IN-SITU"
                       : m.method == rc::MeasurementMethod::Model ? "MODEL" : m.method == rc::MeasurementMethod::Estimate ? "ESTIMATE"
                       : m.method == rc::MeasurementMethod::Custom ? "CUSTOM" : "HANDBOOK";
    if (m.incidence == rc::Incidence::Normal) badge << " / NORMAL";
    g.drawText (badge, w - 112, 0, 106, h, juce::Justification::centredRight);
}

void MaterialsPanel::selectedRowsChanged (int) { updatePlot(); }

double MaterialsPanel::transform (double a) const
{
    a = juce::jlimit (0.0, 0.9999, a);
    switch (view.getSelectedId())
    {
        case 2: return 10.0 * std::log10 (1.0 - a);
        case 3: return 100.0 * (1.0 - a);
        default: return a;
    }
}

rc::models::ImpedanceFn MaterialsPanel::currentModel() const
{
    const double a = pA.getValue(), thick = pB.getValue() / 1000.0, radius = pC.getValue() * 1e-6;
    if (modelType.getSelectedId() == 2)
        return [a, thick] (double f) { return rc::models::delanyBazley (f, a, thick); };
    rc::models::AttenboroughParams p;
    p.bulkDensity = a;
    p.thicknessM = thick;
    p.fibreRadiusM = radius;
    return [p] (double f) { return rc::models::attenborough (f, p); };
}

void MaterialsPanel::updatePlot()
{
    const int v = view.getSelectedId();
    plot.clearSeries();
    plot.setTitle (v == 1 ? "Absorption vs frequency" : v == 2 ? "Reflection loss vs frequency" : "Reflected energy vs frequency");
    plot.setAxisLabels ("Frequency [Hz]", v == 1 ? "alpha" : v == 2 ? "dB" : "%");
    // alpha: zoom in for strong reflectors (plaster, tile) so differences stay visible
    double maxA = 0;
    const auto selRows = list.getSelectedRows();
    for (int i = 0; i < selRows.size(); ++i)
        if (selRows[i] >= 0 && selRows[i] < (int) doc.library.size())
            for (double a : doc.library[(size_t) selRows[i]].absorption) maxA = std::max (maxA, a);
    if (modelType.getSelectedId() > 1) maxA = 1.0;
    if (v == 1) plot.setYRange (0, maxA < 0.3 ? std::max (0.1, std::ceil (maxA * 12.5) / 10.0) : 1.0);
    else if (v == 2) plot.setYRange (maxA < 0.3 ? -2.0 : -30.0, 0);
    else plot.setYRange (maxA < 0.3 ? 70.0 : 0.0, 100);

    const auto rows = list.getSelectedRows();
    int colourIndex = 0;
    for (int i = 0; i < rows.size(); ++i)
    {
        const int r = rows[i];
        if (r < 0 || r >= (int) doc.library.size()) continue;
        const auto& m = doc.library[(size_t) r];
        const auto col = rows.size() == 1 ? colours::accent : colours::series (colourIndex++);
        // measured bands: solid line + markers; extrapolated end bands: dashed, no legend entry
        PlotComponent::Series meas;
        meas.name = s (m.name);
        meas.colour = col;
        meas.markers = true;
        for (int b = 0; b < rc::kNumBands; ++b)
            if (m.measured[(size_t) b] || m.method == rc::MeasurementMethod::Model || m.method == rc::MeasurementMethod::Custom)
            {
                meas.x.push_back (rc::kBandCentres[(size_t) b]);
                meas.y.push_back (transform (m.absorption[(size_t) b]));
            }
        plot.addSeries (meas);
        for (int b : { 0, rc::kNumBands - 1 })
            if (! m.measured[(size_t) b] && m.method != rc::MeasurementMethod::Model && m.method != rc::MeasurementMethod::Custom)
            {
                const int nb = b == 0 ? 1 : b - 1;
                PlotComponent::Series ex;
                ex.name = meas.name + " (extrapolated)";
                ex.colour = col;
                ex.dashed = true;
                ex.legend = false;
                ex.x = { rc::kBandCentres[(size_t) nb], rc::kBandCentres[(size_t) b] };
                ex.y = { transform (m.absorption[(size_t) nb]), transform (m.absorption[(size_t) b]) };
                plot.addSeries (ex);
            }
    }

    // physical model overlay
    const bool modelOn = modelType.getSelectedId() > 1;
    for (auto* c : { (juce::Component*) &pA, (juce::Component*) &pB, (juce::Component*) &lA, (juce::Component*) &lB,
                     (juce::Component*) &randomIncidence, (juce::Component*) &saveModel })
        c->setVisible (modelOn);
    const bool att = modelType.getSelectedId() == 3;
    pC.setVisible (att);
    lC.setVisible (att);
    if (modelOn)
    {
        if (att) { lA.setText ("bulk density [kg/m^3]", juce::dontSendNotification); if (pA.getMaximum() != 1200) { pA.setRange (100, 1200, 1); pA.setValue (220, juce::dontSendNotification); } }
        else     { lA.setText ("flow resistivity sigma [N s/m^4]", juce::dontSendNotification); if (pA.getMaximum() != 100000) { pA.setRange (1000, 100000, 1); pA.setSkewFactorFromMidPoint (10000); pA.setValue (10000, juce::dontSendNotification); } }
        const auto curve = rc::models::evaluate (currentModel(), 50, 10000, 160);
        for (int k = 0; k < 2; ++k)
        {
            const bool rnd = k == 1;
            PlotComponent::Series ms;
            ms.name = juce::String (att ? "Attenborough" : "Delany-Bazley") + (rnd ? " (Paris, random)" : " (normal incidence)");
            ms.colour = rnd ? juce::Colours::white : colours::series (1);
            ms.width = rnd == randomIncidence.getToggleState() ? 2.6f : 1.2f;
            ms.dashed = rnd != randomIncidence.getToggleState();
            ms.x = curve.frequencies;
            for (double a : rnd ? curve.alphaRandom : curve.alphaNormal) ms.y.push_back (transform (a));
            plot.addSeries (ms);
        }
        if (att)
        {
            const double phi = rc::models::porosityFromDensity (pA.getValue());
            const double sig = rc::models::flowResistivityFromDensity (pA.getValue(), pC.getValue() * 1e-6);
            plot.setNote ("Eq.4 porosity = " + juce::String (phi, 3) + ",  Eq.5 sigma = " + juce::String (sig / 1000.0, 1) + " kN s/m^4"
                          + "   (Smardzewski: model deviates from tube data below ~2 kHz)");
        }
        else plot.setNote ("Delany-Bazley valid for 0.01 < rho0 f / sigma < 1 (fibrous absorbers)");
    }
    else plot.setNote ("Solid = measured bands, dashed = extrapolated (63 Hz / 8 kHz). Ctrl/Shift-click to compare materials.");
    updateInfo();
}

void MaterialsPanel::updateInfo()
{
    const auto rows = list.getSelectedRows();
    if (rows.size() != 1 || rows[0] >= (int) doc.library.size()) { info.setText ("Select one material for details.", false); return; }
    const auto& m = doc.library[(size_t) rows[0]];
    juce::String t;
    t << s (m.name) << "\n";
    t << "Category: " << s (m.category) << "\n";
    t << "Data: " << rc::toString (m.method) << ", " << rc::toString (m.incidence) << "\n";
    if (m.thicknessMm > 0)
        t << "Thickness: " << (acoustics::Units::imperial() ? juce::String (m.thicknessMm / 25.4, 2) + " in (" + juce::String (m.thicknessMm) + " mm)"
                                                            : juce::String (m.thicknessMm) + " mm") << "\n";
    if (m.densityKgM3 > 0) t << "Density: " << m.densityKgM3 << " kg/m^3\n";
    t << "\nBand     alpha   s     loss\n";
    for (int b = 0; b < rc::kNumBands; ++b)
        t << juce::String (rc::kBandLabels[(size_t) b]).paddedRight (' ', 6) << "  " << juce::String (m.absorption[(size_t) b], 3)
          << (m.measured[(size_t) b] ? " " : "*") << "  " << juce::String (m.scattering[(size_t) b], 2) << "  "
          << juce::String (10.0 * std::log10 (std::max (1e-4, 1.0 - m.absorption[(size_t) b])), 1) << " dB\n";
    t << "(* = extrapolated)\n\nSource: " << s (m.source) << "\n";
    if (! m.doi.empty()) t << "DOI: " << s (m.doi) << "\n";
    if (! m.notes.empty()) t << "\nNotes: " << s (m.notes) << "\n";
    if (m.incidence == rc::Incidence::Normal)
        t << "\nNormal-incidence tube data: random-incidence absorption of porous layers is usually higher. "
             "Used as-is in the simulation (flagged).\n";
    info.setText (t, false);
}

void MaterialsPanel::paint (juce::Graphics& g) { g.fillAll (colours::background); }

void MaterialsPanel::resized()
{
    auto r = getLocalBounds().reduced (6);
    list.setBounds (r.removeFromLeft (300));
    r.removeFromLeft (6);
    auto right = r.removeFromRight (330);
    r.removeFromRight (6);
    auto top = r.removeFromTop (30);
    view.setBounds (top.removeFromLeft (330));
    top.removeFromLeft (8);
    exportCsv.setBounds (top.removeFromRight (100));
    top.removeFromRight (4);
    exportPng.setBounds (top.removeFromRight (100));
    r.removeFromTop (4);
    plot.setBounds (r);

    modelType.setBounds (right.removeFromTop (30));
    right.removeFromTop (4);
    if (modelType.getSelectedId() > 1)
    {
        for (auto [sl, lb] : { std::pair<juce::Slider*, juce::Label*> { &pA, &lA }, { &pB, &lB }, { &pC, &lC } })
        {
            if (! sl->isVisible() && sl == &pC) continue;
            lb->setBounds (right.removeFromTop (16));
            sl->setBounds (right.removeFromTop (24));
            right.removeFromTop (2);
        }
        randomIncidence.setBounds (right.removeFromTop (24));
        saveModel.setBounds (right.removeFromTop (28));
        right.removeFromTop (6);
    }
    info.setBounds (right);
}
