#pragma once

namespace acoustics::ui
{
/** Dark mode with electric-blue highlights (Valhalla "Electric Blue" inspired). */
namespace colours
{
    inline const juce::Colour background { 0xff1e1f22 };
    inline const juce::Colour panel      { 0xff2a2c30 };
    inline const juce::Colour raised     { 0xff34373c };
    inline const juce::Colour track      { 0xff3a3d42 };
    inline const juce::Colour outline    { 0xff44484e };
    inline const juce::Colour accent     { 0xff6ff3ff };
    inline const juce::Colour accentDim  { 0xff3fafc0 };
    inline const juce::Colour barFill    { 0xff5fb3bb };
    inline const juce::Colour text       { 0xffe8eaed };
    inline const juce::Colour muted      { 0xff8a9099 };
    inline const juce::Colour warning    { 0xffff6b6b };
    inline const juce::Colour good       { 0xff7be08a };

    /** Distinct series colours for plots (accent first). */
    inline juce::Colour series (int i)
    {
        static const juce::uint32 c[] = { 0xff6ff3ff, 0xffffb454, 0xffb48cff, 0xff7be08a, 0xffff6b9a,
                                          0xfff2e46b, 0xff5f9dff, 0xffff8a5c, 0xffc0c4cc, 0xff4fd1a5 };
        return juce::Colour (c[(size_t) (std::abs (i) % 10)]);
    }
}

inline juce::Font uiFont (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (height).withStyle (bold ? "Bold" : "Regular"));
}
} // namespace acoustics::ui
