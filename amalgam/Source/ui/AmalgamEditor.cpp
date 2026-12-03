#include "AmalgamEditor.h"
#include "../PluginEditor.h"
#include "Controls.h"
#include "Pages.h"
#include "Popups.h"
#include "Stage.h"
#include "TopBar.h"

namespace am::ui
{
namespace
{
/// Colours and drawing for the few stock JUCE parts that can still surface (text caret and
/// selection, a non-native host menu, a tooltip): nothing falls back to the default look.
class Look final : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        setColour (juce::ResizableWindow::backgroundColourId, col::background);
        setColour (juce::PopupMenu::backgroundColourId, col::panelHi);
        setColour (juce::PopupMenu::textColourId, col::ink);
        setColour (juce::PopupMenu::headerTextColourId, col::inkFaint);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::well);
        setColour (juce::PopupMenu::highlightedTextColourId, col::ink);
        setColour (juce::TooltipWindow::backgroundColourId, col::ink);
        setColour (juce::TooltipWindow::textColourId, juce::Colours::white);
        setColour (juce::TooltipWindow::outlineColourId, juce::Colours::transparentBlack);
        setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::TextEditor::textColourId, col::ink);
        setColour (juce::ScrollBar::thumbColourId, col::lineStrong);
    }

    juce::Font getPopupMenuFont() override { return font (13.0f); }

    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
    {
        g.fillAll (col::panelHi);
        g.setColour (col::lineStrong);
        g.drawRect (0, 0, width, height, 1);
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height) override
    {
        g.setColour (col::ink);
        g.fillRoundedRectangle (0.0f, 0.0f, (float) width, (float) height, 5.0f);
        g.setColour (juce::Colours::white);
        g.setFont (font (12.0f));
        g.drawFittedText (text, 6, 2, width - 12, height - 4, juce::Justification::centred, 3);
    }
};

//==============================================================================
/// On-screen keyboard, redrawn as flat lab keys; the pressed keys take the accent.
class Keys final : public juce::MidiKeyboardComponent,
                   public AccentClient
{
public:
    static constexpr int kLowest = 24, kHighest = 108;   // C0 .. C7 (middle C = C3): 50 white keys

    explicit Keys (juce::MidiKeyboardState& state)
        : juce::MidiKeyboardComponent (state, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        setAvailableRange (kLowest, kHighest);
        setLowestVisibleKey (kLowest);
        setScrollButtonsVisible (false);
        setBlackNoteLengthProportion (0.60f);
        setBlackNoteWidthProportion (0.62f);
        setKeyPressBaseOctave (4);          // computer keys "a w s e d ..." play from C2 upwards
        setOctaveForMiddleC (3);
        setVelocity (0.8f, true);
        setColour (whiteNoteColourId, col::well);            // the bed between the keys
        setColour (blackNoteColourId, col::ink);
        setColour (keySeparatorLineColourId, juce::Colours::transparentBlack);
        setColour (shadowColourId, juce::Colours::transparentBlack);
        setColour (textLabelColourId, col::inkFaint);
    }

    void setAccent (juce::Colour c) override { accent = c; repaint(); }

    void resized() override
    {
        setKeyWidth (juce::jmax (4.0f, (float) getWidth() / 50.0f));
        juce::MidiKeyboardComponent::resized();
    }

    void drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool isDown, bool isOver,
                        juce::Colour, juce::Colour) override
    {
        auto key = area.reduced (0.6f, 0.0f).withTrimmedBottom (1.5f);
        juce::Path p;
        p.addRoundedRectangle (key.getX(), key.getY(), key.getWidth(), key.getHeight(), 3.0f, 3.0f, false, false, true, true);
        if (isDown)
            g.setGradientFill (juce::ColourGradient (accent.interpolatedWith (juce::Colours::white, 0.45f), 0.0f, key.getY(),
                                                     accent, 0.0f, key.getBottom(), false));
        else
            g.setGradientFill (juce::ColourGradient (isOver ? juce::Colour (0xfff4f6f9) : juce::Colours::white, 0.0f, key.getY(),
                                                     isOver ? juce::Colour (0xffe6eaf0) : juce::Colour (0xfff0f2f6), 0.0f, key.getBottom(), false));
        g.fillPath (p);
        g.setColour (isDown ? accent.darker (0.2f) : col::lineStrong.withAlpha (0.75f));
        g.strokePath (p, juce::PathStrokeType (0.8f));
        if (note % 12 == 0)
        {
            g.setColour (isDown ? juce::Colours::white : col::inkFaint);
            g.setFont (font (8.5f, true));
            g.drawText ("C" + juce::String (note / 12 - 2), key.withTrimmedBottom (3.0f), juce::Justification::centredBottom, false);
        }
    }

    void drawBlackNote (int, juce::Graphics& g, juce::Rectangle<float> area, bool isDown, bool isOver, juce::Colour) override
    {
        juce::Path p;
        p.addRoundedRectangle (area.getX(), area.getY(), area.getWidth(), area.getHeight(), 2.5f, 2.5f, false, false, true, true);
        g.setColour (isDown ? accent.darker (0.15f) : (isOver ? col::inkSoft.darker (0.3f) : col::ink));
        g.fillPath (p);
        if (! isDown)
        {
            g.setColour (juce::Colours::white.withAlpha (0.16f));
            g.fillRoundedRectangle (area.reduced (2.0f, 0.0f).withTrimmedTop (area.getHeight() - 5.0f).translated (0.0f, -2.0f), 1.0f);
        }
    }

private:
    juce::Colour accent { col::cobalt };
};

//==============================================================================
/// The six macros on one raised strip.
class MacroRow final : public juce::Component
{
public:
    explicit MacroRow (AmalgamProcessor& p)
    {
        static const char* const ids[6] = { "macro_viscosity", "macro_droplets", "macro_chrome", "macro_glitch", "macro_pulse", "macro_space" };
        for (auto* id : ids)
        {
            auto* param = p.apvts.getParameter (id);
            jassert (param != nullptr);
            addAndMakeVisible (knobs.add (new Knob (*param, param->getName (32), Knob::Style::macro, true)));
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (4.0f, 3.0f);
        drawPanel (g, r, 9.0f);
        g.setColour (col::line.withAlpha (0.8f));
        for (int i = 1; i < knobs.size(); ++i)
        {
            const float x = (float) knobs.getUnchecked (i)->getX();
            g.fillRect (x - 0.5f, r.getY() + 12.0f, 1.0f, r.getHeight() - 24.0f);
        }
    }

    void resized() override
    {
        const auto r = getLocalBounds().toFloat().reduced (10.0f, 3.0f);
        const float w = r.getWidth() / (float) knobs.size();
        for (int i = 0; i < knobs.size(); ++i)
            knobs.getUnchecked (i)->setBounds (juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).toNearestInt());
    }

private:
    juce::OwnedArray<Knob> knobs;
};
} // namespace

//==============================================================================
/// Everything lives here at the base design size; the editor scales this one component.
class AmalgamEditor::Root final : public juce::Component,
                                  public PopupHost
{
public:
    explicit Root (AmalgamProcessor& p)
        : proc (p), topBar (p), stage (p), macros (p), detail (p), keys (p.keyboardState)
    {
        setOpaque (true);
        setLookAndFeel (&look);
        setWantsKeyboardFocus (true);
        addAndMakeVisible (topBar);
        addAndMakeVisible (stage);
        addAndMakeVisible (macros);
        addAndMakeVisible (detail);
        addAndMakeVisible (keys);
        addChildComponent (popups);
        keys.setWantsKeyboardFocus (false);   // the root holds the focus and forwards the note keys
        topBar.onPresetChanged = [this] { refreshAccent(); };
        setSize (kBaseWidth, kBaseHeight);
        refreshAccent();
    }

    ~Root() override
    {
        setLookAndFeel (nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::background);
        // the well the keyboard sits in
        const auto bed = keys.getBounds().toFloat().expanded (4.0f, 3.0f);
        g.setColour (col::well);
        g.fillRoundedRectangle (bed, 6.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (bed.reduced (0.5f), 6.0f, 1.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        topBar.setBounds (r.removeFromTop (46));
        r.removeFromTop (5);
        stage.setBounds (r.removeFromTop (222).reduced (10, 0));
        r.removeFromTop (1);
        macros.setBounds (r.removeFromTop (64).reduced (9, 0));
        auto keyArea = r.removeFromBottom (62);
        keys.setBounds (keyArea.reduced (17, 0).withTrimmedTop (5).withTrimmedBottom (9));
        detail.setBounds (r.reduced (9, 0));
        popups.setBounds (getLocalBounds());
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        return ! popups.isActive() && keys.keyPressed (k);
    }

    bool keyStateChanged (bool isKeyDown) override
    {
        return ! popups.isActive() && keys.keyStateChanged (isKeyDown);
    }

    void focusLost (FocusChangeType) override
    {
        // never leave a computer-keyboard note hanging when the window loses the focus
        keys.keyStateChanged (false);
    }

    void refreshAccent()
    {
        auto& pm = proc.presets;
        const int f = pm.getCurrentFactoryIndex();
        const auto c = f >= 0 && f < pm.getNumFactory() ? col::forCategory (pm.getFactoryCategory (f)) : col::cobalt;
        applyAccentRecursively (*this, c);
    }

    void advance (double dtSeconds)
    {
        const auto dt = (float) juce::jlimit (0.0, 0.25, dtSeconds);
        auto& viz = proc.getViz();
        const auto ld = [] (const std::atomic<float>& a) { return a.load (std::memory_order_relaxed); };
        FrameData f;
        for (int i = 0; i < kMaxVoices; ++i)
        {
            const auto& v = viz.voice[i];
            f.voice[i].note = v.note.load (std::memory_order_relaxed);
            f.voice[i].droplets = v.droplets.load (std::memory_order_relaxed);
            f.voice[i].level = ld (v.level); f.voice[i].split = ld (v.split);
            f.voice[i].wobble = ld (v.wobble); f.voice[i].pitch = ld (v.pitch);
        }
        f.tiltX = ld (viz.tiltX); f.tiltY = ld (viz.tiltY);
        f.pulseGain = ld (viz.pulseGain); f.beatPhase = ld (viz.beatPhase); f.bpm = ld (viz.bpm);
        f.outLevelL = ld (viz.outLevelL); f.outLevelR = ld (viz.outLevelR); f.limiterGR = ld (viz.limiterGR);
        f.lfo1 = ld (viz.lfo1); f.lfo2 = ld (viz.lfo2);
        f.patternStep = viz.patternStep.load (std::memory_order_relaxed);
        f.glitchStep = viz.glitchStep.load (std::memory_order_relaxed);
        f.glitchType = viz.glitchType.load (std::memory_order_relaxed);
        f.activeVoices = viz.activeVoices.load (std::memory_order_relaxed);

        stage.advance (f, dt);
        topBar.update (f, dt);
        detail.update (f, dt);
    }

    // PopupHost
    void showList (juce::Component& anchor, juce::Rectangle<int> area, std::vector<ListItem> items, std::function<void (int)> onChoose) override
    {
        popups.showList (getLocalArea (&anchor, area), std::move (items), std::move (onChoose));
    }
    void showPrompt (juce::Component& anchor, const juce::String& title, const juce::String& initialText,
                     std::function<void (const juce::String&)> onAccept) override
    {
        popups.showPrompt (getLocalArea (&anchor, anchor.getLocalBounds()), title, initialText, std::move (onAccept));
    }
    void dismissPopups() override { popups.dismiss(); }
    void setHint (const juce::String& name, const juce::String& value) override { detail.setHint (name, value); }

    AmalgamProcessor& proc;
    Look look;
    TopBar topBar;
    Stage stage;
    MacroRow macros;
    DetailArea detail;
    Keys keys;
    PopupLayer popups;
};

//==============================================================================
/// Corner resize handle with our own drawing (three graphite dots).
class AmalgamEditor::Grip final : public juce::ResizableCornerComponent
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
AmalgamEditor::AmalgamEditor (AmalgamProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      vblank (this, [this] (double timestamp)
      {
          const double dt = lastVBlank > 0.0 ? juce::jlimit (0.0, 0.25, timestamp - lastVBlank) : 1.0 / 60.0;
          lastVBlank = timestamp;
          pendingDt += dt;
          // nothing moving: half rate is plenty for the idle shimmer
          if (root != nullptr && ! root->stage.isBusy())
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

AmalgamEditor::~AmalgamEditor()
{
    vblank = {};          // stop frame callbacks before anything is torn down
    grip.reset();
    root.reset();
}

void AmalgamEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::background);
}

void AmalgamEditor::resized()
{
    if (root == nullptr) return;
    const float s = (float) getWidth() / (float) kBaseWidth;
    root->setTransform (juce::AffineTransform::scale (s));
    root->setBounds (0, 0, kBaseWidth, kBaseHeight);
    root->stage.setRootScale (s);
    root->popups.dismiss();
    if (grip != nullptr)
    {
        const int g = juce::roundToInt (14.0f * s);
        grip->setBounds (getWidth() - g - 1, getHeight() - g - 1, g, g);
        grip->toFront (false);
    }
    proc.editorWidth = getWidth();
    proc.editorHeight = getHeight();
}

void AmalgamEditor::advanceFrame (double dtSeconds) { root->advance (dtSeconds); }
void AmalgamEditor::setTab (int index) { root->detail.setTab (index); }
double AmalgamEditor::benchmarkStage (int frames, float pixelScale) { return root->stage.benchmark (frames, pixelScale); }

juce::StringArray AmalgamEditor::getReachableParameterIds() const
{
    juce::StringArray ids { "tilt_x", "tilt_y" };   // the stage itself
    ids.addArray (root->detail.getLaneParameterIds());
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

void AmalgamEditor::showPresetBrowser() { root->topBar.openBrowser(); }
void AmalgamEditor::showGlitchList (int step) { root->detail.openGlitchList (step); }
void AmalgamEditor::previewCategoryAccent (const juce::String& category) { applyAccentRecursively (*root, col::forCategory (category)); }

void AmalgamEditor::showSelectorList (const juce::String& parameterId)
{
    auto shown = [this] (juce::Component& c)
    {
        for (auto* p = &c; p != nullptr && p != root.get(); p = p->getParentComponent())
            if (! p->isVisible()) return false;
        return true;
    };
    std::function<bool (juce::Component&)> walk = [&] (juce::Component& c)
    {
        if (auto* sel = dynamic_cast<Selector*> (&c))
            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (&sel->getParameter()))
                if (withId->paramID == parameterId && shown (*sel)) { sel->openList(); return true; }
        for (auto* child : c.getChildren())
            if (walk (*child)) return true;
        return false;
    };
    walk (*root);
}

} // namespace am::ui

namespace am
{
juce::AudioProcessorEditor* createAmalgamEditor (AmalgamProcessor& p)
{
    return new ui::AmalgamEditor (p);
}
}
