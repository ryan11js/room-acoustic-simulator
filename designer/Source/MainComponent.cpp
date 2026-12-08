#include "MainComponent.h"

using namespace acoustics::ui;

namespace
{
juce::String s (const std::string& x) { return juce::String::fromUTF8 (x.c_str()); }
int structureHash (const rc::RoomModel& r)
{
    int h = (int) r.scene.solids.size() * 1000003 + (int) r.speakers.size() * 101 + (int) r.listeners.size() * 7;
    for (auto& sd : r.scene.solids) h = h * 31 + (int) sd.faces.size();
    return h;
}
} // namespace

// ---- simulation thread -------------------------------------------------------------------------
class MainComponent::SimThread : public juce::Thread
{
public:
    SimThread (MainComponent& o, rc::RoomModel r, rc::SimSettings st, int v)
        : juce::Thread ("Room simulation"), owner (o), room (std::move (r)), settings (st), version (v) {}
    ~SimThread() override { cancel = true; stopThread (20000); }

    void run() override
    {
        auto res = rc::simulateRoom (room, &settings, &cancel, [this] (double f, const std::string& stage)
        {
            progress = (float) f;
            const juce::SpinLock::ScopedLockType sl (lock);
            this->stage = s (stage);
        });
        if (cancel.load()) return;
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MainComponent> (&owner), res, v = version]
        {
            if (safe != nullptr) safe->simulationFinished (res, v);
        });
    }

    juce::String getStage() const { const juce::SpinLock::ScopedLockType sl (lock); return stage; }
    std::atomic<float> progress { 0 };
    std::atomic<bool> cancel { false };

private:
    MainComponent& owner;
    rc::RoomModel room;
    rc::SimSettings settings;
    int version;
    juce::String stage;
    mutable juce::SpinLock lock;
};

// ---- scene tree -------------------------------------------------------------------------------
class MainComponent::TreeItem : public juce::TreeViewItem
{
public:
    TreeItem (const juce::String& t, const juce::String& sub, Pick p, juce::Colour c, std::function<void (const Pick&)> cb)
        : text (t), subText (sub), pick (p), colour (c), onSelect (std::move (cb)) {}
    bool mightContainSubItems() override { return getNumSubItems() > 0; }
    juce::String getUniqueName() const override { return text + juce::String (pick.kind) + juce::String (pick.solid) + juce::String (pick.face) + juce::String (pick.index); }
    int getItemHeight() const override { return 22; }
    void paintItem (juce::Graphics& g, int w, int h) override
    {
        if (isSelected()) { g.setColour (colours::accentDim.withAlpha (0.35f)); g.fillRect (0, 0, w, h); }
        int x = 2;
        if (colour != juce::Colours::transparentBlack)
        {
            g.setColour (colour);
            g.fillRoundedRectangle ((float) x, 5.0f, 10.0f, (float) h - 10.0f, 2.0f);
            x += 16;
        }
        g.setColour (header ? colours::accent : colours::text);
        g.setFont (uiFont (13.0f, header));
        const int nameW = juce::jmin (w - x, (int) std::ceil (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text)) + 2);
        g.drawText (text, x, 0, nameW, h, juce::Justification::centredLeft, true);
        if (subText.isNotEmpty())
        {
            // secondary text only in the space right of the name (ellipsised), never on top of it
            const int sx = x + nameW + 10;
            if (w - 4 - sx > 24)
            {
                g.setColour (colours::muted);
                g.setFont (uiFont (11.0f));
                g.drawText (subText, sx, 0, w - 4 - sx, h, juce::Justification::centredRight, true);
            }
        }
    }
    void itemClicked (const juce::MouseEvent&) override { if (onSelect && ! header) onSelect (pick); }
    bool header = false;
    Pick pick;

private:
    juce::String text, subText;
    juce::Colour colour;
    std::function<void (const Pick&)> onSelect;
};

// ---- main component -----------------------------------------------------------------------------
MainComponent::MainComponent() : inspector (doc)
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);

    for (auto* b : { &newButton, &openButton, &saveButton, &saveAsButton, &simulateButton, &settingsButton }) addAndMakeVisible (b);
    settingsButton.setTooltip ("Display units (feet / metres)");
    settingsButton.onClick = [this] { showSettingsMenu(); };
    templateBox.setTextWhenNothingSelected ("Open template...");
    int id = 1;
    for (auto& n : rc::factoryPresetNames()) templateBox.addItem (s (n), id++);
    templateBox.onChange = [this]
    {
        const auto name = templateBox.getText();
        templateBox.setSelectedId (0, juce::dontSendNotification);
        if (name.isNotEmpty()) newFromTemplate (name);
    };
    addAndMakeVisible (templateBox);
    qualityBox.addItemList ({ "Draft (20k rays)", "Normal (100k rays)", "High (500k rays)" }, 1);
    qualityBox.setSelectedId (1, juce::dontSendNotification);
    addAndMakeVisible (qualityBox);

    newButton.onClick = [this] { newFromTemplate ("Recording Studio"); };
    openButton.onClick = [this] { openRoom(); };
    saveButton.onClick = [this] { saveRoom (false); };
    saveAsButton.onClick = [this] { saveRoom (true); };
    simulateButton.onClick = [this] { startSimulation(); };

    tree.setRootItemVisible (false);
    tree.setDefaultOpenness (true);
    tree.setIndentSize (14);
    addAndMakeVisible (tree);

    viewport.setRoom (&doc.room);
    viewport.onPick = [this] (const Pick& p) { select (p); };
    addAndMakeVisible (viewport);

    inspector.onEdited = [this] { doc.edited(); };
    inspector.onStructureChanged = [this] (const Pick& p) { rebuildTree(); select (p); analysis->roomStructureChanged(); };
    addAndMakeVisible (inspector);

    materials = new MaterialsPanel (doc);
    analysis = new AnalysisPanel (doc);
    audition = new AuditionPanel (doc);
    tabs.addTab ("Analysis", colours::panel, analysis, true);
    tabs.addTab ("Materials", colours::panel, materials, true);
    tabs.addTab ("Audition", colours::panel, audition, true);
    tabs.setTabBarDepth (36);
    addAndMakeVisible (tabs);
    analysis->onListenerChanged = [this] (int l)
    {
        viewport.setActiveListener (l);
        inspector.setActiveListener (l);
        audition->setListener (l);
    };

    vLayout.setItemLayout (0, 260, -0.8, -0.56);   // top: tree / viewport / inspector
    vLayout.setItemLayout (1, 6, 6, 6);            // resizer bar
    vLayout.setItemLayout (2, 220, -0.7, -0.44);   // bottom: tabs
    vBar = std::make_unique<juce::StretchableLayoutResizerBar> (&vLayout, 1, false);
    addAndMakeVisible (*vBar);

    doc.addChangeListener (this);
    rebuildTree();
    setWantsKeyboardFocus (true);
    setSize (1500, 940);
    startTimerHz (10);
    startSimulation();
}

MainComponent::~MainComponent()
{
    stopTimer();
    simThread.reset();
    doc.removeChangeListener (this);
    tabs.clearTabs();
    setLookAndFeel (nullptr);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster*)
{
    viewport.roomChanged();
    const int h = structureHash (doc.room);
    if (h != lastStructureHash) { rebuildTree(); analysis->roomStructureChanged(); }
    else tree.repaint();
    if (onTitleChanged) onTitleChanged (doc.title());
    analysis->simulationUpdated();   // shows "room edited since last simulation"
    repaint();
}

void MainComponent::rebuildTree()
{
    lastStructureHash = structureHash (doc.room);
    std::unique_ptr<juce::XmlElement> openness (tree.getOpennessState (true));
    tree.setRootItem (nullptr);
    auto onSel = [this] (const Pick& p) { select (p); };
    auto root = std::make_unique<TreeItem> ("root", "", Pick {}, juce::Colours::transparentBlack, nullptr);

    auto* roomItem = new TreeItem (s (doc.room.name), "room settings", Pick {}, juce::Colours::transparentBlack, onSel);
    root->addSubItem (roomItem);

    auto* solids = new TreeItem ("Geometry", juce::String ((int) doc.room.scene.solids.size()) + " solids", Pick {}, juce::Colours::transparentBlack, nullptr);
    solids->header = true;
    root->addSubItem (solids);
    for (int si = 0; si < (int) doc.room.scene.solids.size(); ++si)
    {
        const auto& sd = doc.room.scene.solids[(size_t) si];
        auto* solidItem = new TreeItem (s (sd.name), rc::toString (sd.role), Pick { Pick::Face, si, -1, -1, {} }, juce::Colours::transparentBlack, onSel);
        solids->addSubItem (solidItem);
        for (int fi = 0; fi < (int) sd.faces.size(); ++fi)
        {
            const auto& f = sd.faces[(size_t) fi];
            const auto* m = doc.room.findMaterial (f.materialId);
            solidItem->addSubItem (new TreeItem (s (f.name), m ? s (m->name) : juce::String ("?"), Pick { Pick::Face, si, fi, -1, {} },
                                                 juce::Colour (m ? m->colour : 0xff888888), onSel));
        }
        solidItem->setOpen (false);
    }
    auto* spk = new TreeItem ("Speakers", juce::String ((int) doc.room.speakers.size()), Pick {}, juce::Colours::transparentBlack, nullptr);
    spk->header = true;
    root->addSubItem (spk);
    for (int i = 0; i < (int) doc.room.speakers.size(); ++i)
    {
        const auto& sp = doc.room.speakers[(size_t) i];
        spk->addSubItem (new TreeItem (s (sp.name), juce::String (rc::toString (sp.type)) + " / " + rc::toString (sp.routing),
                                       Pick { Pick::Speaker, -1, -1, i, sp.position }, colours::accent, onSel));
    }
    auto* lis = new TreeItem ("Listener seats", juce::String ((int) doc.room.listeners.size()), Pick {}, juce::Colours::transparentBlack, nullptr);
    lis->header = true;
    root->addSubItem (lis);
    for (int i = 0; i < (int) doc.room.listeners.size(); ++i)
        lis->addSubItem (new TreeItem (s (doc.room.listeners[(size_t) i].name), {}, Pick { Pick::Listener, -1, -1, i, {} }, juce::Colours::white, onSel));

    treeRoot = std::move (root);
    tree.setRootItem (treeRoot.get());
    if (openness != nullptr) tree.restoreOpennessState (*openness, false);
}

void MainComponent::select (const Pick& p)
{
    viewport.setSelection (p);
    inspector.setSelection (p);
    if (p.kind == Pick::Listener)
    {
        viewport.setActiveListener (p.index);
        inspector.setActiveListener (p.index);
    }
}

void MainComponent::startSimulation()
{
    if (simThread != nullptr) simThread->cancel = true;
    simThread.reset();
    rc::SimSettings st = doc.room.settings;
    const int q = qualityBox.getSelectedItemIndex();
    if (q > 0) st.rayCount = rc::rayCountFor (q == 1 ? rc::SimQuality::Normal : rc::SimQuality::High);
    simThread = std::make_unique<SimThread> (*this, doc.room, st, doc.version);
    simThread->startThread();
    simStatus = "Simulating...";
}

void MainComponent::simulationFinished (std::shared_ptr<rc::SimulationResult> result, int version)
{
    doc.sim = result;
    doc.simVersion = version;
    simStatus = "Simulated in " + juce::String (result->computeSeconds, 2) + " s" + (version != doc.version ? "  (room edited since - re-run)" : "");
    analysis->simulationUpdated();
    audition->simulationUpdated();
    repaint();
}

void MainComponent::timerCallback()
{
    if (simThread != nullptr && simThread->isThreadRunning())
    {
        simProgress = simThread->progress.load();
        simStatus = simThread->getStage() + "  " + juce::String ((int) (simProgress * 100)) + "%";
        repaint (0, 0, getWidth(), 48);
    }
}

// ---- file operations ----------------------------------------------------------------------------
bool MainComponent::confirmDiscard()
{
    return ! doc.dirty || juce::NativeMessageBox::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Unsaved changes",
                                                                   "Discard changes to '" + s (doc.room.name) + "'?", this, nullptr);
}

void MainComponent::newFromTemplate (const juce::String& name)
{
    if (! confirmDiscard()) return;
    doc.replaceRoom (rc::makeFactoryPreset (name.toStdString()), {});
    viewport.setRoom (&doc.room);
    select ({});
    rebuildTree();
    materials->libraryChanged();
    startSimulation();
}

void MainComponent::openRoom()
{
    if (! confirmDiscard()) return;
    auto folder = acoustics::PresetLibrary::userRoomsFolder();
    folder.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Open room", folder, "*.room");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        rc::RoomModel r;
        juce::String err;
        if (! acoustics::RoomJson::load (f, r, err))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Open failed", err);
            return;
        }
        doc.replaceRoom (std::move (r), f);
        viewport.setRoom (&doc.room);
        select ({});
        rebuildTree();
        materials->libraryChanged();
        startSimulation();
    });
}

void MainComponent::saveRoom (bool saveAs)
{
    auto write = [this] (const juce::File& f)
    {
        juce::String err;
        doc.pruneMaterials();
        if (acoustics::RoomJson::save (doc.room, f, err))
        {
            doc.file = f;
            doc.dirty = false;
            simStatus = "Saved " + f.getFullPathName() + "  (the plugin lists it after 'Rescan')";
            if (onTitleChanged) onTitleChanged (doc.title());
            repaint();
        }
        else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Save failed", err);
    };
    if (! saveAs && doc.file != juce::File()) { write (doc.file); return; }
    auto folder = acoustics::PresetLibrary::userRoomsFolder();
    folder.createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save room (plugin reads this folder)",
                                                   folder.getChildFile (acoustics::PresetLibrary::safeFileName (s (doc.room.name)) + ".room"), "*.room");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                          [write] (const juce::FileChooser& fc) { if (fc.getResult() != juce::File()) write (fc.getResult().withFileExtension ("room")); });
}

bool MainComponent::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress ('s', juce::ModifierKeys::ctrlModifier, 0)) { saveRoom (false); return true; }
    if (k == juce::KeyPress ('o', juce::ModifierKeys::ctrlModifier, 0)) { openRoom(); return true; }
    if (k == juce::KeyPress (juce::KeyPress::F5Key)) { startSimulation(); return true; }
    if (k == juce::KeyPress::escapeKey) { select ({}); return true; }
    return false;
}

// ---- layout ---------------------------------------------------------------------------------
void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    auto bar = getLocalBounds().removeFromTop (48);
    g.setColour (colours::panel);
    g.fillRect (bar);
    g.setColour (colours::text);
    g.setFont (uiFont (22.0f, true));
    g.drawText ("Room Designer", bar.removeFromLeft (190).reduced (14, 0), juce::Justification::centredLeft);

    auto status = bar.removeFromRight (420).reduced (10, 8);
    const bool running = simThread != nullptr && simThread->isThreadRunning();
    g.setColour (running ? colours::accent : (doc.simIsCurrent() ? colours::good : colours::muted));
    g.setFont (uiFont (12.5f, true));
    g.drawFittedText (running ? simStatus : (doc.simIsCurrent() ? simStatus : juce::String ("Room changed - press Simulate (F5)")),
                      status.removeFromTop (18), juce::Justification::centredRight, 1);
    if (running)
    {
        auto p = status.removeFromTop (8).toFloat().withTrimmedLeft (status.getWidth() * 0.4f);
        g.setColour (colours::track);
        g.fillRoundedRectangle (p, 3.0f);
        g.setColour (colours::accent);
        g.fillRoundedRectangle (p.withWidth (p.getWidth() * simProgress), 3.0f);
    }
}

void MainComponent::showSettingsMenu()
{
    using U = acoustics::Units;
    juce::PopupMenu units;
    units.addItem (1, "Feet and inches (ft, in, ft" + juce::String (juce::CharPointer_UTF8 ("\xc2\xb3")) + ", F)", true, U::imperial());
    units.addItem (2, "Metres (m, cm, m" + juce::String (juce::CharPointer_UTF8 ("\xc2\xb3")) + ", C)", true, ! U::imperial());
    juce::PopupMenu menu;
    menu.addSectionHeader ("Display units");
    menu.addSubMenu ("Units", units);
    menu.addSeparator();
    menu.addItem (3, "Typed lengths may carry a unit: 12'6\", 150 in, 3.2 m, 45 cm", false, false);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&settingsButton), [this] (int r)
    {
        if (r == 1) U::set (U::System::Imperial);
        if (r == 2) U::set (U::System::Metric);
        repaint();
    });
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (48).reduced (8, 8);
    const bool narrow = getWidth() < 1250;
    bar.removeFromLeft (narrow ? 150 : 190);
    for (auto* b : { &newButton, &openButton, &saveButton, &saveAsButton })
    {
        b->setBounds (bar.removeFromLeft (b == &saveAsButton ? (narrow ? 82 : 96) : (narrow ? 62 : 76)));
        bar.removeFromLeft (4);
    }
    bar.removeFromLeft (8);
    simulateButton.setBounds (bar.removeFromRight (narrow ? 96 : 110));
    bar.removeFromRight (6);
    qualityBox.setBounds (bar.removeFromRight (narrow ? 130 : 170));
    bar.removeFromRight (6);
    settingsButton.setBounds (bar.removeFromRight (narrow ? 74 : 84));
    bar.removeFromRight (16);
    templateBox.setBounds (bar.removeFromLeft (juce::jmin (bar.getWidth(), 260)));

    r.reduce (6, 6);
    juce::Component dummyTop, dummyBottom;
    juce::Component* comps[] = { &dummyTop, vBar.get(), &dummyBottom };
    vLayout.layOutComponents (comps, 3, r.getX(), r.getY(), r.getWidth(), r.getHeight(), true, true);
    auto top = dummyTop.getBounds();
    tabs.setBounds (dummyBottom.getBounds());

    tree.setBounds (top.removeFromLeft (juce::jlimit (190, 280, (int) (getWidth() * 0.19))));
    top.removeFromLeft (6);
    inspector.setBounds (top.removeFromRight (juce::jlimit (300, 380, (int) (getWidth() * 0.26))));
    top.removeFromRight (6);
    viewport.setBounds (top);
}
