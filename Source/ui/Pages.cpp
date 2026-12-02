#include "Pages.h"
#include "../dsp/Clock.h"
#include "../dsp/FxDynamics.h"

namespace qs::ui
{
namespace
{
constexpr int kTabStripH = 36;
constexpr float kSectionInset = 5.0f;
constexpr float kHeaderH = 27.0f;
const char* const kTabNames[DetailArea::numTabs] = { "Grains", "Mercury", "Chrome", "Space" };
}

struct DetailArea::CellDef
{
    juce::String id, label;
};

struct DetailArea::SectionDef
{
    juce::String title, toggleId;
    int cols = 1;
    std::vector<CellDef> cells;
};

//==============================================================================
/// Small live drawings that sit in a control cell.
class DetailArea::VizCell final : public juce::Component
{
public:
    enum class Kind { pulse, wobble, buffer };

    VizCell (QuicksilverProcessor& p, Kind k, juce::String labelText)
        : proc (p), kind (k), label (std::move (labelText))
    {
        setInterceptsMouseClicks (false, false);
        history.fill (0.0f);
        history2.fill (0.0f);
    }

    void update (const FrameData& f, float)
    {
        frame = f;
        if (kind == Kind::wobble)
        {
            head = (head + 1) % (int) history.size();
            history[(size_t) head] = f.wobbleX;
            history2[(size_t) head] = f.wobbleY;
            const float e = std::abs (f.wobbleX) + std::abs (f.wobbleY);
            if (e > 0.002f) quiet = 0; else if (quiet < 1000) ++quiet;
            if (quiet < (int) history.size() + 2) repaint();
        }
        else if (kind == Kind::pulse)
        {
            const float sig = raw ("pulse_on") * 3.0f + raw ("pulse_depth") + raw ("pulse_shape") * 1.7f
                            + raw ("pulse_rate") * 0.31f + raw ("macro_pulse") * 5.3f + f.beatPhase * 0.123f + f.pulseGain;
            if (std::abs (sig - lastSig) > 1.0e-5f) { lastSig = sig; repaint(); }
        }
        else
        {
            const float sig = f.bufferFill + (f.frozen ? 10.0f : 0.0f);
            if (std::abs (sig - lastSig) > 0.004f) { lastSig = sig; repaint(); }
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        const auto cg = cellGeom (b);
        drawCellLabel (g, label, cg.label, false);
        auto box = cg.body.getUnion (cg.value).withSizeKeepingCentre (juce::jmin (b.getWidth() - 8.0f, 112.0f), cg.body.getHeight() + 14.0f)
                       .withY (cg.body.getY() + 1.0f);

        if (kind == Kind::buffer)
        {
            const auto bar = cg.body.withSizeKeepingCentre (juce::jmin (b.getWidth() - 12.0f, 84.0f), 8.0f);
            g.setColour (col::well.darker (0.04f));
            g.fillRoundedRectangle (bar, 4.0f);
            const float fill = juce::jlimit (0.0f, 1.0f, frame.bufferFill);
            if (fill > 0.0f)
            {
                g.setColour (frame.frozen ? col::ice : col::accent);
                g.fillRoundedRectangle (bar.withWidth (juce::jmax (8.0f, bar.getWidth() * fill)), 4.0f);
            }
            drawCellValue (g, frame.frozen ? juce::String ("Frozen") : juce::String (juce::roundToInt (fill * 100.0f)) + " %",
                           cg.value, frame.frozen ? col::ice.darker (0.3f) : col::inkSoft, false);
            return;
        }

        g.setColour (col::well);
        g.fillRoundedRectangle (box, 6.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (box.reduced (0.5f), 6.0f, 1.0f);
        const auto plot = box.reduced (6.0f, 6.0f);

        if (kind == Kind::pulse)
        {
            // the effective duck, with the Pulse macro applied the way the engine does
            const float P = raw ("macro_pulse") - 0.5f;
            const float base = raw ("pulse_on") > 0.5f ? raw ("pulse_depth") : 0.0f;
            const float depth = juce::jlimit (0.0f, 1.0f, base * (P < 0.0f ? 1.0f + 2.0f * P : 1.0f) + juce::jmax (0.0f, P) * 1.6f);
            const float shape = raw ("pulse_shape");
            const int n = 48;
            juce::Path curve;
            for (int i = 0; i <= n; ++i)
            {
                const float ph = (float) i / (float) n * 0.999f;
                const float gain = pulseCurve (ph, depth, shape, 0.03f, 0.015f);
                const juce::Point<float> pt (plot.getX() + plot.getWidth() * (float) i / (float) n, plot.getY() + plot.getHeight() * (1.0f - gain));
                if (i == 0) curve.startNewSubPath (pt); else curve.lineTo (pt);
            }
            juce::Path area (curve);
            area.lineTo (plot.getBottomRight());
            area.lineTo (plot.getBottomLeft());
            area.closeSubPath();
            const auto c = depth > 0.0005f ? col::accent : col::lineStrong;
            g.setColour (c.withAlpha (0.13f));
            g.fillPath (area);
            g.setColour (c);
            g.strokePath (curve, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // playhead: exact when the cycle divides a beat, otherwise a level marker on the right
            const double beats = divisionBeats (juce::roundToInt (raw ("pulse_rate")));
            const double per = 1.0 / beats;
            float x = plot.getRight();
            if (beats <= 1.0 && std::abs (per - std::round (per)) < 1.0e-6)
            {
                const double ph = (double) frame.beatPhase * per;
                x = plot.getX() + plot.getWidth() * (float) (ph - std::floor (ph));
            }
            const float y = plot.getY() + plot.getHeight() * (1.0f - juce::jlimit (0.0f, 1.0f, frame.pulseGain));
            g.setColour (juce::Colours::white);
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ x, y }));
            g.setColour (col::ink);
            g.fillEllipse (juce::Rectangle<float> (4.6f, 4.6f).withCentre ({ x, y }));
        }
        else
        {
            g.setColour (col::line);
            g.fillRect (plot.getX(), plot.getCentreY() - 0.5f, plot.getWidth(), 1.0f);
            const int n = (int) history.size();
            auto trace = [&] (const std::array<float, 72>& h, juce::Colour c, float thickness)
            {
                juce::Path p;
                for (int i = 0; i < n; ++i)
                {
                    const float v = juce::jlimit (-1.0f, 1.0f, h[(size_t) ((head + 1 + i) % n)] / 1.5f);
                    const juce::Point<float> pt (plot.getX() + plot.getWidth() * (float) i / (float) (n - 1),
                                                 plot.getCentreY() - v * plot.getHeight() * 0.5f);
                    if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
                }
                g.setColour (c);
                g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            };
            trace (history2, col::lineStrong, 1.0f);
            trace (history, col::accent, 1.5f);
        }
    }

private:
    float raw (const char* id) const
    {
        if (auto* v = proc.apvts.getRawParameterValue (id)) return v->load (std::memory_order_relaxed);
        return 0.0f;
    }

    QuicksilverProcessor& proc;
    Kind kind;
    juce::String label;
    FrameData frame;
    std::array<float, 72> history {}, history2 {};
    int head = 0, quiet = 1000;
    float lastSig = -1.0e9f;
};

//==============================================================================
class DetailArea::Section final : public juce::Component
{
public:
    Section (DetailArea& owner, const SectionDef& def, const juce::String& idPrefix, juce::Colour accentColour)
        : title (def.title), cols (juce::jmax (1, def.cols)), accent (accentColour)
    {
        auto& apvts = owner.proc.apvts;
        if (def.toggleId.isNotEmpty())
            if (auto* p = apvts.getParameter (idPrefix + def.toggleId))
            {
                power = std::make_unique<Toggle> (*p, juce::String(), Toggle::Style::header);
                power->setAccent (accent);
                power->onValueChange = [this] { updateDim(); };
                addAndMakeVisible (*power);
            }

        for (auto& cell : def.cells)
        {
            std::unique_ptr<juce::Component> c;
            if (cell.id.startsWithChar ('@'))
            {
                const auto kind = cell.id == "@pulse" ? VizCell::Kind::pulse : (cell.id == "@wobble" ? VizCell::Kind::wobble : VizCell::Kind::buffer);
                auto v = std::make_unique<VizCell> (owner.proc, kind, cell.label);
                owner.vizCells.push_back (v.get());
                c = std::move (v);
            }
            else if (cell.id.isNotEmpty())
            {
                const auto id = idPrefix + cell.id;
                auto* p = apvts.getParameter (id);
                const auto* info = findParam (id);
                jassert (p != nullptr && info != nullptr);
                if (p != nullptr && info != nullptr)
                {
                    std::unique_ptr<ParamControl> pc;
                    switch (info->type)
                    {
                        case ParamInfo::Float:  pc = std::make_unique<Knob> (*p, cell.label, Knob::Style::small, info->min < 0.0f && info->max > 0.0f && info->unit != "dB"); break;
                        case ParamInfo::Bool:   pc = std::make_unique<Toggle> (*p, cell.label); break;
                        case ParamInfo::Choice:
                        case ParamInfo::Int:    pc = std::make_unique<Selector> (*p, cell.label); break;
                    }
                    pc->setAccent (accent);
                    c = std::move (pc);
                }
            }
            if (c != nullptr) addAndMakeVisible (*c);
            cells.add (c.release());   // nullptr = empty slot
        }
        updateDim();
    }

    int getCols() const noexcept { return cols; }

    void paint (juce::Graphics& g) override
    {
        const auto r = panelArea();
        drawPanel (g, r, 9.0f);
        auto header = r.withHeight (kHeaderH).reduced (12.0f, 0.0f).translated (0.0f, 2.0f);
        g.setColour (accent);
        g.fillRoundedRectangle (header.getX(), header.getCentreY() - 4.0f, 3.0f, 8.0f, 1.5f);
        g.setColour (col::ink);
        g.setFont (font (10.5f, true, 0.13f));
        drawFitted (g, title.toUpperCase(), header.withTrimmedLeft (9.0f).withTrimmedRight (power != nullptr ? 32.0f : 0.0f),
                    juce::Justification::centredLeft, 0.75f);
        g.setColour (col::line.withAlpha (0.7f));
        g.fillRect (r.getX() + 10.0f, r.getY() + kHeaderH + 1.0f, r.getWidth() - 20.0f, 1.0f);
    }

    void resized() override
    {
        const auto r = panelArea();
        if (power != nullptr)
            power->setBounds (juce::Rectangle<float> (r.getRight() - 40.0f, r.getY() + 2.0f, 32.0f, kHeaderH).toNearestInt());

        const auto grid = r.withTrimmedTop (kHeaderH + 4.0f).reduced (6.0f, 3.0f);
        const int rows = juce::jmax (1, (cells.size() + cols - 1) / cols);
        const float cw = grid.getWidth() / (float) cols, ch = grid.getHeight() / (float) rows;
        for (int i = 0; i < cells.size(); ++i)
            if (auto* c = cells.getUnchecked (i))
                c->setBounds (juce::Rectangle<float> (grid.getX() + cw * (float) (i % cols), grid.getY() + ch * (float) (i / cols), cw, ch).toNearestInt());
    }

private:
    juce::Rectangle<float> panelArea() const
    {
        return getLocalBounds().toFloat().reduced (kSectionInset).withTrimmedBottom (2.0f);
    }

    void updateDim()
    {
        const float a = (power == nullptr || power->isOn()) ? 1.0f : 0.5f;
        for (auto* c : cells)
            if (c != nullptr) c->setAlpha (a);
    }

    juce::String title;
    int cols;
    juce::Colour accent;
    std::unique_ptr<Toggle> power;
    juce::OwnedArray<juce::Component> cells;
};

//==============================================================================
class DetailArea::TabButton final : public juce::Component
{
public:
    TabButton (juce::String t, std::function<void()> click) : text (std::move (t)), onClick (std::move (click))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void setSelected (bool b) { if (selected != b) { selected = b; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (selected ? col::ink : (hover ? col::inkSoft : col::inkFaint));
        g.setFont (font (12.0f, true, 0.14f));
        g.drawText (text.toUpperCase(), r.withTrimmedBottom (3.0f), juce::Justification::centred, false);
        if (selected)
        {
            g.setColour (col::accent);
            g.fillRoundedRectangle (r.getX() + 8.0f, r.getBottom() - 3.0f, r.getWidth() - 16.0f, 3.0f, 1.5f);
        }
    }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }

private:
    juce::String text;
    std::function<void()> onClick;
    bool selected = false, hover = false;
};

//==============================================================================
/// One of the four stream selectors: number, on/off, tiny level meter.
class DetailArea::StreamTab final : public juce::Component
{
public:
    StreamTab (QuicksilverProcessor& p, int streamIndex, std::function<void()> select)
        : index (streamIndex),
          onParam (*p.apvts.getParameter (streamId (streamIndex, "on"))),
          attach (onParam, [this] (float) { repaint(); }, nullptr),
          onSelect (std::move (select)),
          meter (false)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        meter.setColour (col::stream (index));
        addAndMakeVisible (meter);
    }

    void setSelected (bool b) { if (selected != b) { selected = b; repaint(); } }
    void setLevel (float linear, float dt) { meter.setLevel (isOn() ? LevelBar::toDisplay (linear) : 0.0f, dt); }
    bool isOn() const { return onParam.getValue() > 0.5f; }

    void resized() override
    {
        const auto r = getLocalBounds();
        meter.setBounds (r.getX() + 32, r.getCentreY() - 3, r.getWidth() - 32 - 40, 5);
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.0f, 3.0f);
        const auto accent = col::stream (index);
        const bool on = isOn();
        if (selected)
        {
            softShadow (g, r, 7.0f, 3.0f, 0.07f, 1.0f);
            g.setColour (col::panelHi);
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (accent);
            g.drawRoundedRectangle (r.reduced (0.6f), 7.0f, 1.3f);
        }
        else
        {
            g.setColour (hover ? col::panel : col::well);
            g.fillRoundedRectangle (r, 7.0f);
            g.setColour (col::line);
            g.drawRoundedRectangle (r.reduced (0.5f), 7.0f, 1.0f);
        }
        const auto badge = juce::Rectangle<float> (17.0f, 17.0f).withCentre ({ r.getX() + 16.0f, r.getCentreY() });
        g.setColour (on ? accent : col::lineStrong);
        g.fillEllipse (badge);
        g.setColour (juce::Colours::white);
        g.setFont (font (11.0f, true));
        g.drawText (juce::String (index + 1), badge, juce::Justification::centred, false);

        // power switch
        const auto sw = switchArea();
        const float rad = sw.getHeight() * 0.5f;
        g.setColour (on ? accent : col::line.darker (0.08f));
        g.fillRoundedRectangle (sw, rad);
        const float d = sw.getHeight() - 4.0f;
        g.setColour (juce::Colours::white);
        g.fillEllipse (on ? sw.getRight() - d - 2.0f : sw.getX() + 2.0f, sw.getY() + 2.0f, d, d);
    }

    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (switchArea().expanded (5.0f, 6.0f).contains (e.position))
            attach.setValueAsCompleteGesture (isOn() ? 0.0f : 1.0f);
        else if (onSelect)
            onSelect();
    }

private:
    juce::Rectangle<float> switchArea() const
    {
        const auto r = getLocalBounds().toFloat();
        return { r.getRight() - 34.0f, r.getCentreY() - 7.0f, 25.0f, 14.0f };
    }

    int index;
    juce::RangedAudioParameter& onParam;
    juce::ParameterAttachment attach;
    std::function<void()> onSelect;
    LevelBar meter;
    bool selected = false, hover = false;
};

//==============================================================================
std::vector<DetailArea::SectionDef> DetailArea::definitions (int tab)
{
    switch (tab)
    {
        case grains:
            return {
                { "Grain", "", 5, { { "size", "Size" }, { "density", "Density" }, { "jitter", "Jitter" }, { "position", "Position" }, { "spray", "Spray" },
                                    { "shape", "Shape" }, { "reverse", "Reverse" }, { "spread", "Spread" }, { "level", "Level" }, { "pan", "Pan" } } },
                { "Pitch", "", 2, { { "pitch", "Pitch" }, { "scatter", "Scatter" }, { "pitch_mode", "Mode" }, { "bubble", "Bubble" } } },
                { "Rhythm", "", 2, { { "sync", "Sync" }, { "division", "Division" }, { "swing", "Swing" }, { "prob", "Chance" } } },
                { "Split", "", 2, { { "split_amount", "Amount" }, { "split_voices", "Droplets" }, { "split_rate", "Rate" }, { "", "" } } },
                { "Roll", "", 1, { { "glide", "Glide" }, { "glide_curve", "Curve" } } },
                { "Bounce", "", 2, { { "bounce_prob", "Chance" }, { "bounce_count", "Count" }, { "bounce_accel", "Accel" }, { "bounce_decay", "Decay" } } },
            };
        case mercury:
            return {
                { "Wobble", "", 3, { { "wob_pitch", "Pitch" }, { "wob_amp", "Amp" }, { "wob_rate", "Rate" },
                                     { "wob_damp", "Damping" }, { "wob_sens", "Sensitivity" }, { "@wobble", "Motion" } } },
                { "Tilt", "", 4, { { "tilt_x", "Tilt X" }, { "tilt_y", "Tilt Y" }, { "tilt_inertia", "Inertia" }, { "tilt_slosh", "Slosh" },
                                   { "tilt_pos", "To Position" }, { "tilt_pitch", "To Pitch" }, { "tilt_pan", "To Pan" }, { "", "" } } },
                { "Drift", "", 1, { { "drift_rate", "Rate" }, { "drift_depth", "Depth" } } },
                { "Buffer", "", 2, { { "in_gain", "Input" }, { "feedback", "Feedback" }, { "freeze", "Freeze" }, { "@buffer", "Fill" } } },
            };
        case chrome:
            return {
                { "Resonator", "res_on", 3, { { "res_mix", "Mix" }, { "res_decay", "Decay" }, { "res_bright", "Brightness" },
                                              { "res_structure", "Structure" }, { "res_ping", "Ping" }, { "res_octave", "Octave" } } },
                { "Chorus", "cho_on", 2, { { "cho_mix", "Mix" }, { "cho_rate", "Rate" }, { "cho_depth", "Depth" }, { "", "" } } },
                { "Tone", "", 2, { { "eq_on", "Tilt EQ" }, { "eq_tilt", "Dark / Bright" }, { "width_on", "Width" }, { "width", "Stereo" } } },
            };
        default:
            return {
                { "Delay", "dly_on", 3, { { "dly_mix", "Mix" }, { "dly_time", "Time" }, { "dly_feedback", "Feedback" },
                                          { "dly_tone", "Tone" }, { "dly_width", "Ping-Pong" }, { "", "" } } },
                { "Reverb", "rev_on", 3, { { "rev_mode", "Mode" }, { "rev_mix", "Mix" }, { "rev_decay", "Decay" },
                                           { "rev_size", "Size" }, { "rev_bright", "Brightness" }, { "rev_shimmer", "Shimmer" } } },
                { "Pulse", "pulse_on", 2, { { "pulse_depth", "Depth" }, { "pulse_rate", "Rate" }, { "pulse_shape", "Shape" }, { "@pulse", "Curve" } } },
                { "Output", "", 1, { { "out_gain", "Gain" }, { "lim_on", "Limiter" } } },
            };
    }
}

//==============================================================================
DetailArea::DetailArea (QuicksilverProcessor& p) : proc (p)
{
    for (int i = 0; i < numTabs; ++i)
        addAndMakeVisible (tabButtons.add (new TabButton (kTabNames[i], [this, i] { setTab (i); })));
    for (int s = 0; s < kNumStreams; ++s)
        addAndMakeVisible (streamTabs.add (new StreamTab (p, s, [this, s] { setStream (s); })));
    rebuild();
}

DetailArea::~DetailArea() = default;

void DetailArea::setTab (int t)
{
    t = juce::jlimit (0, numTabs - 1, t);
    if (t == tab) return;
    if (auto* h = PopupHost::find (*this)) h->dismissPopups();
    tab = t;
    rebuild();
}

void DetailArea::setStream (int s)
{
    s = juce::jlimit (0, kNumStreams - 1, s);
    if (s == stream) return;
    if (auto* h = PopupHost::find (*this)) h->dismissPopups();
    stream = s;
    rebuild();
}

void DetailArea::rebuild()
{
    vizCells.clear();
    sections.clear();
    const auto prefix = tab == grains ? "s" + juce::String (stream + 1) + "_" : juce::String();
    const auto accent = tab == grains ? col::stream (stream) : col::accent;
    for (auto& def : definitions (tab))
        addAndMakeVisible (sections.add (new Section (*this, def, prefix, accent)));

    for (int i = 0; i < numTabs; ++i) tabButtons[i]->setSelected (i == tab);
    for (int s = 0; s < kNumStreams; ++s)
    {
        streamTabs[s]->setVisible (tab == grains);
        streamTabs[s]->setSelected (s == stream);
    }
    layoutSections();
    repaint();
}

void DetailArea::resized()
{
    auto r = getLocalBounds();
    auto strip = r.removeFromTop (kTabStripH);
    content = r.withTrimmedTop (4);

    int x = strip.getX() + 6;
    for (auto* t : tabButtons)
    {
        t->setBounds (x, strip.getY() + 2, 96, strip.getHeight() - 4);
        x += 98;
    }
    int rx = strip.getRight() - 6;
    for (int s = kNumStreams - 1; s >= 0; --s)
    {
        streamTabs[s]->setBounds (rx - 112, strip.getY() + 1, 112, strip.getHeight() - 4);
        rx -= 118;
    }
    layoutSections();
}

void DetailArea::layoutSections()
{
    if (sections.isEmpty() || content.isEmpty()) return;
    int totalCols = 0;
    for (auto* s : sections) totalCols += s->getCols();
    const float chrome = 2.0f * (kSectionInset + 6.0f);
    const float avail = (float) content.getWidth();
    const float cellW = juce::jmin (124.0f, (avail - chrome * (float) sections.size()) / (float) totalCols);
    float total = 0.0f;
    for (auto* s : sections) total += (float) s->getCols() * cellW + chrome;
    float x = (float) content.getX() + (avail - total) * 0.5f;
    for (auto* s : sections)
    {
        const float w = (float) s->getCols() * cellW + chrome;
        s->setBounds (juce::roundToInt (x), content.getY(), juce::roundToInt (x + w) - juce::roundToInt (x), content.getHeight());
        x += w;
    }
}

void DetailArea::update (const FrameData& f, float dt)
{
    if (tab == grains)
        for (int s = 0; s < kNumStreams; ++s)
            streamTabs[s]->setLevel (f.streamLevel[s], dt);
    for (auto* v : vizCells)
        v->update (f, dt);
}

void DetailArea::paint (juce::Graphics& g)
{
    g.setColour (col::line);
    g.fillRect (6.0f, (float) kTabStripH - 1.0f, (float) getWidth() - 12.0f, 1.0f);
    if (tab == grains)
    {
        g.setColour (col::inkFaint);
        g.setFont (font (9.5f, true, 0.14f));
        const int left = streamTabs[0]->getX();
        g.drawText ("STREAM", left - 70, 0, 60, kTabStripH - 2, juce::Justification::centredRight, false);
    }
}

} // namespace qs::ui
