// Custom-drawn controls: knob, toggle, stepped selector, amount bar, buttons, meters, and the
// interface the editor root offers to them (in-editor popups and the hint line).
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Theme.h"

namespace am::ui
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
    /// area is in the anchor component's coordinates.
    virtual void showList (juce::Component& anchor, juce::Rectangle<int> area, std::vector<ListItem> items, std::function<void (int)> onChoose) = 0;
    virtual void showPrompt (juce::Component& anchor, const juce::String& title, const juce::String& initialText,
                             std::function<void (const juce::String&)> onAccept) = 0;
    virtual void dismissPopups() = 0;
    /// Text for the hint line (empty = default help).
    virtual void setHint (const juce::String& name, const juce::String& value) = 0;

    static PopupHost* find (juce::Component&);
};

/// Opens the host's context menu for a parameter (automation, MIDI learn...) if the host offers one.
bool showHostContextMenu (juce::Component& source, juce::RangedAudioParameter&, const juce::MouseEvent&);

//==============================================================================
/// Common vertical anatomy of a detail-page cell so knobs, toggles, selectors and scopes line up.
struct CellGeom
{
    juce::Rectangle<float> label, body, value;
};
CellGeom cellGeom (juce::Rectangle<float> cellBounds);
void drawCellLabel (juce::Graphics&, const juce::String& text, juce::Rectangle<float> area, bool strong);
void drawCellValue (juce::Graphics&, const juce::String& text, juce::Rectangle<float> area, juce::Colour, bool bold);
void drawChevron (juce::Graphics&, juce::Point<float> centre, float size, int direction, juce::Colour, float thickness = 1.4f);

//==============================================================================
/// Base for everything bound to one parameter.
class ParamControl : public juce::Component,
                     public AccentClient
{
public:
    ParamControl (juce::RangedAudioParameter&, juce::String labelText);

    void setAccent (juce::Colour c) override { accent = c; repaint(); }
    juce::RangedAudioParameter& getParameter() noexcept { return param; }
    std::function<void()> onValueChange;

protected:
    float getNorm() const { return param.getValue(); }
    void setNormAsGesture (float norm);                 // complete gesture
    void pushHint();
    /// Right-click: hand over to the host. Returns true if the event was a popup-menu click.
    bool handlePopupClick (const juce::MouseEvent&);
    void mouseEnter (const juce::MouseEvent&) override { hover = true; pushHint(); repaint(); }
    void mouseExit (const juce::MouseEvent&) override;

    juce::RangedAudioParameter& param;
    juce::ParameterAttachment attachment;
    juce::String label;
    juce::Colour accent { col::cobalt };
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
/// Slim horizontal bipolar slider with the value written inside (modulation amounts).
class AmountBar final : public ParamControl
{
public:
    explicit AmountBar (juce::RangedAudioParameter&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    bool dragging = false;
    float dragNorm = 0.0f, lastX = 0.0f;
};

//==============================================================================
class Toggle final : public ParamControl
{
public:
    enum class Style { cell, header };
    Toggle (juce::RangedAudioParameter&, juce::String labelText, Style = Style::cell);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isOn() const { return param.getValue() > 0.5f; }

private:
    Style style;
    bool popupClick = false;
};

//==============================================================================
/// Choice / Int parameters: click opens a list, arrows and wheel step.
class Selector final : public ParamControl
{
public:
    enum class Style { cell, inlineLabel, compact };
    Selector (juce::RangedAudioParameter&, juce::String labelText, Style = Style::cell);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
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
    bool popupClick = false;
};

//==============================================================================
class FlatButton final : public juce::Component,
                         public AccentClient
{
public:
    enum class Icon { none, prev, next, trash, chevron };
    explicit FlatButton (juce::String text = {}, Icon = Icon::none);

    void setText (const juce::String& t) { if (text != t) { text = t; repaint(); } }
    void setToggled (bool b) { if (toggled != b) { toggled = b; repaint(); } }
    void setAccent (juce::Colour c) override { accent = c; repaint(); }
    void setFramed (bool b) { framed = b; }
    void setBold (bool b) { bold = b; }
    void setTextSize (float s) { textSize = s; }
    void setJustification (juce::Justification j) { just = j; }
    void setHint (juce::String h) { hint = std::move (h); }
    std::function<void()> onClick;

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override { down = true; repaint(); }
    void mouseUp (const juce::MouseEvent&) override;
    void enablementChanged() override { repaint(); }

private:
    juce::String text, hint;
    Icon icon;
    juce::Colour accent { col::cobalt };
    juce::Justification just { juce::Justification::centred };
    float textSize = 12.5f;
    bool hover = false, down = false, toggled = false, framed = true, bold = false;
};

//==============================================================================
/// Slim level bar, value 0..1 on a dB-ish scale.
class LevelBar final : public juce::Component
{
public:
    LevelBar() { setInterceptsMouseClicks (false, false); }
    void setColour (juce::Colour c) { colour = c; }
    void setLevel (float display01, float dt);
    void setInverted (bool b) { inverted = b; }   // fills from the right (gain reduction)
    void paint (juce::Graphics&) override;

    static float toDisplay (float linear) noexcept;  // -54..0 dB -> 0..1

private:
    bool inverted = false;
    juce::Colour colour { col::ink };
    float shown = 0.0f, lastPainted = -1.0f;
};

} // namespace am::ui
