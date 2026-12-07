namespace acoustics::ui
{
BarSlider::BarSlider (const juce::String& c) : caption (c)
{
    slider.setSliderStyle (juce::Slider::LinearBarVertical);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setVelocityBasedMode (false);
    slider.onValueChange = [this] { updateValueText(); };
    addAndMakeVisible (slider);
    valueLabel.setJustificationType (juce::Justification::centred);
    valueLabel.setFont (uiFont (12.5f, true));
    valueLabel.setMinimumHorizontalScale (0.6f);
    valueLabel.setColour (juce::Label::textColourId, colours::text);
    valueLabel.setEditable (false, true);
    valueLabel.onTextChange = [this] { slider.setValue (slider.getValueFromText (valueLabel.getText()), juce::sendNotificationAsync); };
    addAndMakeVisible (valueLabel);
}

void BarSlider::updateValueText() { valueLabel.setText (slider.getTextFromValue (slider.getValue()), juce::dontSendNotification); }

void BarSlider::paint (juce::Graphics& g)
{
    if (valueLabel.getText().isEmpty()) updateValueText();
    g.setColour (slider.isEnabled() ? colours::text : colours::muted);
    g.setFont (uiFont (13.5f, true));
    g.drawFittedText (caption.toUpperCase(), getLocalBounds().removeFromTop (20), juce::Justification::centred, 1, 0.6f);
}

void BarSlider::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (24);
    valueLabel.setBounds (r.removeFromBottom (20));
    r.removeFromBottom (4);
    slider.setBounds (r.withSizeKeepingCentre (juce::jmin (r.getWidth(), 46), r.getHeight()));
}

Knob::Knob (const juce::String& c, bool compactLayout) : caption (c), compact (compactLayout)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    slider.onValueChange = [this] { updateValueText(); };
    addAndMakeVisible (slider);
    valueLabel.setJustificationType (juce::Justification::centred);
    valueLabel.setFont (uiFont (compact ? 11.0f : 13.0f, true));
    valueLabel.setMinimumHorizontalScale (0.6f);
    valueLabel.setEditable (false, true);
    valueLabel.onTextChange = [this] { slider.setValue (slider.getValueFromText (valueLabel.getText()), juce::sendNotificationAsync); };
    addAndMakeVisible (valueLabel);
}

void Knob::updateValueText() { valueLabel.setText (slider.getTextFromValue (slider.getValue()), juce::dontSendNotification); }

void Knob::paint (juce::Graphics& g)
{
    if (valueLabel.getText().isEmpty()) updateValueText();
    if (caption.isEmpty()) return;
    g.setColour (colours::text);
    g.setFont (uiFont (compact ? 12.0f : 14.0f, true));
    g.drawFittedText (caption, getLocalBounds().removeFromTop (compact ? 16 : 20), juce::Justification::centred, 1);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    if (caption.isNotEmpty()) r.removeFromTop (compact ? 16 : 22);
    valueLabel.setBounds (r.removeFromBottom (compact ? 16 : 20));
    const int d = juce::jmin (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (d, d));
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r, corner);
}

std::unique_ptr<juce::TextButton> makePill (const juce::String& text, bool toggleable)
{
    auto b = std::make_unique<juce::TextButton> (text);
    b->setClickingTogglesState (toggleable);
    return b;
}
} // namespace acoustics::ui
