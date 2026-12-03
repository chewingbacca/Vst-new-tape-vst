#include "Pages.h"
#include "../Params.h"
#include "dsp/Clock.h"
#include "dsp/FxDynamics.h"

namespace sp::ui
{
namespace
{
constexpr int kTabStripH = 30;
constexpr float kSectionInsetX = 4.0f, kSectionInsetY = 4.0f;
constexpr float kHeaderH = 24.0f;
constexpr float kSectionPad = 2.0f * kSectionInsetX + 10.0f;   // horizontal space a section spends on chrome
const char* const kTabNames[DetailArea::numTabs] = { "Signal", "Tape", "Motion", "Splice", "Space" };
const char* const kDefaultHint = "Drag a knob up or down  /  Shift = fine  /  Double-click = default  /  Right-click = host menu";

std::unique_ptr<ParamControl> makeControl (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, const juce::String& label)
{
    auto* p = apvts.getParameter (id);
    const auto* info = findParam (id);
    jassert (p != nullptr && info != nullptr);
    if (p == nullptr || info == nullptr) return {};
    switch (info->type)
    {
        case ParamInfo::Float:  return std::make_unique<Knob> (*p, label, Knob::Style::small, info->min < 0.0f && info->max > 0.0f && info->unit != "dB");
        case ParamInfo::Bool:   return std::make_unique<Toggle> (*p, label);
        case ParamInfo::Choice:
        case ParamInfo::Int:    return std::make_unique<Selector> (*p, label);
    }
    return {};
}

juce::Rectangle<float> sectionPanel (const juce::Component& c)
{
    return c.getLocalBounds().toFloat().reduced (kSectionInsetX, kSectionInsetY).withTrimmedBottom (1.0f);
}
} // namespace

struct DetailArea::CellDef
{
    juce::String id, label;   // id: parameter id, "@viz", "rate|division|sync" or empty
    int span = 1, rows = 1;
};

struct DetailArea::SectionDef
{
    juce::String title, toggleId;
    float cols = 1;
    std::vector<CellDef> cells;
    int rows = 3;
};

//==============================================================================
/// Small drawings that sit in a control cell: they show what the neighbouring knobs do.
class DetailArea::VizCell final : public juce::Component,
                                  public AccentClient
{
public:
    enum class Kind { waveA, waveB, filter, envPrint, envFilter, wear, wow, heads, wobble, tilt, lfo, glide, pulse, echo, reverb, eq };

    VizCell (SpoolProcessor& p, Kind k, juce::String labelText)
        : proc (p), kind (k), label (std::move (labelText))
    {
        setInterceptsMouseClicks (false, false);
        for (auto& id : idsFor (k))
            if (auto* prm = p.apvts.getParameter (id))
                watchers.push_back (std::make_unique<juce::ParameterAttachment> (*prm, [this] (float) { repaint(); }, nullptr));
    }

    static bool parse (const juce::String& id, Kind& k)
    {
        static const char* const names[] = { "@waveA", "@waveB", "@filter", "@envPrint", "@envFilter", "@wear", "@wow", "@heads", "@wobble",
                                             "@tilt", "@lfo", "@glide", "@pulse", "@echo", "@reverb", "@eq" };
        for (int i = 0; i < (int) std::size (names); ++i)
            if (id == names[i]) { k = (Kind) i; return true; }
        return false;
    }

    void setAccent (juce::Colour c) override { accent = c; repaint(); }

    void update (const FrameData& f)
    {
        if (! isShowing()) return;
        if (kind == Kind::tilt)
        {
            if (std::abs (f.tiltX - tiltX) + std::abs (f.tiltY - tiltY) > 0.002f) { tiltX = f.tiltX; tiltY = f.tiltY; repaint(); }
        }
        else if (kind == Kind::pulse)
        {
            if (std::abs (f.beatPhase - beatPhase) > 1.0e-4f || std::abs (f.pulseGain - pulseGain) > 1.0e-3f)
            {
                beatPhase = f.beatPhase; pulseGain = f.pulseGain;
                repaint();
            }
        }
        else if (kind == Kind::lfo)
        {
            if (std::abs (f.lfo - live) > 0.004f) { live = f.lfo; repaint(); }
        }
        else if (kind == Kind::wow)
        {
            if (std::abs (f.wow - live) > 0.002f) { live = f.wow; repaint(); }
        }
        else if (kind == Kind::heads)
        {
            // follow the first sounding loop; rest at the top when nothing plays
            float ph = 0.0f, sp = 0.0f;
            bool rec = false;
            for (const auto& v : f.voice)
                if (v.note >= 0) { ph = v.loopPhase; sp = v.split; rec = v.printing; break; }
            if (std::abs (ph - phase) > 0.0015f || std::abs (sp - split) > 0.004f || rec != printing)
            {
                phase = ph; split = sp; printing = rec;
                repaint();
            }
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        const auto cg = cellGeom (b);
        juce::Rectangle<float> labelArea = cg.label, box;
        if (b.getHeight() > 120.0f)
        {
            // a drawing that spans several rows: caption on the first row's label line, box to the bottom
            labelArea = juce::Rectangle<float> (b.getX(), b.getY() + 7.0f, b.getWidth(), 12.0f);
            box = juce::Rectangle<float> (b.getX() + 5.0f, labelArea.getBottom() + 5.0f, b.getWidth() - 10.0f, b.getBottom() - labelArea.getBottom() - 12.0f);
        }
        else
            box = juce::Rectangle<float> (b.getX() + 5.0f, cg.body.getY(), b.getWidth() - 10.0f, cg.value.getBottom() - cg.body.getY() - 1.0f);
        drawCellLabel (g, label, labelArea, false);
        if (kind == Kind::tilt && b.getHeight() <= 120.0f) box = box.withSizeKeepingCentre (juce::jmin (box.getWidth(), box.getHeight() * 1.25f), box.getHeight());
        g.setColour (col::well);
        g.fillRoundedRectangle (box, 6.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (box.reduced (0.5f), 6.0f, 1.0f);
        const auto plot = box.reduced (6.0f, 6.0f);

        switch (kind)
        {
            case Kind::waveA:     paintWave (g, plot, raw ("osca_shape")); break;
            case Kind::waveB:     paintWave (g, plot, raw ("oscb_shape")); break;
            case Kind::filter:    paintFilter (g, plot); break;
            case Kind::envPrint:  paintEnv (g, plot, "print_a", "print_d", "print_s", true); break;
            case Kind::envFilter: paintEnv (g, plot, "flt_a", "flt_d", "flt_s", false); break;
            case Kind::wear:      paintWear (g, plot); break;
            case Kind::wow:       paintWow (g, plot); break;
            case Kind::heads:     paintHeads (g, plot); break;
            case Kind::wobble:    paintWobble (g, plot); break;
            case Kind::tilt:      paintTilt (g, plot); break;
            case Kind::lfo:       paintLfo (g, plot); break;
            case Kind::glide:     paintGlide (g, plot); break;
            case Kind::pulse:     paintPulse (g, plot); break;
            case Kind::echo:      paintEcho (g, plot); break;
            case Kind::reverb:    paintReverb (g, plot); break;
            case Kind::eq:        paintEq (g, plot); break;
        }
    }

private:
    static juce::StringArray idsFor (Kind k)
    {
        switch (k)
        {
            case Kind::waveA:     return { "osca_shape" };
            case Kind::waveB:     return { "oscb_shape" };
            case Kind::filter:    return { "flt_cutoff", "flt_reso" };
            case Kind::envPrint:  return { "print_a", "print_d", "print_s" };
            case Kind::envFilter: return { "flt_a", "flt_d", "flt_s" };
            case Kind::wear:      return { "wear", "fade", "dropouts", "hiss", "macro_age" };
            case Kind::wow:       return { "wow", "wow_rate", "flutter", "macro_wobble" };
            case Kind::heads:     return { "heads", "head_offset", "head_detune", "split_amount", "spread", "macro_heads" };
            case Kind::wobble:    return { "wob_rate", "wob_damp", "wob_pitch", "macro_wobble" };
            case Kind::tilt:      return {};
            case Kind::lfo:       return { "lfo_shape", "lfo_cutoff", "lfo_speed", "lfo_level" };
            case Kind::glide:     return { "glide", "voice_mode" };
            case Kind::pulse:     return { "pulse_on", "pulse_depth", "pulse_shape", "pulse_rate", "macro_pulse" };
            case Kind::echo:      return { "echo_on", "echo_mix", "echo_feedback", "echo_tone", "echo_width", "macro_space" };
            case Kind::reverb:    return { "rev_on", "rev_mix", "rev_decay", "rev_size", "rev_bright", "rev_shimmer", "macro_space" };
            case Kind::eq:        return { "eq_tilt", "width" };
        }
        return {};
    }

    float raw (const char* id) const
    {
        if (auto* v = proc.apvts.getRawParameterValue (id)) return v->load (std::memory_order_relaxed);
        return 0.0f;
    }

    /// A macro's bipolar position, -0.5 .. +0.5 (as the engine reads it).
    float macro (const char* id) const { return raw (id) - 0.5f; }
    /// The engine's "scaled" macro law: below centre the base value shrinks, above it something is added.
    static float scaled (float base, float m, float add) noexcept
    {
        return juce::jlimit (0.0f, 1.0f, base * (m < 0.0f ? 1.0f + 2.0f * m : 1.0f) + juce::jmax (0.0f, m) * add);
    }

    void strokeCurve (juce::Graphics& g, const juce::Path& curve, juce::Rectangle<float> plot, bool fill, juce::Colour c) const
    {
        if (fill)
        {
            juce::Path area (curve);
            area.lineTo (plot.getBottomRight());
            area.lineTo (plot.getBottomLeft());
            area.closeSubPath();
            g.setColour (c.withAlpha (0.13f));
            g.fillPath (area);
        }
        g.setColour (c);
        g.strokePath (curve, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    static void dot (juce::Graphics& g, juce::Point<float> p, juce::Colour c, float d = 4.6f)
    {
        g.setColour (juce::Colours::white);
        g.fillEllipse (juce::Rectangle<float> (d + 2.4f, d + 2.4f).withCentre (p));
        g.setColour (c);
        g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (p));
    }

    static float oscShape (float shape, float ph) noexcept
    {
        auto basic = [ph] (int k, float width)
        {
            switch (k)
            {
                case 0:  return std::sin (juce::MathConstants<float>::twoPi * ph);
                case 1:  return ph < 0.25f ? 4.0f * ph : (ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f);
                case 2:  return 2.0f * ph - 1.0f;
                default: return ph < width ? 1.0f : -1.0f;
            }
        };
        shape = juce::jlimit (0.0f, 4.0f, shape);
        if (shape >= 3.0f) return basic (3, 0.5f - 0.38f * (shape - 3.0f));
        const int k = (int) shape;
        const float t = shape - (float) k;
        return basic (k, 0.5f) * (1.0f - t) + basic (k + 1, 0.5f) * t;
    }

    void paintWave (juce::Graphics& g, juce::Rectangle<float> plot, float shape) const
    {
        g.setColour (col::line);
        g.fillRect (plot.getX(), plot.getCentreY() - 0.5f, plot.getWidth(), 1.0f);
        juce::Path p;
        const int n = 96;
        for (int i = 0; i <= n; ++i)
        {
            const float x = (float) i / (float) n;
            float ph = x * 2.0f;
            ph -= std::floor (ph);
            const float y = oscShape (shape, juce::jmin (0.9999f, ph));
            const juce::Point<float> pt (plot.getX() + plot.getWidth() * x, plot.getCentreY() - y * plot.getHeight() * 0.46f);
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        strokeCurve (g, p, plot, false, accent);
    }

    void paintFilter (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const float fc = juce::jlimit (20.0f, 20000.0f, raw ("flt_cutoff")), reso = raw ("flt_reso");
        const float q = 0.55f + reso * reso * 9.0f;
        juce::Path p;
        const int n = 72;
        for (int i = 0; i <= n; ++i)
        {
            const float x = (float) i / (float) n;
            const float f = 20.0f * std::pow (1000.0f, x);
            const float w = f / fc;
            const float mag = 1.0f / (std::sqrt ((1.0f - w * w) * (1.0f - w * w) + (w / q) * (w / q)) + 1.0e-6f);
            const float db = juce::jlimit (-36.0f, 18.0f, 20.0f * std::log10 (mag + 1.0e-5f));
            const juce::Point<float> pt (plot.getX() + plot.getWidth() * x, plot.getY() + plot.getHeight() * (18.0f - db) / 54.0f);
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        g.setColour (col::line);
        g.fillRect (plot.getX(), plot.getY() + plot.getHeight() * 18.0f / 54.0f - 0.5f, plot.getWidth(), 1.0f);
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (plot.expanded (2.0f).toNearestInt());
        strokeCurve (g, p, plot, true, accent);
    }

    /// Attack / decay / sustain over the printed pass. For the print envelope the end of the
    /// pass is marked: from there on the oscillators are silent and the note is the tape.
    void paintEnv (juce::Graphics& g, juce::Rectangle<float> plot, const char* aId, const char* dId, const char* sId, bool isPrint) const
    {
        const float a = raw (aId), d = raw (dId), s = juce::jlimit (0.0f, 1.0f, raw (sId));
        auto seg = [] (float t, float tMax) { return std::pow (juce::jlimit (0.0f, 1.0f, t / tMax), 0.33f); };
        const float tail = isPrint ? plot.getWidth() * 0.24f : 0.0f;
        const float passW = plot.getWidth() - tail;
        float wa = 0.05f + seg (a, 2.0f), wd = 0.08f + seg (d, 4.0f), ws = 0.55f;
        const float k = passW / (wa + wd + ws);
        wa *= k; wd *= k; ws *= k;
        const float x0 = plot.getX(), yb = plot.getBottom(), yt = plot.getY() + (isPrint ? 11.0f : 1.0f);
        const float ys = yb - (yb - yt) * s;
        juce::Path p;
        p.startNewSubPath (x0, yb);
        p.lineTo (x0 + wa, yt);
        p.quadraticTo (x0 + wa + wd * 0.25f, ys, x0 + wa + wd, ys);
        p.lineTo (x0 + passW, ys);
        if (isPrint)
        {
            juce::Path area (p);
            area.lineTo (x0 + passW, yb);
            area.closeSubPath();
            g.setColour (accent.withAlpha (0.13f));
            g.fillPath (area);
            g.setColour (accent);
            g.strokePath (p, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // the end of the first pass, and the tape carrying on by itself
            const float xe = x0 + passW;
            g.setColour (col::record);
            for (float y = plot.getY() + 10.0f; y < yb; y += 5.0f)
                g.fillRect (xe - 0.6f, y, 1.2f, 3.0f);
            g.setFont (font (7.6f, true, 0.10f));
            g.drawText ("PRINT: 1 PASS", juce::Rectangle<float> (x0, plot.getY() - 2.0f, passW - 3.0f, 10.0f), juce::Justification::centredRight, false);
            g.setColour (col::inkFaint);
            g.drawText ("TAPE", juce::Rectangle<float> (xe + 3.0f, plot.getY() - 2.0f, tail - 3.0f, 10.0f), juce::Justification::centredLeft, false);
            const float yTape = yb - (yb - yt) * juce::jmax (0.12f, s * 0.8f);
            g.setColour (col::lineStrong);
            for (float x = xe + 3.0f; x < plot.getRight() - 2.0f; x += 6.0f)
                g.fillRoundedRectangle (x, yTape - 0.75f, 3.5f, 1.5f, 0.75f);
        }
        else
            strokeCurve (g, p, plot, true, accent);
        for (auto pt : { juce::Point<float> (x0 + wa, yt), juce::Point<float> (x0 + wa + wd, ys) })
        {
            g.setColour (accent);
            g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre (pt));
        }
    }

    /// What the tape has left after each pass: level falls with Fade, the highs with Wear.
    void paintWear (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const float A = macro ("macro_age");
        const float wear = scaled (raw ("wear"), A, 1.2f), fade = raw ("fade"), drop = scaled (raw ("dropouts"), A, 1.0f), hiss = scaled (raw ("hiss"), A, 0.9f);
        const int n = 12;
        const float bw = plot.getWidth() / (float) n;
        const float floorH = hiss * plot.getHeight() * 0.22f;
        if (floorH > 0.5f)
        {
            g.setColour (col::lineStrong.withAlpha (0.55f));
            for (float x = plot.getX(); x < plot.getRight() - 1.0f; x += 3.0f)
            {
                const float hsh = 0.5f + 0.5f * std::sin (x * 12.9898f) * std::cos (x * 4.1414f);
                g.fillRect (x, plot.getBottom() - floorH * (0.5f + 0.5f * hsh), 1.5f, floorH * (0.5f + 0.5f * hsh));
            }
        }
        for (int i = 0; i < n; ++i)
        {
            const float level = std::pow (1.0f - 0.30f * fade, (float) i);
            const float dull = 1.0f - std::exp (-(float) i * wear * 0.55f);
            const float h = juce::jmax (2.0f, (plot.getHeight() - 2.0f) * level);
            const auto bar = juce::Rectangle<float> (plot.getX() + (float) i * bw + 1.2f, plot.getBottom() - h, bw - 2.4f, h);
            g.setColour (accent.interpolatedWith (col::lineStrong, dull).withAlpha (1.0f - 0.35f * dull));
            g.fillRoundedRectangle (bar, 1.5f);
            // dropouts: bites out of the later passes
            if (drop > 0.01f && i > 0 && ((i * 7 + 3) % 5) < juce::roundToInt (drop * 4.0f) + 0)
            {
                g.setColour (col::well);
                g.fillRect (bar.getX() - 0.2f, bar.getY() + h * (0.2f + 0.11f * (float) ((i * 5) % 4)), bar.getWidth() + 0.4f, juce::jmax (1.5f, h * 0.14f));
            }
        }
    }

    /// The transport's speed error over three seconds: slow wow with flutter riding on it.
    void paintWow (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const float W = macro ("macro_wobble");
        const float wow = scaled (raw ("wow"), W, 1.4f), flutter = scaled (raw ("flutter"), W, 1.4f), rate = raw ("wow_rate");
        g.setColour (col::line);
        g.fillRect (plot.getX(), plot.getCentreY() - 0.5f, plot.getWidth(), 1.0f);
        juce::Path p;
        const int n = 120;
        for (int i = 0; i <= n; ++i)
        {
            const float t = (float) i / (float) n * 3.0f;
            const float y = wow * 0.72f * std::sin (juce::MathConstants<float>::twoPi * rate * t)
                          + flutter * 0.26f * std::sin (juce::MathConstants<float>::twoPi * 9.3f * t + 1.3f * std::sin (t * 5.0f));
            const juce::Point<float> pt (plot.getX() + plot.getWidth() * (float) i / (float) n, plot.getCentreY() - y * plot.getHeight() * 0.48f);
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        strokeCurve (g, p, plot, false, wow + flutter > 0.004f ? accent : col::lineStrong);
        dot (g, { plot.getRight() - 1.0f, plot.getCentreY() - juce::jlimit (-1.0f, 1.0f, live) * plot.getHeight() * 0.48f }, col::ink, 3.6f);
    }

    /// The loop from above with its playback heads. Head 1 leads, the others follow at Spacing;
    /// Split lets them run at their own speeds, Spread places them across the stereo field.
    void paintHeads (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const float H = macro ("macro_heads");
        const int heads = juce::jlimit (1, kMaxHeads, juce::roundToInt (raw ("heads")) + juce::roundToInt (H * 6.0f));
        const float offset = raw ("head_offset"), splitAmt = scaled (raw ("split_amount"), H, 1.4f);
        const float spread = juce::jlimit (0.0f, 1.0f, raw ("spread") + juce::jmax (0.0f, H) * 0.6f);
        const float detune = juce::jlimit (0.0f, 40.0f, raw ("head_detune") + juce::jmax (0.0f, H) * 16.0f);

        // stadium, tape running clockwise, phase 0 at the top centre
        auto area = plot.reduced (16.0f, 15.0f).withTrimmedBottom (13.0f);
        const float rad = juce::jmin (area.getHeight() * 0.5f, area.getWidth() * 0.32f);
        const float straight = juce::jmax (0.0f, area.getWidth() * 0.5f - rad);
        const float cx = area.getCentreX(), cy = area.getCentreY();
        const float perim = 4.0f * straight + juce::MathConstants<float>::twoPi * rad;
        auto at = [&] (float ph, juce::Point<float>& normal)
        {
            ph -= std::floor (ph);
            float d = ph * perim;
            if (d < straight) { normal = { 0.0f, -1.0f }; return juce::Point<float> (cx + d, cy - rad); }
            d -= straight;
            if (d < juce::MathConstants<float>::pi * rad)
            {
                const float a = d / rad - juce::MathConstants<float>::halfPi;
                normal = { std::cos (a), std::sin (a) };
                return juce::Point<float> (cx + straight + rad * normal.x, cy + rad * normal.y);
            }
            d -= juce::MathConstants<float>::pi * rad;
            if (d < 2.0f * straight) { normal = { 0.0f, 1.0f }; return juce::Point<float> (cx + straight - d, cy + rad); }
            d -= 2.0f * straight;
            if (d < juce::MathConstants<float>::pi * rad)
            {
                const float a = d / rad + juce::MathConstants<float>::halfPi;
                normal = { std::cos (a), std::sin (a) };
                return juce::Point<float> (cx - straight + rad * normal.x, cy + rad * normal.y);
            }
            d -= juce::MathConstants<float>::pi * rad;
            normal = { 0.0f, -1.0f };
            return juce::Point<float> (cx - straight + d, cy - rad);
        };

        juce::Path loop;
        loop.addRoundedRectangle (cx - straight - rad, cy - rad, 2.0f * (straight + rad), 2.0f * rad, rad);
        g.setColour (col::shadow.withAlpha (0.10f));
        g.strokePath (loop, juce::PathStrokeType (5.0f), juce::AffineTransform::translation (0.0f, 1.5f));
        g.setColour (col::inkSoft);
        g.strokePath (loop, juce::PathStrokeType (4.6f));
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, 0.0f, cy - rad, juce::Colour (0xffaab3c0), 0.0f, cy + rad, false));
        g.strokePath (loop, juce::PathStrokeType (3.2f));

        // direction of travel
        {
            juce::Point<float> nrm;
            const auto p = at (0.5f + 0.06f, nrm);
            drawChevron (g, { p.x, p.y - 8.0f }, 3.0f, -1, col::inkFaint);
        }

        juce::Point<float> nrm;
        for (int h = heads - 1; h >= 0; --h)
        {
            // the engine starts head h behind head 1 by h x spacing; with Split they drift apart
            const float ph = phase - (float) h * offset + split * 0.07f * (float) h * ((h & 1) != 0 ? 1.0f : -0.6f);
            const auto p = at (ph, nrm);
            const auto c = h == 0 ? accent : accent.interpolatedWith (col::ink, 0.18f + 0.14f * (float) h);
            const auto tip = p + nrm * 9.0f;
            g.setColour (c);
            g.drawLine ({ p - nrm * 4.5f, tip }, 2.4f);
            dot (g, tip + nrm * 3.5f, c, 7.0f);
            g.setColour (juce::Colours::white);
            g.setFont (font (6.6f, true));
            g.drawText (juce::String (h + 1), juce::Rectangle<float> (9.0f, 9.0f).withCentre (tip + nrm * 3.5f), juce::Justification::centred, false);
        }
        if (printing)
        {
            const auto p = at (phase + 0.012f, nrm);
            dot (g, p, col::record, 6.0f);
        }

        // stereo placement of the heads
        const auto bar = juce::Rectangle<float> (plot.getX() + 14.0f, plot.getBottom() - 9.0f, plot.getWidth() - 28.0f, 2.0f);
        g.setColour (col::line);
        g.fillRoundedRectangle (bar, 1.0f);
        g.setColour (col::inkFaint);
        g.setFont (font (7.6f, true, 0.08f));
        g.drawText ("L", juce::Rectangle<float> (plot.getX(), bar.getCentreY() - 5.0f, 12.0f, 10.0f), juce::Justification::centred, false);
        g.drawText ("R", juce::Rectangle<float> (plot.getRight() - 12.0f, bar.getCentreY() - 5.0f, 12.0f, 10.0f), juce::Justification::centred, false);
        for (int h = 0; h < heads; ++h)
        {
            const float pan = heads > 1 ? ((float) h / (float) (heads - 1) - 0.5f) * 2.0f * spread : 0.0f;
            dot (g, { bar.getCentreX() + pan * bar.getWidth() * 0.5f, bar.getCentreY() }, h == 0 ? accent : accent.interpolatedWith (col::ink, 0.18f + 0.14f * (float) h), 4.4f);
        }

        g.setColour (col::inkSoft);
        g.setFont (font (8.2f, true, 0.06f));
        juce::String text = juce::String (heads) + (heads == 1 ? " HEAD" : " HEADS");
        if (heads > 1) text << "   +/-" << juce::String (juce::roundToInt (detune)) << " CT";
        if (splitAmt > 0.01f) text << "   SPLIT " << juce::String (juce::roundToInt (splitAmt * 100.0f)) << "%";
        g.drawText (text, juce::Rectangle<float> (cx - 80.0f, cy - 6.0f, 160.0f, 12.0f), juce::Justification::centred, false);
    }

    void paintWobble (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const float rate = raw ("wob_rate"), damp = raw ("wob_damp");
        const bool used = raw ("wob_pitch") > 0.001f || macro ("macro_wobble") > 0.001f;
        g.setColour (col::line);
        g.fillRect (plot.getX(), plot.getCentreY() - 0.5f, plot.getWidth(), 1.0f);
        juce::Path p;
        const int n = 90;
        for (int i = 0; i <= n; ++i)
        {
            const float t = (float) i / (float) n * 0.9f;   // seconds
            const float y = std::exp (-t * (0.6f + damp * 14.0f)) * std::cos (juce::MathConstants<float>::twoPi * rate * t);
            const juce::Point<float> pt (plot.getX() + plot.getWidth() * (float) i / (float) n, plot.getCentreY() - y * plot.getHeight() * 0.46f);
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        strokeCurve (g, p, plot, false, used ? accent : col::lineStrong);
    }

    void paintTilt (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        g.setColour (col::line);
        g.fillRect (plot.getX(), plot.getCentreY() - 0.5f, plot.getWidth(), 1.0f);
        g.fillRect (plot.getCentreX() - 0.5f, plot.getY(), 1.0f, plot.getHeight());
        if (plot.getHeight() > 70.0f)
        {
            g.setColour (col::inkFaint);
            g.setFont (font (7.6f, true, 0.10f));
            g.drawText ("X", plot.withTrimmedRight (1.0f).withSizeKeepingCentre (plot.getWidth() - 2.0f, 10.0f).translated (0.0f, 7.0f), juce::Justification::centredRight, false);
            g.drawText ("Y", plot.withHeight (10.0f).translated (7.0f, 0.0f), juce::Justification::centred, false);
        }
        const juce::Point<float> pt (plot.getCentreX() + juce::jlimit (-1.0f, 1.0f, tiltX) * plot.getWidth() * 0.5f,
                                     plot.getCentreY() - juce::jlimit (-1.0f, 1.0f, tiltY) * plot.getHeight() * 0.5f);
        g.setColour (accent.withAlpha (0.25f));
        g.drawLine ({ plot.getCentre(), pt }, 1.2f);
        dot (g, pt, accent, 6.0f);
    }

    void paintLfo (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const int shape = juce::roundToInt (raw ("lfo_shape"));
        const bool used = std::abs (raw ("lfo_cutoff")) + std::abs (raw ("lfo_speed")) + std::abs (raw ("lfo_level")) > 0.001f;
        g.setColour (col::line);
        g.fillRect (plot.getX(), plot.getCentreY() - 0.5f, plot.getWidth(), 1.0f);
        static const float hold[8] = { 0.3f, -0.7f, 0.9f, -0.2f, 0.55f, -0.95f, 0.1f, 0.7f };
        juce::Path p;
        const int n = 144;
        const auto area = plot.withTrimmedRight (10.0f);
        float prev = 0.0f;
        for (int i = 0; i <= n; ++i)
        {
            const float x = (float) i / (float) n;
            float ph = x * (shape == 4 ? 8.0f : 3.0f);
            const int cyc = (int) ph;
            ph -= std::floor (ph);
            float y = 0.0f;
            switch (shape)
            {
                case 0:  y = std::sin (juce::MathConstants<float>::twoPi * ph); break;
                case 1:  y = ph < 0.25f ? 4.0f * ph : (ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f); break;
                case 2:  y = 1.0f - 2.0f * ph; break;
                case 3:  y = ph < 0.5f ? 1.0f : -1.0f; break;
                default: y = hold[cyc & 7]; break;
            }
            const float px = area.getX() + area.getWidth() * x;
            const float py = area.getCentreY() - y * area.getHeight() * 0.44f;
            if (i == 0) p.startNewSubPath (px, py);
            else
            {
                if (std::abs (y - prev) > 0.8f && shape >= 2) p.lineTo (px, area.getCentreY() - prev * area.getHeight() * 0.44f);
                p.lineTo (px, py);
            }
            prev = y;
        }
        strokeCurve (g, p, plot, false, used ? accent : col::lineStrong);
        // live value on the right edge
        g.setColour (col::line);
        g.fillRoundedRectangle (plot.getRight() - 3.0f, plot.getY(), 2.0f, plot.getHeight(), 1.0f);
        dot (g, { plot.getRight() - 2.0f, plot.getCentreY() - juce::jlimit (-1.0f, 1.0f, live) * plot.getHeight() * 0.44f }, col::ink, 4.2f);
    }

    /// Varispeed glide: the tape is slowed down or sped up to the next note.
    void paintGlide (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const float glide = raw ("glide");
        const float len = 0.15f + 0.7f * std::pow (juce::jlimit (0.0f, 1.0f, glide / 2.0f), 0.4f);
        const float yLo = plot.getBottom() - 3.0f, yHi = plot.getY() + 3.0f;
        juce::Path p;
        p.startNewSubPath (plot.getX(), yLo);
        const float x0 = plot.getX() + plot.getWidth() * 0.12f, w = plot.getWidth() * 0.76f * len;
        p.lineTo (x0, yLo);
        if (glide < 0.002f) p.lineTo (x0, yHi);
        else
            for (int i = 1; i <= 24; ++i)
            {
                const float t = (float) i / 24.0f;
                p.lineTo (x0 + w * t, yLo + (yHi - yLo) * (1.0f - std::exp (-4.0f * t)) / (1.0f - std::exp (-4.0f)));
            }
        p.lineTo (plot.getRight(), yHi);
        strokeCurve (g, p, plot, false, glide < 0.002f ? col::lineStrong : accent);
    }

    void paintPulse (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        // the effective duck, with the Pulse macro applied the way the engine does
        const float P = macro ("macro_pulse");
        const float base = raw ("pulse_on") > 0.5f ? raw ("pulse_depth") : 0.0f;
        const float depth = juce::jlimit (0.0f, 1.0f, base * (P < 0.0f ? 1.0f + 2.0f * P : 1.0f) + juce::jmax (0.0f, P) * 1.6f);
        const float shape = raw ("pulse_shape");
        const int n = 56;
        juce::Path curve;
        for (int i = 0; i <= n; ++i)
        {
            const float ph = (float) i / (float) n * 0.999f;
            const float gain = qs::pulseCurve (ph, depth, shape, 0.03f, 0.015f);
            const juce::Point<float> pt (plot.getX() + plot.getWidth() * (float) i / (float) n, plot.getY() + plot.getHeight() * (1.0f - gain));
            if (i == 0) curve.startNewSubPath (pt); else curve.lineTo (pt);
        }
        strokeCurve (g, curve, plot, true, depth > 0.0005f ? accent : col::lineStrong);

        // playhead: exact when the cycle divides a beat, otherwise a level marker on the right
        const double beats = qs::divisionBeats (juce::roundToInt (raw ("pulse_rate")));
        const double per = 1.0 / beats;
        float x = plot.getRight();
        if (beats <= 1.0 && std::abs (per - std::round (per)) < 1.0e-6)
        {
            const double ph = (double) beatPhase * per;
            x = plot.getX() + plot.getWidth() * (float) (ph - std::floor (ph));
        }
        dot (g, { x, plot.getY() + plot.getHeight() * (1.0f - juce::jlimit (0.0f, 1.0f, pulseGain)) }, col::ink);
    }

    /// Sound on sound: every repeat is the last one re-recorded, a little quieter and duller.
    void paintEcho (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const float S = macro ("macro_space"), A = macro ("macro_age");
        const float base = raw ("echo_on") > 0.5f ? raw ("echo_mix") : 0.0f;
        const float mix = juce::jlimit (0.0f, 1.0f, base * (S < 0.0f ? 1.0f + 2.0f * S : 1.0f) + juce::jmax (0.0f, S) * 0.4f);
        const float fb = juce::jlimit (0.0f, 0.93f, raw ("echo_feedback") + S * 0.3f);
        const float tone = juce::jlimit (0.0f, 1.0f, raw ("echo_tone") - A * 0.3f), width = raw ("echo_width");
        const bool on = mix > 0.0005f;
        const auto c = on ? accent : col::lineStrong;
        g.setColour (col::line);
        g.fillRect (plot.getX(), plot.getCentreY() - 0.5f, plot.getWidth(), 1.0f);
        const int n = 12;
        const float step = plot.getWidth() / (float) n, half = plot.getHeight() * 0.5f - 1.0f;
        float level = 1.0f;
        for (int i = 0; i < n; ++i)
        {
            const float x = plot.getX() + step * ((float) i + 0.5f);
            const float h = juce::jmax (1.5f, half * level * (i == 0 ? 1.0f : 0.25f + 0.75f * mix));
            // ping-pong: odd repeats lean to one side, even ones to the other
            const float side = i == 0 ? 0.0f : ((i & 1) != 0 ? -1.0f : 1.0f) * width;
            const float up = h * (1.0f + 0.7f * side) * 0.58f, down = h * (1.0f - 0.7f * side) * 0.58f;
            const float dull = i == 0 ? 0.0f : 1.0f - std::pow (0.35f + 0.65f * tone, (float) i * 0.6f);
            g.setColour (i == 0 ? col::ink : c.interpolatedWith (col::lineStrong, dull * 0.8f));
            g.fillRoundedRectangle (x - 2.0f, plot.getCentreY() - up, 4.0f, up + down, 2.0f);
            level *= i == 0 ? 0.85f : fb;
        }
    }

    void paintReverb (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const float S = macro ("macro_space");
        const float base = raw ("rev_on") > 0.5f ? raw ("rev_mix") : 0.0f;
        const float mix = juce::jlimit (0.0f, 1.0f, base * (S < 0.0f ? 1.0f + 2.0f * S : 1.0f) + juce::jmax (0.0f, S) * 0.7f);
        const float decay = juce::jlimit (0.1f, 30.0f, raw ("rev_decay") * std::exp2 (S * 2.0f));
        const float size = juce::jlimit (0.0f, 1.0f, raw ("rev_size") + S * 0.4f), shimmer = raw ("rev_shimmer");
        const bool on = mix > 0.0005f;
        const auto c = on ? accent : col::lineStrong;
        // level in dB over time: 60 dB of fall across the plot's height, 0..8 s across its width
        juce::Path p;
        const int n = 60;
        const float pre = 0.02f + 0.07f * size;
        for (int i = 0; i <= n; ++i)
        {
            const float x = (float) i / (float) n;
            const float t = std::pow (x, 1.6f) * 8.0f;
            float y = t < pre * 8.0f ? t / (pre * 8.0f) : 1.0f - juce::jmin (1.0f, (t - pre * 8.0f) / decay);
            y = juce::jlimit (0.0f, 1.0f, y);
            const juce::Point<float> pt (plot.getX() + plot.getWidth() * x, plot.getBottom() - (plot.getHeight() - 2.0f) * y);
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        strokeCurve (g, p, plot, true, c);
        if (shimmer > 0.01f)
        {
            // the octave-up halo
            g.setColour (c.withAlpha (0.25f + 0.5f * shimmer));
            for (int i = 0; i < 9; ++i)
            {
                const float x = plot.getX() + plot.getWidth() * (0.12f + 0.085f * (float) i);
                const float y = plot.getY() + 3.0f + (float) ((i * 5) % 3) * 3.0f + (float) i * 1.2f;
                g.fillEllipse (x, y, 1.8f, 1.8f);
            }
        }
    }

    void paintEq (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const float tilt = raw ("eq_tilt");
        g.setColour (col::line);
        g.fillRect (plot.getX(), plot.getCentreY() - 0.5f, plot.getWidth(), 1.0f);
        juce::Path p;
        const int n = 40;
        for (int i = 0; i <= n; ++i)
        {
            const float x = (float) i / (float) n;
            const float y = tilt * std::tanh ((x - 0.5f) * 3.2f) * 0.8f;
            const juce::Point<float> pt (plot.getX() + plot.getWidth() * x, plot.getCentreY() - y * plot.getHeight() * 0.46f);
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }
        strokeCurve (g, p, plot, false, std::abs (tilt) > 0.004f ? accent : col::inkSoft);
        g.setColour (col::inkFaint);
        g.setFont (font (7.6f, true, 0.10f));
        g.drawText ("LOW", plot.withHeight (10.0f), juce::Justification::centredLeft, false);
        g.drawText ("HIGH", plot.withHeight (10.0f), juce::Justification::centredRight, false);
    }

    SpoolProcessor& proc;
    Kind kind;
    juce::String label;
    juce::Colour accent { col::copper };
    std::vector<std::unique_ptr<juce::ParameterAttachment>> watchers;
    float tiltX = 0, tiltY = 0, beatPhase = 0, pulseGain = 1.0f, live = 0, phase = 0, split = 0;
    bool printing = false;
};

//==============================================================================
/// A free time / rate knob, or a division selector while Sync is on (loop length, LFO rate).
class DetailArea::DualRate final : public juce::Component
{
public:
    DualRate (juce::AudioProcessorValueTreeState& apvts, const juce::String& rateId, const juce::String& divId,
              const juce::String& syncId, const juce::String& label)
        : rate (*apvts.getParameter (rateId), label),
          division (*apvts.getParameter (divId), label),
          syncParam (*apvts.getParameter (syncId)),
          syncAttach (syncParam, [this] (float) { refresh(); }, nullptr)
    {
        addChildComponent (rate);
        addChildComponent (division);
        refresh();
    }

    void resized() override
    {
        rate.setBounds (getLocalBounds());
        division.setBounds (getLocalBounds());
    }

private:
    void refresh()
    {
        const bool synced = syncParam.getValue() > 0.5f;
        rate.setVisible (! synced);
        division.setVisible (synced);
    }

    Knob rate;
    Selector division;
    juce::RangedAudioParameter& syncParam;
    juce::ParameterAttachment syncAttach;
};

//==============================================================================
class DetailArea::Section final : public juce::Component,
                                  public AccentClient
{
public:
    Section (DetailArea& owner, const SectionDef& def)
        : title (def.title), cols (juce::jmax (1, juce::roundToInt (def.cols))), minRows (def.rows)
    {
        auto& apvts = owner.proc.apvts;
        if (def.toggleId.isNotEmpty())
            if (auto* p = apvts.getParameter (def.toggleId))
            {
                power = std::make_unique<Toggle> (*p, juce::String(), Toggle::Style::header);
                power->onValueChange = [this] { updateDim(); };
                addAndMakeVisible (*power);
            }

        for (auto& cell : def.cells)
        {
            std::unique_ptr<juce::Component> c;
            VizCell::Kind kind;
            if (VizCell::parse (cell.id, kind))
            {
                auto v = std::make_unique<VizCell> (owner.proc, kind, cell.label);
                owner.vizCells.push_back (v.get());
                c = std::move (v);
            }
            else if (cell.id.containsChar ('|'))
            {
                const auto ids = juce::StringArray::fromTokens (cell.id, "|", "");
                c = std::make_unique<DualRate> (apvts, ids[0], ids[1], ids[2], cell.label);
            }
            else if (cell.id.isNotEmpty())
                c = makeControl (apvts, cell.id, cell.label);
            if (c != nullptr) addAndMakeVisible (*c);
            cells.add (c.release());   // nullptr = empty slot
            spans.push_back ({ juce::jlimit (1, cols, cell.span), juce::jmax (1, cell.rows) });
        }
        updateDim();
    }

    void setAccent (juce::Colour c) override { accent = c; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto r = sectionPanel (*this);
        drawPanel (g, r, 8.0f);
        drawPanelHeader (g, r, title, accent, power != nullptr ? 32.0f : 0.0f);
    }

    void resized() override
    {
        const auto r = sectionPanel (*this);
        if (power != nullptr)
            power->setBounds (juce::Rectangle<float> (r.getRight() - 38.0f, r.getY() + 1.5f, 32.0f, kHeaderH).toNearestInt());

        // flow the cells into a grid, honouring column and row spans
        std::vector<juce::Point<int>> slots;
        std::vector<std::vector<bool>> used;
        auto isFree = [&] (int c, int r, juce::Point<int> sp)
        {
            if (c + sp.x > cols) return false;
            for (int y = r; y < r + sp.y; ++y)
                for (int x = c; x < c + sp.x; ++x)
                    if (y < (int) used.size() && used[(size_t) y][(size_t) x]) return false;
            return true;
        };
        int rows = 0;
        for (auto sp : spans)
        {
            juce::Point<int> at { 0, 0 };
            for (int r = 0; ; ++r)
            {
                bool placed = false;
                for (int c = 0; c < cols && ! placed; ++c)
                    if (isFree (c, r, sp)) { at = { c, r }; placed = true; }
                if (placed) break;
            }
            while ((int) used.size() < at.y + sp.y) used.emplace_back ((size_t) cols, false);
            for (int y = at.y; y < at.y + sp.y; ++y)
                for (int x = at.x; x < at.x + sp.x; ++x)
                    used[(size_t) y][(size_t) x] = true;
            slots.push_back (at);
            rows = juce::jmax (rows, at.y + sp.y);
        }
        rows = juce::jmax (minRows, rows);
        const auto grid = r.withTrimmedTop (kHeaderH + 3.0f).reduced (5.0f, 2.0f);
        const float cw = grid.getWidth() / (float) cols, ch = grid.getHeight() / (float) rows;
        for (int i = 0; i < cells.size(); ++i)
            if (auto* c = cells.getUnchecked (i))
                c->setBounds (juce::Rectangle<float> (grid.getX() + cw * (float) slots[(size_t) i].x, grid.getY() + ch * (float) slots[(size_t) i].y,
                                                      cw * (float) spans[(size_t) i].x, ch * (float) spans[(size_t) i].y).toNearestInt());
    }

private:
    void updateDim()
    {
        const float a = (power == nullptr || power->isOn()) ? 1.0f : 0.5f;
        for (auto* c : cells)
            if (c != nullptr) c->setAlpha (a);
    }

    juce::String title;
    int cols, minRows;
    juce::Colour accent { col::copper };
    std::unique_ptr<Toggle> power;
    juce::OwnedArray<juce::Component> cells;
    std::vector<juce::Point<int>> spans;   // columns, rows
};

//==============================================================================
/// The SPLICE page: the 16-cell lane on top, the beat-locked pulse and the playing settings below.
class DetailArea::SplicePanel final : public juce::Component,
                                      public AccentClient
{
public:
    SplicePanel (DetailArea& owner, const std::vector<SectionDef>& lower)
        : lane (owner.proc),
          laneOn (*owner.proc.apvts.getParameter ("splice_on"), {}, Toggle::Style::header)
    {
        auto& apvts = owner.proc.apvts;
        static const char* const ids[3] = { "splice_div", "splice_prob", "splice_mix" };
        static const char* const labels[3] = { "Rate", "Chance", "Mix" };
        for (int i = 0; i < 3; ++i)
            addAndMakeVisible (controls.add (makeControl (apvts, ids[i], labels[i]).release()));
        addAndMakeVisible (lane);
        addAndMakeVisible (laneOn);
        for (auto& def : lower)
        {
            addAndMakeVisible (sections.add (new Section (owner, def)));
            weights.push_back (def.cols);
        }
        laneOn.onValueChange = [this] { updateDim(); };
        updateDim();
    }

    void setAccent (juce::Colour c) override { accent = c; repaint(); }

    void update (const FrameData& f)
    {
        lane.setActiveStep (f.spliceStep, f.spliceType);
    }

    void paint (juce::Graphics& g) override
    {
        drawPanel (g, topPanel, 8.0f);
        drawPanelHeader (g, topPanel, "Splice Lane", accent, topPanel.getRight() - (float) lane.getX());

        g.setColour (col::inkFaint);
        g.setFont (font (8.5f, true, 0.10f));
        drawFitted (g, "EDITS    CLICK A CELL TO CHOOSE: REPEAT / REVERSE / TAPE STOP / GATE    WHEEL: STEP THROUGH",
                    juce::Rectangle<float> ((float) lane.getX(), topPanel.getY() + 2.0f, (float) lane.getWidth() - 40.0f, kHeaderH - 2.0f),
                    juce::Justification::centredLeft, 0.7f);

        g.setColour (col::inkSoft);
        g.setFont (font (10.0f));
        g.drawFittedText ("Each cell re-cuts the finished tape in time with the beat. Chance thins the lane out; "
                          "the Splice macro forces more cells to fire.",
                          noteArea, juce::Justification::centredLeft, 4, 0.85f);
    }

    void resized() override
    {
        auto b = getLocalBounds().toFloat();
        const float topH = std::floor (b.getHeight() * 0.50f);
        topPanel = b.removeFromTop (topH).reduced (kSectionInsetX, kSectionInsetY).withTrimmedBottom (-1.0f);

        // lower sections side by side, widths proportional to their column counts
        float total = 0.0f;
        for (float w : weights) total += w;
        const float unit = (b.getWidth() - kSectionPad * (float) sections.size()) / juce::jmax (1.0f, total);
        float x = b.getX();
        for (int i = 0; i < sections.size(); ++i)
        {
            const float w = kSectionPad + unit * weights[(size_t) i];
            sections.getUnchecked (i)->setBounds (juce::roundToInt (x), juce::roundToInt (b.getY()) - 2,
                                                  juce::roundToInt (x + w) - juce::roundToInt (x), juce::roundToInt (b.getHeight()) + 2);
            x += w;
        }

        auto body = topPanel.withTrimmedTop (kHeaderH + 3.0f).reduced (6.0f, 3.0f);
        const float cellW = 66.0f;
        auto left = body.removeFromLeft (cellW * 3.0f + 150.0f);
        for (auto* c : controls)
            c->setBounds (left.removeFromLeft (cellW).toNearestInt());
        noteArea = left.reduced (10.0f, 6.0f).toNearestInt();
        body.removeFromLeft (8.0f);
        lane.setBounds (body.reduced (0.0f, 3.0f).withTrimmedRight (4.0f).toNearestInt());
        laneOn.setBounds (juce::Rectangle<float> (topPanel.getRight() - 38.0f, topPanel.getY() + 1.5f, 32.0f, kHeaderH).toNearestInt());
    }

    SpliceLane lane;

private:
    void updateDim()
    {
        const float a = laneOn.isOn() ? 1.0f : 0.6f;
        for (auto* c : controls) c->setAlpha (a);
    }

    juce::Colour accent { col::copper };
    Toggle laneOn;
    juce::OwnedArray<ParamControl> controls;
    juce::OwnedArray<Section> sections;
    std::vector<float> weights;
    juce::Rectangle<float> topPanel;
    juce::Rectangle<int> noteArea;
};

//==============================================================================
/// One tab's content: sections side by side, widths proportional to their column counts.
class DetailArea::Page final : public juce::Component
{
public:
    void add (juce::Component* c, float cols)
    {
        addAndMakeVisible (items.add (c));
        weights.push_back (cols);
    }

    void resized() override
    {
        if (items.isEmpty()) return;
        if (items.size() == 1) { items.getFirst()->setBounds (getLocalBounds()); return; }
        float total = 0.0f;
        for (float w : weights) total += w;
        const float unit = ((float) getWidth() - kSectionPad * (float) items.size()) / juce::jmax (1.0f, total);
        float x = 0.0f;
        for (int i = 0; i < items.size(); ++i)
        {
            const float w = kSectionPad + unit * weights[(size_t) i];
            items.getUnchecked (i)->setBounds (juce::roundToInt (x), 0, juce::roundToInt (x + w) - juce::roundToInt (x), getHeight());
            x += w;
        }
    }

private:
    juce::OwnedArray<juce::Component> items;
    std::vector<float> weights;
};

//==============================================================================
class DetailArea::TabButton final : public juce::Component,
                                    public AccentClient
{
public:
    TabButton (juce::String t, std::function<void()> click) : text (std::move (t)), onClick (std::move (click))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void setSelected (bool b) { if (selected != b) { selected = b; repaint(); } }
    void setAccent (juce::Colour c) override { accent = c; repaint(); }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (selected ? col::ink : (hover ? col::inkSoft : col::inkFaint));
        g.setFont (font (12.0f, true, 0.14f));
        g.drawText (text.toUpperCase(), r.withTrimmedBottom (3.0f), juce::Justification::centred, false);
        if (selected)
        {
            g.setColour (accent);
            g.fillRoundedRectangle (r.getX() + 8.0f, r.getBottom() - 3.0f, r.getWidth() - 16.0f, 3.0f, 1.5f);
        }
    }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }

private:
    juce::String text;
    std::function<void()> onClick;
    juce::Colour accent { col::copper };
    bool selected = false, hover = false;
};

//==============================================================================
std::vector<DetailArea::SectionDef> DetailArea::definitions (int tabIndex)
{
    std::vector<SectionDef> d;
    if (tabIndex == signal)
    {
        d.push_back ({ "Osc A", {}, 2, { { "@waveA", "Wave", 2, 2 }, { "osca_shape", "Shape" }, { "osca_octave", "Octave" } } });
        d.push_back ({ "Osc B", {}, 2, { { "@waveB", "Wave", 2 }, { "oscb_shape", "Shape" }, { "oscb_level", "Level" }, { "oscb_semi", "Pitch" }, { "oscb_fine", "Fine" } } });
        d.push_back ({ "Mix", {}, 1, { { "sub_level", "Sub" }, { "noise_level", "Noise" }, { "metal", "Metal" } } });
        d.push_back ({ "Filter", {}, 2, { { "@filter", "Response", 2 }, { "flt_cutoff", "Cutoff" }, { "flt_reso", "Reso" }, { "flt_env", "Env" }, { "flt_key", "Key Track" } } });
        d.push_back ({ "Print Envelope", {}, 3, { { "@envPrint", "Level written to tape", 3, 2 }, { "print_a", "Attack" }, { "print_d", "Decay" }, { "print_s", "Sustain" } } });
        d.push_back ({ "Filter Envelope", {}, 3, { { "@envFilter", "Cutoff during the print", 3, 2 }, { "flt_a", "Attack" }, { "flt_d", "Decay" }, { "flt_s", "Sustain" } } });
    }
    else if (tabIndex == tape)
    {
        d.push_back ({ "Loop + Voice", {}, 2, { { "loop_sync", "Sync" }, { "loop_ms|loop_div|loop_sync", "Length" }, { "rec_level", "Record" }, { "tape_tone", "Head Tone" },
                                                { "attack", "Attack" }, { "release", "Release" } } });
        d.push_back ({ "Wear", {}, 2, { { "@wear", "Pass after pass", 2 }, { "wear", "Wear" }, { "fade", "Fade" }, { "dropouts", "Dropouts" }, { "hiss", "Hiss" } } });
        d.push_back ({ "Transport", {}, 2, { { "@wow", "Speed error", 2 }, { "wow", "Wow" }, { "wow_rate", "Wow Rate" }, { "flutter", "Flutter" }, { "drift", "Drift Apart" } } });
        d.push_back ({ "Heads", {}, 5, { { "@heads", "The loop from above", 3, 3 }, { "heads", "Heads" }, { "head_offset", "Spacing" }, { "head_detune", "Detune" }, { "spread", "Spread" },
                                         { "split_amount", "Split" }, { "split_time", "Split Time" } } });
    }
    else if (tabIndex == motion)
    {
        d.push_back ({ "Wobble", {}, 2, { { "@wobble", "Spring", 2 }, { "wob_pitch", "Pitch" }, { "wob_rate", "Rate" }, { "wob_damp", "Damping", 2 } } });
        d.push_back ({ "Tilt + Drift", {}, 3, { { "@tilt", "Now", 1, 2 }, { "tilt_inertia", "Inertia" }, { "tilt_slosh", "Slosh" }, { "drift_depth", "Drift" }, { "drift_rate", "Drift Rate" },
                                                { "tilt_pan", "Tilt > Pan" }, { "tilt_tone", "Tilt > Tone" }, { "tilt_speed", "Tilt > Speed" } } });
        d.push_back ({ "LFO", {}, 3, { { "@lfo", "Shape", 3 }, { "lfo_shape", "Shape" }, { "lfo_rate|lfo_div|lfo_sync", "Rate" }, { "lfo_sync", "Sync" },
                                       { "lfo_cutoff", "> Cutoff" }, { "lfo_speed", "> Speed" }, { "lfo_level", "> Level" } } });
        d.push_back ({ "Varispeed", {}, 1.4f, { { "@glide", "Glide" }, { "glide", "Time" }, { "voice_mode", "Voices" } } });
    }
    else if (tabIndex == splice)
    {
        d.push_back ({ "Pulse", "pulse_on", 5, { { "@pulse", "Curve", 2 }, { "pulse_depth", "Depth" }, { "pulse_rate", "Rate" }, { "pulse_shape", "Shape" } }, 1 });
        d.push_back ({ "Play", {}, 6, { { "key", "Key" }, { "scale", "Scale", 2 }, { "bend_range", "Bend" }, { "master_tune", "Tune" }, { "vel_sens", "Velocity" } }, 1 });
    }
    else if (tabIndex == space)
    {
        d.push_back ({ "Echo  /  Sound on Sound", "echo_on", 3, { { "@echo", "Repeats", 3 }, { "echo_mix", "Mix" }, { "echo_time", "Time" }, { "echo_feedback", "Overdub" },
                                                                 { "echo_tone", "Tone" }, { "echo_width", "Ping-Pong", 2 } } });
        d.push_back ({ "Reverb", "rev_on", 3, { { "@reverb", "Decay", 2 }, { "rev_mode", "Mode" }, { "rev_mix", "Mix" }, { "rev_decay", "Decay" }, { "rev_size", "Size" },
                                                { "rev_bright", "Bright" }, { "rev_shimmer", "Shimmer", 2 } } });
        d.push_back ({ "Output", {}, 2, { { "@eq", "Tilt EQ", 2 }, { "eq_tilt", "Tilt EQ" }, { "width", "Width" }, { "out_gain", "Output" }, { "lim_on", "Limiter" } } });
    }
    return d;
}

DetailArea::DetailArea (SpoolProcessor& p) : proc (p)
{
    for (int i = 0; i < numTabs; ++i)
        addAndMakeVisible (tabButtons.add (new TabButton (kTabNames[i], [this, i] { setTab (i); })));
    buildPages();
    setTab (signal);
}

DetailArea::~DetailArea() = default;

void DetailArea::buildPages()
{
    for (int t = 0; t < numTabs; ++t)
    {
        auto* page = pages.add (new Page());
        if (t == splice)
        {
            splicePanel = new SplicePanel (*this, definitions (t));
            page->add (splicePanel, 1.0f);
        }
        else
        {
            for (auto& def : definitions (t))
                page->add (new Section (*this, def), def.cols);
        }
        addChildComponent (page);
    }
}

void DetailArea::setTab (int t)
{
    tab = juce::jlimit (0, numTabs - 1, t);
    if (auto* h = PopupHost::find (*this)) h->dismissPopups();
    for (int i = 0; i < numTabs; ++i)
    {
        tabButtons.getUnchecked (i)->setSelected (i == tab);
        pages.getUnchecked (i)->setVisible (i == tab);
    }
}

void DetailArea::setAccent (juce::Colour c)
{
    accent = c;
    repaint();
}

void DetailArea::setHint (const juce::String& name, const juce::String& value)
{
    if (name == hintName && value == hintValue) return;
    hintName = name;
    hintValue = value;
    repaint (hintArea);
}

void DetailArea::update (const FrameData& f, float)
{
    if (tab == splice && splicePanel != nullptr) splicePanel->update (f);
    for (auto* v : vizCells) v->update (f);
}

void DetailArea::openSpliceList (int step)
{
    if (splicePanel != nullptr) splicePanel->lane.openList (step);
}

juce::StringArray DetailArea::getLaneParameterIds() const
{
    juce::StringArray ids;
    if (splicePanel != nullptr) ids.addArray (splicePanel->lane.getParameterIds());
    return ids;
}

void DetailArea::resized()
{
    auto r = getLocalBounds();
    auto strip = r.removeFromTop (kTabStripH);
    strip.removeFromLeft (10);
    for (auto* b : tabButtons)
        b->setBounds (strip.removeFromLeft (84).withTrimmedBottom (2));
    strip.removeFromLeft (16);
    hintArea = strip.withTrimmedRight (10).withTrimmedBottom (3);
    content = r;
    for (auto* p : pages) p->setBounds (content);
}

void DetailArea::paint (juce::Graphics& g)
{
    g.setColour (col::line);
    g.fillRect (8.0f, (float) kTabStripH - 2.5f, (float) getWidth() - 16.0f, 1.0f);

    const auto area = hintArea.toFloat();
    if (hintName.isEmpty())
    {
        g.setColour (col::inkFaint);
        g.setFont (font (10.5f));
        drawFitted (g, kDefaultHint, area, juce::Justification::centredRight, 0.8f);
        return;
    }
    auto valueFont = font (11.5f, true);
    const float vw = hintValue.isEmpty() ? 0.0f : juce::jmin (area.getWidth() * 0.7f, textWidth (valueFont, hintValue) + 10.0f);
    g.setColour (col::ink);
    g.setFont (valueFont);
    drawFitted (g, hintValue, area.withLeft (area.getRight() - vw), juce::Justification::centredRight, 0.8f);
    g.setColour (col::inkSoft);
    g.setFont (font (11.0f, false, 0.04f));
    drawFitted (g, hintName.toUpperCase(), area.withTrimmedRight (vw + 4.0f), juce::Justification::centredRight, 0.8f);
}

} // namespace sp::ui
