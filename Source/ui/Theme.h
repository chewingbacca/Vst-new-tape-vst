// Shared visual language of the Quicksilver editor: palette, type, small drawing helpers.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace qs::ui
{
inline constexpr int kBaseWidth = 1180;
inline constexpr int kBaseHeight = 760;
inline constexpr float kMinScale = 0.7f;
inline constexpr float kMaxScale = 2.0f;

namespace col
{
    inline const juce::Colour background   { 0xffeef0f3 };   // lab bench
    inline const juce::Colour backgroundLo { 0xffe4e7ec };
    inline const juce::Colour panel        { 0xfffafbfc };   // raised surfaces
    inline const juce::Colour panelHi      { 0xffffffff };
    inline const juce::Colour well         { 0xffe9ecf1 };   // recessed surfaces (tracks, fields)
    inline const juce::Colour line         { 0xffd3d8e0 };   // hairlines
    inline const juce::Colour lineStrong   { 0xffb4bbc7 };
    inline const juce::Colour ink          { 0xff1d222b };   // primary text / graphite
    inline const juce::Colour inkSoft      { 0xff5b6472 };   // secondary text
    inline const juce::Colour inkFaint     { 0xff8d95a3 };   // captions, disabled
    inline const juce::Colour accent       { 0xff3653f5 };   // cobalt: global accent
    inline const juce::Colour danger       { 0xffe5484d };
    inline const juce::Colour ice          { 0xff58b8f0 };
    inline const juce::Colour shadow       { 0xff1c2433 };

    /// One bright accent per grain stream: cyan, magenta, lime, amber.
    inline juce::Colour stream (int index) noexcept
    {
        static const juce::Colour c[4] = { juce::Colour (0xff08b2dc), juce::Colour (0xffe8348f),
                                           juce::Colour (0xff72c11c), juce::Colour (0xfff59b0a) };
        return c[juce::jlimit (0, 3, index)];
    }
}

inline juce::Font font (float height, bool bold = false, float tracking = 0.0f)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain).withKerningFactor (tracking));
}

inline float textWidth (const juce::Font& f, const juce::String& s)
{
    return juce::GlyphArrangement::getStringWidth (f, s);
}

/// Single-line text that shrinks horizontally (down to 70 %) instead of being clipped.
inline void drawFitted (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area,
                        juce::Justification just, float minScale = 0.7f)
{
    g.drawFittedText (text, area.getSmallestIntegerContainer(), just, 1, minScale);
}

/// Soft, cheap drop shadow below a rounded rectangle (stacked translucent outlines).
inline void softShadow (juce::Graphics& g, juce::Rectangle<float> r, float radius, float spread = 6.0f, float alpha = 0.10f, float dy = 2.0f)
{
    const int steps = 5;
    for (int i = steps; i >= 1; --i)
    {
        const float t = (float) i / (float) steps;
        const float e = spread * t;
        g.setColour (col::shadow.withAlpha (alpha * (1.0f - t) * 0.9f + alpha * 0.08f));
        g.fillRoundedRectangle (r.expanded (e).translated (0.0f, dy), radius + e);
    }
}

inline void softShadowEllipse (juce::Graphics& g, juce::Rectangle<float> r, float spread = 5.0f, float alpha = 0.12f, float dy = 2.0f)
{
    const int steps = 5;
    for (int i = steps; i >= 1; --i)
    {
        const float t = (float) i / (float) steps;
        const float e = spread * t;
        g.setColour (col::shadow.withAlpha (alpha * (1.0f - t) * 0.9f + alpha * 0.08f));
        g.fillEllipse (r.expanded (e).translated (0.0f, dy));
    }
}

/// A raised lab panel: shadow, white fill, hairline.
inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, float radius = 8.0f)
{
    softShadow (g, r, radius, 5.0f, 0.07f, 1.5f);
    g.setColour (col::panel);
    g.fillRoundedRectangle (r, radius);
    g.setColour (col::line);
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

/// Critically damped follower: x chases target with the given response time.
struct Damped
{
    float x = 0.0f, v = 0.0f;
    void reset (float value) noexcept { x = value; v = 0.0f; }
    float step (float target, float dt, float timeConstant) noexcept
    {
        const float w = 1.0f / juce::jmax (1.0e-4f, timeConstant);
        // implicit (stable for any dt) integration of x'' = w^2 (target - x) - 2 w x'
        const float f = 1.0f + 2.0f * dt * w;
        const float ww = w * w, hww = dt * ww, detInv = 1.0f / (f + dt * hww);
        const float nx = (f * x + dt * v + dt * hww * target) * detInv;
        const float nv = (v + hww * (target - x)) * detInv;
        x = nx; v = nv;
        return x;
    }
};

inline float smoothstep01 (float t) noexcept
{
    t = juce::jlimit (0.0f, 1.0f, t);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace qs::ui
