// The WEFT editor: a loom at night. Each stream is a coloured thread.
//   header    preset, Hold, output
//   LOOM      the sample, with the threads moving through it and the cloth they have woven underneath
//   REACH     an XY pad (where / how far apart), and four scenes to glide between
//   below     Streams, Grains, Motion, Coupling, Burst, Space
#include "../PluginEditor.h"

namespace wf
{
namespace
{
using juce::Colour;
constexpr int kW = 1100, kH = 768;

const Colour cBg (0xff12141c), cPanel (0xff1a1d29), cWell (0xff0d0f15), cLine (0xff2e3347), cText (0xffece5d3), cDim (0xff8b90a6), cGold (0xffe8b04a);
const Colour cThread[kMaxStreams] = { Colour (0xffe8b04a), Colour (0xffe2574c), Colour (0xff4fb8a8), Colour (0xff8f7be8), Colour (0xffe98bb0),
                                      Colour (0xff6fb4ee), Colour (0xffa9d06a), Colour (0xfff08a3c), Colour (0xffd9d3c2) };

juce::Font font (float h, bool bold = true) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }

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
        const auto b = getLocalBounds().toFloat().reduced (3.0f);
        const float d = std::min (b.getWidth(), b.getHeight()), r = d * 0.5f;
        const auto c = b.getCentre();
        const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
        const float t = (float) valueToProportionOfLength (getValue());
        const float a = a0 + t * (a1 - a0);
        const float from = bipolar ? a0 + 0.5f * (a1 - a0) : a0;
        juce::Path track; track.addCentredArc (c.x, c.y, r - 1.5f, r - 1.5f, 0.0f, a0, a1, true);
        g.setColour (cLine); g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path val; val.addCentredArc (c.x, c.y, r - 1.5f, r - 1.5f, 0.0f, std::min (from, a), std::max (from, a), true);
        g.setColour (colour); g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float kr = r - 7.0f;
        g.setColour (isMouseOverOrDragging() ? Colour (0xff2b3044) : Colour (0xff232737)); g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
        const auto tip = c.getPointOnCircumference (kr - 4.0f, a);
        g.setColour (cText); g.fillEllipse (tip.x - 2.2f, tip.y - 2.2f, 4.4f, 4.4f);
    }
    void mouseEnter (const juce::MouseEvent& e) override { juce::Slider::mouseEnter (e); if (auto* p = getParentComponent()) p->repaint(); }
    void mouseExit (const juce::MouseEvent& e) override { juce::Slider::mouseExit (e); if (auto* p = getParentComponent()) p->repaint(); }
    bool bipolar = false;
    Colour colour = cGold;
};

/// A knob with its name underneath; the name turns into the value while you touch it.
struct Ctl final : juce::Component
{
    Ctl (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String label, Colour col) : name (std::move (label))
    {
        knob.colour = col;
        if (auto* info = findParam (id)) knob.bipolar = info->min < 0.0f;
        addAndMakeVisible (knob);
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, knob);
        knob.onValueChange = [this] { repaint(); };
        knob.onDragStart = [this] { repaint(); }; knob.onDragEnd = [this] { repaint(); };
    }
    void resized() override { knob.setBounds (getLocalBounds().withTrimmedBottom (15)); }
    void paint (juce::Graphics& g) override
    {
        const bool live = knob.isMouseOverOrDragging();
        g.setColour (live ? cText : cDim); g.setFont (font (11.5f, live));
        g.drawFittedText (live ? knob.getTextFromValue (knob.getValue()) : name, getLocalBounds().removeFromBottom (15), juce::Justification::centred, 1, 0.6f);
    }
    Knob knob;
    juce::String name;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

/// A pill showing a choice; click for the list, wheel to step.
struct Chooser final : juce::Component
{
    Chooser (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String label, Colour col)
        : param (*s.getParameter (id)), name (std::move (label)), colour (col), att (param, [this] (float) { repaint(); })
    { att.sendInitialUpdate(); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    int index() const { return (int) std::lround (param.convertFrom0to1 (param.getValue())); }
    int count() const { return (int) std::lround (param.getNormalisableRange().end) + 1; }
    void set (int i) { att.setValueAsCompleteGesture ((float) juce::jlimit (0, count() - 1, i)); }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        auto lab = b.removeFromBottom (15.0f);
        const auto box = b.withSizeKeepingCentre (b.getWidth() - 6.0f, 26.0f);
        g.setColour (isMouseOver() ? Colour (0xff2b3044) : Colour (0xff232737)); g.fillRoundedRectangle (box, 13.0f);
        g.setColour (colour); g.drawRoundedRectangle (box, 13.0f, 1.2f);
        g.setColour (cText); g.setFont (font (12.5f));
        g.drawFittedText (param.getCurrentValueAsText(), box.toNearestInt().reduced (8, 0), juce::Justification::centred, 1, 0.55f);
        g.setColour (cDim); g.setFont (font (11.5f, false));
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
    Colour colour;
    juce::ParameterAttachment att;
};

/// A switch: filled when on.
struct Toggle final : juce::Component
{
    Toggle (juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String label, Colour col, float h = 26.0f)
        : param (*s.getParameter (id)), name (std::move (label)), colour (col), height (h), att (param, [this] (float) { repaint(); })
    { att.sendInitialUpdate(); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    bool on() const { return param.getValue() > 0.5f; }
    void paint (juce::Graphics& g) override
    {
        const auto box = getLocalBounds().toFloat().withSizeKeepingCentre ((float) getWidth() - 6.0f, height);
        g.setColour (on() ? colour : Colour (0xff232737)); g.fillRoundedRectangle (box, height * 0.5f);
        g.setColour (on() ? colour : cLine.brighter (0.3f)); g.drawRoundedRectangle (box, height * 0.5f, 1.2f);
        g.setColour (on() ? cWell : cDim); g.setFont (font (height > 30.0f ? 15.0f : 12.5f));
        g.drawFittedText (name, box.toNearestInt().reduced (6, 0), juce::Justification::centred, 1, 0.6f);
    }
    void mouseDown (const juce::MouseEvent&) override { att.setValueAsCompleteGesture (on() ? 0.0f : 1.0f); }
    juce::RangedAudioParameter& param;
    juce::String name;
    Colour colour;
    float height;
    juce::ParameterAttachment att;
};

//==============================================================================
/// The sample on top with a thread for every stream; underneath, where each thread has been for the last few seconds.
/// Drag sideways to move Position.
struct Loom final : juce::Component
{
    static constexpr int kHist = 150;
    explicit Loom (WeftProcessor& p) : proc (p), position (*p.apvts.getParameter ("position"), [] (float) {})
    {
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        for (auto& row : hist) for (auto& v : row) v = -1.0f;
    }
    void tick()
    {
        auto& v = proc.getViz();
        n = juce::jlimit (0, kMaxStreams, v.streams.load());
        head = (head + 1) % kHist;
        for (int i = 0; i < kMaxStreams; ++i)
        {
            pos[i] = v.pos[i].load(); env[i] = juce::jlimit (0.0f, 1.0f, 8.0f * v.env[i].load()); open[i] = v.open[i].load() != 0;
            hist[head][i] = i < n && v.gate.load() > 0.01f ? pos[i] : -1.0f;
            lit[head][i] = env[i];
        }
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (cWell); g.fillRoundedRectangle (b, 10.0f);
        const auto wave = b.withHeight (b.getHeight() * 0.44f).reduced (10.0f, 8.0f);
        const auto cloth = b.withTrimmedTop (b.getHeight() * 0.46f).reduced (10.0f, 8.0f);
        const auto sample = proc.getSample();
        // where the streams live: Position +/- half of Spread
        const float P = proc.apvts.getRawParameterValue ("position")->load(), S = proc.apvts.getRawParameterValue ("spread")->load();
        g.setColour (cGold.withAlpha (0.07f));
        for (float off : { -1.0f, 0.0f, 1.0f })
        {
            const auto r = juce::Rectangle<float> (wave.getX() + (P - 0.5f * S + off) * wave.getWidth(), wave.getY(), std::max (2.0f, S * wave.getWidth()), wave.getHeight()).getIntersection (wave);
            if (! r.isEmpty()) g.fillRect (r);
        }
        if (sample != nullptr && ! sample->peaks.empty())
        {
            juce::Path p; const int bins = (int) sample->peaks.size(); const float mid = wave.getCentreY(), hh = wave.getHeight() * 0.5f;
            float top = 1.0e-3f; for (float v : sample->peaks) top = std::max (top, v);
            const int cols = (int) wave.getWidth();
            for (int x = 0; x < cols; ++x)
            {
                const int a = x * bins / cols, e = std::max (a + 1, (x + 1) * bins / cols);
                float pk = 0.0f; for (int i = a; i < e && i < bins; ++i) pk = std::max (pk, sample->peaks[(size_t) i]);
                const float h = std::max (0.6f, hh * std::sqrt (pk / top));
                p.addRectangle (wave.getX() + (float) x, mid - h, 1.0f, 2.0f * h);
            }
            g.setColour (Colour (0xff4a5070)); g.fillPath (p);
        }
        g.setColour (cLine); g.fillRect (cloth.getX(), cloth.getY() - 6.0f, cloth.getWidth(), 1.0f);
        // the cloth: time runs downwards, newest at the top
        const float rowH = cloth.getHeight() / (float) (kHist - 1);
        for (int i = 0; i < n; ++i)
        {
            for (int k = 0; k < kHist - 1; ++k)
            {
                const int a = (head - k + kHist) % kHist, c = (head - k - 1 + 2 * kHist) % kHist;
                const float pa = hist[a][i], pc = hist[c][i];
                if (pa < 0.0f || pc < 0.0f || std::abs (pa - pc) > 0.5f) continue;
                const float fade = 1.0f - (float) k / (float) kHist;
                g.setColour (cThread[i].withAlpha (std::sqrt (fade) * (0.5f + 0.5f * lit[a][i])));
                g.drawLine (cloth.getX() + pa * cloth.getWidth(), cloth.getY() + (float) k * rowH, cloth.getX() + pc * cloth.getWidth(), cloth.getY() + (float) (k + 1) * rowH, 1.0f + 1.6f * lit[a][i]);
            }
        }
        // the threads on the sample
        for (int i = 0; i < n; ++i)
        {
            const float x = wave.getX() + pos[i] * wave.getWidth();
            const float y = wave.getY() + ((float) i + 0.5f) * wave.getHeight() / (float) n;
            g.setColour (cThread[i].withAlpha (0.3f + 0.7f * env[i])); g.fillRect (x - 0.75f, wave.getY(), 1.5f, wave.getHeight());
            const float r = 3.0f + 4.0f * env[i];
            g.setColour (cThread[i].withAlpha (0.25f)); g.fillEllipse (x - r - 3.0f, y - r - 3.0f, 2.0f * r + 6.0f, 2.0f * r + 6.0f);
            g.setColour (open[i] ? cThread[i] : cThread[i].withAlpha (0.45f)); g.fillEllipse (x - r, y - r, 2.0f * r, 2.0f * r);
        }
        g.setFont (font (11.5f, false)); g.setColour (cDim);
        if (sample != nullptr)
        {
            const int secs = (int) sample->seconds;
            g.drawText (sample->name + "   " + juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2), wave.toNearestInt().reduced (4, 0).removeFromBottom (14), juce::Justification::bottomLeft);
        }
        g.drawText (juce::String (proc.getViz().grains.load()) + " grains", wave.toNearestInt().reduced (4, 0).removeFromBottom (14), juce::Justification::bottomRight);
        if (proc.getViz().gate.load() < 0.01f)
        {
            g.setColour (cText.withAlpha (0.75f)); g.setFont (font (14.0f));
            g.drawText ("Press HOLD or play a key.  Drop any audio file here.", cloth.toNearestInt(), juce::Justification::centred);
        }
        if (dropping) { g.setColour (cGold); g.drawRoundedRectangle (b.reduced (1.5f), 10.0f, 3.0f); }
    }
    void mouseDown (const juce::MouseEvent& e) override { position.beginGesture(); mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override { position.setValueAsPartOfGesture (juce::jlimit (0.0f, 1.0f, ((float) e.x - 10.0f) / ((float) getWidth() - 20.0f))); }
    void mouseUp (const juce::MouseEvent&) override { position.endGesture(); }

    WeftProcessor& proc;
    juce::ParameterAttachment position;
    float hist[kHist][kMaxStreams], lit[kHist][kMaxStreams] {};
    float pos[kMaxStreams] {}, env[kMaxStreams] {};
    bool open[kMaxStreams] {};
    int head = 0, n = 0;
    bool dropping = false;
};

/// Across: Position. Up: Spread. Find a sweet spot.
struct Pad final : juce::Component
{
    explicit Pad (WeftProcessor& p) : proc (p), px (*p.apvts.getParameter ("position"), [this] (float) { repaint(); }), py (*p.apvts.getParameter ("spread"), [this] (float) { repaint(); })
    { setMouseCursor (juce::MouseCursor::CrosshairCursor); }
    void tick() { repaint(); }
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (cWell); g.fillRoundedRectangle (b, 10.0f);
        const auto in = b.reduced (12.0f);
        g.setColour (cLine.withAlpha (0.6f));
        for (int i = 1; i < 4; ++i) { g.fillRect (in.getX() + in.getWidth() * (float) i / 4.0f, in.getY(), 1.0f, in.getHeight()); g.fillRect (in.getX(), in.getY() + in.getHeight() * (float) i / 4.0f, in.getWidth(), 1.0f); }
        const float P = proc.apvts.getRawParameterValue ("position")->load(), S = proc.apvts.getRawParameterValue ("spread")->load();
        const float x = in.getX() + P * in.getWidth(), y = in.getBottom() - S * in.getHeight();
        // the fan of threads this point means
        auto& v = proc.getViz(); const int n = juce::jlimit (1, kMaxStreams, v.streams.load());
        for (int i = 0; i < n; ++i)
        {
            const float lane = n > 1 ? 2.0f * (float) i / (float) (n - 1) - 1.0f : 0.0f;
            float hx = P + 0.5f * S * lane; hx -= std::floor (hx);
            g.setColour (cThread[i].withAlpha (0.55f)); g.drawLine (x, y, in.getX() + hx * in.getWidth(), in.getBottom(), 1.2f);
        }
        g.setColour (cGold.withAlpha (0.25f)); g.fillEllipse (x - 13.0f, y - 13.0f, 26.0f, 26.0f);
        g.setColour (cGold); g.fillEllipse (x - 6.0f, y - 6.0f, 12.0f, 12.0f);
        g.setColour (cDim); g.setFont (font (10.5f, false));
        g.drawText ("POSITION", in.toNearestInt().removeFromBottom (12), juce::Justification::bottomRight);
        g.drawText ("SPREAD", in.toNearestInt().removeFromTop (12), juce::Justification::topLeft);
    }
    void mouseDown (const juce::MouseEvent& e) override { px.beginGesture(); py.beginGesture(); mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        px.setValueAsPartOfGesture (juce::jlimit (0.0f, 1.0f, ((float) e.x - 12.0f) / ((float) getWidth() - 24.0f)));
        py.setValueAsPartOfGesture (juce::jlimit (0.0f, 1.0f, 1.0f - ((float) e.y - 12.0f) / ((float) getHeight() - 24.0f)));
    }
    void mouseUp (const juce::MouseEvent&) override { px.endGesture(); py.endGesture(); }
    WeftProcessor& proc;
    juce::ParameterAttachment px, py;
};

/// One scene slot. Click: recall (or store, if empty). Right-click or shift-click: store. Alt-click: clear.
struct SceneButton final : juce::Component
{
    SceneButton (WeftProcessor& p, int i) : proc (p), index (i) {}
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat().reduced (2.0f);
        const bool has = proc.hasScene (index), cur = proc.getCurrentScene() == index;
        g.setColour (cur ? cGold : (has ? Colour (0xff343a52) : Colour (0xff1f2231))); g.fillRoundedRectangle (b, 7.0f);
        g.setColour (has ? cGold : cLine.brighter (0.2f)); g.drawRoundedRectangle (b, 7.0f, over ? 2.0f : 1.2f);
        g.setColour (cur ? cWell : (has ? cText : cDim)); g.setFont (font (15.0f));
        g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + index)), getLocalBounds(), juce::Justification::centred);
    }
    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isAltDown()) proc.clearScene (index);
        else if (e.mods.isPopupMenu() || e.mods.isShiftDown() || ! proc.hasScene (index)) proc.storeScene (index);
        else proc.recallScene (index);
    }
    WeftProcessor& proc;
    int index;
    bool over = false;
};

struct Meter final : juce::Component
{
    explicit Meter (WeftProcessor& p) : proc (p) {}
    void tick() { repaint(); }
    void paint (juce::Graphics& g) override
    {
        auto& v = proc.getViz();
        const float lv[2] = { v.outL.load(), v.outR.load() };
        for (int c = 0; c < 2; ++c)
        {
            auto r = juce::Rectangle<float> ((float) c * 8.0f, 0.0f, 6.0f, (float) getHeight());
            g.setColour (cLine); g.fillRoundedRectangle (r, 2.0f);
            const float db = juce::jlimit (-48.0f, 0.0f, juce::Decibels::gainToDecibels (lv[c], -60.0f));
            g.setColour (db > -1.0f ? cThread[1] : cThread[2]); g.fillRoundedRectangle (r.withTop (r.getBottom() - r.getHeight() * (db + 48.0f) / 48.0f), 2.0f);
        }
        const float gr = juce::jlimit (0.0f, 1.0f, 1.0f - v.limiterGR.load());
        g.setColour (cGold); g.fillRect (18.0f, 0.0f, 3.0f, (float) getHeight() * std::min (1.0f, gr * 2.0f));
    }
    WeftProcessor& proc;
};

struct Buttons final : juce::LookAndFeel_V4
{
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const Colour&, bool over, bool down) override
    {
        const auto box = b.getLocalBounds().toFloat().reduced (0.8f);
        g.setColour (down ? cGold.withAlpha (0.5f) : (over ? Colour (0xff2b3044) : Colour (0xff232737))); g.fillRoundedRectangle (box, box.getHeight() * 0.5f);
        g.setColour (cLine.brighter (0.4f)); g.drawRoundedRectangle (box, box.getHeight() * 0.5f, 1.2f);
    }
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return font (h > 28 ? 14.5f : 12.0f); }
    juce::Font getPopupMenuFont() override { return font (13.5f, false); }
};

//==============================================================================
struct Content final : juce::Component, juce::ChangeListener, juce::Timer, juce::FileDragAndDropTarget
{
    explicit Content (WeftProcessor& p)
        : proc (p), loom (p), pad (p), meter (p), keys (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        setSize (kW, kH);
        setLookAndFeel (&lnf);
        lnf.setColour (juce::PopupMenu::backgroundColourId, cPanel);
        lnf.setColour (juce::PopupMenu::textColourId, cText);
        lnf.setColour (juce::PopupMenu::highlightedBackgroundColourId, cGold);
        lnf.setColour (juce::PopupMenu::highlightedTextColourId, cWell);
        auto& s = p.apvts;
        using Row = std::vector<juce::Component*>;
        Colour col = cGold;
        auto K = [&] (Row& row, const char* id, const char* label) { auto* c = all.add (new Ctl (s, id, label, col)); addAndMakeVisible (c); row.push_back (c); };
        auto C = [&] (Row& row, const char* id, const char* label) { auto* c = all.add (new Chooser (s, id, label, col)); addAndMakeVisible (c); row.push_back (c); };
        auto T = [&] (Row& row, const char* id, const char* label, float h = 26.0f) { auto* c = all.add (new Toggle (s, id, label, col, h)); addAndMakeVisible (c); row.push_back (c); };

        col = cGold;      T (rHold, "hold", "HOLD", 34.0f); K (rHead, "out_gain", "OUTPUT"); K (rScene, "glide", "GLIDE");
        col = cThread[0]; K (rStreams, "streams", "STREAMS"); K (rStreams, "position", "POSITION"); K (rStreams, "spread", "SPREAD");
        col = cThread[5]; K (rGrain, "size", "SIZE"); K (rGrain, "density", "DENSITY"); K (rGrain, "jitter", "SCATTER"); K (rGrain, "shape", "EDGE");
                          K (rGrain, "pitch", "PITCH"); K (rGrain, "detune", "DETUNE"); K (rGrain, "octaves", "OCTAVES"); K (rGrain, "reverse", "REVERSE");
        col = cThread[2]; C (rMotion, "motion_mode", "SHAPE"); T (rMotion, "motion_sync", "SYNC"); C (rMotion, "motion_rate", "RATE (BARS)"); K (rMotion, "motion_hz", "FREE RATE");
                          K (rMotion, "motion_amt", "AMOUNT"); K (rMotion, "drift", "DRIFT");
        col = cThread[4]; K (rCouple, "couple", "FOLLOW"); K (rCouple, "react", "REACT");
        col = cThread[1]; T (rBurst, "burst_on", "BURST"); T (rBurst, "burst_sync", "SYNC"); C (rBurst, "burst_div", "RATE"); K (rBurst, "burst_hz", "FREE RATE");
                          K (rBurst, "burst_len", "LENGTH"); K (rBurst, "burst_boost", "DENSITY"); K (rBurst, "burst_prob", "CHANCE"); K (rBurst, "burst_stagger", "STAGGER");
        col = cThread[3]; K (rSpace, "width", "WIDTH"); K (rSpace, "tone", "TONE"); K (rSpace, "tone_spread", "TONE SPREAD"); K (rSpace, "attack", "FADE IN"); K (rSpace, "release", "FADE OUT");
                          T (rSpace, "rev_on", "REVERB"); K (rSpace, "rev_mix", "MIX"); K (rSpace, "rev_decay", "DECAY"); K (rSpace, "rev_size", "SIZE"); T (rSpace, "lim_on", "LIMIT");

        addAndMakeVisible (loom); addAndMakeVisible (pad); addAndMakeVisible (meter);
        for (int i = 0; i < kNumScenes; ++i) addAndMakeVisible (scenes.add (new SceneButton (p, i)));
        keys.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, cText);
        keys.setColour (juce::MidiKeyboardComponent::blackNoteColourId, cWell);
        keys.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, cGold.withAlpha (0.9f));
        keys.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, cGold.withAlpha (0.3f));
        keys.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, cDim);
        keys.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
        keys.setAvailableRange (24, 96); keys.setKeyWidth (1068.0f / 43.0f); keys.setWantsKeyboardFocus (false);
        addAndMakeVisible (keys);

        for (auto* b : { &prev, &next, &presetBtn, &loadBtn, &builtInBtn }) { addAndMakeVisible (*b); b->setColour (juce::TextButton::textColourOffId, cText); b->setColour (juce::TextButton::textColourOnId, cText); }
        prev.setButtonText ("<"); next.setButtonText (">"); loadBtn.setButtonText ("LOAD SAMPLE"); builtInBtn.setButtonText ("BUILT-IN");
        prev.onClick = [this] { proc.presets.step (-1); }; next.onClick = [this] { proc.presets.step (1); };
        presetBtn.onClick = [this] { showPresetMenu(); };
        loadBtn.onClick = [this] { browse(); };
        builtInBtn.onClick = [this] { proc.loadBuiltInSample(); };
        proc.presets.addChangeListener (this); proc.addChangeListener (this);
        changeListenerCallback (nullptr);
        layout();
        startTimerHz (30);
    }
    ~Content() override { proc.presets.removeChangeListener (this); proc.removeChangeListener (this); setLookAndFeel (nullptr); }

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        presetBtn.setButtonText (proc.presets.getCurrentName());
        for (auto* sc : scenes) sc->repaint();
        loom.repaint();
    }
    void timerCallback() override { loom.tick(); pad.tick(); meter.tick(); }

    // drop a file anywhere on the plug-in
    bool isInterestedInFileDrag (const juce::StringArray& files) override { for (auto& f : files) if (WeftProcessor::canLoad (juce::File (f))) return true; return false; }
    void fileDragEnter (const juce::StringArray&, int, int) override { loom.dropping = true; loom.repaint(); }
    void fileDragExit (const juce::StringArray&) override { loom.dropping = false; loom.repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        loom.dropping = false;
        for (auto& f : files) if (WeftProcessor::canLoad (juce::File (f))) { load (juce::File (f)); break; }
    }
    void load (const juce::File& f)
    {
        const auto err = proc.loadSampleFile (f);
        message = err.isEmpty() ? juce::String() : f.getFileName() + ": " + err;
        repaint();
    }
    void browse()
    {
        chooser = std::make_unique<juce::FileChooser> ("Load a sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        juce::Component::SafePointer<Content> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
        {
            if (safe != nullptr && fc.getResult().existsAsFile()) safe->load (fc.getResult());
        });
    }

    static void place (juce::Rectangle<int> area, const std::vector<juce::Component*>& row)
    {
        const float w = (float) area.getWidth() / (float) row.size();
        for (size_t i = 0; i < row.size(); ++i)
            row[i]->setBounds (juce::Rectangle<float> ((float) area.getX() + w * (float) i, (float) area.getY(), w, (float) area.getHeight()).toNearestInt().reduced (2, 0));
    }
    const juce::Rectangle<int> pLoom { 16, 66, 760, 268 }, pReach { 784, 66, 300, 268 },
                               pStreams { 16, 342, 250, 104 }, pGrain { 274, 342, 810, 104 },
                               pMotion { 16, 454, 430, 104 }, pCouple { 454, 454, 150, 104 }, pBurst { 612, 454, 472, 104 },
                               pSpace { 16, 566, 1068, 104 };
    void layout()
    {
        prev.setBounds (300, 16, 32, 32); presetBtn.setBounds (336, 16, 300, 32); next.setBounds (640, 16, 32, 32);
        place ({ 700, 8, 140, 46 }, rHold); place ({ 960, 4, 70, 58 }, rHead); meter.setBounds (1056, 10, 22, 44);
        loom.setBounds (pLoom.withTrimmedTop (26).reduced (8, 0).withTrimmedBottom (8));
        loadBtn.setBounds (pLoom.getRight() - 212, pLoom.getY() + 3, 112, 20); builtInBtn.setBounds (pLoom.getRight() - 94, pLoom.getY() + 3, 84, 20);
        pad.setBounds (pReach.getX() + 8, pReach.getY() + 26, pReach.getWidth() - 16, 168);
        for (int i = 0; i < kNumScenes; ++i) scenes[i]->setBounds (pReach.getX() + 10 + i * 50, pReach.getY() + 216, 46, 36);
        place ({ pReach.getRight() - 78, pReach.getY() + 200, 70, 62 }, rScene);
        place (pStreams.withTrimmedTop (26).reduced (8, 2), rStreams); place (pGrain.withTrimmedTop (26).reduced (8, 2), rGrain);
        place (pMotion.withTrimmedTop (26).reduced (8, 2), rMotion); place (pCouple.withTrimmedTop (26).reduced (8, 2), rCouple); place (pBurst.withTrimmedTop (26).reduced (8, 2), rBurst);
        place (pSpace.withTrimmedTop (26).reduced (8, 2), rSpace);
        keys.setBounds (16, 680, 1068, 76);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (cBg);
        // a woven ground: faint warp and weft
        g.setColour (Colour (0xffffffff).withAlpha (0.018f));
        for (int x = 0; x < kW; x += 6) g.fillRect (x, 0, 1, kH);
        for (int y = 0; y < kH; y += 6) g.fillRect (0, y, kW, 1);
        // the logo: four letters with threads through them
        g.setColour (cText); g.setFont (font (40.0f)); g.drawText ("WEFT", 18, 6, 150, 44, juce::Justification::centredLeft);
        for (int i = 0; i < 5; ++i)
        {
            juce::Path p; const float y0 = 16.0f + (float) i * 7.0f;
            p.startNewSubPath (132.0f, y0);
            for (int k = 1; k <= 28; ++k) p.lineTo (132.0f + (float) k * 5.0f, y0 + 5.0f * std::sin ((float) k * 0.45f + (float) i * 1.3f));
            g.setColour (cThread[i]); g.strokePath (p, juce::PathStrokeType (1.6f));
        }
        g.setColour (cDim); g.setFont (font (10.5f, false)); g.drawText ("WEAVING GRANULAR", 20, 50, 200, 12, juce::Justification::centredLeft);
        if (message.isNotEmpty()) { g.setColour (cThread[1]); g.setFont (font (11.5f)); g.drawText (message, 300, 50, 500, 14, juce::Justification::centredLeft); }

        auto panel = [&g] (juce::Rectangle<int> ri, const char* title, const char* note, Colour tint)
        {
            const auto r = ri.toFloat();
            g.setColour (cPanel); g.fillRoundedRectangle (r, 12.0f);
            g.setColour (cLine); g.drawRoundedRectangle (r, 12.0f, 1.0f);
            g.setColour (tint); g.fillRoundedRectangle (r.getX() + 12.0f, r.getY() + 9.0f, 4.0f, 12.0f, 2.0f);
            g.setColour (cText); g.setFont (font (13.0f)); g.drawText (title, (int) r.getX() + 22, (int) r.getY() + 6, 160, 18, juce::Justification::centredLeft);
            const int tw = juce::GlyphArrangement::getStringWidthInt (font (13.0f), title);
            g.setColour (cDim); g.setFont (font (11.0f, false)); g.drawText (note, (int) r.getX() + 34 + tw, (int) r.getY() + 6, (int) r.getWidth() - tw - 44, 18, juce::Justification::centredLeft);
        };
        panel (pLoom, "LOOM", "the sample, the streams reading it, and what they have woven", cGold);
        panel (pReach, "REACH", "find a sweet spot", cGold);
        panel (pStreams, "STREAMS", "where they read", cThread[0]);
        panel (pGrain, "GRAINS", "what each stream scatters around the place it is at", cThread[5]);
        panel (pMotion, "MOTION", "how the streams travel", cThread[2]);
        panel (pCouple, "COUPLING", "", cThread[4]);
        panel (pBurst, "BURST", "grains in groups, the streams taking turns", cThread[1]);
        panel (pSpace, "SPACE", "each stream gets its own place and tone, then the room", cThread[3]);
        g.setColour (cDim); g.setFont (font (10.0f, false));
        g.drawText ("SCENES   click: go   right-click: store", pReach.getX() + 10, pReach.getY() + 198, 210, 14, juce::Justification::centredLeft);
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

    WeftProcessor& proc;
    Buttons lnf;
    juce::OwnedArray<juce::Component> all;
    std::vector<juce::Component*> rHold, rHead, rScene, rStreams, rGrain, rMotion, rCouple, rBurst, rSpace;
    Loom loom;
    Pad pad;
    Meter meter;
    juce::OwnedArray<SceneButton> scenes;
    juce::MidiKeyboardComponent keys;
    juce::TextButton prev, next, presetBtn, loadBtn, builtInBtn;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;
};

struct Editor final : juce::AudioProcessorEditor
{
    explicit Editor (WeftProcessor& p) : juce::AudioProcessorEditor (p), proc (p), content (p)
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
    WeftProcessor& proc;
    Content content;
};
} // namespace

juce::AudioProcessorEditor* createWeftEditor (WeftProcessor& p) { return new Editor (p); }

} // namespace wf
