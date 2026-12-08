#pragma once

#include "Document.h"

/** Lambda-backed property components for the Inspector's PropertyPanel. */
namespace props
{
class Text : public juce::TextPropertyComponent
{
public:
    Text (const juce::String& name, std::function<juce::String()> get, std::function<void (const juce::String&)> set, bool multiLine = false)
        : TextPropertyComponent (name, 2000, multiLine), getter (std::move (get)), setter (std::move (set)) { refresh(); }
    void setText (const juce::String& t) override { setter (t); }
    juce::String getText() const override { return getter(); }
private:
    std::function<juce::String()> getter;
    std::function<void (const juce::String&)> setter;
};

/** Numeric field (typed); invalid input is ignored. */
inline std::unique_ptr<juce::PropertyComponent> number (const juce::String& name, std::function<double()> get,
                                                        std::function<void (double)> set, int decimals = 3)
{
    return std::make_unique<Text> (name, [get, decimals] { return juce::String (get(), decimals); },
                                   [set] (const juce::String& t)
                                   {
                                       if (t.trim().containsOnly ("0123456789.-+eE") && t.trim().isNotEmpty())
                                           set (t.getDoubleValue());
                                   });
}

/** Length shown in the current display unit (ft / m; in / cm when small). Typed input may carry its
    own unit (12'6", 150 in, 3.2 m, 45 cm); a bare number uses the display unit. */
inline std::unique_ptr<juce::PropertyComponent> length (const juce::String& name, std::function<double()> getMetres,
                                                        std::function<void (double)> setMetres, bool small = false)
{
    using U = acoustics::Units;
    const int dec = small ? 2 : (U::imperial() ? 2 : 3);
    return std::make_unique<Text> (name,
        [getMetres, small, dec] { const double v = getMetres(); return juce::String (small ? U::toDisplaySmall (v) : U::toDisplay (v), dec); },
        [setMetres, small] (const juce::String& t) { double m = 0; if (U::parseLength (t, small, m)) setMetres (m); });
}

/** "X (ft, +right)" with the current unit. */
inline juce::String withUnit (const juce::String& base, const juce::String& hint = {}, bool small = false)
{
    const auto u = small ? acoustics::Units::smallUnit() : acoustics::Units::lengthUnit();
    return base + " (" + u + (hint.isEmpty() ? juce::String() : ", " + hint) + ")";
}

class Choice : public juce::ChoicePropertyComponent
{
public:
    Choice (const juce::String& name, const juce::StringArray& items, std::function<int()> get, std::function<void (int)> set)
        : ChoicePropertyComponent (name), getter (std::move (get)), setter (std::move (set))
    {
        choices = items;
        refresh();
    }
    void setIndex (int i) override { setter (i); }
    int getIndex() const override { return getter(); }
private:
    std::function<int()> getter;
    std::function<void (int)> setter;
};

class Bool : public juce::BooleanPropertyComponent
{
public:
    Bool (const juce::String& name, const juce::String& onText, std::function<bool()> get, std::function<void (bool)> set)
        : BooleanPropertyComponent (name, onText, onText), getter (std::move (get)), setter (std::move (set)) { refresh(); }
    void setState (bool b) override { setter (b); }
    bool getState() const override { return getter(); }
private:
    std::function<bool()> getter;
    std::function<void (bool)> setter;
};

class Button : public juce::ButtonPropertyComponent
{
public:
    Button (const juce::String& name, const juce::String& text, std::function<void()> click)
        : ButtonPropertyComponent (name, false), label (text), onClick (std::move (click)) { refresh(); }
    void buttonClicked() override { onClick(); }
    juce::String getButtonText() const override { return label; }
private:
    juce::String label;
    std::function<void()> onClick;
};

/** Read-only info line. */
inline std::unique_ptr<juce::PropertyComponent> info (const juce::String& name, const juce::String& value)
{
    auto t = std::make_unique<Text> (name, [value] { return value; }, [] (const juce::String&) {});
    t->setEnabled (false);
    return t;
}
} // namespace props
