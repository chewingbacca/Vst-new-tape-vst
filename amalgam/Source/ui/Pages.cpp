#include "Pages.h"
#include "../Params.h"
#include "dsp/Clock.h"
#include "dsp/FxDynamics.h"

namespace am::ui
{
namespace
{
constexpr int kTabStripH = 30;
constexpr float kSectionInsetX = 4.0f, kSectionInsetY = 4.0f;
constexpr float kHeaderH = 24.0f;
constexpr float kSectionPad = 2.0f * kSectionInsetX + 10.0f;   // horizontal space a section spends on chrome
const char* const kTabNames[DetailArea::numTabs] = { "Sound", "Liquid", "Pattern", "Space" };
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
    int span = 1;
};

struct DetailArea::SectionDef
{
    juce::String title, toggleId;
    float cols = 1;
    std::vector<CellDef> cells;
};

//==============================================================================
/// Small drawings that sit in a control cell: they show what the neighbouring knobs do.
class DetailArea::VizCell final : public juce::Component,
                                  public AccentClient
{
public:
    enum class Kind { waveA, waveB, filter, env1, env2, env3, glide, bounce, wobble, tilt, pulse };

    VizCell (AmalgamProcessor& p, Kind k, juce::String labelText)
        : proc (p), kind (k), label (std::move (labelText))
    {
        setInterceptsMouseClicks (false, false);
        for (auto& id : idsFor (k))
            if (auto* prm = p.apvts.getParameter (id))
                watchers.push_back (std::make_unique<juce::ParameterAttachment> (*prm, [this] (float) { repaint(); }, nullptr));
    }

    static bool parse (const juce::String& id, Kind& k)
    {
        static const char* const names[] = { "@waveA", "@waveB", "@filter", "@env1", "@env2", "@env3", "@glide", "@bounce", "@wobble", "@tilt", "@pulse" };
        for (int i = 0; i < (int) std::size (names); ++i)
            if (id == names[i]) { k = (Kind) i; return true; }
        return false;
    }

    void setAccent (juce::Colour c) override { accent = c; repaint(); }

    void update (const FrameData& f)
    {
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
    }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        const auto cg = cellGeom (b);
        drawCellLabel (g, label, cg.label, false);
        auto box = juce::Rectangle<float> (b.getX() + 5.0f, cg.body.getY(), b.getWidth() - 10.0f, cg.value.getBottom() - cg.body.getY() - 1.0f);
        if (kind == Kind::tilt) box = box.withSizeKeepingCentre (juce::jmin (box.getWidth(), box.getHeight() * 1.25f), box.getHeight());
        g.setColour (col::well);
        g.fillRoundedRectangle (box, 6.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (box.reduced (0.5f), 6.0f, 1.0f);
        const auto plot = box.reduced (6.0f, 6.0f);

        switch (kind)
        {
            case Kind::waveA:  paintWave (g, plot, raw ("osca_shape")); break;
            case Kind::waveB:  paintWave (g, plot, raw ("oscb_shape")); break;
            case Kind::filter: paintFilter (g, plot); break;
            case Kind::env1:   paintEnv (g, plot, 1); break;
            case Kind::env2:   paintEnv (g, plot, 2); break;
            case Kind::env3:   paintEnv (g, plot, 3); break;
            case Kind::glide:  paintGlide (g, plot); break;
            case Kind::bounce: paintBounce (g, plot); break;
            case Kind::wobble: paintWobble (g, plot); break;
            case Kind::tilt:   paintTilt (g, plot); break;
            case Kind::pulse:  paintPulse (g, plot); break;
        }
    }

private:
    static juce::StringArray idsFor (Kind k)
    {
        switch (k)
        {
            case Kind::waveA:  return { "osca_shape" };
            case Kind::waveB:  return { "oscb_shape" };
            case Kind::filter: return { "flt_cutoff", "flt_reso", "flt_morph" };
            case Kind::env1:   return { "env1_a", "env1_d", "env1_s", "env1_r" };
            case Kind::env2:   return { "env2_a", "env2_d", "env2_s", "env2_r" };
            case Kind::env3:   return { "env3_a", "env3_d", "env3_s", "env3_r" };
            case Kind::glide:  return { "glide", "glide_curve" };
            case Kind::bounce: return { "bounce_on", "bounce_count", "bounce_accel", "bounce_decay", "macro_droplets" };
            case Kind::wobble: return { "wob_rate", "wob_damp", "wob_pitch", "wob_filter", "wob_amp" };
            case Kind::tilt:   return {};
            case Kind::pulse:  return { "pulse_on", "pulse_depth", "pulse_shape", "pulse_rate", "macro_pulse" };
        }
        return {};
    }

    float raw (const char* id) const
    {
        if (auto* v = proc.apvts.getRawParameterValue (id)) return v->load (std::memory_order_relaxed);
        return 0.0f;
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
        const float fc = juce::jlimit (20.0f, 20000.0f, raw ("flt_cutoff")), reso = raw ("flt_reso"), morph = raw ("flt_morph");
        const float q = 0.55f + reso * reso * 9.0f;
        juce::Path p;
        const int n = 72;
        for (int i = 0; i <= n; ++i)
        {
            const float x = (float) i / (float) n;
            const float f = 20.0f * std::pow (1000.0f, x);
            const float w = f / fc;
            const float den = std::sqrt ((1.0f - w * w) * (1.0f - w * w) + (w / q) * (w / q)) + 1.0e-6f;
            const float lp = 1.0f / den, bp = (w / q) / den, hp = w * w / den;
            const float mag = morph < 0.5f ? lp + (bp - lp) * morph * 2.0f : bp + (hp - bp) * (morph - 0.5f) * 2.0f;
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

    void paintEnv (juce::Graphics& g, juce::Rectangle<float> plot, int index) const
    {
        const auto id = [index] (const char* s) { return "env" + juce::String (index) + "_" + s; };
        auto get = [this] (const juce::String& pid) { auto* v = proc.apvts.getRawParameterValue (pid); return v != nullptr ? v->load() : 0.0f; };
        const float a = get (id ("a")), d = get (id ("d")), s = juce::jlimit (0.0f, 1.0f, get (id ("s"))), r = get (id ("r"));
        auto seg = [] (float t, float tMax) { return std::pow (juce::jlimit (0.0f, 1.0f, t / tMax), 0.33f); };
        // every stage keeps a visible minimum; the whole shape always spans the plot
        float wa = 0.05f + seg (a, 8.0f), wd = 0.08f + seg (d, 10.0f), ws = 0.42f, wr = 0.08f + seg (r, 10.0f);
        const float k = plot.getWidth() / (wa + wd + ws + wr);
        wa *= k; wd *= k; ws *= k; wr *= k;
        const float x0 = plot.getX(), yb = plot.getBottom(), yt = plot.getY() + 1.0f;
        const float ys = yb - (yb - yt) * s;
        juce::Path p;
        p.startNewSubPath (x0, yb);
        p.lineTo (x0 + wa, yt);
        p.quadraticTo (x0 + wa + wd * 0.25f, ys, x0 + wa + wd, ys);
        p.lineTo (x0 + wa + wd + ws, ys);
        p.quadraticTo (x0 + wa + wd + ws + wr * 0.25f, yb, x0 + wa + wd + ws + wr, yb);
        strokeCurve (g, p, plot, true, accent);
        g.setColour (accent);
        for (auto pt : { juce::Point<float> (x0 + wa, yt), juce::Point<float> (x0 + wa + wd, ys), juce::Point<float> (x0 + wa + wd + ws, ys) })
            g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre (pt));
    }

    void paintGlide (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const float glide = raw ("glide"), curve = raw ("glide_curve");
        const float len = 0.15f + 0.7f * std::pow (juce::jlimit (0.0f, 1.0f, glide / 2.0f), 0.4f);
        const float gamma = std::exp2 (-curve * 2.2f);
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
                p.lineTo (x0 + w * t, yLo + (yHi - yLo) * std::pow (t, gamma));
            }
        p.lineTo (plot.getRight(), yHi);
        strokeCurve (g, p, plot, false, glide < 0.002f ? col::lineStrong : accent);
    }

    void paintBounce (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const bool on = raw ("bounce_on") > 0.5f || raw ("macro_droplets") - 0.5f > 0.3f;
        const int count = juce::jlimit (1, 16, juce::roundToInt (raw ("bounce_count")));
        const float accel = raw ("bounce_accel"), decay = raw ("bounce_decay");
        const float ratio = std::exp2 (-accel * 0.45f);
        float total = 0.0f, sp = 1.0f;
        for (int i = 0; i < count; ++i) { total += sp; sp *= ratio; }
        const auto c = on ? accent : col::lineStrong;
        g.setColour (col::line);
        g.fillRect (plot.getX(), plot.getBottom() - 1.0f, plot.getWidth(), 1.0f);
        float x = plot.getX() + 3.0f, level = 1.0f;
        sp = 1.0f;
        const float usable = plot.getWidth() - 6.0f;
        juce::Path arcs;
        for (int i = 0; i <= count; ++i)
        {
            const float h = (plot.getHeight() - 5.0f) * level;
            g.setColour (c.withAlpha (i == 0 ? 1.0f : 0.85f));
            g.fillRoundedRectangle (x - 1.5f, plot.getBottom() - 1.0f - h, 3.0f, h, 1.5f);
            if (i == count) break;
            const float nx = x + usable * sp / total;
            arcs.startNewSubPath (x, plot.getBottom() - 1.0f - h);
            arcs.quadraticTo ((x + nx) * 0.5f, plot.getBottom() - 1.0f - h * 1.15f, nx, plot.getBottom() - 1.0f - h * decay);
            x = nx; sp *= ratio; level *= decay;
        }
        g.setColour (c.withAlpha (0.35f));
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (plot.expanded (2.0f).toNearestInt());
        g.strokePath (arcs, juce::PathStrokeType (1.0f));
    }

    void paintWobble (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        const float rate = raw ("wob_rate"), damp = raw ("wob_damp");
        const bool used = raw ("wob_pitch") + raw ("wob_filter") + raw ("wob_amp") > 0.001f;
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
        const juce::Point<float> pt (plot.getCentreX() + juce::jlimit (-1.0f, 1.0f, tiltX) * plot.getWidth() * 0.5f,
                                     plot.getCentreY() - juce::jlimit (-1.0f, 1.0f, tiltY) * plot.getHeight() * 0.5f);
        g.setColour (accent.withAlpha (0.25f));
        g.drawLine ({ plot.getCentre(), pt }, 1.2f);
        g.setColour (juce::Colours::white);
        g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre (pt));
        g.setColour (accent);
        g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (pt));
    }

    void paintPulse (juce::Graphics& g, juce::Rectangle<float> plot) const
    {
        // the effective duck, with the Pulse macro applied the way the engine does
        const float P = raw ("macro_pulse") - 0.5f;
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
        const float y = plot.getY() + plot.getHeight() * (1.0f - juce::jlimit (0.0f, 1.0f, pulseGain));
        g.setColour (juce::Colours::white);
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ x, y }));
        g.setColour (col::ink);
        g.fillEllipse (juce::Rectangle<float> (4.6f, 4.6f).withCentre ({ x, y }));
    }

    AmalgamProcessor& proc;
    Kind kind;
    juce::String label;
    juce::Colour accent { col::cobalt };
    std::vector<std::unique_ptr<juce::ParameterAttachment>> watchers;
    float tiltX = 0, tiltY = 0, beatPhase = 0, pulseGain = 1.0f;
};

//==============================================================================
/// An LFO's speed: a free rate knob, or a division selector while Sync is on.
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
        : title (def.title), cols (juce::jmax (1, juce::roundToInt (def.cols)))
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
            spans.push_back (juce::jlimit (1, cols, cell.span));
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

        // flow the cells into rows, honouring column spans
        std::vector<juce::Point<int>> slots;
        int col = 0, row = 0;
        for (int span : spans)
        {
            if (col + span > cols) { col = 0; ++row; }
            slots.push_back ({ col, row });
            col += span;
        }
        const int rows = juce::jmax (3, row + 1);
        const auto grid = r.withTrimmedTop (kHeaderH + 3.0f).reduced (5.0f, 2.0f);
        const float cw = grid.getWidth() / (float) cols, ch = grid.getHeight() / (float) rows;
        for (int i = 0; i < cells.size(); ++i)
            if (auto* c = cells.getUnchecked (i))
                c->setBounds (juce::Rectangle<float> (grid.getX() + cw * (float) slots[(size_t) i].x, grid.getY() + ch * (float) slots[(size_t) i].y,
                                                      cw * (float) spans[(size_t) i], ch).toNearestInt());
    }

private:
    void updateDim()
    {
        const float a = (power == nullptr || power->isOn()) ? 1.0f : 0.5f;
        for (auto* c : cells)
            if (c != nullptr) c->setAlpha (a);
    }

    juce::String title;
    int cols;
    juce::Colour accent { col::cobalt };
    std::unique_ptr<Toggle> power;
    juce::OwnedArray<juce::Component> cells;
    std::vector<int> spans;
};

//==============================================================================
/// Eight rows of source -> target with a bipolar amount.
class DetailArea::ModMatrix final : public juce::Component,
                                    public AccentClient
{
public:
    explicit ModMatrix (AmalgamProcessor& p)
    {
        for (int i = 0; i < kModSlots; ++i)
        {
            const juce::String id = "mod" + juce::String (i + 1) + "_";
            auto* row = rows.add (new Row { Selector (*p.apvts.getParameter (id + "src"), {}, Selector::Style::compact),
                                            Selector (*p.apvts.getParameter (id + "dst"), {}, Selector::Style::compact),
                                            AmountBar (*p.apvts.getParameter (id + "amt")) });
            addAndMakeVisible (row->source);
            addAndMakeVisible (row->target);
            addAndMakeVisible (row->amount);
            row->source.onValueChange = row->target.onValueChange = [this] { updateDim(); };
        }
        updateDim();
    }

    void setAccent (juce::Colour c) override { accent = c; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto r = sectionPanel (*this);
        drawPanel (g, r, 8.0f);
        drawPanelHeader (g, r, "Mod Matrix", accent, r.getRight() - (float) (rows.getFirst() != nullptr ? rows.getFirst()->target.getX() : 0));
        g.setColour (col::inkFaint);
        g.setFont (font (8.5f, true, 0.10f));
        if (auto* first = rows.getFirst())
        {
            const float y = r.getY() + 3.0f;
            g.drawText ("TARGET", juce::Rectangle<float> ((float) first->target.getX() + 2.0f, y, 60.0f, kHeaderH - 3.0f), juce::Justification::centredLeft, false);
            g.drawText ("AMOUNT", first->amount.getBounds().toFloat().withY (y).withHeight (kHeaderH - 3.0f), juce::Justification::centred, false);
        }
        for (int i = 0; i < rows.size(); ++i)
        {
            const auto* row = rows.getUnchecked (i);
            const auto sb = row->source.getBounds().toFloat();
            g.setColour (col::inkFaint);
            g.setFont (font (9.5f, true));
            g.drawText (juce::String (i + 1), juce::Rectangle<float> (r.getX() + 6.0f, sb.getY(), 14.0f, sb.getHeight()), juce::Justification::centred, false);
            drawChevron (g, { (sb.getRight() + (float) row->target.getX()) * 0.5f, sb.getCentreY() }, 2.6f, 1, col::lineStrong);
        }
    }

    void resized() override
    {
        const auto r = sectionPanel (*this);
        const auto grid = r.withTrimmedTop (kHeaderH + 5.0f).reduced (6.0f, 0.0f).withTrimmedBottom (5.0f);
        const float rowH = grid.getHeight() / (float) kModSlots;
        const float idx = 15.0f, arrow = 13.0f, amountW = juce::jmax (46.0f, grid.getWidth() * 0.23f);
        const float selW = (grid.getWidth() - idx - arrow - amountW - 5.0f) * 0.5f;
        for (int i = 0; i < rows.size(); ++i)
        {
            auto* row = rows.getUnchecked (i);
            const auto line = juce::Rectangle<float> (grid.getX(), grid.getY() + rowH * (float) i, grid.getWidth(), rowH).withSizeKeepingCentre (grid.getWidth(), juce::jmin (24.0f, rowH - 4.0f));
            float x = line.getX() + idx;
            row->source.setBounds (juce::Rectangle<float> (x, line.getY(), selW, line.getHeight()).toNearestInt());
            x += selW + arrow;
            row->target.setBounds (juce::Rectangle<float> (x, line.getY(), selW, line.getHeight()).toNearestInt());
            x += selW + 5.0f;
            row->amount.setBounds (juce::Rectangle<float> (x, line.getY(), line.getRight() - x, line.getHeight()).toNearestInt());
        }
    }

private:
    struct Row
    {
        Selector source, target;
        AmountBar amount;
    };

    void updateDim()
    {
        for (auto* row : rows)
        {
            const bool used = row->source.getParameter().getValue() > 0.0f && row->target.getParameter().getValue() > 0.0f;
            row->amount.setAlpha (used ? 1.0f : 0.5f);
        }
    }

    juce::Colour accent { col::cobalt };
    juce::OwnedArray<Row> rows;
};

//==============================================================================
/// The PATTERN page: two stacked panels whose 16-step lanes line up.
class DetailArea::PatternPanel final : public juce::Component,
                                       public AccentClient
{
public:
    explicit PatternPanel (AmalgamProcessor& p)
        : steps (p), glitch (p),
          glitchOn (*p.apvts.getParameter ("glitch_on"), {}, Toggle::Style::header)
    {
        static const char* const patIds[7] = { "pat_mode", "pat_div", "pat_octaves", "pat_length", "pat_swing", "pat_gate", "pat_prob" };
        static const char* const patLabels[7] = { "Mode", "Rate", "Octaves", "Length", "Swing", "Gate", "Chance" };
        for (int i = 0; i < 7; ++i)
            addAndMakeVisible (patternControls.add (makeControl (p.apvts, patIds[i], patLabels[i]).release()));
        static const char* const glIds[3] = { "glitch_div", "glitch_prob", "glitch_mix" };
        static const char* const glLabels[3] = { "Rate", "Chance", "Mix" };
        for (int i = 0; i < 3; ++i)
            addAndMakeVisible (glitchControls.add (makeControl (p.apvts, glIds[i], glLabels[i]).release()));
        addAndMakeVisible (steps);
        addAndMakeVisible (glitch);
        addAndMakeVisible (glitchOn);
        glitchOn.onValueChange = [this] { updateDim(); };
        updateDim();
    }

    void setAccent (juce::Colour c) override { accent = c; repaint(); }

    void update (const FrameData& f)
    {
        steps.setPlayingStep (f.patternStep);
        glitch.setActiveStep (f.glitchStep, f.glitchType);
    }

    void paint (juce::Graphics& g) override
    {
        drawPanel (g, topPanel, 8.0f);
        drawPanelHeader (g, topPanel, "Pattern Player", accent);
        drawPanel (g, bottomPanel, 8.0f);
        drawPanelHeader (g, bottomPanel, "Glitch Lane", accent, 32.0f);

        auto caption = [&g] (juce::Rectangle<float> panel, juce::Rectangle<int> lane, const juce::String& text)
        {
            g.setColour (col::inkFaint);
            g.setFont (font (8.5f, true, 0.10f));
            g.drawText (text, juce::Rectangle<float> ((float) lane.getX(), panel.getY() + 2.0f, (float) lane.getWidth(), kHeaderH - 2.0f),
                        juce::Justification::centredLeft, false);
        };
        caption (topPanel, steps.getBounds(), "STEPS    CLICK: REST / NOTE / ACCENT / TIE    DRAG: PITCH IN SCALE STEPS");
        caption (bottomPanel, glitch.getBounds(), "EDITS    CLICK A STEP TO CHOOSE: REPEAT / REVERSE / TAPE DROP / GATE");

        g.setColour (col::inkSoft);
        g.setFont (font (10.5f));
        g.drawFittedText ("Each step re-cuts the synth's own output in time with the beat. "
                          "Chance thins the lane out; the Glitch macro forces more steps to fire.",
                          noteArea, juce::Justification::centredLeft, 4, 0.85f);
    }

    void resized() override
    {
        auto b = getLocalBounds().toFloat().reduced (kSectionInsetX, kSectionInsetY).withTrimmedBottom (1.0f);
        topPanel = b.removeFromTop ((b.getHeight() - 7.0f) * 0.5f);
        b.removeFromTop (7.0f);
        bottomPanel = b;

        const float cellW = juce::jmin (70.0f, (topPanel.getWidth() * 0.47f) / 7.0f);
        const float controlsW = cellW * 7.0f;
        auto layoutRow = [&] (juce::Rectangle<float> panel, juce::OwnedArray<ParamControl>& controls, juce::Component& lane)
        {
            auto body = panel.withTrimmedTop (kHeaderH + 3.0f).reduced (6.0f, 3.0f);
            auto left = body.removeFromLeft (controlsW);
            for (int i = 0; i < controls.size(); ++i)
                controls.getUnchecked (i)->setBounds (left.removeFromLeft (cellW).toNearestInt());
            body.removeFromLeft (12.0f);
            lane.setBounds (body.reduced (0.0f, 3.0f).withTrimmedRight (4.0f).toNearestInt());
            return left;
        };
        layoutRow (topPanel, patternControls, steps);
        noteArea = layoutRow (bottomPanel, glitchControls, glitch).reduced (10.0f, 8.0f).toNearestInt();
        glitchOn.setBounds (juce::Rectangle<float> (bottomPanel.getRight() - 38.0f, bottomPanel.getY() + 1.5f, 32.0f, kHeaderH).toNearestInt());
    }

    StepEditor steps;
    GlitchLane glitch;

private:
    void updateDim()
    {
        const float a = glitchOn.isOn() ? 1.0f : 0.6f;
        for (auto* c : glitchControls) c->setAlpha (a);
    }

    juce::Colour accent { col::cobalt };
    Toggle glitchOn;
    juce::OwnedArray<ParamControl> patternControls, glitchControls;
    juce::Rectangle<float> topPanel, bottomPanel;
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
    juce::Colour accent { col::cobalt };
    bool selected = false, hover = false;
};

//==============================================================================
std::vector<DetailArea::SectionDef> DetailArea::definitions (int tabIndex)
{
    std::vector<SectionDef> d;
    if (tabIndex == sound)
    {
        d.push_back ({ "Osc A", {}, 2, { { "@waveA", "Wave", 2 }, { "osca_shape", "Shape" }, { "osca_octave", "Octave" }, { "osca_level", "Level", 2 } } });
        d.push_back ({ "Osc B", {}, 2, { { "@waveB", "Wave", 2 }, { "oscb_shape", "Shape" }, { "oscb_level", "Level" }, { "oscb_semi", "Pitch" }, { "oscb_fine", "Fine" } } });
        d.push_back ({ "Mix + Shaper", {}, 2, { { "sub_level", "Sub" }, { "sub_octave", "Sub Oct" }, { "noise_level", "Noise", 2 }, { "metal", "Metal" }, { "sheen", "Sheen" } } });
        d.push_back ({ "Liquid Filter", {}, 3, { { "@filter", "Response", 3 }, { "flt_cutoff", "Cutoff" }, { "flt_reso", "Reso" }, { "flt_morph", "LP-BP-HP" },
                                                 { "flt_env", "Env" }, { "flt_key", "Key Track" }, { "flt_tube", "Tube" } } });
        SectionDef env { "Envelopes", {}, 6, {} };
        static const char* const envNames[3] = { "Amp Env", "Filter Env", "Mod Env" };
        for (int e = 0; e < 3; ++e)
        {
            const juce::String id = "env" + juce::String (e + 1) + "_";
            env.cells.push_back ({ "@env" + juce::String (e + 1), envNames[e], 2 });
            env.cells.push_back ({ id + "a", "Attack" });
            env.cells.push_back ({ id + "d", "Decay" });
            env.cells.push_back ({ id + "s", "Sustain" });
            env.cells.push_back ({ id + "r", "Release" });
        }
        d.push_back (std::move (env));
    }
    else if (tabIndex == liquid)
    {
        d.push_back ({ "Droplets + Split", {}, 2, { { "droplets", "Droplets" }, { "detune", "Detune" }, { "spread", "Spread" }, { "split_amount", "Split" },
                                                    { "split_cycle", "Cycle" }, { "split_time", "Merge" } } });
        d.push_back ({ "Roll", {}, 1, { { "@glide", "Glide" }, { "glide", "Time" }, { "glide_curve", "Curve" } } });
        d.push_back ({ "Bounce", "bounce_on", 2, { { "@bounce", "Hops", 2 }, { "bounce_count", "Count" }, { "bounce_div", "Length" }, { "bounce_accel", "Accel" }, { "bounce_decay", "Decay" } } });
        d.push_back ({ "Wobble", {}, 2, { { "@wobble", "Spring" }, { "wob_rate", "Rate" }, { "wob_damp", "Damping" }, { "wob_pitch", "Pitch" }, { "wob_filter", "Filter" }, { "wob_amp", "Amp" } } });
        d.push_back ({ "Tilt + Drift", {}, 3, { { "@tilt", "Now" }, { "tilt_inertia", "Inertia" }, { "tilt_slosh", "Slosh" },
                                                { "drift_rate", "Drift Rate" }, { "drift_depth", "Drift" }, { "tilt_shape", "X > Shape" },
                                                { "tilt_pan", "X > Pan" }, { "tilt_cutoff", "Y > Cutoff" }, { "tilt_sheen", "Y > Sheen" } } });
        d.push_back ({ "LFO 1 / 2", {}, 2, { { "lfo1_rate|lfo1_div|lfo1_sync", "1 Rate" }, { "lfo2_rate|lfo2_div|lfo2_sync", "2 Rate" },
                                             { "lfo1_sync", "1 Sync" }, { "lfo2_sync", "2 Sync" }, { "lfo1_shape", "1 Shape" }, { "lfo2_shape", "2 Shape" } } });
    }
    else if (tabIndex == space)
    {
        d.push_back ({ "Chorus", "cho_on", 1.4f, { { "cho_mix", "Mix" }, { "cho_rate", "Rate" }, { "cho_depth", "Depth" } } });
        d.push_back ({ "Delay", "dly_on", 2, { { "dly_mix", "Mix" }, { "dly_time", "Time" }, { "dly_feedback", "Feedback" }, { "dly_tone", "Tone" }, { "dly_width", "Ping-Pong", 2 } } });
        d.push_back ({ "Reverb", "rev_on", 2, { { "rev_mode", "Mode" }, { "rev_mix", "Mix" }, { "rev_decay", "Decay" }, { "rev_size", "Size" }, { "rev_bright", "Bright" }, { "rev_shimmer", "Shimmer" } } });
        d.push_back ({ "Pulse", "pulse_on", 2, { { "@pulse", "Curve", 2 }, { "pulse_depth", "Depth" }, { "pulse_rate", "Rate" }, { "pulse_shape", "Shape" }, { "pulse_filter", "> Filter" } } });
        d.push_back ({ "Drive + Output", {}, 2, { { "drive", "Drive" }, { "eq_tilt", "Tilt EQ" }, { "width", "Width" }, { "out_gain", "Output" }, { "lim_on", "Limiter", 2 } } });
        d.push_back ({ "Play", {}, 3, { { "key", "Key" }, { "scale", "Scale", 2 }, { "chord", "Chord" }, { "voice_mode", "Voices" }, { "bend_range", "Bend" },
                                        { "master_tune", "Tune" }, { "vel_sens", "Velocity" } } });
    }
    return d;
}

DetailArea::DetailArea (AmalgamProcessor& p) : proc (p)
{
    for (int i = 0; i < numTabs; ++i)
        addAndMakeVisible (tabButtons.add (new TabButton (kTabNames[i], [this, i] { setTab (i); })));
    buildPages();
    setTab (sound);
}

DetailArea::~DetailArea() = default;

void DetailArea::buildPages()
{
    for (int t = 0; t < numTabs; ++t)
    {
        auto* page = pages.add (new Page());
        if (t == pattern)
        {
            patternPanel = new PatternPanel (proc);
            page->add (patternPanel, 1.0f);
        }
        else
        {
            for (auto& def : definitions (t))
                page->add (new Section (*this, def), def.cols);
            if (t == liquid)
                page->add (new ModMatrix (proc), 4.0f);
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
    if (tab == pattern && patternPanel != nullptr) patternPanel->update (f);
    for (auto* v : vizCells) v->update (f);
}

void DetailArea::openGlitchList (int step)
{
    if (patternPanel != nullptr) patternPanel->glitch.openList (step);
}

juce::StringArray DetailArea::getLaneParameterIds() const
{
    juce::StringArray ids;
    if (patternPanel != nullptr)
    {
        ids.addArray (patternPanel->steps.getParameterIds());
        ids.addArray (patternPanel->glitch.getParameterIds());
    }
    return ids;
}

void DetailArea::resized()
{
    auto r = getLocalBounds();
    auto strip = r.removeFromTop (kTabStripH);
    strip.removeFromLeft (10);
    for (auto* b : tabButtons)
        b->setBounds (strip.removeFromLeft (92).withTrimmedBottom (2));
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

} // namespace am::ui
