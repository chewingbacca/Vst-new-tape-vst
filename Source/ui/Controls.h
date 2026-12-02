// Custom-drawn controls: knob, toggle, stepped selector, buttons, meters, and the popup host interface.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"

namespace qs::ui
{
//==============================================================================
struct ListItem
{
    juce::String text;
    int id = -1;
    bool header = false;
    bool ticked = false;
    bool hint = false;     // a quiet, non-selectable line of help text
};

/// Implemented by the editor's root: popups are drawn inside the editor (no extra windows).
class PopupHost
{
public:
    virtual ~PopupHost() = default;
    virtual void showList (juce::Component& anchor, std::vector<ListItem> items, std::function<void (int)> onChoose) = 0;
    virtual void showPrompt (juce::Component& anchor, const juce::String& title, const juce::String& initialText,
                             std::function<void (const juce::String&)> onAccept) = 0;
    virtual void dismissPopups() = 0;

    static PopupHost* find (juce::Component&);
};

//==============================================================================
/// Common vertical anatomy of a detail-page cell so knobs, toggles, selectors and scopes line up.
struct CellGeom
{
    juce::Rectangle<float> label, body, value;
};
CellGeom cellGeom (juce::Rectangle<float> cellBounds);
void drawCellLabel (juce::Graphics&, const juce::String& text, juce::Rectangle<float> area, bool strong);
void drawCellValue (juce::Graphics&, const juce::String& text, juce::Rectangle<float> area, juce::Colour, bool bold);

//==============================================================================
/// Base for everything bound to one parameter.
class ParamControl : public juce::Component
{
public:
    ParamControl (juce::RangedAudioParameter&, juce::String labelText);

    void setAccent (juce::Colour c) { accent = c; repaint(); }
    juce::RangedAudioParameter& getParameter() noexcept { return param; }
    std::function<void()> onValueChange;

protected:
    float getNorm() const { return param.getValue(); }
    void setNormAsGesture (float norm);                 // complete gesture
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }

    juce::RangedAudioParameter& param;
    juce::ParameterAttachment attachment;
    juce::String label;
    juce::Colour accent { col::accent };
    bool hover = false;
};

//==============================================================================
class Knob final : public ParamControl
{
public:
    enum class Style { small, macro };
    Knob (juce::RangedAudioParameter&, juce::String labelText, Style = Style::small, bool bipolar = false);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    Style style;
    bool bipolar;
    bool dragging = false;
    float dragNorm = 0.0f;
    float lastY = 0.0f;
};

//==============================================================================
class Toggle final : public ParamControl
{
public:
    enum class Style { cell, header, pill };
    Toggle (juce::RangedAudioParameter&, juce::String labelText, Style = Style::cell);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isOn() const { return param.getValue() > 0.5f; }

private:
    Style style;
};

//==============================================================================
/// Choice / Int parameters: click opens a list, arrows and wheel step.
class Selector final : public ParamControl
{
public:
    enum class Style { cell, inlineLabel };
    Selector (juce::RangedAudioParameter&, juce::String labelText, Style = Style::cell);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void openList();

private:
    juce::Rectangle<float> boxArea() const;
    int numSteps() const;
    int currentIndex() const;
    void setIndex (int);
    int zoneAt (juce::Point<float>) const;   // -1 left arrow, +1 right arrow, 0 body, 2 outside

    Style style;
    int hoverZone = 2;
    float wheelAccum = 0.0f;
};

//==============================================================================
class FlatButton final : public juce::Component
{
public:
    enum class Icon { none, prev, next, trash, chevron };
    explicit FlatButton (juce::String text = {}, Icon = Icon::none);

    void setText (const juce::String& t) { if (text != t) { text = t; repaint(); } }
    void setToggled (bool b) { if (toggled != b) { toggled = b; repaint(); } }
    void setAccent (juce::Colour c) { accent = c; repaint(); }
    void setFramed (bool b) { framed = b; }
    void setBold (bool b) { bold = b; }
    void setTextSize (float s) { textSize = s; }
    void setJustification (juce::Justification j) { just = j; }
    std::function<void()> onClick;

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; down = false; repaint(); }
    void mouseDown (const juce::MouseEvent&) override { down = true; repaint(); }
    void mouseUp (const juce::MouseEvent&) override;
    void enablementChanged() override { repaint(); }

private:
    juce::String text;
    Icon icon;
    juce::Colour accent { col::accent };
    juce::Justification just { juce::Justification::centred };
    float textSize = 12.5f;
    bool hover = false, down = false, toggled = false, framed = true, bold = false;
};

//==============================================================================
/// Slim level bar (vertical or horizontal), value 0..1 on a dB-ish scale.
class LevelBar final : public juce::Component
{
public:
    explicit LevelBar (bool verticalBar = true) : vertical (verticalBar) { setInterceptsMouseClicks (false, false); }
    void setColour (juce::Colour c) { colour = c; }
    /// linear peak -> smoothed display. Returns true if a repaint was triggered.
    void setLevel (float linearPeak, float dt);
    void setInverted (bool b) { inverted = b; }   // fills from the top/right (gain reduction)
    void paint (juce::Graphics&) override;

    static float toDisplay (float linear) noexcept;  // -60..0 dB -> 0..1

private:
    bool vertical, inverted = false;
    juce::Colour colour { col::ink };
    float shown = 0.0f, lastPainted = -1.0f;
};

} // namespace qs::ui
