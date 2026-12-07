namespace acoustics::ui
{
ElectricBlueLookAndFeel::ElectricBlueLookAndFeel()
{
    using namespace colours;
    setColour (juce::ResizableWindow::backgroundColourId, background);
    setColour (juce::DocumentWindow::backgroundColourId, background);
    setColour (juce::Label::textColourId, text);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::thumbColourId, accent);
    setColour (juce::Slider::trackColourId, barFill);
    setColour (juce::Slider::backgroundColourId, track);
    setColour (juce::TextButton::buttonColourId, raised);
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, background);
    setColour (juce::ToggleButton::textColourId, text);
    setColour (juce::ToggleButton::tickColourId, accent);
    setColour (juce::ComboBox::backgroundColourId, raised);
    setColour (juce::ComboBox::textColourId, accent);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::arrowColourId, accent);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accentDim);
    setColour (juce::PopupMenu::highlightedTextColourId, background);
    setColour (juce::TextEditor::backgroundColourId, raised);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::outlineColourId, outline);
    setColour (juce::TextEditor::focusedOutlineColourId, accent);
    setColour (juce::TextEditor::highlightColourId, accentDim.withAlpha (0.5f));
    setColour (juce::CaretComponent::caretColourId, accent);
    setColour (juce::ListBox::backgroundColourId, panel);
    setColour (juce::ListBox::textColourId, text);
    setColour (juce::TreeView::backgroundColourId, panel);
    setColour (juce::TreeView::linesColourId, outline);
    setColour (juce::TreeView::selectedItemBackgroundColourId, accentDim.withAlpha (0.35f));
    setColour (juce::ScrollBar::thumbColourId, outline);
    setColour (juce::TabbedComponent::backgroundColourId, panel);
    setColour (juce::TabbedComponent::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TabbedButtonBar::tabTextColourId, text);
    setColour (juce::TabbedButtonBar::frontTextColourId, background);
    setColour (juce::AlertWindow::backgroundColourId, panel);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::TooltipWindow::backgroundColourId, raised);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::GroupComponent::outlineColourId, outline);
    setColour (juce::GroupComponent::textColourId, muted);
    setColour (juce::PropertyComponent::backgroundColourId, panel);
    setColour (juce::PropertyComponent::labelTextColourId, text);

    setDefaultSansSerifTypefaceName ("Segoe UI");
}

void ElectricBlueLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                                float startAngle, float endAngle, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const bool on = s.isEnabled();

    g.setColour (on ? colours::accent : colours::muted);
    g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);

    const float angle = startAngle + pos * (endAngle - startAngle);
    const juce::Point<float> a (c.x + std::sin (angle) * r * 0.42f, c.y - std::cos (angle) * r * 0.42f);
    const juce::Point<float> b (c.x + std::sin (angle) * r * 0.92f, c.y - std::cos (angle) * r * 0.92f);
    g.setColour (colours::background);
    g.drawLine ({ a, b }, juce::jmax (2.5f, r * 0.16f));
}

void ElectricBlueLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos,
                                                float minPos, float maxPos, juce::Slider::SliderStyle style, juce::Slider& s)
{
    if (style == juce::Slider::LinearBarVertical || style == juce::Slider::LinearVertical)
    {
        const auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        g.setColour (colours::track);
        g.fillRect (area);
        const float top = style == juce::Slider::LinearBarVertical ? sliderPos : sliderPos;
        auto fill = area.withTop (juce::jlimit (area.getY(), area.getBottom(), top));
        g.setColour (s.isEnabled() ? colours::barFill : colours::muted.withAlpha (0.5f));
        g.fillRect (fill);
        g.setColour (s.isEnabled() ? colours::accent : colours::muted);
        g.fillRect (fill.withHeight (juce::jmin (7.0f, area.getHeight() * 0.05f + 3.0f)));
        juce::ignoreUnused (minPos, maxPos);
        return;
    }
    if (style == juce::Slider::LinearBar || style == juce::Slider::LinearHorizontal)
    {
        const auto area = juce::Rectangle<float> ((float) x, (float) y + h * 0.3f, (float) w, (float) h * 0.4f);
        g.setColour (colours::track);
        g.fillRoundedRectangle (area, 3.0f);
        g.setColour (colours::barFill);
        g.fillRoundedRectangle (area.withRight (sliderPos), 3.0f);
        g.setColour (colours::accent);
        g.fillRoundedRectangle (juce::Rectangle<float> (sliderPos - 3.0f, area.getY() - 3.0f, 6.0f, area.getHeight() + 6.0f), 2.0f);
        return;
    }
    LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, style, s);
}

void ElectricBlueLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hi, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    auto c = on ? colours::accent : colours::raised;
    if (hi && ! on) c = c.brighter (0.12f);
    if (down) c = c.darker (0.15f);
    if (! b.isEnabled()) c = c.withAlpha (0.4f);
    g.setColour (c);
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f > 14.0f ? 8.0f : r.getHeight() * 0.5f);
}

void ElectricBlueLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.getToggleState() ? colours::background : (b.isEnabled() ? colours::text : colours::muted));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 1), juce::Justification::centred, 1);
}

void ElectricBlueLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool hi, bool)
{
    auto r = b.getLocalBounds().toFloat();
    const float box = juce::jmin (16.0f, r.getHeight() - 4.0f);
    auto tick = juce::Rectangle<float> (r.getX() + 2, r.getCentreY() - box / 2, box, box);
    g.setColour (b.getToggleState() ? colours::accent : (hi ? colours::outline.brighter() : colours::outline));
    g.fillRoundedRectangle (tick, 3.0f);
    if (b.getToggleState())
    {
        g.setColour (colours::background);
        juce::Path p;
        p.startNewSubPath (tick.getX() + box * 0.22f, tick.getCentreY());
        p.lineTo (tick.getX() + box * 0.42f, tick.getBottom() - box * 0.25f);
        p.lineTo (tick.getRight() - box * 0.2f, tick.getY() + box * 0.25f);
        g.strokePath (p, juce::PathStrokeType (2.0f));
    }
    g.setColour (b.isEnabled() ? colours::text : colours::muted);
    g.setFont (uiFont (14.0f));
    g.drawFittedText (b.getButtonText(), r.withTrimmedLeft (box + 8).toNearestInt(), juce::Justification::centredLeft, 1);
}

void ElectricBlueLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 4.0f);
    juce::Path arrow;
    const float cx = (float) w - 12.0f, cy = h * 0.5f;
    arrow.addTriangle (cx - 5, cy - 3, cx + 5, cy - 3, cx, cy + 4);
    g.setColour (colours::accent);
    g.fillPath (arrow);
}

juce::Font ElectricBlueLookAndFeel::getComboBoxFont (juce::ComboBox& b) { return uiFont (juce::jmin (16.0f, b.getHeight() * 0.62f), true); }
juce::Font ElectricBlueLookAndFeel::getTextButtonFont (juce::TextButton&, int h) { return uiFont (juce::jmin (15.0f, h * 0.55f), true); }
juce::Font ElectricBlueLookAndFeel::getLabelFont (juce::Label& l) { return l.getFont(); }

void ElectricBlueLookAndFeel::drawTabButton (juce::TabBarButton& b, juce::Graphics& g, bool over, bool)
{
    auto r = b.getActiveArea().toFloat().reduced (3.0f, 4.0f);
    const bool front = b.isFrontTab();
    g.setColour (front ? colours::accent : (over ? colours::raised.brighter (0.1f) : colours::raised));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (front ? colours::background : colours::text);
    g.setFont (uiFont (juce::jmin (16.0f, r.getHeight() * 0.6f), true));
    g.drawFittedText (b.getButtonText().toUpperCase(), r.toNearestInt(), juce::Justification::centred, 1);
}

int ElectricBlueLookAndFeel::getTabButtonBestWidth (juce::TabBarButton& b, int depth)
{
    return juce::jmax (90, (int) juce::GlyphArrangement::getStringWidth (uiFont (15.0f, true), b.getButtonText()) + depth);
}
} // namespace acoustics::ui
