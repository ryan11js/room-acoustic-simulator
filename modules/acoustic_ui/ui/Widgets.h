#pragma once

namespace acoustics::ui
{
/** Valhalla-style vertical bar: caption above, bar in the middle, value text below. */
class BarSlider : public juce::Component
{
public:
    explicit BarSlider (const juce::String& caption);
    juce::Slider slider;
    void setCaption (const juce::String& c) { caption = c; repaint(); }
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    juce::String caption;
    juce::Label valueLabel;
    void updateValueText();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BarSlider)
};

/** Solid cyan knob with caption above and value below. */
class Knob : public juce::Component
{
public:
    explicit Knob (const juce::String& caption, bool compact = false);
    juce::Slider slider;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    juce::String caption;
    bool compact;
    juce::Label valueLabel;
    void updateValueText();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Knob)
};

/** Rounded dark panel background helper. */
void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float corner = 10.0f);

/** Small "pill" toggle button (e.g. M / S speaker buttons, EARLY/LATE tabs). */
std::unique_ptr<juce::TextButton> makePill (const juce::String& text, bool toggleable = true);
} // namespace acoustics::ui
