#pragma once

namespace acoustics::ui
{
/** Line / grouped-bar plot for paper figures: log or linear x, legend, hover readout,
    pin-to-compare overlay, PNG and CSV export. */
class PlotComponent : public juce::Component
{
public:
    struct Series
    {
        juce::String name;
        std::vector<double> x, y;
        juce::Colour colour = colours::accent;
        float width = 1.8f;
        bool dashed = false;
        bool markers = false;
        bool line = true;      // false = markers only
        bool legend = true;    // false = hide from legend
    };

    PlotComponent();

    void setTitle (const juce::String& t)                     { title = t; repaint(); }
    void setAxisLabels (const juce::String& x, const juce::String& y) { xLabel = x; yLabel = y; repaint(); }
    void setLogX (bool b)                                       { logX = b; repaint(); }
    void setXRange (double lo, double hi)                       { xMin = lo; xMax = hi; repaint(); }
    void setYRange (double lo, double hi)                       { yMin = lo; yMax = hi; autoY = false; repaint(); }
    void setAutoY (bool b, double minSpan = 1.0)                { autoY = b; minYSpan = minSpan; repaint(); }
    /** Grouped-bar mode: series.x holds category indices 0..n-1. Empty = line mode. */
    void setCategories (const juce::StringArray& c)             { categories = c; repaint(); }
    void setNote (const juce::String& n)                        { note = n; repaint(); }

    void clearSeries()                                          { series.clear(); repaint(); }
    void addSeries (Series s)                                   { series.push_back (std::move (s)); repaint(); }
    const std::vector<Series>& getSeries() const                { return series; }

    void pinCurrent();
    void clearPinned()                                          { pinned.clear(); repaint(); }

    bool exportPng (const juce::File& f, int width = 1600, int height = 900);
    bool exportCsv (const juce::File& f) const;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    juce::Rectangle<float> plotArea() const;
    float toX (double x, juce::Rectangle<float> a) const;
    float toY (double y, juce::Rectangle<float> a) const;
    double fromX (float px, juce::Rectangle<float> a) const;
    void computeYRange (double& lo, double& hi) const;
    void drawSeries (juce::Graphics&, const Series&, juce::Rectangle<float>, double lo, double hi, bool pinnedStyle, int index, int count);

    juce::String title, xLabel, yLabel, note;
    bool logX = true, autoY = true;
    double xMin = 20, xMax = 20000, yMin = -40, yMax = 10, minYSpan = 1.0;
    mutable double curYMin = 0, curYMax = 1;
    juce::StringArray categories;
    std::vector<Series> series, pinned;
    float hoverX = -1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlotComponent)
};
} // namespace acoustics::ui
