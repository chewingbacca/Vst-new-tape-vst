// Shared visual language of the Amalgam editor: palette, type, small drawing helpers and the
// per-frame copy of the audio thread's visualisation state.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "dsp/AmParams.h"

namespace am::ui
{
inline constexpr int kBaseWidth = 1100;
inline constexpr int kBaseHeight = 720;
inline constexpr float kMinScale = 0.75f;
inline constexpr float kMaxScale = 2.0f;

namespace col
{
    inline const juce::Colour background   { 0xfff1f3f6 };   // lab bench
    inline const juce::Colour panel        { 0xfffbfcfd };   // raised surfaces
    inline const juce::Colour panelHi      { 0xffffffff };
    inline const juce::Colour well         { 0xffe9ecf1 };   // recessed surfaces (tracks, fields)
    inline const juce::Colour line         { 0xffd5dae2 };   // hairlines
    inline const juce::Colour lineStrong   { 0xffb4bbc7 };
    inline const juce::Colour ink          { 0xff1d222b };   // primary text / graphite
    inline const juce::Colour inkSoft      { 0xff5b6472 };   // secondary text
    inline const juce::Colour inkFaint     { 0xff8d95a3 };   // captions, disabled
    inline const juce::Colour cobalt       { 0xff3355f0 };   // default accent
    inline const juce::Colour danger       { 0xffe5484d };
    inline const juce::Colour shadow       { 0xff1c2433 };

    /// The one saturated accent of the instrument follows the category of the loaded preset.
    inline juce::Colour forCategory (const juce::String& category) noexcept
    {
        const auto c = category.toLowerCase();
        if (c.contains ("bass"))   return juce::Colour (0xff3355f0);   // cobalt
        if (c.contains ("lead"))   return juce::Colour (0xffe8348f);   // magenta
        if (c.contains ("pluck"))  return juce::Colour (0xfff07a12);   // orange
        if (c.contains ("bell") || c.contains ("key")) return juce::Colour (0xff0aa5d6);   // cyan
        if (c.contains ("pad"))    return juce::Colour (0xff8757f2);   // violet
        if (c.contains ("stab") || c.contains ("chord")) return juce::Colour (0xffe5484d);   // red
        if (c.contains ("seq"))    return juce::Colour (0xff0fae8e);   // teal
        if (c.contains ("glitch")) return juce::Colour (0xff5fa30f);   // acid green
        return cobalt;
    }

    /// Droplets are tinted by pitch class.
    inline juce::Colour pitchClass (int note) noexcept
    {
        const int pc = ((note % 12) + 12) % 12;
        return juce::Colour::fromHSV ((float) ((pc * 7) % 12) / 12.0f, 0.78f, 0.96f, 1.0f);   // circle of fifths
    }

    /// One colour per glitch type (index = am::GlitchType).
    inline juce::Colour glitch (int type) noexcept
    {
        static const juce::Colour c[7] = { juce::Colour (0xffb4bbc7), juce::Colour (0xff0aa5d6), juce::Colour (0xff3355f0),
                                           juce::Colour (0xff8757f2), juce::Colour (0xffe8348f), juce::Colour (0xfff07a12),
                                           juce::Colour (0xff1d222b) };
        return c[juce::jlimit (0, 6, type)];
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

/// Single-line text that shrinks horizontally instead of being clipped.
inline void drawFitted (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area,
                        juce::Justification just, float minScale = 0.7f)
{
    g.drawFittedText (text, area.getSmallestIntegerContainer(), just, 1, minScale);
}

/// Soft, cheap drop shadow below a rounded rectangle (stacked translucent fills).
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

/// Panel header: accent tick, tracked capitals, hairline. Returns the header height.
inline float drawPanelHeader (juce::Graphics& g, juce::Rectangle<float> panel, const juce::String& title, juce::Colour accent, float reserveRight = 0.0f)
{
    const float h = 24.0f;
    auto header = panel.withHeight (h).reduced (11.0f, 0.0f).translated (0.0f, 1.5f);
    g.setColour (accent);
    g.fillRoundedRectangle (header.getX(), header.getCentreY() - 4.0f, 3.0f, 8.0f, 1.5f);
    g.setColour (col::ink);
    g.setFont (font (10.5f, true, 0.13f));
    drawFitted (g, title.toUpperCase(), header.withTrimmedLeft (9.0f).withTrimmedRight (reserveRight), juce::Justification::centredLeft, 0.7f);
    g.setColour (col::line.withAlpha (0.7f));
    g.fillRect (panel.getX() + 9.0f, panel.getY() + h + 1.0f, panel.getWidth() - 18.0f, 1.0f);
    return h;
}

/// Critically damped follower: x chases target with the given response time.
struct Damped
{
    float x = 0.0f, v = 0.0f;
    void reset (float value) noexcept { x = value; v = 0.0f; }
    float step (float target, float dt, float timeConstant) noexcept
    {
        const float w = 1.0f / juce::jmax (1.0e-4f, timeConstant);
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

/// One frame of audio-thread state, copied out of AmViz by the editor.
struct FrameData
{
    struct Voice
    {
        int note = -1, droplets = 1;
        float level = 0, split = 0, wobble = 0, pitch = 60;
    };
    Voice voice[kMaxVoices];
    float tiltX = 0, tiltY = 0, pulseGain = 1.0f, beatPhase = 0, bpm = 120.0f;
    float outLevelL = 0, outLevelR = 0, limiterGR = 1.0f, lfo1 = 0, lfo2 = 0;
    int patternStep = -1, glitchStep = -1, glitchType = 0, activeVoices = 0;
};

/// Implemented by everything that draws with the preset's accent colour.
class AccentClient
{
public:
    virtual ~AccentClient() = default;
    virtual void setAccent (juce::Colour) = 0;
};

inline void applyAccentRecursively (juce::Component& c, juce::Colour accent)
{
    if (auto* a = dynamic_cast<AccentClient*> (&c)) a->setAccent (accent);
    for (auto* child : c.getChildren()) applyAccentRecursively (*child, accent);
}

} // namespace am::ui
