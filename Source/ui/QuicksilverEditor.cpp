#include "QuicksilverEditor.h"
#include "../PluginEditor.h"
#include "Controls.h"
#include "Dish.h"
#include "Pages.h"
#include "Popups.h"
#include "TopBar.h"

namespace qs::ui
{
namespace
{
/// Small live read-out next to the macros: grain count, buffer fill, pulse gain.
class StatusCell final : public juce::Component
{
public:
    StatusCell() { setInterceptsMouseClicks (false, false); }

    void update (const FrameData& f)
    {
        const float sig = (float) f.activeGrains + std::round (f.bufferFill * 100.0f) * 7.0f
                        + std::round (f.pulseGain * 60.0f) * 1000.0f + (f.frozen ? 0.5f : 0.0f);
        if (std::abs (sig - lastSig) > 1.0e-3f)
        {
            lastSig = sig;
            frame = f;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        auto r = b.withSizeKeepingCentre (juce::jmin (b.getWidth() - 20.0f, 104.0f), 122.0f).translated (0.0f, -4.0f);
        drawPanel (g, r, 9.0f);
        r = r.reduced (11.0f, 9.0f);

        auto row = [&] (const juce::String& name, const juce::String& value, float bar, juce::Colour c)
        {
            auto line = r.removeFromTop (r.getHeight() > 60.0f ? 35.0f : r.getHeight());
            auto top = line.removeFromTop (14.0f);
            g.setColour (col::inkFaint);
            g.setFont (font (8.5f, true, 0.14f));
            g.drawText (name, top, juce::Justification::centredLeft, false);
            g.setColour (col::ink);
            g.setFont (font (11.5f, true));
            g.drawText (value, top, juce::Justification::centredRight, false);
            const auto track = line.removeFromTop (9.0f).withSizeKeepingCentre (line.getWidth(), 4.0f);
            g.setColour (col::well.darker (0.04f));
            g.fillRoundedRectangle (track, 2.0f);
            bar = juce::jlimit (0.0f, 1.0f, bar);
            if (bar > 0.0f)
            {
                g.setColour (c);
                g.fillRoundedRectangle (track.withWidth (juce::jmax (4.0f, track.getWidth() * bar)), 2.0f);
            }
        };
        row ("GRAINS", juce::String (frame.activeGrains), (float) frame.activeGrains / 96.0f, col::ink);
        row ("BUFFER", frame.frozen ? juce::String ("ICE") : juce::String (juce::roundToInt (frame.bufferFill * 100.0f)) + "%",
             frame.bufferFill, frame.frozen ? col::ice : col::accent);
        row ("PULSE", juce::String (juce::roundToInt (juce::jlimit (0.0f, 1.0f, frame.pulseGain) * 100.0f)) + "%", frame.pulseGain, col::accent);
    }

private:
    FrameData frame;
    float lastSig = -1.0e9f;
};
} // namespace

//==============================================================================
/// Everything lives here at the base design size; the editor scales this one component.
class QuicksilverEditor::Root final : public juce::Component,
                                      public PopupHost
{
public:
    explicit Root (QuicksilverProcessor& p) : proc (p), topBar (p), dish (p), detail (p)
    {
        setOpaque (true);
        static const char* const ids[7] = { "macro_viscosity", "macro_droplets", "macro_flow", "macro_chrome", "macro_pulse", "macro_space", "mix" };
        for (int i = 0; i < 7; ++i)
        {
            auto* param = p.apvts.getParameter (ids[i]);
            jassert (param != nullptr);
            auto* k = macros.add (new Knob (*param, param->getName (32), Knob::Style::macro, i < 6));
            if (i == 6) k->setAccent (col::ink);
            addAndMakeVisible (k);
        }
        addAndMakeVisible (topBar);
        addAndMakeVisible (dish);
        addAndMakeVisible (status);
        addAndMakeVisible (detail);
        addChildComponent (popups);
        setSize (kBaseWidth, kBaseHeight);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::background);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        topBar.setBounds (r.removeFromTop (56));
        r.removeFromTop (8);
        auto centreRow = r.removeFromTop (362).reduced (14, 0);
        auto left = centreRow.removeFromLeft (236);
        auto right = centreRow.removeFromRight (236);
        dish.setBounds (centreRow.reduced (6, 0));

        const int cw = left.getWidth() / 2, ch = left.getHeight() / 2;
        auto cell = [cw, ch] (juce::Rectangle<int> zone, int i) { return juce::Rectangle<int> (zone.getX() + (i % 2) * cw, zone.getY() + (i / 2) * ch, cw, ch).reduced (0, 4); };
        for (int i = 0; i < 4; ++i) macros[i]->setBounds (cell (left, i));
        for (int i = 4; i < 7; ++i) macros[i]->setBounds (cell (right, i - 4));
        status.setBounds (cell (right, 3));

        r.removeFromTop (4);
        detail.setBounds (r.reduced (12, 0).withTrimmedBottom (8));
        popups.setBounds (getLocalBounds());
    }

    void advance (double dtSeconds)
    {
        const auto dt = (float) juce::jlimit (0.0, 0.25, dtSeconds);
        auto& viz = proc.getViz();
        const auto ld = [] (const std::atomic<float>& a) { return a.load (std::memory_order_relaxed); };
        FrameData f;
        f.blobX = ld (viz.blobX); f.blobY = ld (viz.blobY);
        f.blobVX = ld (viz.blobVX); f.blobVY = ld (viz.blobVY);
        f.wobbleX = ld (viz.wobbleX); f.wobbleY = ld (viz.wobbleY);
        for (int s = 0; s < kNumStreams; ++s)
        {
            f.split[s] = ld (viz.split[s]);
            f.splitVoices[s] = viz.splitVoices[s].load (std::memory_order_relaxed);
            f.streamLevel[s] = ld (viz.streamLevel[s]);
        }
        f.activeGrains = viz.activeGrains.load (std::memory_order_relaxed);
        f.pulseGain = ld (viz.pulseGain); f.beatPhase = ld (viz.beatPhase);
        f.inLevel = ld (viz.inLevel); f.outLevelL = ld (viz.outLevelL); f.outLevelR = ld (viz.outLevelR);
        f.limiterGR = ld (viz.limiterGR);
        f.bufferFill = ld (viz.bufferFill);
        f.frozen = viz.frozen.load (std::memory_order_relaxed);
        f.bpm = ld (viz.bpm);

        // the editor is the only consumer of the grain event queue: drain it every frame
        GrainEvent e;
        int guard = 0;
        while (viz.events.pop (e) && ++guard < 2048)
            dish.addEvent (e);

        dish.advance (f, dt);
        topBar.update (f, dt);
        detail.update (f, dt);
        status.update (f);
    }

    // PopupHost
    void showList (juce::Component& anchor, std::vector<ListItem> items, std::function<void (int)> onChoose) override
    {
        popups.showList (getLocalArea (&anchor, anchor.getLocalBounds()), std::move (items), std::move (onChoose));
    }
    void showPrompt (juce::Component& anchor, const juce::String& title, const juce::String& initialText,
                     std::function<void (const juce::String&)> onAccept) override
    {
        popups.showPrompt (getLocalArea (&anchor, anchor.getLocalBounds()), title, initialText, std::move (onAccept));
    }
    void dismissPopups() override { popups.dismiss(); }

    QuicksilverProcessor& proc;
    TopBar topBar;
    Dish dish;
    juce::OwnedArray<Knob> macros;
    StatusCell status;
    DetailArea detail;
    PopupLayer popups;
};

//==============================================================================
/// Corner resize handle with our own drawing (three graphite dots).
class QuicksilverEditor::Grip final : public juce::ResizableCornerComponent
{
public:
    using juce::ResizableCornerComponent::ResizableCornerComponent;
    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (col::lineStrong);
        const float d = juce::jmax (1.6f, b.getWidth() * 0.13f), step = b.getWidth() * 0.27f;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j <= i; ++j)
                g.fillEllipse (b.getRight() - step * (float) (j + 1), b.getBottom() - step * (float) (i - j + 1), d, d);
    }
};

//==============================================================================
QuicksilverEditor::QuicksilverEditor (QuicksilverProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      vblank (this, [this] (double timestamp)
      {
          const double dt = lastVBlank > 0.0 ? juce::jlimit (0.0, 0.25, timestamp - lastVBlank) : 1.0 / 60.0;
          lastVBlank = timestamp;
          pendingDt += dt;
          // nothing moving: half rate is plenty for the idle shimmer
          if (root != nullptr && ! root->dish.isBusy())
          {
              skipToggle = ! skipToggle;
              if (skipToggle) return;
          }
          const double step = pendingDt;
          pendingDt = 0.0;
          advanceFrame (step);
      })
{
    setOpaque (true);
    root = std::make_unique<Root> (p);
    addAndMakeVisible (*root);

    const double ratio = (double) kBaseWidth / (double) kBaseHeight;
    setResizable (true, false);
    setResizeLimits (juce::roundToInt (kBaseWidth * kMinScale), juce::roundToInt (kBaseHeight * kMinScale),
                     juce::roundToInt (kBaseWidth * kMaxScale), juce::roundToInt (kBaseHeight * kMaxScale));
    getConstrainer()->setFixedAspectRatio (ratio);
    grip = std::make_unique<Grip> (this, getConstrainer());
    addAndMakeVisible (*grip);

    int w = p.editorWidth.load();
    if (w < juce::roundToInt (kBaseWidth * kMinScale) || w > juce::roundToInt (kBaseWidth * kMaxScale))
        w = kBaseWidth;
    setSize (w, juce::roundToInt ((double) w / ratio));
    root->advance (0.0);
}

QuicksilverEditor::~QuicksilverEditor()
{
    vblank = {};          // stop frame callbacks before anything is torn down
    grip.reset();
    root.reset();
}

void QuicksilverEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::background);
}

void QuicksilverEditor::resized()
{
    if (root == nullptr) return;
    const float s = (float) getWidth() / (float) kBaseWidth;
    root->setTransform (juce::AffineTransform::scale (s));
    root->setBounds (0, 0, kBaseWidth, kBaseHeight);
    root->dish.setRootScale (s);
    root->popups.dismiss();
    if (grip != nullptr)
    {
        const int g = juce::roundToInt (15.0f * s);
        grip->setBounds (getWidth() - g - 1, getHeight() - g - 1, g, g);
        grip->toFront (false);
    }
    proc.editorWidth = getWidth();
    proc.editorHeight = getHeight();
}

void QuicksilverEditor::advanceFrame (double dtSeconds) { root->advance (dtSeconds); }
void QuicksilverEditor::setTab (int index) { root->detail.setTab (index); }
void QuicksilverEditor::setStream (int index) { root->detail.setStream (index); }
double QuicksilverEditor::benchmarkBlob (int frames, float pixelScale) { return root->dish.benchmark (frames, pixelScale); }

juce::StringArray QuicksilverEditor::getVisibleParameterIds() const
{
    juce::StringArray ids { "tilt_x", "tilt_y" };   // the dish itself
    for (int s = 0; s < kNumStreams; ++s) ids.add (streamId (s, "on"));   // the stream tabs
    std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
    {
        if (auto* pc = dynamic_cast<ParamControl*> (&c))
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (&pc->getParameter()))
                ids.addIfNotAlreadyThere (withId->paramID);
        for (auto* child : c.getChildren())
            walk (*child);
    };
    walk (*root);
    return ids;
}

void QuicksilverEditor::showPresetBrowser()
{
    std::function<bool (juce::Component&)> walk = [&] (juce::Component& c)
    {
        if (auto* b = dynamic_cast<FlatButton*> (&c))
            if (b->onClick && b->getWidth() > 120) { b->onClick(); return true; }
        for (auto* child : c.getChildren())
            if (walk (*child)) return true;
        return false;
    };
    walk (root->topBar);
}

void QuicksilverEditor::showSelectorList (const juce::String& parameterId)
{
    std::function<bool (juce::Component&)> walk = [&] (juce::Component& c)
    {
        if (auto* sel = dynamic_cast<Selector*> (&c))
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (&sel->getParameter()))
                if (withId->paramID == parameterId) { sel->openList(); return true; }
        for (auto* child : c.getChildren())
            if (walk (*child)) return true;
        return false;
    };
    walk (*root);
}

} // namespace qs::ui

namespace qs
{
juce::AudioProcessorEditor* createQuicksilverEditor (QuicksilverProcessor& p)
{
    return new ui::QuicksilverEditor (p);
}
}
