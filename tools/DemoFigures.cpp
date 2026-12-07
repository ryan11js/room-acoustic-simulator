#include "DemoFigures.h"

namespace demofig
{
using namespace acoustics::ui;

namespace
{
juce::Colour lerpStops (const std::vector<std::pair<float, juce::uint32>>& stops, float t)
{
    t = juce::jlimit (0.0f, 1.0f, t);
    for (size_t i = 1; i < stops.size(); ++i)
        if (t <= stops[i].first)
        {
            const float a = stops[i - 1].first, b = stops[i].first;
            return juce::Colour (stops[i - 1].second).interpolatedWith (juce::Colour (stops[i].second), (t - a) / juce::jmax (1e-6f, b - a));
        }
    return juce::Colour (stops.back().second);
}

juce::Colour ice (float t)   // dark -> blue -> electric cyan -> white
{
    static const std::vector<std::pair<float, juce::uint32>> s { { 0.0f, 0xff0d0e12 }, { 0.25f, 0xff13284f }, { 0.5f, 0xff1f60a0 },
                                                                 { 0.72f, 0xff2fb6d8 }, { 0.88f, 0xff6ff3ff }, { 1.0f, 0xffffffff } };
    return lerpStops (s, t);
}

juce::Colour diverging (float t)   // -1 cyan (room removed energy) .. 0 dark .. +1 orange (room added energy)
{
    static const std::vector<std::pair<float, juce::uint32>> s { { 0.0f, 0xff6ff3ff }, { 0.35f, 0xff1f5f78 }, { 0.5f, 0xff1e1f22 },
                                                                 { 0.65f, 0xff7a4a1c }, { 1.0f, 0xffffb454 } };
    return lerpStops (s, 0.5f * (t + 1.0f));
}

juce::String hzLabel (double f) { return f >= 1000 ? juce::String (f / 1000, f >= 10000 ? 0 : 1).replace (".0", "") + "k" : juce::String ((int) f); }

/** Draws a spectrogram (or a difference map) into r with log-frequency axis labels. */
void drawSpec (juce::Graphics& g, juce::Rectangle<int> r, const rc::Spectrogram& s, const juce::String& title,
               std::function<juce::Colour (int frame, int row)> colourAt, const juce::String& legend)
{
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r.toFloat(), 6.0f);
    auto inner = r.reduced (10);
    g.setColour (colours::text);
    g.setFont (uiFont (15.0f, true));
    g.drawText (title, inner.removeFromTop (20), juce::Justification::centredLeft);
    g.setColour (colours::muted);
    g.setFont (uiFont (12.0f));
    g.drawText (legend, inner.withTrimmedTop (-20).removeFromTop (20), juce::Justification::centredRight);
    inner.removeFromTop (4);
    auto axisY = inner.removeFromLeft (40);
    auto axisX = inner.removeFromBottom (18);
    if (s.frames <= 0 || s.rows <= 0) return;

    juce::Image img (juce::Image::RGB, s.frames, s.rows, false);
    for (int f = 0; f < s.frames; ++f)
        for (int row = 0; row < s.rows; ++row)
            img.setPixelAt (f, s.rows - 1 - row, colourAt (f, row));
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (img, inner.toFloat(), juce::RectanglePlacement::stretchToFit);

    // axes
    g.setFont (uiFont (11.5f));
    const double fMin = s.rowHz.front(), fMax = s.rowHz.back();
    for (double f : { 31.5, 63.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0 })
    {
        if (f < fMin || f > fMax) continue;
        const float y = (float) inner.getBottom() - (float) (std::log (f / fMin) / std::log (fMax / fMin)) * (float) inner.getHeight();
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawHorizontalLine ((int) y, (float) inner.getX(), (float) inner.getRight());
        g.setColour (colours::muted);
        g.drawText (hzLabel (f), axisY.getX(), (int) y - 7, axisY.getWidth() - 4, 14, juce::Justification::centredRight);
    }
    const double len = s.frames * s.hopS;
    const double step = len > 20 ? 5.0 : (len > 6 ? 2.0 : 1.0);
    for (double t = std::ceil (s.startS / step) * step; t <= s.startS + len + 1e-9; t += step)
    {
        const float x = (float) inner.getX() + (float) ((t - s.startS) / len) * (float) inner.getWidth();
        g.setColour (colours::muted);
        g.drawText (juce::String (t, 0) + " s", (int) x - 25, axisX.getY() + 2, 50, 14, juce::Justification::centred);
    }
}

void drawPlot (juce::Graphics& g, PlotComponent& p, juce::Rectangle<int> r)
{
    p.setBounds (r);
    g.saveState();
    g.setOrigin (r.getPosition());
    g.reduceClipRegion (0, 0, r.getWidth(), r.getHeight());
    p.paintEntireComponent (g, true);
    g.restoreState();
}

std::vector<double> bandX()
{
    std::vector<double> x;
    for (int b = 0; b < rc::kNumBands; ++b) x.push_back (b);
    return x;
}

juce::StringArray bandCats()
{
    juce::StringArray c;
    for (auto* l : rc::kBandLabels) c.add (l);
    return c;
}

std::vector<double> envelopeDb (const rc::BandFrames& f, int band, double fromS, double lenS, double shiftS, double gainDb,
                                std::vector<double>& t)
{
    std::vector<double> y;
    t.clear();
    const int a = (int) std::floor ((fromS + shiftS) / f.hopS), n = (int) (lenS / f.hopS);
    for (int i = 0; i < n; ++i)
    {
        const int k = a + i;
        if (k < 0 || k >= (int) f.power.size()) continue;
        t.push_back (fromS + i * f.hopS);
        y.push_back (10.0 * std::log10 (std::max (1e-20, f.power[(size_t) k][(size_t) band])) - gainDb);
    }
    return y;
}

float specMax (const rc::Spectrogram& s)
{
    float m = -200.0f;
    for (float v : s.db) m = std::max (m, v);
    return m;
}
} // namespace

// ---------------------------------------------------------------------------------------------
juce::Image seatFigure (const DryAnalysis& dry, const SeatAnalysis& w)
{
    const int W = 1800, H = 1280;
    juce::Image img (juce::Image::RGB, W, H, true);
    juce::Graphics g (img);
    g.fillAll (colours::background);

    // ---- header ----
    {
        auto h = juce::Rectangle<int> (0, 0, W, 78).reduced (18, 10);
        g.setColour (colours::accent);
        g.setFont (uiFont (24.0f, true));
        g.drawText (w.room + "  -  " + w.seat + "  (binaural)  vs  dry", h.removeFromTop (32), juce::Justification::centredLeft);
        juce::String t20, mti;
        for (int b = 0; b < rc::kNumBands; ++b)
        {
            t20 << rc::kBandLabels[(size_t) b] << " " << (std::isfinite (w.metrics.t20[(size_t) b]) ? juce::String (w.metrics.t20[(size_t) b], 2) : juce::String ("-")) << "   ";
        }
        g.setColour (colours::text);
        g.setFont (uiFont (14.5f));
        g.drawText ("T20 [s]:  " + t20 + "    C80(125/1k): " + juce::String (w.metrics.c80[1], 1) + " / " + juce::String (w.metrics.c80[4], 1)
                        + " dB    STI " + juce::String (w.speech.sti, 2) + " (" + rc::stiRating (w.speech.sti) + ", noise-free)"
                        + "    wet delay " + juce::String (w.cmp.lagS * 1000.0, 0) + " ms",
                    h, juce::Justification::centredLeft);
    }

    const float dryTop = specMax (dry.spec);
    const float gain = (float) w.cmp.broadbandGainDb;
    const float range = 75.0f;
    auto shade = [&] (float db) { return ice ((db - (dryTop - range)) / range); };

    const auto a = juce::Rectangle<int> (12, 80, W / 2 - 18, 380);
    const auto b = juce::Rectangle<int> (W / 2 + 6, 80, W / 2 - 18, 380);
    drawSpec (g, a, dry.spec, "Dry programme", [&] (int f, int r) { return shade (dry.spec.at (f, r)); }, juce::String ((int) range) + " dB range");
    const int lagFrames = (int) std::lround (w.cmp.lagS / juce::jmax (1e-9, w.wetSpec.hopS));
    auto wetAt = [&] (int f, int r)
    {
        const int k = juce::jlimit (0, juce::jmax (0, w.wetSpec.frames - 1), f + lagFrames);
        return w.wetSpec.frames > 0 ? w.wetSpec.at (k, r) - gain : -200.0f;
    };
    drawSpec (g, b, dry.spec, "Through the room (level-matched, delay-aligned)", [&] (int f, int r) { return shade (wetAt (f, r)); },
              "same scale as dry");

    const auto c = juce::Rectangle<int> (12, 470, W / 2 - 18, 380);
    drawSpec (g, c, dry.spec, "Difference: room - dry",
              [&] (int f, int r)
              {
                  const float d = dry.spec.at (f, r), x = wetAt (f, r);
                  if (std::max (d, x) < dryTop - range) return colours::background;
                  return diverging (juce::jlimit (-1.0f, 1.0f, (x - d) / 24.0f));
              },
              "orange = energy added (reverb/boost), cyan = removed;  +-24 dB");

    // ---- envelopes ("power curves") ----
    {
        PlotComponent p;
        p.setTitle ("Octave-band power vs time (dry dim, room bright)");
        p.setAxisLabels ("time [s]", "band level [dB]");
        p.setLogX (false);
        p.setXRange (w.segStartS, w.segStartS + w.segLenS);
        std::vector<double> t;
        const int bands[] = { 1, 5 };
        const juce::Colour cols[] = { colours::series (1), colours::accent };
        for (int i = 0; i < 2; ++i)
        {
            const int bd = bands[i];
            auto yd = envelopeDb (dry.frames, bd, w.segStartS, w.segLenS, 0.0, 0.0, t);
            p.addSeries ({ juce::String (rc::kBandLabels[(size_t) bd]) + " Hz dry", t, yd, cols[i].withAlpha (0.45f), 1.2f });
            auto yw = envelopeDb (w.wetFrames, bd, w.segStartS, w.segLenS, w.cmp.lagS, w.cmp.broadbandGainDb, t);
            p.addSeries ({ juce::String (rc::kBandLabels[(size_t) bd]) + " Hz room", t, yw, cols[i], 2.0f });
        }
        p.setAutoY (true, 30.0);
        drawPlot (g, p, { W / 2 + 6, 470, W / 2 - 18, 380 });
    }

    // ---- long-term spectrum ----
    {
        PlotComponent p;
        p.setTitle ("Long-term average spectrum (1/3 octave, level-matched)");
        p.setAxisLabels ("frequency [Hz]", "dB");
        p.setXRange (20, 20000);
        p.addSeries ({ "dry", dry.ltas.x, dry.ltas.y, colours::muted, 1.6f });
        std::vector<double> y = w.ltasWet.y;
        for (auto& v : y) v -= w.cmp.broadbandGainDb;
        p.addSeries ({ "room", w.ltasWet.x, y, colours::accent, 2.0f });
        std::vector<double> ir = w.irResponse.y;
        if (! ir.empty())
        {
            double mid = 0; int k = 0;
            for (size_t i = 0; i < w.irResponse.x.size(); ++i)
                if (w.irResponse.x[i] > 250 && w.irResponse.x[i] < 4000) { mid += ir[i]; ++k; }
            mid = k ? mid / k : 0;
            double ltasMid = 0; int k2 = 0;
            for (size_t i = 0; i < dry.ltas.x.size(); ++i)
                if (dry.ltas.x[i] > 250 && dry.ltas.x[i] < 4000) { ltasMid += dry.ltas.y[i]; ++k2; }
            ltasMid = k2 ? ltasMid / k2 : 0;
            for (auto& v : ir) v = v - mid + ltasMid - 20.0;
            p.addSeries ({ "omni IR response (offset -20 dB)", w.irResponse.x, ir, colours::series (2).withAlpha (0.8f), 1.2f, true });
        }
        p.setAutoY (true, 40.0);
        drawPlot (g, p, { 12, 860, W / 2 - 18, 408 });
    }

    // ---- per-band bars ----
    {
        PlotComponent p;
        p.setTitle ("Tonal change per octave (room - dry, dB)");
        p.setCategories (bandCats());
        p.setAxisLabels ("octave band [Hz]", "dB");
        p.addSeries ({ "level change", bandX(), rc::toVector (w.cmp.levelChangeDb), colours::barFill });
        p.setAutoY (true, 6.0);
        drawPlot (g, p, { W / 2 + 6, 860, W / 4 - 12, 408 });
    }
    {
        PlotComponent p;
        p.setTitle ("Envelope modulation kept (%)");
        p.setCategories (bandCats());
        p.setAxisLabels ("octave band [Hz]", "%");
        std::vector<double> mod, mti;
        for (int bd = 0; bd < rc::kNumBands; ++bd)
        {
            mod.push_back (100.0 * w.cmp.modulationRetained[(size_t) bd]);
            mti.push_back (std::isfinite (w.speech.mti[(size_t) bd]) ? 100.0 * w.speech.mti[(size_t) bd] : 0.0);
        }
        p.addSeries ({ "music envelope", bandX(), mod, colours::accent });
        p.addSeries ({ "MTI from IR (speech)", bandX(), mti, colours::series (1) });
        p.setYRange (0, 110);
        drawPlot (g, p, { W / 2 + W / 4, 860, W / 4 - 12, 408 });
    }
    return img;
}

// ---------------------------------------------------------------------------------------------
juce::Image summaryFigure (const std::vector<SeatAnalysis>& all)
{
    const int W = 1800, H = 1500;
    juce::Image img (juce::Image::RGB, W, H, true);
    juce::Graphics g (img);
    g.fillAll (colours::background);
    g.setColour (colours::accent);
    g.setFont (uiFont (24.0f, true));
    g.drawText ("Acoustic Space - what each room does to the music", 18, 8, W - 36, 36, juce::Justification::centredLeft);

    PlotComponent tonal, mod, t20;
    tonal.setTitle ("Tonal change vs dry (dB, broadband gain removed)");
    tonal.setAxisLabels ("octave band [Hz]", "dB");
    mod.setTitle ("Music envelope modulation kept (%) - low = smeared / muddy");
    mod.setAxisLabels ("octave band [Hz]", "%");
    t20.setTitle ("T20 per octave at each seat (omni IR)");
    t20.setAxisLabels ("octave band [Hz]", "s");
    for (auto* p : { &tonal, &mod, &t20 }) { p->setLogX (true); p->setXRange (50, 10000); }
    juce::String lastRoom;
    int roomIndex = -1;
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto& s = all[i];
        if (s.room != lastRoom) { lastRoom = s.room; ++roomIndex; }
        const auto col = colours::series (roomIndex);
        const bool firstSeat = (i == 0 || all[i - 1].room != s.room);
        std::vector<double> x (rc::kBandCentres.begin(), rc::kBandCentres.end()), m, tt;
        for (int b = 0; b < rc::kNumBands; ++b)
        {
            m.push_back (100.0 * s.cmp.modulationRetained[(size_t) b]);
            tt.push_back (std::isfinite (s.metrics.t20[(size_t) b]) ? s.metrics.t20[(size_t) b] : 0.0);
        }
        PlotComponent::Series a { s.room + " / " + s.seat, x, rc::toVector (s.cmp.levelChangeDb), col, firstSeat ? 2.2f : 1.2f, ! firstSeat, true };
        a.legend = true;
        tonal.addSeries (a);
        a.y = m;
        mod.addSeries (a);
        a.y = tt;
        t20.addSeries (a);
    }
    tonal.setAutoY (true, 12.0);
    mod.setYRange (0, 110);
    t20.setAutoY (true, 0.5);
    drawPlot (g, tonal, { 12, 50, W - 24, 480 });
    drawPlot (g, mod, { 12, 540, W - 24, 470 });
    drawPlot (g, t20, { 12, 1020, W - 24, 470 });
    return img;
}

juce::Image drySpectrogramFigure (const DryAnalysis& dry, const juce::String& title)
{
    juce::Image img (juce::Image::RGB, 1800, 460, true);
    juce::Graphics g (img);
    g.fillAll (colours::background);
    const float top = specMax (dry.spec);
    drawSpec (g, { 12, 12, 1776, 436 }, dry.spec, title, [&] (int f, int r) { return ice ((dry.spec.at (f, r) - (top - 75.0f)) / 75.0f); }, "75 dB range");
    return img;
}

bool savePng (const juce::Image& img, const juce::File& f)
{
    f.deleteFile();
    juce::FileOutputStream out (f);
    return out.openedOk() && juce::PNGImageFormat().writeImageToStream (img, out);
}
} // namespace demofig
