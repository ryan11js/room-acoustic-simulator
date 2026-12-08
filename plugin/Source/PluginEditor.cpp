#include "PluginEditor.h"

using namespace acoustics::ui;

// ---- speaker row ----------------------------------------------------------------------------
class AcousticSpaceEditor::SpeakerRow : public juce::Component
{
public:
    SpeakerRow (AcousticSpaceProcessor& p, int idx, const rc::Speaker& s) : proc (p), index (idx), level ("", true)
    {
        name = s.name;
        info = juce::String (rc::toString (s.type)) + "  |  " + rc::toString (s.routing);
        if (s.highPassHz > 0 || s.lowPassHz > 0)
            info << "  |  " << (s.highPassHz > 0 ? juce::String ((int) s.highPassHz) : juce::String ("-")) << "-"
                 << (s.lowPassHz > 0 ? juce::String ((int) s.lowPassHz) : juce::String ("-")) << " Hz";
        for (auto* b : { &mute, &solo })
        {
            b->setClickingTogglesState (true);
            addAndMakeVisible (*b);
            b->onClick = [this] { push(); };
        }
        level.slider.setRange (-24.0, 12.0, 0.5);
        level.slider.setDoubleClickReturnValue (true, 0.0);
        level.slider.textFromValueFunction = [] (double v) { return juce::String (v, 1) + " dB"; };
        level.slider.onDragEnd = [this] { push(); };
        level.slider.onValueChange = [this] { if (! level.slider.isMouseButtonDown()) push(); };
        addAndMakeVisible (level);
        const auto st = proc.getSpeakerStates();
        if (index < (int) st.size())
        {
            mute.setToggleState (st[(size_t) index].mute, juce::dontSendNotification);
            solo.setToggleState (st[(size_t) index].solo, juce::dontSendNotification);
            level.slider.setValue (st[(size_t) index].levelDb, juce::dontSendNotification);
        }
    }

    void push()
    {
        proc.setSpeakerState (index, { mute.getToggleState(), solo.getToggleState(), level.slider.getValue() });
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2, 2);
        g.setColour (colours::raised.withAlpha (0.6f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (colours::text);
        g.setFont (uiFont (13.0f, true));
        g.drawText (name, r.reduced (8, 4).withHeight (18).withTrimmedRight (130), juce::Justification::centredLeft);
        g.setColour (colours::muted);
        g.setFont (uiFont (11.0f));
        g.drawText (info, r.reduced (8, 4).withTrimmedTop (20).withTrimmedRight (130), juce::Justification::topLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (6, 6);
        level.setBounds (r.removeFromRight (50));
        r.removeFromRight (4);
        auto btns = r.removeFromRight (72).withSizeKeepingCentre (72, 26);
        mute.setBounds (btns.removeFromLeft (34));
        btns.removeFromLeft (4);
        solo.setBounds (btns);
    }

private:
    AcousticSpaceProcessor& proc;
    int index;
    juce::String name, info;
    juce::TextButton mute { "M" }, solo { "S" };
    Knob level;
};

// ---- listener panel ----------------------------------------------------------------------------
class AcousticSpaceEditor::ListenerPanel : public juce::Component
{
public:
    explicit ListenerPanel (AcousticSpaceProcessor& p) : proc (p), yaw ("Head yaw"), output ("Output")
    {
        addAndMakeVisible (yaw);
        addAndMakeVisible (output);
        receiver.addItemList ({ "Binaural (head model)", "ORTF mic pair", "Omni (mono)" }, 1);
        addAndMakeVisible (receiver);
        yawAtt = std::make_unique<SliderAtt> (proc.apvts, "headyaw", yaw.slider);
        outAtt = std::make_unique<SliderAtt> (proc.apvts, "output", output.slider);
        recAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "receiver", receiver);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::muted);
        g.setFont (uiFont (12.0f, true));
        g.drawText ("RECEIVER", receiverLabel, juce::Justification::centredLeft);

        // RT60 per band (ray-traced), mini bar chart
        auto r = rtArea.toFloat();
        g.setColour (colours::muted);
        g.drawText ("RT60 (ray-traced, s)", r.removeFromTop (16), juce::Justification::centredLeft);
        const auto t = proc.getEngine().getLateT60();
        double tMax = 0.1;
        for (double v : t) tMax = std::max (tMax, v);
        const float bw = r.getWidth() / rc::kNumBands;
        auto labels = r.removeFromBottom (14);
        for (int b = 0; b < rc::kNumBands; ++b)
        {
            const float h = (float) (t[(size_t) b] / tMax) * (r.getHeight() - 14);
            auto bar = juce::Rectangle<float> (r.getX() + b * bw + 3, r.getBottom() - h, bw - 6, h);
            g.setColour (colours::barFill);
            g.fillRect (bar);
            g.setColour (colours::accent);
            g.fillRect (bar.withHeight (std::min (3.0f, h)));
            g.setColour (colours::text);
            g.setFont (uiFont (10.0f));
            g.drawText (juce::String (t[(size_t) b], t[(size_t) b] < 1 ? 2 : 1), juce::Rectangle<float> (bar.getX() - 4, bar.getY() - 13, bw, 12),
                        juce::Justification::centred);
            g.setColour (colours::muted);
            g.drawText (rc::kBandLabels[(size_t) b], juce::Rectangle<float> (r.getX() + b * bw, labels.getY(), bw, 14), juce::Justification::centred);
        }

        g.setColour (colours::muted);
        g.setFont (uiFont (12.0f));
        const auto& e = proc.getEngine();
        g.drawFittedText ("Volume " + acoustics::Units::volume (e.getVolume()) + "   |   Schroeder f " + juce::String ((int) e.getSchroederFrequency())
                              + " Hz\nBelow f_S the room is modal: geometric acoustics is approximate.",
                          infoArea, juce::Justification::topLeft, 3);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto top = r.removeFromTop (130);
        yaw.setBounds (top.removeFromLeft (top.getWidth() / 2).reduced (6));
        output.setBounds (top.reduced (6));
        r.removeFromTop (6);
        receiverLabel = r.removeFromTop (18);
        receiver.setBounds (r.removeFromTop (28));
        r.removeFromTop (14);
        rtArea = r.removeFromTop (140);
        r.removeFromTop (8);
        infoArea = r;
    }

private:
    AcousticSpaceProcessor& proc;
    Knob yaw, output;
    juce::ComboBox receiver;
    std::unique_ptr<SliderAtt> yawAtt, outAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> recAtt;
    juce::Rectangle<int> receiverLabel, rtArea, infoArea;
};


// ---- player panel ------------------------------------------------------------------------------------
class AcousticSpaceEditor::PlayerPanel : public juce::Component, private juce::Timer
{
public:
    explicit PlayerPanel (AcousticSpaceProcessor& p) : proc (p)
    {
        for (auto* b : { &loadButton, &playButton, &stopButton, &loopButton, &roomButton, &dryButton, &renderButton })
            addAndMakeVisible (b);
        loopButton.setClickingTogglesState (true);
        loopButton.setToggleState (proc.getPlayerLoop(), juce::dontSendNotification);
        loopButton.onClick = [this] { proc.setPlayerLoop (loopButton.getToggleState()); };
        for (auto* b : { &roomButton, &dryButton })
        {
            b->setClickingTogglesState (true);
            b->setRadioGroupId (78);
        }
        (proc.isRoomBypassed() ? dryButton : roomButton).setToggleState (true, juce::dontSendNotification);
        roomButton.onClick = [this] { proc.setRoomBypassed (false); };
        dryButton.onClick = [this] { proc.setRoomBypassed (true); };
        loadButton.onClick = [this] { chooseFile(); };
        playButton.onClick = [this]
        {
            if (! proc.hasPlayerFile()) { chooseFile(); return; }
            proc.setPlayerPlaying (! proc.isPlayerPlaying());
            refresh();
        };
        stopButton.onClick = [this] { proc.setPlayerPlaying (false); proc.setPlayerPositionSeconds (0); refresh(); };
        renderButton.onClick = [this] { chooseRender(); };

        position.setSliderStyle (juce::Slider::LinearHorizontal);
        position.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        position.setRange (0.0, 1.0);
        position.onDragStart = [this] { dragging = true; };
        position.onDragEnd = [this] { dragging = false; };
        position.onValueChange = [this]
        {
            if (dragging || position.isMouseButtonDown())
                proc.setPlayerPositionSeconds (position.getValue() * proc.getPlayerLengthSeconds());
        };
        addAndMakeVisible (position);
        lastDir = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        refresh();
        startTimerHz (15);
    }

    void loadFile (const juce::File& f, bool autoPlay)
    {
        juce::String err;
        if (proc.loadPlayerFile (f, err))
        {
            lastDir = f.getParentDirectory();
            message = {};
            if (autoPlay) proc.setPlayerPlaying (true);
        }
        else
        {
            message = err;
        }
        refresh();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::muted);
        g.setFont (uiFont (12.0f, true));
        g.drawText ("FILE PLAYER", titleArea, juce::Justification::centredLeft);

        auto r = fileArea.toFloat();
        g.setColour (colours::raised.withAlpha (0.6f));
        g.fillRoundedRectangle (r, 6.0f);
        auto t = r.reduced (8, 4);
        g.setColour (proc.hasPlayerFile() ? colours::text : colours::muted);
        g.setFont (uiFont (13.0f, true));
        g.drawFittedText (proc.hasPlayerFile() ? proc.getPlayerFileName() : juce::String ("No file loaded"),
                          t.removeFromTop (20).toNearestInt(), juce::Justification::centredLeft, 1);
        g.setColour (colours::muted);
        g.setFont (uiFont (12.0f));
        g.drawText (timeText(), t, juce::Justification::centredLeft);

        g.setColour (colours::muted);
        g.setFont (uiFont (12.0f, true));
        g.drawText ("LISTEN", abLabel, juce::Justification::centredLeft);
        g.drawText ("RENDER", renderLabel, juce::Justification::centredLeft);

        g.setFont (uiFont (11.5f));
        g.setColour (message.isNotEmpty() ? colours::warning : colours::muted);
        g.drawFittedText (message.isNotEmpty() ? message
                                               : juce::String ("Plays through the room instead of the input. Drop audio files anywhere on the window."),
                          hintArea, juce::Justification::topLeft, 3);

        const auto status = proc.getRenderStatus();
        if (proc.isRendering())
        {
            auto bar = statusArea.toFloat().removeFromTop (6.0f);
            g.setColour (colours::track);
            g.fillRoundedRectangle (bar, 3.0f);
            g.setColour (colours::accent);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * proc.getRenderProgress()), 3.0f);
        }
        g.setColour (proc.isRendering() ? colours::accent : colours::text);
        g.setFont (uiFont (11.5f));
        g.drawFittedText (status.isNotEmpty() ? status
                                              : juce::String ("Renders a file through the current room, seat, speakers and knobs (offline, WAV/FLAC 24-bit)."),
                          statusArea.withTrimmedTop (10), juce::Justification::topLeft, 4);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        titleArea = r.removeFromTop (18);
        r.removeFromTop (4);
        loadButton.setBounds (r.removeFromTop (30));
        r.removeFromTop (8);
        fileArea = r.removeFromTop (46);
        r.removeFromTop (6);
        position.setBounds (r.removeFromTop (22));
        r.removeFromTop (6);
        auto row = r.removeFromTop (30);
        const int w3 = (row.getWidth() - 8) / 3;
        playButton.setBounds (row.removeFromLeft (w3));
        row.removeFromLeft (4);
        stopButton.setBounds (row.removeFromLeft (w3));
        row.removeFromLeft (4);
        loopButton.setBounds (row);
        r.removeFromTop (14);
        abLabel = r.removeFromTop (18);
        auto ab = r.removeFromTop (30);
        roomButton.setBounds (ab.removeFromLeft (ab.getWidth() / 2).reduced (0, 0).withTrimmedRight (2));
        dryButton.setBounds (ab.withTrimmedLeft (2));
        r.removeFromTop (8);
        hintArea = r.removeFromTop (48);
        r.removeFromTop (8);
        renderLabel = r.removeFromTop (18);
        renderButton.setBounds (r.removeFromTop (30));
        r.removeFromTop (8);
        statusArea = r;
    }

private:
    void timerCallback() override
    {
        refresh();
        const auto st = proc.getRenderStatus();
        const bool rendering = proc.isRendering();
        const juce::String t = timeText();
        if (t != lastTime || st != lastStatus || rendering || rendering != wasRendering)
            repaint();
        lastTime = t;
        lastStatus = st;
        wasRendering = rendering;
    }

    void refresh()
    {
        playButton.setButtonText (proc.isPlayerPlaying() ? "Pause" : "Play");
        const double len = proc.getPlayerLengthSeconds();
        if (! dragging && ! position.isMouseButtonDown())
            position.setValue (len > 0 ? proc.getPlayerPositionSeconds() / len : 0.0, juce::dontSendNotification);
        position.setEnabled (len > 0);
        renderButton.setEnabled (! proc.isRendering());
        (proc.isRoomBypassed() ? dryButton : roomButton).setToggleState (true, juce::dontSendNotification);
    }

    static juce::String mmss (double s)
    {
        const int t = (int) std::floor (juce::jmax (0.0, s));
        return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2);
    }

    juce::String timeText() const
    {
        if (! proc.hasPlayerFile()) return "wav / aiff / flac / ogg / mp3";
        return mmss (proc.getPlayerPositionSeconds()) + " / " + mmss (proc.getPlayerLengthSeconds())
               + (proc.isPlayerPlaying() ? "   playing" : "   paused");
    }

    void chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Load an audio file to play through the room", lastDir,
                                                       "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile()) loadFile (f, true);
                              });
    }

    void chooseRender()
    {
        auto startSave = [this] (const juce::File& in)
        {
            juce::String room = "room", seat = "seat";
            if (auto r = proc.getRoom())
            {
                room = acoustics::PresetLibrary::safeFileName (juce::String (r->name));
                if (proc.getSeat() < (int) r->listeners.size())
                    seat = acoustics::PresetLibrary::safeFileName (juce::String (r->listeners[(size_t) proc.getSeat()].name));
            }
            const auto suggestion = in.getParentDirectory().getChildFile (in.getFileNameWithoutExtension() + " - " + room + " - " + seat + ".wav");
            chooser = std::make_unique<juce::FileChooser> ("Render through the room to...", suggestion, "*.wav;*.flac");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this, in] (const juce::FileChooser& fc)
                                  {
                                      auto out = fc.getResult();
                                      if (out == juce::File()) return;
                                      if (! out.hasFileExtension ("wav;flac")) out = out.withFileExtension ("wav");
                                      proc.startRender (in, out);
                                      repaint();
                                  });
        };

        juce::File in;
        {
            // render the loaded player file if there is one, otherwise ask for a file
            if (proc.hasPlayerFile())
                in = lastLoaded();
        }
        if (in.existsAsFile()) { startSave (in); return; }
        chooser = std::make_unique<juce::FileChooser> ("Audio file to render through the room", lastDir, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [startSave] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile()) startSave (f);
                              });
    }

    juce::File lastLoaded() const { return lastDir.getChildFile (proc.getPlayerFileName()); }

    AcousticSpaceProcessor& proc;
    juce::TextButton loadButton { "Load audio file..." }, playButton { "Play" }, stopButton { "Stop" }, loopButton { "Loop" };
    juce::TextButton roomButton { "Room" }, dryButton { "Dry (bypass)" }, renderButton { "Render file to disk..." };
    juce::Slider position;
    bool dragging = false, wasRendering = false;
    juce::File lastDir;
    juce::String message, lastTime, lastStatus;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> titleArea, fileArea, abLabel, hintArea, renderLabel, statusArea;
};

// ---- content (fixed design size, scaled by the editor) ---------------------------------------------
class AcousticSpaceEditor::Content : public juce::Component
{
public:
    explicit Content (AcousticSpaceEditor& ed) : editor (ed), listener (ed.proc), player (ed.proc)
    {
        auto& apvts = ed.proc.apvts;
        const char* ids[] = { "mix", "predelay", "decay", "lowcut", "highcut", "direct", "early", "late" };
        const char* names[] = { "Mix", "Predelay", "Decay", "Lo Cut", "Hi Cut", "Direct", "Early", "Late" };
        for (int i = 0; i < 8; ++i)
        {
            bars.push_back (std::make_unique<BarSlider> (names[i]));
            addAndMakeVisible (*bars.back());
            atts.push_back (std::make_unique<SliderAtt> (apvts, ids[i], bars.back()->slider));
        }
        addAndMakeVisible (viewport);
        viewport.setShowLabels (false);

        prev.onClick = [this] { editor.selectPresetIndex (presetBox.getSelectedItemIndex() - 1); };
        next.onClick = [this] { editor.selectPresetIndex (presetBox.getSelectedItemIndex() + 1); };
        presetBox.onChange = [this]
        {
            if (presetBox.getSelectedId() == 9999) { editor.rebuildPresetList(); return; }
            editor.selectPresetIndex (presetBox.getSelectedItemIndex());
        };
        seatBox.onChange = [this] { if (seatBox.getSelectedItemIndex() >= 0) editor.proc.setSeat (seatBox.getSelectedItemIndex()); };
        for (auto* c : { (juce::Component*) &prev, (juce::Component*) &next, (juce::Component*) &presetBox, (juce::Component*) &seatBox })
            addAndMakeVisible (c);
        unitsButton.setTooltip ("Display units: click to switch between feet and metres");
        unitsButton.onClick = [this]
        {
            using U = acoustics::Units;
            U::set (U::imperial() ? U::System::Metric : U::System::Imperial);
            unitsButton.setButtonText (U::lengthUnit());
            repaint();
            listener.repaint();
        };
        unitsButton.setButtonText (acoustics::Units::lengthUnit());
        addAndMakeVisible (unitsButton);

        for (auto* t : { &speakersTab, &listenerTab, &playerTab })
        {
            t->setClickingTogglesState (true);
            t->setRadioGroupId (77);
            t->onClick = [this] { showTab(); };
            addAndMakeVisible (t);
        }
        speakersTab.setToggleState (true, juce::dontSendNotification);
        speakerScroll.setViewedComponent (&speakerList, false);
        speakerScroll.setScrollBarsShown (true, false);
        addAndMakeVisible (speakerScroll);
        addChildComponent (listener);
        addChildComponent (player);
        showTab();
    }

    void showTab()
    {
        speakerScroll.setVisible (speakersTab.getToggleState());
        listener.setVisible (listenerTab.getToggleState());
        player.setVisible (playerTab.getToggleState());
    }

    void showPlayer()
    {
        playerTab.setToggleState (true, juce::dontSendNotification);
        showTab();
    }

    void rebuildSpeakers (const rc::RoomModel& room)
    {
        rows.clear();
        for (int i = 0; i < (int) room.speakers.size(); ++i)
        {
            rows.push_back (std::make_unique<SpeakerRow> (editor.proc, i, room.speakers[(size_t) i]));
            speakerList.addAndMakeVisible (*rows.back());
        }
        layoutSpeakers();
    }

    void layoutSpeakers()
    {
        const int w = speakerScroll.getWidth() - (rows.size() * 54 > (size_t) speakerScroll.getHeight() ? 10 : 0);
        speakerList.setSize (w, (int) rows.size() * 54);
        for (size_t i = 0; i < rows.size(); ++i) rows[i]->setBounds (0, (int) i * 54, w, 54);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::background);
        g.setColour (colours::text);
        g.setFont (uiFont (40.0f, true));
        g.drawText ("Acoustic Space", juce::Rectangle<int> (22, 6, 420, 52), juce::Justification::centredLeft);
        g.setColour (colours::muted);
        g.setFont (uiFont (12.0f, true));
        g.drawText ("PRESET", juce::Rectangle<int> (500, 8, 100, 14), juce::Justification::centredLeft);
        g.drawText ("SEAT", juce::Rectangle<int> (884, 8, 100, 14), juce::Justification::centredLeft);

        drawPanel (g, viewArea.toFloat(), 12.0f);
        drawPanel (g, barArea.toFloat(), 12.0f);
        drawPanel (g, tabArea.toFloat(), 12.0f);
        // divider between room bars and level bars
        g.setColour (colours::outline);
        const int dx = bars[5]->getX() - 7;
        g.drawVerticalLine (dx, (float) barArea.getY() + 20, (float) barArea.getBottom() - 20);

        // footer
        auto foot = footer;   // local copy: never shrink the member while painting
        auto statusArea = foot.removeFromRight (300);
        if (auto room = editor.shownRoom)
        {
            g.setColour (colours::text);
            g.setFont (uiFont (12.5f));
            g.drawFittedText (juce::String (room->name) + ": " + juce::String (room->description), foot.withTrimmedRight (20),
                              juce::Justification::centredLeft, 3, 1.0f);
        }
        g.setColour (editor.proc.getEngine().isBusy() ? colours::accent : colours::muted);
        g.setFont (uiFont (12.0f));
        g.drawFittedText (editor.proc.getEngine().getStatus(), statusArea, juce::Justification::centredRight, 2);
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        auto& e = editor.proc.getEngine();
        if (e.isBusy() || ! editor.proc.isIrReady())
        {
            auto r = viewArea.reduced (40).withHeight (64).withY (viewArea.getCentreY() - 32).toFloat();
            g.setColour (colours::background.withAlpha (0.85f));
            g.fillRoundedRectangle (r, 10.0f);
            g.setColour (colours::accent);
            g.setFont (uiFont (15.0f, true));
            g.drawText ("Simulating room...  " + juce::String ((int) (e.getProgress() * 100)) + "%", r.removeFromTop (38), juce::Justification::centred);
            auto bar = r.reduced (20, 8).withHeight (6);
            g.setColour (colours::track);
            g.fillRoundedRectangle (bar, 3.0f);
            g.setColour (colours::accent);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * e.getProgress()), 3.0f);
        }
    }

    void resized() override
    {
        prev.setBounds (500, 24, 30, 30);
        presetBox.setBounds (534, 24, 300, 30);
        next.setBounds (838, 24, 30, 30);
        seatBox.setBounds (884, 24, 300, 30);

        viewArea = { 16, 68, 430, 528 };
        barArea = { 458, 68, 430, 528 };
        tabArea = { 900, 68, 284, 528 };
        footer = { 22, 604, kW - 44, 48 };

        viewport.setBounds (viewArea.reduced (6));
        unitsButton.setBounds (viewArea.getRight() - 52, viewArea.getY() + 12, 40, 22);
        auto b = barArea.reduced (14, 18);
        const int bw = (b.getWidth() - 14) / 8;
        for (int i = 0; i < 8; ++i)
        {
            if (i == 5) b.removeFromLeft (14);
            bars[(size_t) i]->setBounds (b.removeFromLeft (bw).reduced (3, 0));
        }

        auto t = tabArea.reduced (10);
        auto tabs = t.removeFromTop (34);
        const int tw = tabs.getWidth() / 3;
        speakersTab.setBounds (tabs.removeFromLeft (tw).reduced (2));
        listenerTab.setBounds (tabs.removeFromLeft (tw).reduced (2));
        playerTab.setBounds (tabs.reduced (2));
        t.removeFromTop (6);
        speakerScroll.setBounds (t);
        listener.setBounds (t);
        player.setBounds (t);
        layoutSpeakers();
    }

    AcousticSpaceEditor& editor;
    RoomViewport viewport;
    std::vector<std::unique_ptr<BarSlider>> bars;
    std::vector<std::unique_ptr<SliderAtt>> atts;
    juce::TextButton prev { "<" }, next { ">" };
    juce::TextButton unitsButton { "ft" };
    juce::ComboBox presetBox, seatBox;
    juce::TextButton speakersTab { "Speakers" }, listenerTab { "Listener" }, playerTab { "Player" };
    juce::Viewport speakerScroll;
    juce::Component speakerList;
    std::vector<std::unique_ptr<SpeakerRow>> rows;
    ListenerPanel listener;
    PlayerPanel player;
    juce::Rectangle<int> viewArea, barArea, tabArea, footer;
};

// ---- editor --------------------------------------------------------------------------------------
AcousticSpaceEditor::AcousticSpaceEditor (AcousticSpaceProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    content = std::make_unique<Content> (*this);
    content->setSize (kW, kH);
    addAndMakeVisible (*content);
    rebuildPresetList();
    setResizable (true, true);
    setResizeLimits (kW / 2, kH / 2, kW * 2, kH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) kW / kH);
    setSize (kW, kH);
    refreshFromRoom();
    startTimerHz (15);
}

AcousticSpaceEditor::~AcousticSpaceEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AcousticSpaceEditor::paint (juce::Graphics& g) { g.fillAll (colours::background); }

bool AcousticSpaceEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3")) return true;
    return false;
}

void AcousticSpaceEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"))
        {
            content->showPlayer();
            content->player.loadFile (juce::File (f), true);
            return;
        }
}

void AcousticSpaceEditor::resized()
{
    const float s = (float) getWidth() / kW;
    content->setTransform (juce::AffineTransform::scale (s));
}

void AcousticSpaceEditor::rebuildPresetList()
{
    presets = acoustics::PresetLibrary::scan();
    auto& box = content->presetBox;
    box.clear (juce::dontSendNotification);
    bool userHeader = false;
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        if (! presets[(size_t) i].isFactory && ! userHeader)
        {
            box.addSectionHeading ("User rooms (Room Designer)");
            userHeader = true;
        }
        box.addItem (presets[(size_t) i].name, i + 1);
    }
    box.addSeparator();
    box.addItem ("Rescan rooms folder", 9999);
    for (int i = 0; i < (int) presets.size(); ++i)
        if (presets[(size_t) i].name == proc.getPresetName())
            box.setSelectedId (i + 1, juce::dontSendNotification);
}

void AcousticSpaceEditor::selectPresetIndex (int index)
{
    if (presets.empty()) return;
    index = (index + (int) presets.size()) % (int) presets.size();
    content->presetBox.setSelectedId (index + 1, juce::dontSendNotification);
    if (presets[(size_t) index].name != proc.getPresetName() || ! presets[(size_t) index].isFactory)
        proc.loadPreset (presets[(size_t) index]);
}

void AcousticSpaceEditor::refreshFromRoom()
{
    shownRoom = proc.getRoom();
    if (shownRoom == nullptr) return;
    content->viewport.setRoom (shownRoom.get());
    auto& seat = content->seatBox;
    seat.clear (juce::dontSendNotification);
    for (int i = 0; i < (int) shownRoom->listeners.size(); ++i)
        seat.addItem (shownRoom->listeners[(size_t) i].name, i + 1);
    seat.setSelectedItemIndex (proc.getSeat(), juce::dontSendNotification);
    content->rebuildSpeakers (*shownRoom);
    for (int i = 0; i < (int) presets.size(); ++i)
        if (presets[(size_t) i].name == proc.getPresetName())
            content->presetBox.setSelectedId (i + 1, juce::dontSendNotification);
    content->repaint();
}

void AcousticSpaceEditor::timerCallback()
{
    if (proc.getRoom() != shownRoom) refreshFromRoom();

    auto& vp = content->viewport;
    vp.setActiveListener (proc.getSeat());
    vp.setHeadYawOffset (proc.apvts.getRawParameterValue ("headyaw")->load());
    std::vector<bool> on;
    bool anySolo = false;
    const auto st = proc.getSpeakerStates();
    for (auto& s : st) anySolo = anySolo || s.solo;
    for (auto& s : st) on.push_back (anySolo ? s.solo : ! s.mute);
    if (content->seatBox.getSelectedItemIndex() != proc.getSeat())
        content->seatBox.setSelectedItemIndex (proc.getSeat(), juce::dontSendNotification);

    // repaint only when something visible changed (the 3D view is software-rendered)
    const bool busy = proc.getEngine().isBusy() || ! proc.isIrReady();
    const auto status = proc.getEngine().getStatus();
    const auto yaw = proc.apvts.getRawParameterValue ("headyaw")->load();
    const bool changed = on != lastSpeakerOn || proc.getSeat() != lastSeat || yaw != lastYaw;
    if (changed) vp.setSpeakerEnabled (on);
    if (busy || wasBusy || changed)
        content->repaint (content->viewArea);
    if (status != lastStatus || busy != wasBusy)
    {
        content->repaint (content->footer.expanded (2));
        if (content->listener.isVisible()) content->listener.repaint();
    }
    lastSpeakerOn = on;
    lastSeat = proc.getSeat();
    lastYaw = yaw;
    lastStatus = status;
    wasBusy = busy;
}
