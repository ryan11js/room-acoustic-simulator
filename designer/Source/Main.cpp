#include "MainComponent.h"

class DesignerApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const juce::String& cmd) override
    {
        window = std::make_unique<MainWindow> (getApplicationName());
        if (cmd.contains ("--screenshot"))
            shots = std::make_unique<ScreenshotRunner> (*window, juce::File (cmd.fromFirstOccurrenceOf ("--screenshot", false, false).trim().unquoted()));
    }
    void shutdown() override { shots = nullptr; window = nullptr; }
    void systemRequestedQuit() override
    {
        if (window == nullptr || window->content->confirmDiscard()) quit();
    }

    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (const juce::String& name)
            : DocumentWindow (name, acoustics::ui::colours::background, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            content = new MainComponent();
            content->onTitleChanged = [this, name] (const juce::String& t) { setName (name + "  -  " + t); };
            setContentOwned (content, true);
            setResizable (true, false);   // native frame resizing (no corner grip over the content)
            setResizeLimits (960, 600, 8000, 6000);

            // fit the usable desktop area (excludes the taskbar; honours Windows display scaling) so
            // the title bar and the bottom panel are never off-screen on a laptop
            juce::Rectangle<int> area (0, 0, 1500, 940);
            if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
                area = d->userArea;
            const int w = juce::jmin (1500, area.getWidth() - 40);
            const int h = juce::jmin (940, area.getHeight() - 60);
            setBounds (juce::Rectangle<int> (juce::jmax (960, w), juce::jmax (600, h)).withCentre (area.getCentre())
                           .constrainedWithin (area));
            setVisible (true);
            if (area.getWidth() < 1540 || area.getHeight() < 1000)
                setFullScreen (true);   // = maximised with the native title bar on Windows
        }
        void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
        MainComponent* content = nullptr;
    };

private:
    /** --screenshot <dir>: wait for simulation + analysis, save PNGs of each view, quit. */
    struct ScreenshotRunner : juce::Timer
    {
        ScreenshotRunner (MainWindow& w, juce::File d) : win (w), dir (d) { dir.createDirectory(); startTimer (250); }
        void timerCallback() override
        {
            auto& mc = *win.content;
            if (! mc.isIdle()) { if (++waited < 400) return; }
            waited = 0;
            auto snap = [&] (const juce::String& name)
            {
                auto img = mc.createComponentSnapshot (mc.getLocalBounds(), true, 1.0f);
                juce::FileOutputStream out (dir.getChildFile (name + ".png"));
                out.setPosition (0); out.truncate();
                juce::PNGImageFormat().writeImageToStream (img, out);
            };
            switch (step++)
            {
                case 0: mc.showTab (0); mc.setAnalysisView (3); break;
                case 1: snap ("01_analysis_rt60"); mc.setAnalysisView (4); break;
                case 2: snap ("02_analysis_response"); mc.setAnalysisView (1); break;
                case 3: snap ("03_analysis_edc"); mc.showTab (1); break;
                case 4: snap ("04_materials"); mc.showTab (2); break;
                case 5: snap ("05_audition"); mc.showTab (0); mc.selectForDemo ({ Pick::Face, 0, 4, -1, {} }); break;
                case 6: snap ("06_face_selected"); mc.selectForDemo ({ Pick::Speaker, -1, -1, 0, {} }); break;
                case 7: snap ("07_speaker_selected"); mc.loadTemplate ("Compact MPV (validation)"); break;
                case 8: mc.setAnalysisView (3); break;
                case 9: snap ("08_mpv_rt60_vs_measured"); break;
                default: stopTimer(); juce::JUCEApplication::quit(); break;
            }
        }
        MainWindow& win;
        juce::File dir;
        int step = 0, waited = 0;
    };

    std::unique_ptr<MainWindow> window;
    std::unique_ptr<ScreenshotRunner> shots;
};

START_JUCE_APPLICATION (DesignerApplication)
