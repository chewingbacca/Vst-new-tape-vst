// The PB&J editor: one window drawn as a sandwich on a picnic cloth.
//   top slice     the mix of the three layers and the live cross-section
//   jelly         the pad
//   jam           the step groove
//   peanut butter the bass
//   bottom slice  the bread controls (how the layers act on each other) and the plate (echo, room)
#include "../PluginEditor.h"

namespace pbj
{
namespace
{
using juce::Colour;
constexpr int kW = 1040, kH = 736;

struct Scheme { Colour knob, arc, text; };
const Colour cInk (0xff3b2410), cCream (0xfffff4dc), cCloth (0xfff7ecd8), cCheck (0xffd9534f);
const Colour cBread (0xffecca88), cBreadIn (0xfff6e2b5), cCrust (0xffa86f34);
const Colour cPb (0xffc98f4a), cPbDark (0xff9a6528), cJelly (0xff7a2a8f), cJellyHi (0xffb04fc4), cJam (0xffb3243f), cJamDark (0xff7c1430), cSeed (0xffffd98a);
const Scheme sBread { Colour (0xff8a5a2b), Colour (0xfffff1cf), cInk };
const Scheme sJelly { Colour (0xff4a1759), Colour (0xfff9c0ff), Colour (0xfffff0ff) };
const Scheme sJam   { Colour (0xff660d25), cSeed, Colour (0xfffff3da) };
const Scheme sPb    { Colour (0xff75491b), Colour (0xffffe9b5), cInk };
const Scheme sCloth { Colour (0xff8a5a2b), cJam, cInk };

juce::Font font (float h, bool bold = true) { return juce::Font (juce::FontOptions().withHeight (h).withStyle (bold ? "Bold" : "Regular")); }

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
        juce::Path track; track.addCentredArc (c.x, c.y, r - 2.0f, r - 2.0f, 0.0f, a0, a1, true);
        g.setColour (scheme.knob.withAlpha (0.35f));
        g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path val; val.addCentredArc (c.x, c.y, r - 2.0f, r - 2.0f, 0.0f, std::min (from, a), std::max (from, a), true);
        g.setColour (scheme.arc);
        g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float kr = r - 6.5f;
        g.setColour (scheme.knob.darker (0.25f)); g.fillEllipse (c.x - kr, c.y - kr + 1.5f, kr * 2.0f, kr * 2.0f);
        g.setColour (isMouseOverOrDragging() ? scheme.knob.brighter (0.18f) : scheme.knob); g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.13f)); g.fillEllipse (c.x - kr * 0.72f, c.y - kr * 0.85f, kr * 1.1f, kr * 0.8f);
        juce::Path p; p.addRoundedRectangle (-1.6f, -kr + 2.0f, 3.2f, kr * 0.55f, 1.6f);
        g.setColour (scheme.arc); g.fillPath (p, juce::AffineTransform::rotation (a).translated (c.x, c.y));
    }
    void mouseEnter (const juce::MouseEvent& e) override { juce::Slider::mouseEnter (e); if (auto* p = getParentComponent()) p->repaint(); }
    void mouseExit (const juce::MouseEvent& e) override { juce::Slider::mouseExit (e); if (auto* p = getParentComponent()) p->repaint(); }
    Scheme scheme = sBread;
    bool bipolar = false;
};

/// A knob with its name underneath; the name turns into the value while you touch it.
struct Ctl final : juce::Component
{
    Ctl (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String label, Scheme sc, float labelH = 13.0f)
        : name (std::move (label)), labelHeight (labelH)
    {
        knob.scheme = sc;
        if (auto* info = findParam (id)) knob.bipolar = info->min < 0.0f;
        addAndMakeVisible (knob);
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, knob);
        knob.onValueChange = [this] { repaint(); };
        knob.onDragStart = [this] { repaint(); }; knob.onDragEnd = [this] { repaint(); };
    }
    void resized() override { knob.setBounds (getLocalBounds().withTrimmedBottom ((int) labelHeight + 1)); }
    void paint (juce::Graphics& g) override
    {
        const bool live = knob.isMouseOverOrDragging();
        g.setColour (knob.scheme.text.withAlpha (live ? 1.0f : 0.85f));
        g.setFont (font (labelHeight - 2.0f, true));
        g.drawFittedText (live ? knob.getTextFromValue (knob.getValue()) : name, getLocalBounds().removeFromBottom ((int) labelHeight + 2), juce::Justification::centred, 1, 0.7f);
    }
    Knob knob;
    juce::String name;
    float labelHeight;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

/// A pill showing a choice; click for the list, wheel to step.
struct Chooser final : juce::Component
{
    Chooser (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String label, Scheme sc)
        : param (*s.getParameter (id)), name (std::move (label)), scheme (sc), att (param, [this] (float) { repaint(); })
    { att.sendInitialUpdate(); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    int index() const { return (int) std::lround (param.convertFrom0to1 (param.getValue())); }
    int count() const { return (int) std::lround (param.getNormalisableRange().end) + 1; }
    void set (int i) { att.setValueAsCompleteGesture ((float) juce::jlimit (0, count() - 1, i)); }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        auto lab = b.removeFromBottom (15.0f);
        auto pill = b.withSizeKeepingCentre (b.getWidth() - 6.0f, 24.0f);
        g.setColour (scheme.knob.withAlpha (isMouseOver() ? 1.0f : 0.88f)); g.fillRoundedRectangle (pill, 12.0f);
        g.setColour (scheme.arc); g.setFont (font (12.0f));
        g.drawFittedText (param.getCurrentValueAsText(), pill.toNearestInt().reduced (5, 0), juce::Justification::centred, 1, 0.6f);
        g.setColour (scheme.text.withAlpha (0.85f)); g.setFont (font (11.0f));
        g.drawFittedText (name, lab.toNearestInt(), juce::Justification::centred, 1, 0.7f);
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
    Scheme scheme;
    juce::ParameterAttachment att;
};

/// A lit pill for a switch.
struct Toggle final : juce::Component
{
    Toggle (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String label, Scheme sc)
        : param (*s.getParameter (id)), name (std::move (label)), scheme (sc), att (param, [this] (float) { repaint(); })
    { att.sendInitialUpdate(); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    bool on() const { return param.getValue() > 0.5f; }
    void paint (juce::Graphics& g) override
    {
        const auto pill = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth() - 6.0f, 26.0f);
        g.setColour (on() ? scheme.arc : scheme.knob.withAlpha (0.45f)); g.fillRoundedRectangle (pill, 13.0f);
        g.setColour (scheme.knob); g.drawRoundedRectangle (pill, 13.0f, 1.5f);
        g.setColour (on() ? scheme.knob.darker (0.3f) : scheme.arc.withAlpha (0.8f)); g.setFont (font (12.0f));
        g.drawFittedText (name, pill.toNearestInt().reduced (4, 0), juce::Justification::centred, 1, 0.7f);
    }
    void mouseDown (const juce::MouseEvent&) override { att.setValueAsCompleteGesture (on() ? 0.0f : 1.0f); }
    juce::RangedAudioParameter& param;
    juce::String name;
    Scheme scheme;
    juce::ParameterAttachment att;
};

//==============================================================================
/// The jam: three lanes of sixteen steps. Click cycles a step, right-click clears it, drag paints.
struct StepGrid final : juce::Component
{
    StepGrid (PbjProcessor& p) : proc (p)
    {
        for (int l = 0; l < kNumLanes; ++l)
            for (int s = 0; s < kSteps; ++s) par[l][s] = p.apvts.getParameter (laneParamId (l, s));
        len = p.apvts.getParameter ("jam_len"); on = p.apvts.getParameter ("jam_on");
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
        const float x0 = 62.0f, cw = ((float) getWidth() - x0) / (float) kSteps, ch = (float) getHeight() / (float) kNumLanes;
        return { x0 + cw * (float) s, ch * (float) l, cw, ch };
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
        uint32_t h = 0; for (int l = 0; l < kNumLanes; ++l) for (int s = 0; s < kSteps; ++s) h = h * 5u + (uint32_t) value (l, s);
        h = h * 31u + (uint32_t) std::lround (len->convertFrom0to1 (len->getValue())) + (on->getValue() > 0.5f ? 97u : 0u);
        if (st != lastStep || h != lastHash) { lastStep = st; lastHash = h; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        static const char* names[kNumLanes] = { "PB", "JELLY", "CRUMBS" };
        static const Colour col[kNumLanes] = { Colour (0xffe6ab5e), Colour (0xffc76bdc), cSeed };
        const int n = (int) std::lround (len->convertFrom0to1 (len->getValue()));
        const bool jamOn = on->getValue() > 0.5f;
        for (int l = 0; l < kNumLanes; ++l)
        {
            g.setColour (col[l].withAlpha (jamOn ? 1.0f : 0.5f)); g.setFont (font (11.5f));
            g.drawText (names[l], juce::Rectangle<float> (0.0f, cell (l, 0).getY(), 58.0f, cell (l, 0).getHeight()), juce::Justification::centredRight);
            for (int s = 0; s < kSteps; ++s)
            {
                const auto c = cell (l, s).reduced (2.0f, 3.0f);
                const bool live = s < n && jamOn, now = live && s == lastStep;
                const int v = value (l, s);
                g.setColour (Colour (0xff3a0613).withAlpha (live ? (s % 4 == 0 ? 0.62f : 0.42f) : 0.2f)); g.fillRoundedRectangle (c, 6.0f);
                if (now) { g.setColour (cCream.withAlpha (0.9f)); g.drawRoundedRectangle (c, 6.0f, 1.8f); }
                if (v == 0) continue;
                const auto k = col[l].withAlpha (live ? 1.0f : 0.3f);
                g.setColour (now ? k.brighter (0.5f) : k);
                const auto in = c.reduced (3.5f, 4.0f);
                if (l == LanePB)
                {
                    if (v == PbTie) g.fillRoundedRectangle (in.withSizeKeepingCentre (c.getWidth() + 2.0f, 6.0f), 3.0f);
                    else
                    {
                        g.fillRoundedRectangle (v == PbAccent ? in : in.withTrimmedTop (in.getHeight() * 0.3f), 4.0f);
                        g.setColour (cJamDark.withAlpha (live ? 0.9f : 0.3f)); g.setFont (font (11.0f));
                        if (v == PbAccent) g.drawText ("!", in, juce::Justification::centred);
                        if (v == PbOctave) g.drawText ("8", in.withTrimmedTop (in.getHeight() * 0.3f), juce::Justification::centred);
                    }
                }
                else if (l == LaneJelly)
                {
                    g.fillRoundedRectangle (in, 8.0f);
                    if (v == JAccent) { g.setColour (juce::Colours::white.withAlpha (live ? 0.85f : 0.3f)); g.fillEllipse (in.withSizeKeepingCentre (7.0f, 7.0f)); }
                }
                else
                {
                    const auto m = in.getCentre();
                    if (v == CSeed) g.fillEllipse (m.x - 3.0f, m.y - 3.0f, 6.0f, 6.0f);
                    if (v == CCrunch) for (int i = 0; i < 4; ++i) g.fillEllipse (m.x - 2.5f + (i % 2 ? 5.0f : -5.0f), m.y - 2.5f + (i / 2 ? 4.5f : -4.5f), 5.0f, 5.0f);
                    if (v == CThump) g.fillEllipse (m.x - 9.0f, m.y - 9.0f, 18.0f, 18.0f);
                }
            }
        }
    }
    PbjProcessor& proc;
    juce::RangedAudioParameter* par[kNumLanes][kSteps] {};
    juce::RangedAudioParameter *len = nullptr, *on = nullptr;
    int paintLane = -1, paintValue = 0, lastStep = -2;
    uint32_t lastHash = 0;
};

//==============================================================================
/// The live cross-section: the jelly is pressed flat by every bass hit, the peanut butter swells, crumbs fly.
struct SandwichViz final : juce::Component
{
    explicit SandwichViz (PbjProcessor& p) : proc (p) {}
    void tick()
    {
        auto& v = proc.getViz();
        bass += 0.5f * (v.bassEnv.load() - bass);
        duck += 0.5f * (v.duck.load() * v.chop.load() - duck);
        pad += 0.3f * (v.padLevel.load() - pad);
        wob = v.wobble.load(); phase += 0.12f + 0.25f * std::abs (wob);
        for (int i = 0; i < 3; ++i)
        {
            const uint32_t h = v.crumbHits[i].load();
            if (h != seen[i]) { seen[i] = h; for (int k = 0; k < 2 + i; ++k) bits.push_back ({ rnd.nextFloat(), 0.0f, (rnd.nextFloat() - 0.5f) * 0.06f, -0.05f - 0.05f * rnd.nextFloat(), i }); }
        }
        for (auto& b : bits) { b.x += b.vx; b.y += b.vy; b.vy += 0.012f; }
        bits.erase (std::remove_if (bits.begin(), bits.end(), [] (const Bit& b) { return b.y > 0.2f; }), bits.end());
        if (bits.size() > 60) bits.erase (bits.begin(), bits.begin() + 20);
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (6.0f, 2.0f);
        const float w = b.getWidth(), cx = b.getCentreX(), bottom = b.getBottom();
        const float slice = 11.0f, pbH = 7.0f + 10.0f * bass, jH = (9.0f + 14.0f * pad) * (0.35f + 0.65f * duck);
        float y = bottom;
        auto layer = [&] (float h, float inset, Colour c, float radius) { y -= h; g.setColour (c); g.fillRoundedRectangle (cx - w * 0.5f + inset, y, w - 2.0f * inset, h, radius); };
        layer (slice, 0.0f, cBread.darker (0.12f), 5.0f);
        g.setColour (cCrust); g.drawRoundedRectangle (cx - w * 0.5f, y, w, slice, 5.0f, 1.5f);
        layer (pbH, 5.0f, cPb, 3.0f);
        // jelly with a moving surface
        const float jy = y - jH;
        juce::Path j; j.startNewSubPath (cx - w * 0.5f + 8.0f, y);
        for (int i = 0; i <= 24; ++i)
        {
            const float t = (float) i / 24.0f;
            j.lineTo (cx - w * 0.5f + 8.0f + t * (w - 16.0f), jy + (1.5f + 3.0f * std::abs (wob)) * std::sin (phase + t * 9.0f));
        }
        j.lineTo (cx + w * 0.5f - 8.0f, y); j.closeSubPath();
        g.setColour (cJellyHi.interpolatedWith (cJelly, 0.4f)); g.fillPath (j);
        y = jy - 1.0f;
        y -= slice; 
        juce::Path top; top.addRoundedRectangle (cx - w * 0.5f, y, w, slice, 9.0f, 9.0f, true, true, false, false);
        g.setColour (cBread); g.fillPath (top); g.setColour (cCrust); g.strokePath (top, juce::PathStrokeType (1.5f));
        static const Colour bc[3] = { cSeed, cCrust, cPbDark };
        for (auto& bit : bits) { g.setColour (bc[bit.kind]); const float s = 3.0f + 2.0f * (float) bit.kind; g.fillEllipse (b.getX() + bit.x * w, y + bit.y * 220.0f - s, s, s); }
    }
    struct Bit { float x, y, vx, vy; int kind; };
    PbjProcessor& proc;
    float bass = 0, duck = 1, pad = 0, wob = 0, phase = 0;
    uint32_t seen[3] {};
    std::vector<Bit> bits;
    juce::Random rnd { 7 };
};

struct Meter final : juce::Component
{
    explicit Meter (PbjProcessor& p) : proc (p) {}
    void tick() { repaint(); }
    void paint (juce::Graphics& g) override
    {
        auto& v = proc.getViz();
        const float lv[2] = { v.outL.load(), v.outR.load() };
        for (int c = 0; c < 2; ++c)
        {
            auto r = juce::Rectangle<float> (c * 9.0f, 0.0f, 7.0f, (float) getHeight());
            g.setColour (cInk.withAlpha (0.18f)); g.fillRoundedRectangle (r, 3.0f);
            const float db = juce::jlimit (-48.0f, 0.0f, juce::Decibels::gainToDecibels (lv[c], -60.0f));
            g.setColour (db > -1.0f ? cJam : cPbDark); g.fillRoundedRectangle (r.withTop (r.getBottom() - r.getHeight() * (db + 48.0f) / 48.0f), 3.0f);
        }
    }
    PbjProcessor& proc;
};

//==============================================================================
struct Content final : juce::Component, juce::ChangeListener, juce::Timer
{
    explicit Content (PbjProcessor& p)
        : proc (p), grid (p), viz (p), meter (p), keys (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        setSize (kW, kH);
        auto& s = p.apvts;
        auto K = [&] (std::vector<juce::Component*>& row, const char* id, const char* label, Scheme sc) { auto* c = all.add (new Ctl (s, id, label, sc)); addAndMakeVisible (c); row.push_back (c); };
        auto C = [&] (std::vector<juce::Component*>& row, const char* id, const char* label, Scheme sc) { auto* c = all.add (new Chooser (s, id, label, sc)); addAndMakeVisible (c); row.push_back (c); };
        auto T = [&] (std::vector<juce::Component*>& row, const char* id, const char* label, Scheme sc) { auto* c = all.add (new Toggle (s, id, label, sc)); addAndMakeVisible (c); row.push_back (c); };

        K (rMix, "mix_pb", "PEANUT BUTTER", sBread); K (rMix, "mix_jelly", "JELLY", sBread); K (rMix, "mix_jam", "JAM", sBread); K (rMix, "bread", "BREAD", sBread);
        K (rHead, "vel_sens", "Velocity", sCloth); K (rHead, "bend_range", "Bend", sCloth); K (rHead, "master_tune", "Tune", sCloth); K (rHead, "out_gain", "Output", sCloth);

        K (rJelly, "j_shape", "Shape", sJelly); C (rJelly, "j_octave", "Octave", sJelly); K (rJelly, "j_detune", "Detune", sJelly); K (rJelly, "j_sweet", "Sweet", sJelly);
        K (rJelly, "j_cutoff", "Cutoff", sJelly); K (rJelly, "j_reso", "Reso", sJelly); K (rJelly, "j_attack", "Attack", sJelly); K (rJelly, "j_decay", "Decay", sJelly);
        K (rJelly, "j_sustain", "Sustain", sJelly); K (rJelly, "j_release", "Release", sJelly); K (rJelly, "j_wobble", "Wobble", sJelly); K (rJelly, "j_wobble_rate", "Rate", sJelly);
        K (rJelly, "j_chorus", "Chorus", sJelly); K (rJelly, "j_width", "Width", sJelly);

        T (rJam1, "jam_on", "JAM ON", sJam); C (rJam1, "jam_div", "Rate", sJam); K (rJam1, "jam_len", "Length", sJam); K (rJam1, "jam_swing", "Swing", sJam); K (rJam1, "jam_mess", "Mess", sJam);
        K (rJam2, "jam_chop", "Chop", sJam); K (rJam2, "jam_gate", "Gate", sJam); K (rJam2, "c_level", "Crumbs", sJam); K (rJam2, "c_tone", "Tone", sJam); K (rJam2, "c_decay", "Decay", sJam);

        C (rPb, "pb_follow", "Follows", sPb); K (rPb, "pb_split", "Split", sPb); C (rPb, "pb_octave", "Octave", sPb); K (rPb, "pb_shape", "Shape", sPb);
        K (rPb, "pb_crunch", "Crunch", sPb); K (rPb, "pb_sub", "Sub", sPb); K (rPb, "pb_cutoff", "Cutoff", sPb); K (rPb, "pb_reso", "Reso", sPb);
        K (rPb, "pb_env", "Env", sPb); K (rPb, "pb_decay", "Decay", sPb); K (rPb, "pb_sustain", "Sustain", sPb); K (rPb, "pb_release", "Release", sPb);
        K (rPb, "pb_glide", "Glide", sPb); K (rPb, "pb_space", "To FX", sPb);

        K (rBread, "squish", "Squish", sBread); K (rBread, "carve", "Carve", sBread); K (rBread, "spread", "Spread", sBread); K (rBread, "stick", "Stick", sBread);
        K (rBread, "toast", "Toast", sBread); K (rBread, "crust", "Crust", sBread);
        T (rBread, "echo_on", "ECHO", sBread); K (rBread, "echo_mix", "Mix", sBread); C (rBread, "echo_div", "Time", sBread); K (rBread, "echo_fb", "Feedback", sBread); K (rBread, "echo_tone", "Tone", sBread);
        T (rBread, "rev_on", "ROOM", sBread); K (rBread, "rev_mix", "Mix", sBread); K (rBread, "rev_decay", "Decay", sBread); K (rBread, "rev_size", "Size", sBread); K (rBread, "rev_bright", "Bright", sBread);
        T (rBread, "lim_on", "LIMIT", sBread);

        addAndMakeVisible (grid); addAndMakeVisible (viz); addAndMakeVisible (meter);
        keys.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, cCream);
        keys.setColour (juce::MidiKeyboardComponent::blackNoteColourId, cInk);
        keys.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, cJam.withAlpha (0.7f));
        keys.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, cJellyHi.withAlpha (0.35f));
        keys.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, cCrust.withAlpha (0.5f));
        keys.setAvailableRange (24, 96); keys.setKeyWidth (1000.0f / 43.0f); keys.setWantsKeyboardFocus (false);
        addAndMakeVisible (keys);

        for (auto* b : { &prev, &next, &presetBtn }) { addAndMakeVisible (*b); b->setColour (juce::TextButton::buttonColourId, cJam); b->setColour (juce::TextButton::textColourOffId, cCream); }
        prev.setButtonText ("<"); next.setButtonText (">");
        prev.onClick = [this] { proc.presets.step (-1); }; next.onClick = [this] { proc.presets.step (1); };
        presetBtn.onClick = [this] { showPresetMenu(); };
        proc.presets.addChangeListener (this);
        changeListenerCallback (nullptr);
        layout();
        startTimerHz (30);
    }
    ~Content() override { proc.presets.removeChangeListener (this); }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { presetBtn.setButtonText (proc.presets.getCurrentName()); }
    void timerCallback() override { grid.tick(); viz.tick(); meter.tick(); }

    static void place (juce::Rectangle<int> area, const std::vector<juce::Component*>& row)
    {
        const float w = (float) area.getWidth() / (float) row.size();
        for (size_t i = 0; i < row.size(); ++i)
            row[i]->setBounds (juce::Rectangle<float> ((float) area.getX() + w * (float) i, (float) area.getY(), w, (float) area.getHeight()).toNearestInt().reduced (2, 0));
    }
    void layout()
    {
        place ({ 716, 4, 232, 54 }, rHead); meter.setBounds (962, 10, 18, 42);
        prev.setBounds (300, 16, 30, 30); presetBtn.setBounds (334, 16, 300, 30); next.setBounds (638, 16, 30, 30);
        place ({ 60, 82, 520, 70 }, rMix); viz.setBounds (640, 70, 320, 84);
        place ({ 44, 187, 952, 80 }, rJelly);
        grid.setBounds (40, 296, 590, 116);
        place ({ 648, 284, 350, 66 }, rJam1); place ({ 648, 350, 350, 66 }, rJam2);
        place ({ 44, 443, 952, 80 }, rPb);
        place ({ 36, 556, 968, 74 }, rBread);
        keys.setBounds (20, 648, 1000, 78);
    }

    void paint (juce::Graphics& g) override
    {
        // picnic cloth
        g.fillAll (cCloth);
        for (int y = 0; y < kH; y += 40) for (int x = 0; x < kW; x += 40)
        {
            g.setColour (cCheck.withAlpha (0.10f)); g.fillRect (x, y, 20, 40); g.fillRect (x, y, 40, 20);
        }
        g.setColour (cInk); g.setFont (font (34.0f)); g.drawText ("PB&J", 22, 6, 130, 40, juce::Justification::centredLeft);
        g.setFont (font (11.5f)); g.setColour (cInk.withAlpha (0.75f)); g.drawText ("PADS   BASS   JAMS", 24, 40, 220, 14, juce::Justification::centredLeft);
        for (int i = 0; i < 3; ++i) { static const Colour c[3] = { cJelly, cJam, cPb }; g.setColour (c[i]); g.fillRoundedRectangle (120.0f + 0.0f, 12.0f + (float) i * 9.0f, 34.0f, 7.0f, 3.5f); }

        auto shadow = [&g] (juce::Rectangle<float> r, float rad) { g.setColour (cInk.withAlpha (0.13f)); g.fillRoundedRectangle (r.translated (0.0f, 5.0f), rad); };

        // bottom slice first, then the fillings, then the top slice
        const juce::Rectangle<float> bot (20, 536, 1000, 100), pb (30, 420, 980, 122), jam (26, 270, 988, 156), jel (30, 152, 980, 124);
        shadow (bot, 22.0f);
        g.setColour (cBread); g.fillRoundedRectangle (bot, 22.0f);
        g.setColour (cBreadIn.withAlpha (0.6f)); g.fillRoundedRectangle (bot.reduced (7.0f), 16.0f);
        g.setColour (cCrust); g.drawRoundedRectangle (bot.reduced (1.5f), 22.0f, 4.0f);

        g.setColour (cPbDark); g.fillRoundedRectangle (pb.translated (0.0f, 3.0f), 20.0f);
        g.setColour (cPb); g.fillRoundedRectangle (pb, 20.0f);
        juce::Random r (11);
        for (int i = 0; i < 70; ++i)
        {   // peanut chunks along the lower edge
            const float x = pb.getX() + 20.0f + r.nextFloat() * (pb.getWidth() - 40.0f), y = pb.getBottom() - 13.0f + r.nextFloat() * 7.0f;
            g.setColour ((i % 2 ? cPbDark : cBreadIn).withAlpha (0.55f)); g.fillEllipse (x, y, 7.0f + r.nextFloat() * 5.0f, 5.0f + r.nextFloat() * 3.0f);
        }

        g.setColour (cJamDark); g.fillRoundedRectangle (jam.translated (0.0f, 3.0f), 20.0f);
        g.setGradientFill (juce::ColourGradient (cJam.brighter (0.08f), 0.0f, jam.getY(), cJam.darker (0.2f), 0.0f, jam.getBottom(), false)); g.fillRoundedRectangle (jam, 20.0f);
        for (int i = 0; i < 90; ++i)
        {   // strawberry seeds
            const float x = jam.getX() + 12.0f + r.nextFloat() * (jam.getWidth() - 24.0f), y = jam.getY() + 6.0f + r.nextFloat() * (jam.getHeight() - 12.0f);
            g.setColour (cSeed.withAlpha (0.16f)); g.fillEllipse (x, y, 3.0f, 4.5f);
        }

        juce::Path jp;   // jelly with a wobbly lower lip
        jp.startNewSubPath (jel.getX(), jel.getY() + 20.0f);
        jp.lineTo (jel.getX(), jel.getBottom() - 10.0f);
        for (int i = 0; i <= 49; ++i) { const float t = (float) i / 49.0f; jp.lineTo (jel.getX() + t * jel.getWidth(), jel.getBottom() - 6.0f + 5.0f * std::sin (t * 40.0f)); }
        jp.lineTo (jel.getRight(), jel.getY() + 20.0f); jp.closeSubPath();
        g.setColour (Colour (0xff561a66)); g.fillPath (jp, juce::AffineTransform::translation (0.0f, 3.0f));
        g.setGradientFill (juce::ColourGradient (cJellyHi.interpolatedWith (cJelly, 0.35f), 0.0f, jel.getY(), cJelly, 0.0f, jel.getBottom(), false)); g.fillPath (jp);
        g.setColour (juce::Colours::white.withAlpha (0.10f)); g.fillRoundedRectangle (jel.getX() + 24.0f, jel.getY() + 26.0f, jel.getWidth() - 48.0f, 7.0f, 3.5f);

        juce::Path top; top.addRoundedRectangle (20.0f, 62.0f, 1000.0f, 104.0f, 46.0f, 46.0f, true, true, false, false);
        g.setColour (cInk.withAlpha (0.13f)); g.fillPath (top, juce::AffineTransform::translation (0.0f, 5.0f));
        g.setColour (cBread); g.fillPath (top);
        juce::Path topIn; topIn.addRoundedRectangle (28.0f, 70.0f, 984.0f, 90.0f, 38.0f, 38.0f, true, true, false, false);
        g.setColour (cBreadIn.withAlpha (0.6f)); g.fillPath (topIn);
        g.setColour (cCrust); g.strokePath (top, juce::PathStrokeType (4.0f));
        for (int i = 0; i < 120; ++i)
        {   // crumb texture on both slices
            const bool t = i % 2 == 0;
            const float x = 50.0f + r.nextFloat() * 940.0f, y = t ? 78.0f + r.nextFloat() * 76.0f : 546.0f + r.nextFloat() * 80.0f;
            g.setColour (cCrust.withAlpha (0.10f)); g.fillEllipse (x, y, 2.0f + r.nextFloat() * 3.0f, 2.0f + r.nextFloat() * 2.0f);
        }

        auto title = [&g] (const char* a, const char* b, int x, int y, Colour c)
        {
            g.setColour (c); g.setFont (font (13.0f)); g.drawText (a, x, y, 200, 16, juce::Justification::centredLeft);
            const int w = juce::GlyphArrangement::getStringWidthInt (font (13.0f), a);
            g.setColour (c.withAlpha (0.7f)); g.setFont (font (11.5f, false)); g.drawText (b, x + w + 8, y, 500, 16, juce::Justification::centredLeft);
        };
        title ("THE SANDWICH", "how much of each layer", 62, 67, cInk);
        title ("JELLY", "the pad: sweet, wide and wobbly", 48, 169, sJelly.text);
        title ("JAM", "the groove: click a step to change it, right-click to clear", 44, 276, sJam.text);
        title ("PEANUT BUTTER", "the bass: takes its note from the chord you hold", 48, 427, cInk);
        title ("BREAD", "how the layers hold together   |   toast and crust   |   echo and room", 44, 540, cInk);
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
        auto* w = new juce::AlertWindow ("Save preset", "Name your sandwich:", juce::MessageBoxIconType::NoIcon, this);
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

    PbjProcessor& proc;
    juce::OwnedArray<juce::Component> all;
    std::vector<juce::Component*> rMix, rHead, rJelly, rJam1, rJam2, rPb, rBread;
    StepGrid grid;
    SandwichViz viz;
    Meter meter;
    juce::MidiKeyboardComponent keys;
    juce::TextButton prev, next, presetBtn;
};

struct Editor final : juce::AudioProcessorEditor
{
    explicit Editor (PbjProcessor& p) : juce::AudioProcessorEditor (p), proc (p), content (p)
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
    void paint (juce::Graphics& g) override { g.fillAll (cCloth); }
    PbjProcessor& proc;
    Content content;
};
} // namespace

juce::AudioProcessorEditor* createPbjEditor (PbjProcessor& p) { return new Editor (p); }

} // namespace pbj
