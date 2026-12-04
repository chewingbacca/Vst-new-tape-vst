// The RIPSAW editor: a black machine with red light in it.
//   header   preset, play settings, output
//   top row  RAGE and the mix, GORE (the amp), and the scope
//   BLADE    the synth
//   BREAK    five lanes of sixteen steps and the drum controls
//   bottom   glitch, crush, echo, hall, limiter, and a keyboard
#include "../PluginEditor.h"

namespace rs
{
namespace
{
using juce::Colour;
constexpr int kW = 1100, kH = 780;

const Colour cBg (0xff060607), cPanel (0xff0f0f11), cLine (0xff2a2a2e), cRed (0xffe8141f), cRedDim (0xff5c0b11), cWhite (0xfff1f1f1), cGrey (0xff85858c), cHot (0xffffb21a);

juce::Font font (float h, bool bold = true)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, bold ? juce::Font::bold : juce::Font::plain));
}

/// A rectangle with two opposite corners cut off.
juce::Path cut (juce::Rectangle<float> r, float c)
{
    juce::Path p;
    p.startNewSubPath (r.getX() + c, r.getY()); p.lineTo (r.getRight(), r.getY()); p.lineTo (r.getRight(), r.getBottom() - c);
    p.lineTo (r.getRight() - c, r.getBottom()); p.lineTo (r.getX(), r.getBottom()); p.lineTo (r.getX(), r.getY() + c); p.closeSubPath();
    return p;
}

//==============================================================================
struct Knob final : juce::Slider
{
    Knob() : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
    {
        setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        setMouseDragSensitivity (180);
    }
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat().reduced (2.0f);
        const float d = std::min (b.getWidth(), b.getHeight()), r = d * 0.5f;
        const auto c = b.getCentre();
        const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
        const float t = (float) valueToProportionOfLength (getValue());
        const float a = a0 + t * (a1 - a0);
        const float from = bipolar ? a0 + 0.5f * (a1 - a0) : a0;
        const float w = big ? 5.0f : 3.0f;
        juce::Path track; track.addCentredArc (c.x, c.y, r - w * 0.5f, r - w * 0.5f, 0.0f, a0, a1, true);
        g.setColour (cLine); g.strokePath (track, juce::PathStrokeType (w));
        juce::Path val; val.addCentredArc (c.x, c.y, r - w * 0.5f, r - w * 0.5f, 0.0f, std::min (from, a), std::max (from, a), true);
        g.setColour (cRed); g.strokePath (val, juce::PathStrokeType (w));
        const float kr = r - w - 3.0f;
        g.setColour (isMouseOverOrDragging() ? Colour (0xff26262a) : Colour (0xff18181b)); g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
        g.setColour (cLine); g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.0f);
        juce::Path p; p.addRectangle (-1.25f, -kr, 2.5f, kr * 0.7f);
        g.setColour (cWhite); g.fillPath (p, juce::AffineTransform::rotation (a).translated (c.x, c.y));
    }
    void mouseEnter (const juce::MouseEvent& e) override { juce::Slider::mouseEnter (e); if (auto* p = getParentComponent()) p->repaint(); }
    void mouseExit (const juce::MouseEvent& e) override { juce::Slider::mouseExit (e); if (auto* p = getParentComponent()) p->repaint(); }
    bool bipolar = false, big = false;
};

/// A knob with its name underneath; the name turns into the value while you touch it.
struct Ctl final : juce::Component
{
    Ctl (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String label, bool big = false)
        : name (std::move (label)), labelHeight (big ? 16.0f : 12.0f)
    {
        knob.big = big;
        if (auto* info = findParam (id)) knob.bipolar = info->min < 0.0f;
        addAndMakeVisible (knob);
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, knob);
        knob.onValueChange = [this] { repaint(); };
        knob.onDragStart = [this] { repaint(); }; knob.onDragEnd = [this] { repaint(); };
    }
    void resized() override { knob.setBounds (getLocalBounds().withTrimmedBottom ((int) labelHeight + 2)); }
    void paint (juce::Graphics& g) override
    {
        const bool live = knob.isMouseOverOrDragging();
        g.setColour (live ? cWhite : (knob.big ? cRed : cGrey));
        g.setFont (font (labelHeight - 1.0f));
        g.drawFittedText (live ? knob.getTextFromValue (knob.getValue()) : name, getLocalBounds().removeFromBottom ((int) labelHeight + 2), juce::Justification::centred, 1, 0.6f);
    }
    Knob knob;
    juce::String name;
    float labelHeight;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

/// A cut-corner box showing a choice; click for the list, wheel to step.
struct Chooser final : juce::Component
{
    Chooser (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String label)
        : param (*s.getParameter (id)), name (std::move (label)), att (param, [this] (float) { repaint(); })
    { att.sendInitialUpdate(); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    int index() const { return (int) std::lround (param.convertFrom0to1 (param.getValue())); }
    int count() const { return (int) std::lround (param.getNormalisableRange().end) + 1; }
    void set (int i) { att.setValueAsCompleteGesture ((float) juce::jlimit (0, count() - 1, i)); }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        auto lab = b.removeFromBottom (14.0f);
        const auto box = cut (b.withSizeKeepingCentre (b.getWidth() - 6.0f, 24.0f), 6.0f);
        g.setColour (isMouseOver() ? cRedDim : Colour (0xff18181b)); g.fillPath (box);
        g.setColour (cRed); g.strokePath (box, juce::PathStrokeType (1.2f));
        g.setColour (cWhite); g.setFont (font (11.5f));
        g.drawFittedText (param.getCurrentValueAsText().toUpperCase(), b.toNearestInt().reduced (7, 0), juce::Justification::centred, 1, 0.55f);
        g.setColour (cGrey); g.setFont (font (11.0f));
        g.drawFittedText (name, lab.toNearestInt(), juce::Justification::centred, 1, 0.6f);
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override
    {
        juce::PopupMenu m;
        for (int i = 0; i < count(); ++i) m.addItem (i + 1, param.getText (param.convertTo0to1 ((float) i), 32), true, i == index());
        juce::Component::SafePointer<Chooser> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r) { if (safe != nullptr && r > 0) safe->set (r - 1); });
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { if (w.deltaY != 0.0f) set (index() + (w.deltaY > 0 ? 1 : -1)); }
    juce::RangedAudioParameter& param;
    juce::String name;
    juce::ParameterAttachment att;
};

/// A switch: solid red when on.
struct Toggle final : juce::Component
{
    Toggle (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String label)
        : param (*s.getParameter (id)), name (std::move (label)), att (param, [this] (float) { repaint(); })
    { att.sendInitialUpdate(); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    bool on() const { return param.getValue() > 0.5f; }
    void paint (juce::Graphics& g) override
    {
        const auto box = cut (getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth() - 6.0f, 28.0f), 7.0f);
        g.setColour (on() ? cRed : Colour (0xff18181b)); g.fillPath (box);
        g.setColour (on() ? cRed : cGrey.withAlpha (0.6f)); g.strokePath (box, juce::PathStrokeType (1.2f));
        g.setColour (on() ? Colour (0xff000000) : cGrey); g.setFont (font (12.0f));
        g.drawFittedText (name, getLocalBounds().reduced (6, 0), juce::Justification::centred, 1, 0.6f);
    }
    void mouseDown (const juce::MouseEvent&) override { att.setValueAsCompleteGesture (on() ? 0.0f : 1.0f); }
    juce::RangedAudioParameter& param;
    juce::String name;
    juce::ParameterAttachment att;
};

//==============================================================================
/// The break: five lanes of sixteen steps. Click cycles a step, right-click clears it, drag paints.
struct StepGrid final : juce::Component
{
    StepGrid (RipsawProcessor& p) : proc (p)
    {
        for (int l = 0; l < kNumLanes; ++l)
            for (int s = 0; s < kSteps; ++s) par[l][s] = p.apvts.getParameter (laneParamId (l, s));
        len = p.apvts.getParameter ("brk_len"); run = p.apvts.getParameter ("brk_run"); glOn = p.apvts.getParameter ("gl_on");
    }
    int value (int l, int s) const { return (int) std::lround (par[l][s]->convertFrom0to1 (par[l][s]->getValue())); }
    void setValue (int l, int s, int v)
    {
        if (value (l, s) == v) return;
        par[l][s]->beginChangeGesture(); par[l][s]->setValueNotifyingHost (par[l][s]->convertTo0to1 ((float) v)); par[l][s]->endChangeGesture();
        repaint();
    }
    juce::Rectangle<float> cell (int l, int s) const
    {
        const float x0 = 60.0f, gap = 6.0f;   // a gap sets the glitch lane apart
        const float cw = ((float) getWidth() - x0) / (float) kSteps, ch = ((float) getHeight() - gap) / (float) kNumLanes;
        return { x0 + cw * (float) s, ch * (float) l + (l == LaneGlitch ? gap : 0.0f), cw, ch };
    }
    bool hit (juce::Point<float> p, int& l, int& s) const
    {
        for (l = 0; l < kNumLanes; ++l) for (s = 0; s < kSteps; ++s) if (cell (l, s).contains (p)) return true;
        return false;
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        int l, s; if (! hit (e.position, l, s)) return;
        paintLane = l;
        paintValue = (e.mods.isPopupMenu() || e.mods.isAltDown()) ? 0 : (value (l, s) + 1) % kLaneValues[l];
        setValue (l, s, paintValue);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        int l, s; if (paintLane >= 0 && hit ({ e.position.x, cell (paintLane, 0).getCentreY() }, l, s)) setValue (paintLane, s, paintValue);
    }
    void mouseUp (const juce::MouseEvent&) override { paintLane = -1; }
    void tick()
    {
        const int st = proc.getViz().step.load();
        uint32_t h = 0; for (int l = 0; l < kNumLanes; ++l) for (int s = 0; s < kSteps; ++s) h = h * 7u + (uint32_t) value (l, s);
        h = h * 31u + (uint32_t) std::lround (len->convertFrom0to1 (len->getValue())) + (uint32_t) (run->getValue() * 200.0f) + (glOn->getValue() > 0.5f ? 97u : 0u);
        if (st != lastStep || h != lastHash) { lastStep = st; lastHash = h; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        static const char* names[kNumLanes] = { "KICK", "SNARE", "HAT", "CHOP", "GLITCH" };
        static const char* chop[] = { "", "x2", "x3", "x4", "BZ", "DN" };
        static const char* gl[] = { "", "1/8", "16", "32", "REV", "DRP", "GATE" };
        const int n = (int) std::lround (len->convertFrom0to1 (len->getValue()));
        const bool brkOn = run->getValue() < 0.75f, glitchOn = glOn->getValue() > 0.5f;
        for (int l = 0; l < kNumLanes; ++l)
        {
            const bool laneOn = l == LaneGlitch ? glitchOn : brkOn;
            g.setColour (laneOn ? cWhite : cGrey.withAlpha (0.5f)); g.setFont (font (11.5f));
            g.drawText (names[l], juce::Rectangle<float> (0.0f, cell (l, 0).getY(), 54.0f, cell (l, 0).getHeight()), juce::Justification::centredRight);
            for (int s = 0; s < kSteps; ++s)
            {
                const auto c = cell (l, s).reduced (1.5f, 2.0f);
                const bool live = laneOn && (l == LaneGlitch || s < n), now = live && l != LaneGlitch && s == lastStep;
                const int v = value (l, s);
                g.setColour (Colour (s % 4 == 0 ? 0xff222226 : 0xff17171a).withAlpha (live ? 1.0f : 0.45f)); g.fillRect (c);
                if (now) { g.setColour (cWhite); g.drawRect (c, 1.5f); }
                if (v == 0) continue;
                const float al = live ? 1.0f : 0.3f;
                const auto in = c.reduced (3.0f);
                const Colour red = (now ? cRed.brighter (0.6f) : cRed).withAlpha (al);
                g.setColour (red);
                if (l == LaneKick)
                {
                    if (v == 2) { g.setColour (cHot.withAlpha (al)); g.fillRect (in); }
                    else g.fillRect (in.withTrimmedTop (in.getHeight() * 0.35f));
                }
                else if (l == LaneSnare)
                {
                    if (v == 1) g.fillRect (in);
                    else if (v == 2) g.fillRect (in.withSizeKeepingCentre (in.getWidth() * 0.45f, in.getHeight() * 0.45f));
                    else g.drawRect (in, 2.0f);
                }
                else if (l == LaneHat)
                {
                    if (v == 1) g.fillRect (in.withSizeKeepingCentre (4.0f, in.getHeight()));
                    else if (v == 2) { g.fillRect (in.withSizeKeepingCentre (4.0f, in.getHeight())); g.fillRect (in.withSizeKeepingCentre (in.getWidth(), 4.0f)); }
                    else g.drawEllipse (in.withSizeKeepingCentre (in.getHeight(), in.getHeight()), 2.0f);
                }
                else
                {
                    g.setColour ((l == LaneChop ? cHot : cWhite).withAlpha (al)); g.setFont (font (10.5f));
                    g.drawFittedText (l == LaneChop ? chop[v] : gl[v], c.toNearestInt(), juce::Justification::centred, 1, 0.5f);
                    g.setColour (red); g.fillRect (c.withTop (c.getBottom() - 2.5f));
                }
            }
        }
    }
    RipsawProcessor& proc;
    juce::RangedAudioParameter* par[kNumLanes][kSteps] {};
    juce::RangedAudioParameter *len = nullptr, *run = nullptr, *glOn = nullptr;
    int paintLane = -1, paintValue = 0, lastStep = -2;
    uint32_t lastHash = 0;
};

//==============================================================================
/// What is coming out, drawn in red, with the tempo, the voice count and whatever the glitcher is doing.
struct Scope final : juce::Component
{
    explicit Scope (RipsawProcessor& p) : proc (p) {}
    void tick()
    {
        auto& v = proc.getViz();
        const int pos = v.scopePos.load();
        for (int i = 0; i < kScope; ++i) buf[i] = v.scope[(pos + i) % kScope].load (std::memory_order_relaxed);
        kick += 0.6f * (v.kick.load() - kick);
        for (int i = 0; i < 3; ++i) { const uint32_t h = v.hits[i].load(); if (h != seen[i]) { seen[i] = h; flash[i] = 1.0f; } else flash[i] *= 0.75f; }
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (Colour (0xff0a0000).interpolatedWith (cRedDim, 0.35f * juce::jlimit (0.0f, 1.0f, kick))); g.fillRect (b);
        g.setColour (cRed.withAlpha (0.12f));
        for (int i = 1; i < 8; ++i) g.fillRect (b.getX() + b.getWidth() * (float) i / 8.0f, b.getY(), 1.0f, b.getHeight());
        g.fillRect (b.getX(), b.getCentreY(), b.getWidth(), 1.0f);
        juce::Path p;
        for (int i = 0; i < kScope; ++i)
        {
            const float x = b.getX() + b.getWidth() * (float) i / (float) (kScope - 1), y = b.getCentreY() - juce::jlimit (-1.0f, 1.0f, buf[i]) * b.getHeight() * 0.46f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (cRed.withAlpha (0.25f)); g.strokePath (p, juce::PathStrokeType (5.0f));
        g.setColour (cRed.brighter (0.25f)); g.strokePath (p, juce::PathStrokeType (1.4f));
        auto& v = proc.getViz();
        g.setFont (font (11.0f)); g.setColour (cWhite.withAlpha (0.8f));
        g.drawText (juce::String (v.bpm.load(), 1) + " BPM", b.reduced (8.0f, 5.0f), juce::Justification::topLeft);
        g.drawText ("VOICES " + juce::String (v.voices.load()), b.reduced (8.0f, 5.0f), juce::Justification::topRight);
        static const char* gl[] = { "", "REPEAT 1/8", "REPEAT 1/16", "REPEAT 1/32", "REVERSE", "DROP", "GATE" };
        const int gt = juce::jlimit (0, 6, v.glitchType.load());
        if (gt > 0) { g.setColour (cHot); g.drawText (gl[gt], b.reduced (8.0f, 5.0f), juce::Justification::bottomRight); }
        static const char* dn[3] = { "K", "S", "H" };
        for (int i = 0; i < 3; ++i)
        {
            const auto r = juce::Rectangle<float> (b.getX() + 8.0f + (float) i * 20.0f, b.getBottom() - 21.0f, 16.0f, 15.0f);
            g.setColour (cRed.withAlpha (0.15f + 0.85f * flash[i])); g.fillRect (r);
            g.setColour (Colour (0xff000000)); g.drawText (dn[i], r, juce::Justification::centred);
        }
        g.setColour (cRed); g.strokePath (cut (b.reduced (0.6f), 0.0f), juce::PathStrokeType (1.2f));
    }
    RipsawProcessor& proc;
    float buf[kScope] {}, kick = 0, flash[3] {};
    uint32_t seen[3] {};
};

struct Meter final : juce::Component
{
    explicit Meter (RipsawProcessor& p) : proc (p) {}
    void tick() { repaint(); }
    void paint (juce::Graphics& g) override
    {
        auto& v = proc.getViz();
        const float lv[2] = { v.outL.load(), v.outR.load() };
        for (int c = 0; c < 2; ++c)
        {
            auto r = juce::Rectangle<float> ((float) c * 8.0f, 0.0f, 6.0f, (float) getHeight());
            g.setColour (cLine); g.fillRect (r);
            const float db = juce::jlimit (-48.0f, 0.0f, juce::Decibels::gainToDecibels (lv[c], -60.0f));
            g.setColour (db > -1.0f ? cHot : cRed); g.fillRect (r.withTop (r.getBottom() - r.getHeight() * (db + 48.0f) / 48.0f));
        }
        const float gr = juce::jlimit (0.0f, 1.0f, 1.0f - v.limiterGR.load());   // limiter working: a white bar from the top
        g.setColour (cWhite); g.fillRect (18.0f, 0.0f, 3.0f, (float) getHeight() * std::min (1.0f, gr * 2.0f));
    }
    RipsawProcessor& proc;
};

struct FlatButtons final : juce::LookAndFeel_V4
{
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const Colour&, bool over, bool down) override
    {
        const auto box = cut (b.getLocalBounds().toFloat().reduced (0.6f), 7.0f);
        g.setColour (down ? cRed : (over ? cRedDim : Colour (0xff141416))); g.fillPath (box);
        g.setColour (cRed); g.strokePath (box, juce::PathStrokeType (1.2f));
    }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (14.0f); }
    juce::Font getPopupMenuFont() override { return font (13.0f, false); }
};

//==============================================================================
struct Content final : juce::Component, juce::ChangeListener, juce::Timer
{
    explicit Content (RipsawProcessor& p)
        : proc (p), grid (p), scope (p), meter (p), keys (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        setSize (kW, kH);
        setLookAndFeel (&lnf);
        lnf.setColour (juce::PopupMenu::backgroundColourId, Colour (0xff111113));
        lnf.setColour (juce::PopupMenu::textColourId, cWhite);
        lnf.setColour (juce::PopupMenu::highlightedBackgroundColourId, cRed);
        lnf.setColour (juce::PopupMenu::highlightedTextColourId, Colour (0xff000000));
        auto& s = p.apvts;
        using Row = std::vector<juce::Component*>;
        auto K = [&] (Row& row, const char* id, const char* label, bool big = false) { auto* c = all.add (new Ctl (s, id, label, big)); addAndMakeVisible (c); row.push_back (c); };
        auto C = [&] (Row& row, const char* id, const char* label) { auto* c = all.add (new Chooser (s, id, label)); addAndMakeVisible (c); row.push_back (c); };
        auto T = [&] (Row& row, const char* id, const char* label) { auto* c = all.add (new Toggle (s, id, label)); addAndMakeVisible (c); row.push_back (c); };

        K (rHead, "vel_sens", "VELOCITY"); K (rHead, "bend_range", "BEND"); K (rHead, "master_tune", "TUNE"); K (rHead, "out_gain", "OUTPUT");
        K (rRage, "rage", "RAGE", true);
        K (rMix, "synth_level", "BLADE"); K (rMix, "brk_level", "BREAK"); K (rMix, "loud", "LOUD");
        C (rGore, "gore_type", "TYPE"); K (rGore, "gore_drive", "DRIVE"); K (rGore, "gore_tone", "TONE"); K (rGore, "gore_cab", "CABINET");

        C (rOsc, "osc_wave", "WAVE"); C (rOsc, "osc_octave", "OCTAVE"); C (rOsc, "voice_mode", "VOICES"); K (rOsc, "osc_detune", "DETUNE"); K (rOsc, "osc_sync", "SCREAM");
        K (rOsc, "osc_sub", "SUB"); K (rOsc, "osc_noise", "NOISE"); K (rOsc, "glide", "GLIDE"); K (rOsc, "pitch_env", "DIVE"); K (rOsc, "pitch_time", "DIVE TIME");
        C (rFlt, "flt_type", "FILTER"); K (rFlt, "flt_cutoff", "CUTOFF"); K (rFlt, "flt_reso", "RESO"); K (rFlt, "flt_env", "ENV"); K (rFlt, "flt_decay", "ENV DECAY");
        K (rFlt, "wub_amt", "WUB"); C (rFlt, "wub_div", "WUB RATE"); C (rFlt, "wub_shape", "WUB SHAPE");
        K (rFlt, "amp_attack", "ATTACK"); K (rFlt, "amp_decay", "DECAY"); K (rFlt, "amp_sustain", "SUSTAIN"); K (rFlt, "amp_release", "RELEASE");

        C (rBrk1, "brk_run", "RUNS"); C (rBrk1, "brk_div", "RATE"); K (rBrk1, "brk_len", "LENGTH"); K (rBrk1, "brk_swing", "SWING"); K (rBrk1, "brk_chaos", "CHAOS");
        K (rBrk1, "brk_drive", "DRIVE"); K (rBrk1, "brk_crush", "CRUSH"); K (rBrk1, "pump", "PUMP");
        K (rBrk2, "kick_tune", "KICK TUNE"); K (rBrk2, "kick_decay", "DECAY"); K (rBrk2, "kick_drive", "DRIVE"); K (rBrk2, "snare_tune", "SNR TUNE"); K (rBrk2, "snare_snap", "SNAP");
        K (rBrk2, "snare_decay", "DECAY"); K (rBrk2, "hat_tone", "HAT TONE"); K (rBrk2, "hat_decay", "DECAY");

        T (rGl, "gl_on", "GLITCH"); C (rGl, "gl_div", "RATE"); K (rGl, "gl_prob", "CHANCE"); K (rGl, "gl_mix", "MIX");
        K (rCrush, "crush_bits", "BITS"); K (rCrush, "crush_rate", "RATE");
        T (rEcho, "echo_on", "ECHO"); K (rEcho, "echo_mix", "MIX"); C (rEcho, "echo_div", "TIME"); K (rEcho, "echo_fb", "FEEDBACK");
        T (rHall, "rev_on", "HALL"); K (rHall, "rev_mix", "MIX"); K (rHall, "rev_decay", "DECAY"); K (rHall, "rev_size", "SIZE");
        T (rLim, "lim_on", "LIMIT");

        addAndMakeVisible (grid); addAndMakeVisible (scope); addAndMakeVisible (meter);
        keys.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, Colour (0xffdcdcdc));
        keys.setColour (juce::MidiKeyboardComponent::blackNoteColourId, Colour (0xff0a0a0a));
        keys.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, cRed.withAlpha (0.85f));
        keys.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, cRed.withAlpha (0.3f));
        keys.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, Colour (0xff000000));
        keys.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
        keys.setAvailableRange (24, 96); keys.setKeyWidth (1068.0f / 43.0f); keys.setWantsKeyboardFocus (false);
        addAndMakeVisible (keys);

        for (auto* b : { &prev, &next, &presetBtn }) { addAndMakeVisible (*b); b->setColour (juce::TextButton::textColourOffId, cWhite); b->setColour (juce::TextButton::textColourOnId, cWhite); }
        prev.setButtonText ("<"); next.setButtonText (">");
        prev.onClick = [this] { proc.presets.step (-1); }; next.onClick = [this] { proc.presets.step (1); };
        presetBtn.onClick = [this] { showPresetMenu(); };
        proc.presets.addChangeListener (this);
        changeListenerCallback (nullptr);
        layout();
        startTimerHz (30);
    }
    ~Content() override { proc.presets.removeChangeListener (this); setLookAndFeel (nullptr); }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { presetBtn.setButtonText (proc.presets.getCurrentName().toUpperCase()); }
    void timerCallback() override { grid.tick(); scope.tick(); meter.tick(); }

    static void place (juce::Rectangle<int> area, const std::vector<juce::Component*>& row)
    {
        const float w = (float) area.getWidth() / (float) row.size();
        for (size_t i = 0; i < row.size(); ++i)
            row[i]->setBounds (juce::Rectangle<float> ((float) area.getX() + w * (float) i, (float) area.getY(), w, (float) area.getHeight()).toNearestInt().reduced (2, 0));
    }
    // panel rectangles, shared by layout() and paint()
    const juce::Rectangle<int> pMix { 16, 70, 330, 124 }, pGore { 354, 70, 300, 124 }, pScope { 662, 70, 422, 124 }, pBlade { 16, 202, 1068, 178 },
                               pBreak { 16, 388, 1068, 196 }, pGl { 16, 592, 262, 98 }, pCrush { 286, 592, 132, 98 }, pEcho { 426, 592, 262, 98 }, pHall { 696, 592, 262, 98 }, pLim { 966, 592, 118, 98 };
    void layout()
    {
        prev.setBounds (330, 16, 32, 32); presetBtn.setBounds (366, 16, 300, 32); next.setBounds (670, 16, 32, 32);
        place ({ 790, 6, 250, 54 }, rHead); meter.setBounds (1056, 10, 22, 44);
        place (pMix.withTrimmedTop (22).withWidth (120).reduced (4, 2), rRage); place (pMix.withTrimmedTop (36).withTrimmedLeft (124).reduced (6, 8), rMix);
        place (pGore.withTrimmedTop (36).reduced (8, 8), rGore);
        scope.setBounds (pScope);
        place (pBlade.withTrimmedTop (22).withHeight (76).reduced (8, 2), rOsc);
        place (pBlade.withTrimmedTop (100).withHeight (76).reduced (8, 2), rFlt);
        grid.setBounds (pBreak.getX() + 6, pBreak.getY() + 28, 596, 160);
        place ({ pBreak.getX() + 618, pBreak.getY() + 26, 444, 80 }, rBrk1); place ({ pBreak.getX() + 618, pBreak.getY() + 110, 444, 80 }, rBrk2);
        place (pGl.withTrimmedTop (24).reduced (6, 2), rGl); place (pCrush.withTrimmedTop (24).reduced (6, 2), rCrush);
        place (pEcho.withTrimmedTop (24).reduced (6, 2), rEcho); place (pHall.withTrimmedTop (24).reduced (6, 2), rHall); place (pLim.withTrimmedTop (24).reduced (10, 2), rLim);
        keys.setBounds (16, 698, 1068, 70);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (cBg);
        g.setGradientFill (juce::ColourGradient (cRed.withAlpha (0.10f), 0.0f, 0.0f, juce::Colours::transparentBlack, 0.0f, 260.0f, false)); g.fillRect (0, 0, kW, 260);

        // the logo: the name with a row of teeth under it
        g.setColour (cRed); g.setFont (font (40.0f)); g.drawText ("RIPSAW", 18, 4, 220, 42, juce::Justification::centredLeft);
        juce::Path saw; saw.startNewSubPath (20.0f, 47.0f); saw.lineTo (244.0f, 47.0f);
        for (int i = 15; i >= 0; --i) { const float x = 20.0f + (float) i * 14.0f; saw.lineTo (x + 14.0f, 58.0f); saw.lineTo (x, 47.0f + 0.01f); }
        saw.closeSubPath(); g.setColour (cWhite); g.fillPath (saw);
        g.setColour (cGrey); g.setFont (font (10.5f)); g.drawText ("BREAKCORE ENGINE", 250, 44, 160, 14, juce::Justification::centredLeft);

        auto panel = [&g] (juce::Rectangle<int> ri, const char* title, const char* note)
        {
            const auto r = ri.toFloat();
            const auto box = cut (r, 12.0f);
            g.setColour (cPanel); g.fillPath (box);
            g.setColour (cLine); g.strokePath (box, juce::PathStrokeType (1.0f));
            const float tw = (float) juce::GlyphArrangement::getStringWidthInt (font (13.0f), title) + 26.0f;
            juce::Path tab; tab.startNewSubPath (r.getX() + 12.0f, r.getY()); tab.lineTo (r.getX() + tw + 12.0f, r.getY()); tab.lineTo (r.getX() + tw, r.getY() + 18.0f);
            tab.lineTo (r.getX(), r.getY() + 18.0f); tab.lineTo (r.getX(), r.getY() + 12.0f); tab.closeSubPath();
            g.setColour (cRed); g.fillPath (tab);
            g.setColour (Colour (0xff000000)); g.setFont (font (13.0f)); g.drawText (title, (int) r.getX() + 10, (int) r.getY() + 1, (int) tw, 16, juce::Justification::centredLeft);
            g.setColour (cGrey.withAlpha (0.8f)); g.setFont (font (10.5f, false)); g.drawText (note, (int) (r.getX() + tw) + 18, (int) r.getY() + 3, (int) (r.getWidth() - tw) - 30, 14, juce::Justification::centredLeft);
        };
        panel (pMix, "RAGE", "pushes every drive at once");
        panel (pGore, "GORE", "one amp for the whole chord");
        panel (pBlade, "BLADE", "the synth: three saws per voice, a sync scream, a filter that can wub in time");
        panel (pBreak, "BREAK", "click a step to change it, right-click to clear, drag to paint");
        panel (pGl, "GLITCH", "bottom lane"); panel (pCrush, "CRUSH", ""); panel (pEcho, "ECHO", ""); panel (pHall, "HALL", ""); panel (pLim, "OUT", "");

        // scanlines over everything painted here
        g.setColour (Colour (0xff000000).withAlpha (0.16f));
        for (int y = 0; y < kH; y += 3) g.fillRect (0, y, kW, 1);
    }

    void showPresetMenu()
    {
        juce::PopupMenu m;
        juce::StringArray cats;
        auto& pm = proc.presets;
        for (int i = 0; i < pm.getNumFactory(); ++i) cats.addIfNotAlreadyThere (pm.getFactoryCategory (i));
        for (auto& c : cats)
        {
            juce::PopupMenu sub;
            for (int i = 0; i < pm.getNumFactory(); ++i)
                if (pm.getFactoryCategory (i) == c) sub.addItem (1 + i, pm.getFactoryName (i), true, i == pm.getCurrentFactoryIndex());
            m.addSubMenu (c, sub);
        }
        const auto users = pm.getUserPresetNames();
        if (! users.isEmpty())
        {
            juce::PopupMenu sub;
            for (int i = 0; i < users.size(); ++i) sub.addItem (1000 + i, users[i]);
            m.addSubMenu ("My presets", sub);
        }
        m.addSeparator();
        m.addItem (900, "Save as...");
        m.addItem (901, "Open my presets folder");
        juce::Component::SafePointer<Content> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn), [safe, users] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            auto& pm = safe->proc.presets;
            if (r == 900) safe->saveDialog();
            else if (r == 901) { auto d = PresetManager::getUserDirectory(); d.createDirectory(); d.revealToUser(); }
            else if (r >= 1000) pm.loadUser (users[r - 1000]);
            else pm.loadFactory (r - 1);
        });
    }
    void saveDialog()
    {
        auto* w = new juce::AlertWindow ("Save preset", "Name it:", juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("name", proc.presets.getCurrentName());
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<Content> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
        {
            const auto name = w->getTextEditorContents ("name").trim();
            if (safe != nullptr && r == 1 && name.isNotEmpty()) safe->proc.presets.saveUser (name);
        }), true);
    }

    RipsawProcessor& proc;
    FlatButtons lnf;
    juce::OwnedArray<juce::Component> all;
    std::vector<juce::Component*> rHead, rRage, rMix, rGore, rOsc, rFlt, rBrk1, rBrk2, rGl, rCrush, rEcho, rHall, rLim;
    StepGrid grid;
    Scope scope;
    Meter meter;
    juce::MidiKeyboardComponent keys;
    juce::TextButton prev, next, presetBtn;
};

struct Editor final : juce::AudioProcessorEditor
{
    explicit Editor (RipsawProcessor& p) : juce::AudioProcessorEditor (p), proc (p), content (p)
    {
        addAndMakeVisible (content);
        setResizable (true, true);
        getConstrainer()->setFixedAspectRatio ((double) kW / (double) kH);
        setResizeLimits (kW * 3 / 4, kH * 3 / 4, kW * 2, kH * 2);
        const int w = p.editorWidth.load();
        setSize (w >= kW * 3 / 4 ? w : kW, w >= kW * 3 / 4 ? (int) std::lround (w * (double) kH / kW) : kH);
    }
    void resized() override
    {
        content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) kW, (float) getHeight() / (float) kH));
        content.setTopLeftPosition (0, 0);
        proc.editorWidth = getWidth(); proc.editorHeight = getHeight();
    }
    void paint (juce::Graphics& g) override { g.fillAll (cBg); }
    RipsawProcessor& proc;
    Content content;
};
} // namespace

juce::AudioProcessorEditor* createRipsawEditor (RipsawProcessor& p) { return new Editor (p); }

} // namespace rs
