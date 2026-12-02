#include "Controls.h"

namespace qs::ui
{
namespace
{
constexpr float kArcStart = -2.3562f, kArcEnd = 2.3562f;   // +-135 degrees from 12 o'clock

void drawSwitch (juce::Graphics& g, juce::Rectangle<float> r, bool on, juce::Colour accent, bool hover)
{
    const float rad = r.getHeight() * 0.5f;
    g.setColour (on ? accent : (hover ? col::lineStrong : col::line.darker (0.06f)));
    g.fillRoundedRectangle (r, rad);
    if (! on)
    {
        g.setColour (col::lineStrong);
        g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
    }
    const float d = r.getHeight() - 4.0f;
    const auto thumb = juce::Rectangle<float> (on ? r.getRight() - d - 2.0f : r.getX() + 2.0f, r.getY() + 2.0f, d, d);
    g.setColour (col::shadow.withAlpha (0.18f));
    g.fillEllipse (thumb.translated (0.0f, 0.8f));
    g.setColour (juce::Colours::white);
    g.fillEllipse (thumb);
}

void drawChevron (juce::Graphics& g, juce::Point<float> c, float size, int direction, juce::Colour colour, float thickness = 1.4f)
{
    // direction: 0 left, 1 right, 2 down
    juce::Path p;
    if (direction == 2)
    {
        p.startNewSubPath (c.x - size, c.y - size * 0.5f);
        p.lineTo (c.x, c.y + size * 0.5f);
        p.lineTo (c.x + size, c.y - size * 0.5f);
    }
    else
    {
        const float s = direction == 0 ? 1.0f : -1.0f;
        p.startNewSubPath (c.x + s * size * 0.5f, c.y - size);
        p.lineTo (c.x - s * size * 0.5f, c.y);
        p.lineTo (c.x + s * size * 0.5f, c.y + size);
    }
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
} // namespace

/// Common vertical anatomy of a detail-page cell so knobs, toggles and selectors line up.
CellGeom cellGeom (juce::Rectangle<float> b)
{
    const float labelH = 13.0f, valueH = 15.0f, gap = 5.0f;
    const float bodyH = juce::jlimit (24.0f, 46.0f, b.getHeight() - labelH - valueH - 2.0f * gap);
    const float total = labelH + valueH + 2.0f * gap + bodyH;
    auto r = b.withSizeKeepingCentre (b.getWidth(), total);
    CellGeom g;
    g.label = r.removeFromTop (labelH);
    r.removeFromTop (gap);
    g.body = r.removeFromTop (bodyH);
    r.removeFromTop (gap);
    g.value = r.removeFromTop (valueH);
    return g;
}

void drawCellLabel (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, bool strong)
{
    g.setColour (strong ? col::ink : col::inkSoft);
    g.setFont (font (10.0f, false, 0.07f));
    drawFitted (g, text.toUpperCase(), area.expanded (2.0f, 1.0f), juce::Justification::centred, 0.72f);
}

void drawCellValue (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area, juce::Colour c, bool bold)
{
    g.setColour (c);
    g.setFont (font (11.5f, bold));
    drawFitted (g, text, area.expanded (2.0f, 1.0f), juce::Justification::centred, 0.72f);
}

//==============================================================================
PopupHost* PopupHost::find (juce::Component& c)
{
    for (auto* p = &c; p != nullptr; p = p->getParentComponent())
        if (auto* h = dynamic_cast<PopupHost*> (p))
            return h;
    return nullptr;
}

//==============================================================================
ParamControl::ParamControl (juce::RangedAudioParameter& p, juce::String labelText)
    : param (p),
      attachment (p, [this] (float) { repaint(); if (onValueChange) onValueChange(); }, nullptr),
      label (std::move (labelText))
{
    setRepaintsOnMouseActivity (false);
}

void ParamControl::setNormAsGesture (float norm)
{
    attachment.setValueAsCompleteGesture (param.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, norm)));
}

//==============================================================================
Knob::Knob (juce::RangedAudioParameter& p, juce::String labelText, Style s, bool isBipolar)
    : ParamControl (p, std::move (labelText)), style (s), bipolar (isBipolar)
{
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void Knob::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const bool macro = style == Style::macro;
    const float norm = getNorm();
    const bool active = dragging || hover;

    juce::Rectangle<float> body, labelArea, valueArea;
    if (macro)
    {
        const float textH = 34.0f;
        const float d = juce::jmin (b.getWidth() - 34.0f, b.getHeight() - textH - 20.0f);
        auto r = b.withSizeKeepingCentre (b.getWidth(), d + 20.0f + textH);
        body = r.removeFromTop (d + 20.0f).withSizeKeepingCentre (d, d);
        labelArea = r.removeFromTop (17.0f);
        valueArea = r.removeFromTop (16.0f);
    }
    else
    {
        const auto cg = cellGeom (b);
        const float d = juce::jmin (cg.body.getHeight(), b.getWidth() - 14.0f) - 6.0f;
        body = cg.body.withSizeKeepingCentre (d, d);
        labelArea = cg.label;
        valueArea = cg.value;
    }

    const auto centre = body.getCentre();
    const float rBody = body.getWidth() * 0.5f;
    const float rArc = rBody + (macro ? 9.0f : 4.5f);
    const float thick = macro ? 3.6f : 2.6f;

    // ---- track + value arc
    {
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, rArc, rArc, 0.0f, kArcStart, kArcEnd, true);
        g.setColour (col::line);
        g.strokePath (track, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float angle = kArcStart + (kArcEnd - kArcStart) * norm;
        float from = kArcStart;
        if (bipolar)
        {
            const float mid = macro ? 0.5f : param.convertTo0to1 (0.0f);
            from = kArcStart + (kArcEnd - kArcStart) * mid;
            // centre detent tick
            const auto dir = juce::Point<float> (std::sin (from), -std::cos (from));
            g.setColour (col::lineStrong);
            g.drawLine ({ centre + dir * (rArc + thick * 0.5f + 1.5f), centre + dir * (rArc + thick * 0.5f + (macro ? 6.0f : 4.0f)) }, 1.2f);
        }
        if (std::abs (angle - from) > 0.003f)
        {
            juce::Path value;
            value.addCentredArc (centre.x, centre.y, rArc, rArc, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
            g.setColour (accent);
            g.strokePath (value, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    // ---- body
    {
        softShadowEllipse (g, body, macro ? 4.5f : 3.0f, macro ? 0.15f : 0.12f, macro ? 2.5f : 1.5f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white, centre.x, body.getY(),
                                                 juce::Colour (0xffe9ecf1), centre.x, body.getBottom(), false));
        g.fillEllipse (body);
        g.setColour (active ? col::lineStrong : col::line.darker (0.05f));
        g.drawEllipse (body.reduced (0.5f), 1.0f);

        if (macro)
        {
            // brushed cap: a second disc catching the light, echoing the mercury
            const auto cap = body.reduced (rBody * 0.20f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffdfe3ea), cap.getX(), cap.getY(),
                                                     juce::Colour (0xfffdfdfe), cap.getRight(), cap.getBottom(), false));
            g.fillEllipse (cap);
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            g.drawEllipse (cap.reduced (0.6f), 1.0f);
            g.setColour (col::line.darker (0.1f));
            g.drawEllipse (cap, 0.8f);
        }

        const float angle = kArcStart + (kArcEnd - kArcStart) * norm;
        const auto dir = juce::Point<float> (std::sin (angle), -std::cos (angle));
        g.setColour (dragging ? accent : col::ink);
        if (macro)
            g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (centre + dir * (rBody * 0.62f)));
        else
            g.drawLine ({ centre + dir * (rBody * 0.38f), centre + dir * (rBody * 0.80f) }, 1.8f);
    }

    // ---- text
    const auto valueText = param.getCurrentValueAsText();
    if (macro)
    {
        g.setColour (col::ink);
        g.setFont (font (12.5f, true, 0.10f));
        drawFitted (g, label.toUpperCase(), labelArea, juce::Justification::centred, 0.8f);
        g.setColour (active ? accent : col::inkSoft);
        g.setFont (font (12.0f, dragging));
        drawFitted (g, valueText, valueArea, juce::Justification::centred, 0.8f);
    }
    else
    {
        drawCellLabel (g, label, labelArea, active);
        drawCellValue (g, valueText, valueArea, dragging ? accent.darker (0.15f) : (hover ? col::ink : col::inkSoft), dragging);
    }
}

void Knob::mouseDown (const juce::MouseEvent& e)
{
    if (auto* h = PopupHost::find (*this)) h->dismissPopups();
    dragging = true;
    dragNorm = getNorm();
    lastY = e.position.y;
    attachment.beginGesture();
    repaint();
}

void Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const float dy = lastY - e.position.y;
    lastY = e.position.y;
    const float sens = e.mods.isShiftDown() ? 1.0f / 1400.0f : 1.0f / 190.0f;
    dragNorm = juce::jlimit (0.0f, 1.0f, dragNorm + dy * sens);
    attachment.setValueAsPartOfGesture (param.convertFrom0to1 (dragNorm));
}

void Knob::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    attachment.endGesture();
    repaint();
}

void Knob::mouseDoubleClick (const juce::MouseEvent&)
{
    // The second press of the double-click has already opened a drag gesture: reuse it.
    if (dragging)
    {
        dragNorm = param.getDefaultValue();
        attachment.setValueAsPartOfGesture (param.convertFrom0to1 (dragNorm));
    }
    else
        setNormAsGesture (param.getDefaultValue());
}

void Knob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (dragging) return;
    const float amount = (std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
    if (amount == 0.0f) return;
    setNormAsGesture (getNorm() + amount * (e.mods.isShiftDown() ? 0.02f : 0.12f));
}

//==============================================================================
Toggle::Toggle (juce::RangedAudioParameter& p, juce::String labelText, Style s)
    : ParamControl (p, std::move (labelText)), style (s)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Toggle::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const bool on = isOn();
    if (style == Style::header)
    {
        drawSwitch (g, b.withSizeKeepingCentre (26.0f, 14.0f), on, accent, hover);
        return;
    }
    if (style == Style::pill)
    {
        const auto r = b.reduced (0.5f);
        const float rad = 6.0f;
        g.setColour (on ? accent : (hover ? col::panelHi : col::well));
        g.fillRoundedRectangle (r, rad);
        g.setColour (on ? accent.darker (0.12f) : (hover ? col::lineStrong : col::line));
        g.drawRoundedRectangle (r, rad, 1.0f);

        // snowflake glyph
        const auto fg = on ? juce::Colours::white : col::inkSoft;
        const auto c = juce::Point<float> (r.getX() + 15.0f, r.getCentreY());
        g.setColour (fg);
        for (int i = 0; i < 3; ++i)
        {
            const float a = juce::MathConstants<float>::pi * (float) i / 3.0f;
            const auto d = juce::Point<float> (std::sin (a), std::cos (a)) * 5.2f;
            g.drawLine ({ c - d, c + d }, 1.3f);
        }
        g.setFont (font (11.0f, true, 0.09f));
        drawFitted (g, label.toUpperCase(), r.withTrimmedLeft (25.0f).withTrimmedRight (6.0f), juce::Justification::centredLeft, 0.8f);
        return;
    }

    const auto cg = cellGeom (b);
    drawCellLabel (g, label, cg.label, hover);
    drawSwitch (g, cg.body.withSizeKeepingCentre (34.0f, 18.0f), on, accent, hover);
    drawCellValue (g, on ? "On" : "Off", cg.value, on ? col::ink : col::inkFaint, false);
}

void Toggle::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition())) return;
    if (auto* h = PopupHost::find (*this)) h->dismissPopups();
    setNormAsGesture (isOn() ? 0.0f : 1.0f);
}

//==============================================================================
Selector::Selector (juce::RangedAudioParameter& p, juce::String labelText, Style s)
    : ParamControl (p, std::move (labelText)), style (s)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

int Selector::numSteps() const { return juce::jmax (2, param.getNumSteps()); }
int Selector::currentIndex() const { return juce::roundToInt (param.getValue() * (float) (numSteps() - 1)); }
void Selector::setIndex (int i)
{
    i = juce::jlimit (0, numSteps() - 1, i);
    if (i != currentIndex())
        setNormAsGesture ((float) i / (float) (numSteps() - 1));
}

juce::Rectangle<float> Selector::boxArea() const
{
    const auto b = getLocalBounds().toFloat();
    if (style == Style::inlineLabel) return b.reduced (0.5f);
    const auto cg = cellGeom (b);
    return cg.body.withSizeKeepingCentre (juce::jmin (b.getWidth() - 6.0f, 92.0f), 24.0f);
}

int Selector::zoneAt (juce::Point<float> p) const
{
    const auto box = boxArea();
    if (! box.expanded (2.0f).contains (p)) return 2;
    if (style == Style::inlineLabel) return 0;
    if (p.x < box.getX() + 15.0f) return -1;
    if (p.x > box.getRight() - 15.0f) return 1;
    return 0;
}

void Selector::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const auto box = boxArea();
    const auto text = param.getCurrentValueAsText();
    const float rad = 6.0f;

    g.setColour (hover ? col::panelHi : col::well);
    g.fillRoundedRectangle (box, rad);
    g.setColour (hover ? col::lineStrong : col::line);
    g.drawRoundedRectangle (box, rad, 1.0f);

    if (style == Style::inlineLabel)
    {
        auto r = box.reduced (9.0f, 0.0f);
        g.setFont (font (9.5f, false, 0.09f));
        g.setColour (col::inkFaint);
        const float lw = textWidth (g.getCurrentFont(), label.toUpperCase()) + 7.0f;
        g.drawText (label.toUpperCase(), r.removeFromLeft (lw), juce::Justification::centredLeft, false);
        drawChevron (g, { r.getRight() - 4.0f, r.getCentreY() }, 3.2f, 2, col::inkSoft);
        r.removeFromRight (12.0f);
        g.setColour (col::ink);
        g.setFont (font (12.0f, true));
        drawFitted (g, text, r, juce::Justification::centredLeft, 0.75f);
        return;
    }

    const auto cg = cellGeom (b);
    drawCellLabel (g, label, cg.label, hover);
    g.setColour (col::ink);
    g.setFont (font (11.5f, true));
    drawFitted (g, text, box.reduced (14.0f, 0.0f), juce::Justification::centred, 0.7f);
    const int idx = currentIndex();
    drawChevron (g, { box.getX() + 8.0f, box.getCentreY() }, 3.0f, 0,
                 idx <= 0 ? col::line : (hoverZone == -1 ? accent : col::inkFaint));
    drawChevron (g, { box.getRight() - 8.0f, box.getCentreY() }, 3.0f, 1,
                 idx >= numSteps() - 1 ? col::line : (hoverZone == 1 ? accent : col::inkFaint));

    // position pips under the box
    const int n = numSteps();
    if (n <= 16)
    {
        const float pipW = juce::jmin (5.0f, (box.getWidth() - 8.0f) / (float) n - 1.5f);
        const float total = (float) n * (pipW + 1.5f) - 1.5f;
        float x = cg.value.getCentreX() - total * 0.5f;
        const float y = cg.value.getY() + 4.0f;
        for (int i = 0; i < n; ++i, x += pipW + 1.5f)
        {
            g.setColour (i == idx ? accent : col::line);
            g.fillRoundedRectangle (x, y, pipW, 2.5f, 1.2f);
        }
    }
}

void Selector::mouseExit (const juce::MouseEvent&)
{
    hover = false;
    hoverZone = 2;
    repaint();
}

void Selector::mouseMove (const juce::MouseEvent& e)
{
    const int z = zoneAt (e.position);
    if (z != hoverZone) { hoverZone = z; repaint(); }
}

void Selector::mouseUp (const juce::MouseEvent& e)
{
    const int z = zoneAt (e.position);
    auto* host = PopupHost::find (*this);
    if (z == 2) { if (host != nullptr) host->dismissPopups(); return; }
    if (z != 0)
    {
        if (host != nullptr) host->dismissPopups();
        setIndex (currentIndex() + z);
        return;
    }
    juce::ignoreUnused (host);
    openList();
}

void Selector::openList()
{
    auto* host = PopupHost::find (*this);
    if (host == nullptr) return;
    std::vector<ListItem> items;
    const int n = numSteps(), cur = currentIndex();
    for (int i = 0; i < n; ++i)
        items.push_back ({ param.getText ((float) i / (float) (n - 1), 64), i, false, i == cur, false });
    juce::Component::SafePointer<Selector> safe (this);
    host->showList (*this, std::move (items), [safe] (int id) { if (safe != nullptr) safe->setIndex (id); });
}

void Selector::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    wheelAccum += (std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
    const float step = 0.08f;
    while (wheelAccum > step) { wheelAccum -= step; setIndex (currentIndex() + 1); }
    while (wheelAccum < -step) { wheelAccum += step; setIndex (currentIndex() - 1); }
}

//==============================================================================
FlatButton::FlatButton (juce::String t, Icon i) : text (std::move (t)), icon (i)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void FlatButton::mouseUp (const juce::MouseEvent& e)
{
    const bool wasDown = down;
    down = false;
    repaint();
    if (wasDown && isEnabled() && getLocalBounds().contains (e.getPosition()) && onClick)
        onClick();
}

void FlatButton::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool en = isEnabled();
    const float rad = 6.0f;
    if (toggled)
    {
        g.setColour (accent);
        g.fillRoundedRectangle (r, rad);
    }
    else if (framed || (hover && en))
    {
        g.setColour (down && en ? col::line : (hover && en ? col::panelHi : col::well));
        g.fillRoundedRectangle (r, rad);
        g.setColour (hover && en ? col::lineStrong : col::line);
        g.drawRoundedRectangle (r, rad, 1.0f);
    }

    const auto fg = toggled ? juce::Colours::white : (en ? (hover ? col::ink : col::inkSoft) : col::lineStrong);
    auto content = r;
    if (icon == Icon::prev || icon == Icon::next)
        drawChevron (g, r.getCentre(), 4.0f, icon == Icon::prev ? 0 : 1, fg, 1.6f);
    else if (icon == Icon::chevron)
    {
        drawChevron (g, { r.getRight() - 12.0f, r.getCentreY() }, 3.6f, 2, fg, 1.5f);
        content = r.withTrimmedRight (20.0f);
    }
    else if (icon == Icon::trash)
    {
        const auto c = r.getCentre();
        juce::Path p;
        p.addRoundedRectangle (c.x - 4.5f, c.y - 3.0f, 9.0f, 9.0f, 1.5f);
        p.startNewSubPath (c.x - 6.5f, c.y - 4.5f); p.lineTo (c.x + 6.5f, c.y - 4.5f);
        p.startNewSubPath (c.x - 2.0f, c.y - 6.5f); p.lineTo (c.x + 2.0f, c.y - 6.5f);
        p.startNewSubPath (c.x - 1.5f, c.y - 0.5f); p.lineTo (c.x - 1.5f, c.y + 3.5f);
        p.startNewSubPath (c.x + 1.5f, c.y - 0.5f); p.lineTo (c.x + 1.5f, c.y + 3.5f);
        g.setColour (en && hover ? col::danger : fg);
        g.strokePath (p, juce::PathStrokeType (1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    if (text.isNotEmpty())
    {
        g.setColour (fg.interpolatedWith (col::ink, toggled || ! en ? 0.0f : 0.35f));
        g.setFont (font (textSize, bold));
        drawFitted (g, text, content.reduced (just == juce::Justification::centred ? 4.0f : 10.0f, 0.0f), just, 0.75f);
    }
}

//==============================================================================
float LevelBar::toDisplay (float linear) noexcept
{
    if (linear <= 1.0e-3f) return 0.0f;
    const float db = 20.0f * std::log10 (linear);
    return juce::jlimit (0.0f, 1.0f, (db + 54.0f) / 54.0f);
}

void LevelBar::setLevel (float target, float dt)
{
    target = juce::jlimit (0.0f, 1.0f, target);
    shown = target > shown ? target : shown + (target - shown) * juce::jmin (1.0f, dt * 9.0f);
    if (shown < 0.002f) shown = 0.0f;
    if (std::abs (shown - lastPainted) > 0.006f)
        repaint();
}

void LevelBar::paint (juce::Graphics& g)
{
    lastPainted = shown;
    const auto r = getLocalBounds().toFloat();
    const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
    g.setColour (col::well.darker (0.04f));
    g.fillRoundedRectangle (r, rad);
    if (shown <= 0.0f) return;
    auto fill = r;
    if (vertical)
        fill = inverted ? r.withHeight (juce::jmax (r.getWidth(), r.getHeight() * shown))
                        : r.withTop (r.getBottom() - juce::jmax (r.getWidth(), r.getHeight() * shown));
    else
        fill = inverted ? r.withLeft (r.getRight() - juce::jmax (r.getHeight(), r.getWidth() * shown))
                        : r.withWidth (juce::jmax (r.getHeight(), r.getWidth() * shown));
    g.setColour (colour);
    g.fillRoundedRectangle (fill, rad);
}

} // namespace qs::ui
