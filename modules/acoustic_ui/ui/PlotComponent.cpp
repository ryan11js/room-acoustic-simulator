namespace acoustics::ui
{
namespace
{
juce::String freqLabel (double f)
{
    if (f >= 1000.0) return juce::String (f / 1000.0, f >= 10000 || std::fmod (f, 1000.0) == 0 ? 0 : 1) + "k";
    return juce::String ((int) std::round (f));
}

std::vector<double> niceTicks (double lo, double hi, int target = 6)
{
    std::vector<double> t;
    if (! (hi > lo)) return t;
    const double raw = (hi - lo) / target;
    const double mag = std::pow (10.0, std::floor (std::log10 (raw)));
    double step = mag;
    for (double m : { 1.0, 2.0, 2.5, 5.0, 10.0 })
        if (raw <= m * mag) { step = m * mag; break; }
    for (double v = std::ceil (lo / step) * step; v <= hi + step * 1e-6; v += step)
        t.push_back (std::abs (v) < step * 1e-9 ? 0.0 : v);
    return t;
}
} // namespace

PlotComponent::PlotComponent() { setOpaque (true); }

void PlotComponent::pinCurrent()
{
    for (auto s : series)
    {
        s.name = "pinned: " + s.name;
        s.dashed = true;
        pinned.push_back (s);
    }
    repaint();
}

juce::Rectangle<float> PlotComponent::plotArea() const
{
    auto r = getLocalBounds().toFloat();
    r.removeFromTop (title.isNotEmpty() ? 26.0f : 8.0f);
    r.removeFromLeft (56.0f);
    r.removeFromRight (12.0f);
    r.removeFromBottom (38.0f);
    return r;
}

float PlotComponent::toX (double x, juce::Rectangle<float> a) const
{
    if (! categories.isEmpty())
        return a.getX() + (float) ((x + 0.5) / categories.size()) * a.getWidth();
    double t = logX ? (std::log (std::max (x, 1e-9)) - std::log (xMin)) / (std::log (xMax) - std::log (xMin))
                    : (x - xMin) / (xMax - xMin);
    return a.getX() + (float) t * a.getWidth();
}

double PlotComponent::fromX (float px, juce::Rectangle<float> a) const
{
    const double t = (px - a.getX()) / a.getWidth();
    if (! categories.isEmpty()) return t * categories.size() - 0.5;
    return logX ? std::exp (std::log (xMin) + t * (std::log (xMax) - std::log (xMin))) : xMin + t * (xMax - xMin);
}

float PlotComponent::toY (double y, juce::Rectangle<float> a) const
{
    const double t = (y - curYMin) / (curYMax - curYMin);
    return a.getBottom() - (float) t * a.getHeight();
}

void PlotComponent::computeYRange (double& lo, double& hi) const
{
    if (! autoY) { lo = yMin; hi = yMax; return; }
    lo = 1e300; hi = -1e300;
    auto scan = [&] (const std::vector<Series>& v)
    {
        for (auto& s : v)
            for (size_t i = 0; i < s.y.size() && i < s.x.size(); ++i)
            {
                if (! std::isfinite (s.y[i])) continue;
                if (categories.isEmpty() && (s.x[i] < xMin || s.x[i] > xMax)) continue;
                lo = std::min (lo, s.y[i]);
                hi = std::max (hi, s.y[i]);
            }
    };
    scan (series);
    scan (pinned);
    if (lo > hi) { lo = 0; hi = 1; }
    if (! categories.isEmpty()) lo = std::min (lo, 0.0);
    if (hi - lo < minYSpan) { const double c = 0.5 * (hi + lo); lo = c - minYSpan / 2; hi = c + minYSpan / 2; }
    const double pad = (hi - lo) * 0.06;
    lo -= categories.isEmpty() ? pad : 0.0;
    hi += pad;
}

void PlotComponent::drawSeries (juce::Graphics& g, const Series& s, juce::Rectangle<float> a, double, double, bool pin, int index, int count)
{
    const auto col = pin ? s.colour.withAlpha (0.5f) : s.colour;
    if (! categories.isEmpty())
    {
        const float slot = a.getWidth() / categories.size();
        const float groupW = slot * 0.8f, barW = groupW / std::max (1, count);
        for (size_t i = 0; i < s.x.size() && i < s.y.size(); ++i)
        {
            if (! std::isfinite (s.y[i])) continue;
            const float cx = toX (s.x[i], a) - groupW / 2 + barW * index;
            const float y0 = toY (0.0, a), y1 = toY (s.y[i], a);
            g.setColour (col);
            g.fillRect (juce::Rectangle<float> (cx + 1, std::min (y0, y1), barW - 2, std::abs (y1 - y0)));
        }
        return;
    }
    juce::Path p;
    bool started = false;
    for (size_t i = 0; i < s.x.size() && i < s.y.size(); ++i)
    {
        if (! std::isfinite (s.y[i]) || s.x[i] < xMin || s.x[i] > xMax) { started = false; continue; }
        const juce::Point<float> pt (toX (s.x[i], a), juce::jlimit (a.getY() - 2, a.getBottom() + 2, toY (s.y[i], a)));
        if (! started) { p.startNewSubPath (pt); started = true; } else p.lineTo (pt);
        if (s.markers)
        {
            g.setColour (col);
            g.fillEllipse (pt.x - 3.5f, pt.y - 3.5f, 7, 7);
        }
    }
    g.setColour (col);
    if (! s.line) return;
    if (s.dashed || pin)
    {
        juce::Path dashed;
        const float d[] = { 6.0f, 4.0f };
        juce::PathStrokeType (s.width).createDashedStroke (dashed, p, d, 2);
        g.fillPath (dashed);
    }
    else
        g.strokePath (p, juce::PathStrokeType (s.width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void PlotComponent::paint (juce::Graphics& g)
{
    g.fillAll (colours::panel);
    const auto a = plotArea();
    computeYRange (curYMin, curYMax);

    if (title.isNotEmpty())
    {
        g.setColour (colours::text);
        g.setFont (uiFont (14.0f, true));
        g.drawText (title, getLocalBounds().removeFromTop (24).reduced (10, 0), juce::Justification::centredLeft);
    }
    g.setColour (colours::background.withAlpha (0.55f));
    g.fillRect (a);

    // grid + ticks
    g.setFont (uiFont (11.0f));
    if (! categories.isEmpty())
    {
        for (int i = 0; i < categories.size(); ++i)
        {
            g.setColour (colours::muted);
            g.drawText (categories[i], juce::Rectangle<float> (toX (i, a) - 30, a.getBottom() + 3, 60, 14), juce::Justification::centred);
        }
    }
    else
    {
        std::vector<double> xt;
        if (logX)
        {
            for (double dec = 1; dec <= 100000; dec *= 10)
                for (double m : { 1.0, 2.0, 5.0 })
                    if (dec * m >= xMin && dec * m <= xMax) xt.push_back (dec * m);
        }
        else xt = niceTicks (xMin, xMax, 8);
        for (double x : xt)
        {
            const float px = toX (x, a);
            g.setColour (colours::outline.withAlpha (0.6f));
            g.drawVerticalLine ((int) px, a.getY(), a.getBottom());
            g.setColour (colours::muted);
            g.drawText (logX ? freqLabel (x) : juce::String (x, x == std::round (x) ? 0 : 2),
                        juce::Rectangle<float> (px - 30, a.getBottom() + 3, 60, 14), juce::Justification::centred);
        }
    }
    for (double y : niceTicks (curYMin, curYMax, 6))
    {
        const float py = toY (y, a);
        g.setColour (colours::outline.withAlpha (y == 0.0 ? 1.0f : 0.6f));
        g.drawHorizontalLine ((int) py, a.getX(), a.getRight());
        g.setColour (colours::muted);
        g.drawText (juce::String (y, std::abs (y) < 10 && y != std::round (y) ? 2 : 0),
                    juce::Rectangle<float> (a.getX() - 54, py - 7, 50, 14), juce::Justification::centredRight);
    }

    g.setColour (colours::muted);
    g.setFont (uiFont (12.0f));
    g.drawText (xLabel, juce::Rectangle<float> (a.getX(), a.getBottom() + 18, a.getWidth(), 16), juce::Justification::centred);
    {
        juce::Graphics::ScopedSaveState s (g);
        g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, 12.0f, a.getCentreY()));
        g.drawText (yLabel, juce::Rectangle<float> (12.0f - a.getHeight() / 2, a.getCentreY() - 8, a.getHeight(), 16), juce::Justification::centred);
    }

    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (a.toNearestInt());
        const int count = (int) series.size();
        for (size_t i = 0; i < pinned.size(); ++i) drawSeries (g, pinned[i], a, curYMin, curYMax, true, (int) i, (int) pinned.size());
        for (int i = 0; i < count; ++i) drawSeries (g, series[(size_t) i], a, curYMin, curYMax, false, i, count);
    }

    // legend
    std::vector<const Series*> all;
    for (auto& s : series) if (s.legend) all.push_back (&s);
    for (auto& s : pinned) if (s.legend) all.push_back (&s);
    if (! all.empty())
    {
        float w = 0;
        g.setFont (uiFont (11.0f));
        for (auto* s : all) w = std::max (w, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), s->name));
        auto box = juce::Rectangle<float> (a.getRight() - w - 34, a.getY() + 6, w + 28, 16.0f * all.size() + 6);
        g.setColour (colours::panel.withAlpha (0.85f));
        g.fillRoundedRectangle (box, 4.0f);
        for (size_t i = 0; i < all.size(); ++i)
        {
            const float y = box.getY() + 4 + 16.0f * i;
            g.setColour (all[i]->colour.withAlpha (all[i]->dashed ? 0.6f : 1.0f));
            g.fillRect (box.getX() + 6, y + 6, 12.0f, 3.0f);
            g.setColour (colours::text);
            g.drawText (all[i]->name, juce::Rectangle<float> (box.getX() + 22, y, w + 4, 15), juce::Justification::centredLeft);
        }
    }

    if (note.isNotEmpty())
    {
        g.setColour (colours::muted);
        g.setFont (uiFont (11.0f));
        g.drawFittedText (note, a.reduced (8, 6).withHeight (32).toNearestInt(), juce::Justification::topLeft, 2);
    }

    // hover readout
    if (hoverX >= a.getX() && hoverX <= a.getRight() && ! series.empty())
    {
        g.setColour (colours::accent.withAlpha (0.4f));
        g.drawVerticalLine ((int) hoverX, a.getY(), a.getBottom());
        const double xv = fromX (hoverX, a);
        juce::StringArray lines;
        lines.add (categories.isEmpty() ? (logX ? freqLabel (xv) + " Hz" : juce::String (xv, 3))
                                        : categories[juce::jlimit (0, categories.size() - 1, (int) std::round (xv))]);
        for (auto& s : series)
        {
            size_t best = 0;
            double bd = 1e300;
            for (size_t i = 0; i < s.x.size(); ++i)
            {
                const double d = categories.isEmpty() && logX ? std::abs (std::log (std::max (s.x[i], 1e-9)) - std::log (std::max (xv, 1e-9))) : std::abs (s.x[i] - xv);
                if (d < bd) { bd = d; best = i; }
            }
            if (best < s.y.size()) lines.add (s.name + ": " + juce::String (s.y[best], 3));
        }
        g.setFont (uiFont (11.0f));
        const float h = 14.0f * lines.size() + 6;
        auto box = juce::Rectangle<float> (juce::jmin (hoverX + 8, a.getRight() - 200), a.getY() + 6, 190, h);
        g.setColour (colours::background.withAlpha (0.9f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (colours::text);
        for (int i = 0; i < lines.size(); ++i)
            g.drawText (lines[i], box.withY (box.getY() + 3 + 14.0f * i).withHeight (14).reduced (6, 0), juce::Justification::centredLeft);
    }
}

void PlotComponent::mouseMove (const juce::MouseEvent& e) { hoverX = e.position.x; repaint(); }
void PlotComponent::mouseExit (const juce::MouseEvent&) { hoverX = -1; repaint(); }

bool PlotComponent::exportPng (const juce::File& f, int width, int height)
{
    const auto old = getBounds();
    const float saveHover = hoverX;
    hoverX = -1;
    setSize (width / 2, height / 2);
    auto img = createComponentSnapshot (getLocalBounds(), true, 2.0f);
    setBounds (old);
    hoverX = saveHover;
    f.deleteFile();
    juce::FileOutputStream out (f);
    juce::PNGImageFormat png;
    return out.openedOk() && png.writeImageToStream (img, out);
}

bool PlotComponent::exportCsv (const juce::File& f) const
{
    juce::String out;
    if (! categories.isEmpty())
    {
        out << "category";
        for (auto& s : series) out << "," << s.name;
        out << "\n";
        for (int c = 0; c < categories.size(); ++c)
        {
            out << categories[c];
            for (auto& s : series) out << "," << (c < (int) s.y.size() && std::isfinite (s.y[(size_t) c]) ? juce::String (s.y[(size_t) c], 6) : juce::String());
            out << "\n";
        }
    }
    else
    {
        size_t rows = 0;
        juce::StringArray head;
        for (auto& s : series) { head.add (s.name + " x"); head.add (s.name + " y"); rows = std::max (rows, s.x.size()); }
        out << head.joinIntoString (",") << "\n";
        for (size_t r = 0; r < rows; ++r)
        {
            juce::StringArray cells;
            for (auto& s : series)
            {
                cells.add (r < s.x.size() ? juce::String (s.x[r], 6) : juce::String());
                cells.add (r < s.y.size() && std::isfinite (s.y[r]) ? juce::String (s.y[r], 6) : juce::String());
            }
            out << cells.joinIntoString (",") << "\n";
        }
    }
    return f.replaceWithText (out);
}
} // namespace acoustics::ui
