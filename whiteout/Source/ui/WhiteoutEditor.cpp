// The WHITEOUT editor: snow, with one loud colour in it.
//   header   preset, play settings, output
//   SNOW     the synth, and the scope
//   FLURRY   the arp lane and the gate lane, sixteen steps each
//   SPACE    chorus, echo, reverb   ->   PUMP   ->   BLOWOUT: the order the sound travels in
#include "../PluginEditor.h"

namespace wo
{
namespace
{
using juce::Colour;
constexpr int kW = 1100, kH = 742;

const Colour cBg (0xfff1f4f9), cPanel (0xfffcfdff), cLine (0xffd3dae6), cPink (0xffff2e88), cPinkPale (0xffffd3e6), cInk (0xff15171c), cGrey (0xff768091), cIce (0xff1f9cf0);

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
        g.setColour (cPink); g.strokePath (val, juce::PathStrokeType (w));
        const float kr = r - w - 3.0f;
        g.setColour (isMouseOverOrDragging() ? Colour (0xffeef2f8) : Colour (0xffffffff)); g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
        g.setColour (cLine); g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.0f);
        juce::Path p; p.addRectangle (-1.25f, -kr, 2.5f, kr * 0.7f);
        g.setColour (cInk); g.fillPath (p, juce::AffineTransform::rotation (a).translated (c.x, c.y));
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
        g.setColour (live ? cInk : (knob.big ? cPink : cGrey));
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
        g.setColour (isMouseOver() ? cPinkPale : Colour (0xffffffff)); g.fillPath (box);
        g.setColour (cPink); g.strokePath (box, juce::PathStrokeType (1.2f));
        g.setColour (cInk); g.setFont (font (11.5f));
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
        g.setColour (on() ? cPink : Colour (0xffffffff)); g.fillPath (box);
        g.setColour (on() ? cPink : cGrey.withAlpha (0.6f)); g.strokePath (box, juce::PathStrokeType (1.2f));
        g.setColour (on() ? Colour (0xffffffff) : cGrey); g.setFont (font (12.0f));
        g.drawFittedText (name, getLocalBounds().reduced (6, 0), juce::Justification::centred, 1, 0.6f);
    }
    void mouseDown (const juce::MouseEvent&) override { att.setValueAsCompleteGesture (on() ? 0.0f : 1.0f); }
    juce::RangedAudioParameter& param;
    juce::String name;
    juce::ParameterAttachment att;
};

//==============================================================================
/// Two lanes of sixteen steps: what the arp plays, and where the gate is open. Click cycles, right-click clears, drag paints.
struct StepGrid final : juce::Component
{
    StepGrid (WhiteoutProcessor& p) : proc (p)
    {
        for (int l = 0; l < kNumLanes; ++l)
            for (int s = 0; s < kSteps; ++s) par[l][s] = p.apvts.getParameter (laneParamId (l, s));
        len = p.apvts.getParameter ("arp_len"); arpOn = p.apvts.getParameter ("arp_on"); gateOn = p.apvts.getParameter ("gate_on");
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
        const float x0 = 52.0f, gap = 10.0f;
        const float cw = ((float) getWidth() - x0) / (float) kSteps, ch = ((float) getHeight() - gap) / (float) kNumLanes;
        return { x0 + cw * (float) s, (ch + gap) * (float) l, cw, ch };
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
        const int st = proc.getViz().step.load(), gs = proc.getViz().gateStep.load();
        uint32_t h = 0; for (int l = 0; l < kNumLanes; ++l) for (int s = 0; s < kSteps; ++s) h = h * 7u + (uint32_t) value (l, s);
        h = h * 31u + (uint32_t) std::lround (len->convertFrom0to1 (len->getValue())) + (arpOn->getValue() > 0.5f ? 97u : 0u) + (gateOn->getValue() > 0.5f ? 193u : 0u);
        if (st != lastStep || gs != lastGate || h != lastHash) { lastStep = st; lastGate = gs; lastHash = h; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        static const char* names[kNumLanes] = { "ARP", "GATE" };
        static const char* arp[] = { "", "", "+8", "-8", "x2" };
        const int n = (int) std::lround (len->convertFrom0to1 (len->getValue()));
        const bool on[kNumLanes] = { arpOn->getValue() > 0.5f, gateOn->getValue() > 0.5f };
        for (int l = 0; l < kNumLanes; ++l)
        {
            g.setColour (on[l] ? cInk : cGrey.withAlpha (0.6f)); g.setFont (font (11.5f));
            g.drawText (names[l], juce::Rectangle<float> (0.0f, cell (l, 0).getY(), 46.0f, cell (l, 0).getHeight()), juce::Justification::centredRight);
            for (int s = 0; s < kSteps; ++s)
            {
                const auto c = cell (l, s).reduced (1.5f, 0.0f);
                const bool live = on[l] && (l == LaneGate || s < n), now = live && s == (l == LaneArp ? lastStep : lastGate);
                const int v = value (l, s);
                g.setColour (Colour (s % 4 == 0 ? 0xffdbe2ed : 0xffe9edf4).withAlpha (live ? 1.0f : 0.5f)); g.fillRect (c);
                const float al = live ? 1.0f : 0.3f;
                const auto in = c.reduced (3.0f);
                if (l == LaneArp && v != ARest)
                {
                    g.setColour (cPink.withAlpha (al));
                    if (v == ANote) g.fillRect (in.withTrimmedTop (in.getHeight() * 0.33f).withTrimmedBottom (in.getHeight() * 0.33f));
                    else if (v == AUp) g.fillRect (in.withTrimmedBottom (in.getHeight() * 0.66f));
                    else if (v == ADown) g.fillRect (in.withTrimmedTop (in.getHeight() * 0.66f));
                    else { g.fillRect (in.withTrimmedRight (in.getWidth() * 0.55f)); g.fillRect (in.withTrimmedLeft (in.getWidth() * 0.55f)); }
                    if (v != ANote) { g.setColour ((v == ARatchet ? Colour (0xffffffff) : cInk).withAlpha (al)); g.setFont (font (10.5f)); g.drawText (arp[v], v == AUp ? in.withTrimmedTop (in.getHeight() * 0.3f) : (v == ADown ? in.withTrimmedBottom (in.getHeight() * 0.3f) : in), juce::Justification::centred); }
                }
                if (l == LaneGate && v != GShut) { g.setColour (cIce.withAlpha (al)); g.fillRect (v == GHalf ? in.withTrimmedRight (in.getWidth() * 0.5f) : in); }
                if (now) { g.setColour (cInk); g.drawRect (c, 2.0f); }
            }
        }
    }
    WhiteoutProcessor& proc;
    juce::RangedAudioParameter* par[kNumLanes][kSteps] {};
    juce::RangedAudioParameter *len = nullptr, *arpOn = nullptr, *gateOn = nullptr;
    int paintLane = -1, paintValue = 0, lastStep = -2, lastGate = -2;
    uint32_t lastHash = 0;
};

//==============================================================================
/// What is coming out, with the pump and gate drawn as the white that eats it, and the three squash bands.
struct Scope final : juce::Component
{
    explicit Scope (WhiteoutProcessor& p) : proc (p) { juce::Random r (5); for (auto& f : flake) f = { r.nextFloat(), r.nextFloat(), 0.5f + r.nextFloat() }; }
    void tick()
    {
        auto& v = proc.getViz();
        const int pos = v.scopePos.load();
        for (int i = 0; i < kScope; ++i) buf[i] = v.scope[(pos + i) % kScope].load (std::memory_order_relaxed);
        duck += 0.5f * (1.0f - v.pump.load() * v.gate.load() - duck);
        level += 0.3f * (std::max (v.outL.load(), v.outR.load()) - level);
        for (auto& f : flake) { f.y += 0.004f * f.s * (1.0f + 6.0f * level); f.x += 0.0015f * std::sin (f.y * 20.0f + f.s * 9.0f); if (f.y > 1.0f) { f.y -= 1.0f; } }
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (Colour (0xff15171c)); g.fillRect (b);
        g.setColour (Colour (0xffffffff).withAlpha (0.55f));
        for (auto& f : flake) { const float s = 1.2f + 1.6f * f.s; g.fillEllipse (b.getX() + frac01 (f.x) * b.getWidth(), b.getY() + f.y * b.getHeight(), s, s); }
        juce::Path p;
        for (int i = 0; i < kScope; ++i)
        {
            const float x = b.getX() + b.getWidth() * (float) i / (float) (kScope - 1), y = b.getCentreY() - juce::jlimit (-1.0f, 1.0f, buf[i]) * b.getHeight() * 0.44f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (cPink.withAlpha (0.3f)); g.strokePath (p, juce::PathStrokeType (5.0f));
        g.setColour (cPink.brighter (0.3f)); g.strokePath (p, juce::PathStrokeType (1.5f));
        // the pump: white closing in from both edges
        const float w = b.getWidth() * 0.5f * juce::jlimit (0.0f, 1.0f, duck) * 0.85f;
        g.setColour (Colour (0xffffffff).withAlpha (0.8f)); g.fillRect (b.withWidth (w)); g.fillRect (b.withLeft (b.getRight() - w));
        auto& v = proc.getViz();
        g.setFont (font (11.0f)); g.setColour (Colour (0xffffffff));
        g.drawText (juce::String (v.bpm.load(), 1) + " BPM", b.reduced (8.0f, 5.0f), juce::Justification::topLeft);
        g.drawText ("VOICES " + juce::String (v.voices.load()), b.reduced (8.0f, 5.0f), juce::Justification::topRight);
        static const char* bn[3] = { "LO", "MID", "HI" };
        for (int k = 0; k < 3; ++k)
        {   // squash: how far each band is being pulled, up (blue) or down (pink)
            const float db = juce::jlimit (-24.0f, 24.0f, juce::Decibels::gainToDecibels (v.band[k].load(), -60.0f));
            const auto r = juce::Rectangle<float> (b.getX() + 8.0f + (float) k * 34.0f, b.getBottom() - 34.0f, 30.0f, 28.0f);
            g.setColour (Colour (0xffffffff).withAlpha (0.18f)); g.fillRect (r);
            g.setColour (db >= 0.0f ? cIce : cPink);
            const float h = std::abs (db) / 24.0f * 14.0f;
            g.fillRect (r.getX(), db >= 0.0f ? r.getCentreY() - h : r.getCentreY(), r.getWidth(), h);
            g.setColour (Colour (0xffffffff)); g.setFont (font (9.5f)); g.drawText (bn[k], r, juce::Justification::centred);
        }
    }
    static float frac01 (float x) { return x - std::floor (x); }
    struct Flake { float x, y, s; };
    WhiteoutProcessor& proc;
    float buf[kScope] {}, duck = 0, level = 0;
    Flake flake[60];
};

struct Meter final : juce::Component
{
    explicit Meter (WhiteoutProcessor& p) : proc (p) {}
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
            g.setColour (db > -1.0f ? cIce : cPink); g.fillRect (r.withTop (r.getBottom() - r.getHeight() * (db + 48.0f) / 48.0f));
        }
        const float gr = juce::jlimit (0.0f, 1.0f, 1.0f - v.limiterGR.load());   // limiter working: a white bar from the top
        g.setColour (cInk); g.fillRect (18.0f, 0.0f, 3.0f, (float) getHeight() * std::min (1.0f, gr * 2.0f));
    }
    WhiteoutProcessor& proc;
};

struct FlatButtons final : juce::LookAndFeel_V4
{
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const Colour&, bool over, bool down) override
    {
        const auto box = cut (b.getLocalBounds().toFloat().reduced (0.6f), 7.0f);
        g.setColour (down ? cPink : (over ? cPinkPale : Colour (0xffffffff))); g.fillPath (box);
        g.setColour (cPink); g.strokePath (box, juce::PathStrokeType (1.2f));
    }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (14.0f); }
    juce::Font getPopupMenuFont() override { return font (13.0f, false); }
};

//==============================================================================
struct Content final : juce::Component, juce::ChangeListener, juce::Timer
{
    explicit Content (WhiteoutProcessor& p)
        : proc (p), grid (p), scope (p), meter (p), keys (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        setSize (kW, kH);
        setLookAndFeel (&lnf);
        lnf.setColour (juce::PopupMenu::backgroundColourId, Colour (0xffffffff));
        lnf.setColour (juce::PopupMenu::textColourId, cInk);
        lnf.setColour (juce::PopupMenu::highlightedBackgroundColourId, cPink);
        lnf.setColour (juce::PopupMenu::highlightedTextColourId, Colour (0xffffffff));
        auto& s = p.apvts;
        using Row = std::vector<juce::Component*>;
        auto K = [&] (Row& row, const char* id, const char* label, bool big = false) { auto* c = all.add (new Ctl (s, id, label, big)); addAndMakeVisible (c); row.push_back (c); };
        auto C = [&] (Row& row, const char* id, const char* label) { auto* c = all.add (new Chooser (s, id, label)); addAndMakeVisible (c); row.push_back (c); };
        auto T = [&] (Row& row, const char* id, const char* label) { auto* c = all.add (new Toggle (s, id, label)); addAndMakeVisible (c); row.push_back (c); };

        K (rHead, "vel_sens", "VELOCITY"); K (rHead, "bend_range", "BEND"); K (rHead, "master_tune", "TUNE"); K (rHead, "out_gain", "OUTPUT");
        C (rOsc, "osc_wave", "WAVE"); C (rOsc, "osc_octave", "OCTAVE"); C (rOsc, "voice_mode", "VOICES"); K (rOsc, "osc_detune", "DETUNE"); K (rOsc, "osc_width", "WIDTH"); K (rOsc, "osc_pw", "PULSE W");
        K (rOsc, "osc_layer", "LAYER"); K (rOsc, "osc_sub", "SUB"); K (rOsc, "osc_noise", "NOISE"); K (rOsc, "drift", "WOBBLE"); K (rOsc, "glide", "GLIDE");
        C (rFlt, "flt_type", "FILTER"); K (rFlt, "flt_cutoff", "CUTOFF"); K (rFlt, "flt_reso", "RESO"); K (rFlt, "flt_env", "ENV"); K (rFlt, "flt_decay", "ENV DECAY");
        K (rFlt, "amp_attack", "ATTACK"); K (rFlt, "amp_decay", "DECAY"); K (rFlt, "amp_sustain", "SUSTAIN"); K (rFlt, "amp_release", "RELEASE");

        T (rArp, "arp_on", "ARP"); C (rArp, "arp_mode", "MODE"); C (rArp, "arp_div", "RATE"); K (rArp, "arp_oct", "OCTAVES"); K (rArp, "arp_gate", "LENGTH");
        K (rArp, "arp_swing", "SWING"); K (rArp, "arp_len", "STEPS"); K (rArp, "arp_glitch", "GLITCH");
        T (rGate, "gate_on", "GATE"); C (rGate, "gate_div", "RATE"); K (rGate, "gate_depth", "DEPTH"); K (rGate, "gate_smooth", "SMOOTH");

        K (rSpace, "chorus", "CHORUS"); T (rSpace, "echo_on", "ECHO"); K (rSpace, "echo_mix", "MIX"); C (rSpace, "echo_div", "TIME"); K (rSpace, "echo_fb", "FEEDBACK");
        T (rSpace, "rev_on", "REVERB"); K (rSpace, "rev_mix", "MIX"); K (rSpace, "rev_decay", "DECAY"); K (rSpace, "rev_size", "SIZE"); K (rSpace, "rev_shimmer", "SHIMMER");
        K (rPump, "pump_amt", "PUMP", true); C (rPump2, "pump_div", "RATE"); K (rPump2, "pump_shape", "RELEASE");
        C (rBlow, "blow_type", "TYPE"); K (rBlow, "blow_drive", "DRIVE"); K (rBlow, "blow_tone", "TONE"); K (rBlow, "crush_bits", "BITS"); K (rBlow, "crush_rate", "RATE"); K (rBlow, "squash", "SQUASH");
        T (rBlow, "lim_on", "LIMIT");

        addAndMakeVisible (grid); addAndMakeVisible (scope); addAndMakeVisible (meter);
        keys.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, Colour (0xffffffff));
        keys.setColour (juce::MidiKeyboardComponent::blackNoteColourId, cInk);
        keys.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, cPink.withAlpha (0.85f));
        keys.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, cPink.withAlpha (0.25f));
        keys.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, cLine);
        keys.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
        keys.setAvailableRange (24, 96); keys.setKeyWidth (1068.0f / 43.0f); keys.setWantsKeyboardFocus (false);
        addAndMakeVisible (keys);

        for (auto* b : { &prev, &next, &presetBtn }) { addAndMakeVisible (*b); b->setColour (juce::TextButton::textColourOffId, cInk); b->setColour (juce::TextButton::textColourOnId, cInk); }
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
    const juce::Rectangle<int> pSnow { 16, 70, 730, 178 }, pScope { 754, 70, 330, 178 }, pFlurry { 16, 256, 1068, 164 },
                               pSpace { 16, 428, 700, 104 }, pPump { 724, 428, 360, 104 }, pBlow { 16, 540, 1068, 104 };
    void layout()
    {
        prev.setBounds (330, 16, 32, 32); presetBtn.setBounds (366, 16, 300, 32); next.setBounds (670, 16, 32, 32);
        place ({ 790, 6, 250, 54 }, rHead); meter.setBounds (1056, 10, 22, 44);
        place (pSnow.withTrimmedTop (22).withHeight (76).reduced (8, 2), rOsc);
        place (pSnow.withTrimmedTop (100).withHeight (76).reduced (8, 2), rFlt);
        scope.setBounds (pScope);
        grid.setBounds (pFlurry.getX() + 8, pFlurry.getY() + 30, 560, 122);
        place ({ pFlurry.getX() + 584, pFlurry.getY() + 22, 476, 70 }, rArp); place ({ pFlurry.getX() + 584, pFlurry.getY() + 92, 238, 70 }, rGate);
        place (pSpace.withTrimmedTop (24).reduced (8, 2), rSpace);
        place (pPump.withTrimmedTop (20).withWidth (110).reduced (6, 2), rPump); place (pPump.withTrimmedTop (30).withTrimmedLeft (114).withWidth (150).reduced (4, 4), rPump2);
        place (pBlow.withTrimmedTop (24).withWidth (560).reduced (8, 2), rBlow);
        keys.setBounds (16, 652, 1068, 78);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (cBg);
        juce::Random r (3);
        for (int i = 0; i < 260; ++i)
        {   // snow on the faceplate, heavier towards the top
            const float y = r.nextFloat(); const float s = 1.0f + 2.5f * r.nextFloat();
            g.setColour (Colour (0xffffffff).withAlpha (0.9f)); g.fillEllipse (r.nextFloat() * (float) kW, y * y * (float) kH, s, s);
        }
        // the logo: the name, over-exposed
        g.setColour (cPink.withAlpha (0.25f)); g.setFont (font (40.0f)); g.drawText ("WHITEOUT", 21, 6, 260, 42, juce::Justification::centredLeft);
        g.setColour (cInk); g.drawText ("WHITEOUT", 18, 4, 260, 42, juce::Justification::centredLeft);
        g.setColour (cPink); g.fillRect (20, 47, 214, 4);
        g.setColour (cGrey); g.setFont (font (10.5f)); g.drawText ("BLOWN-OUT LEADS", 20, 52, 200, 12, juce::Justification::centredLeft);

        auto panel = [&g] (juce::Rectangle<int> ri, const char* title, const char* note, Colour tabCol)
        {
            const auto r = ri.toFloat();
            const auto box = cut (r, 12.0f);
            g.setColour (Colour (0xff9aa6b8).withAlpha (0.25f)); g.fillPath (box, juce::AffineTransform::translation (0.0f, 3.0f));
            g.setColour (cPanel); g.fillPath (box);
            g.setColour (cLine); g.strokePath (box, juce::PathStrokeType (1.0f));
            const float tw = (float) juce::GlyphArrangement::getStringWidthInt (font (13.0f), title) + 26.0f;
            juce::Path tab; tab.startNewSubPath (r.getX() + 12.0f, r.getY()); tab.lineTo (r.getX() + tw + 12.0f, r.getY()); tab.lineTo (r.getX() + tw, r.getY() + 18.0f);
            tab.lineTo (r.getX(), r.getY() + 18.0f); tab.lineTo (r.getX(), r.getY() + 12.0f); tab.closeSubPath();
            g.setColour (tabCol); g.fillPath (tab);
            g.setColour (Colour (0xffffffff)); g.setFont (font (13.0f)); g.drawText (title, (int) r.getX() + 10, (int) r.getY() + 1, (int) tw, 16, juce::Justification::centredLeft);
            g.setColour (cGrey); g.setFont (font (10.5f, false)); g.drawText (note, (int) (r.getX() + tw) + 18, (int) r.getY() + 3, (int) (r.getWidth() - tw) - 30, 14, juce::Justification::centredLeft);
        };
        panel (pSnow, "SNOW", "the synth: seven saws a voice, a pulse, or a 4-bit chip triangle", cInk);
        panel (pFlurry, "FLURRY", "arp and gate: click a step to change it, right-click to clear, drag to paint", cInk);
        panel (pSpace, "1  SPACE", "first the sound is drowned ...", cIce);
        panel (pPump, "2  PUMP", "... then the whole wash ducks on the beat ...", cIce);
        panel (pBlow, "3  BLOWOUT", "... then all of it, tails included, is crushed", cPink);

        // the path the sound takes, written out
        const auto f = pBlow.withTrimmedLeft (590).withTrimmedTop (30).reduced (10, 6);
        g.setColour (cGrey); g.setFont (font (11.0f, false));
        g.drawFittedText ("Reverb before distortion is the whole trick: the tail gets pumped, gated and clipped along with the notes, so it "
                          "breathes and smears instead of sitting politely behind them. SQUASH then drags every quiet detail up to the front.",
                          f, juce::Justification::centredLeft, 5, 1.0f);
        g.setColour (cGrey); g.setFont (font (10.5f, false));
        g.drawFittedText ("Ducks in time with the song. No kick drum needed.", pPump.withTrimmedLeft (272).withTrimmedTop (28).reduced (6, 8), juce::Justification::centredLeft, 4, 1.0f);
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

    WhiteoutProcessor& proc;
    FlatButtons lnf;
    juce::OwnedArray<juce::Component> all;
    std::vector<juce::Component*> rHead, rOsc, rFlt, rArp, rGate, rSpace, rPump, rPump2, rBlow;
    StepGrid grid;
    Scope scope;
    Meter meter;
    juce::MidiKeyboardComponent keys;
    juce::TextButton prev, next, presetBtn;
};

struct Editor final : juce::AudioProcessorEditor
{
    explicit Editor (WhiteoutProcessor& p) : juce::AudioProcessorEditor (p), proc (p), content (p)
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
    WhiteoutProcessor& proc;
    Content content;
};
} // namespace

juce::AudioProcessorEditor* createWhiteoutEditor (WhiteoutProcessor& p) { return new Editor (p); }

} // namespace wo
