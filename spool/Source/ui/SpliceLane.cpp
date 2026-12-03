#include "SpliceLane.h"

namespace sp::ui
{
namespace
{
constexpr float kNumberRow = 13.0f;
const char* const kSpliceShort[7] = { "", "1/8", "1/16", "1/32", "REV", "STOP", "GATE" };

juce::Rectangle<float> laneColumn (juce::Rectangle<float> b, int i)
{
    const float groupGap = 5.0f, gap = 3.0f;
    const float w = (b.getWidth() - 3.0f * groupGap - 12.0f * gap) / 16.0f;
    const float x = b.getX() + (float) i * w + (float) (i - i / 4) * gap + (float) (i / 4) * groupGap;
    return { x, b.getY(), w, b.getHeight() };
}

int columnAt (juce::Rectangle<float> b, juce::Point<float> p)
{
    if (! b.contains (p)) return -1;
    for (int i = 0; i < kSteps; ++i)
    {
        const auto c = laneColumn (b, i);
        if (p.x < c.getRight() + 1.5f) return i;
    }
    return kSteps - 1;
}

int plainInt (const juce::RangedAudioParameter& p)
{
    return juce::roundToInt (p.convertFrom0to1 (p.getValue()));
}

void drawStepNumber (juce::Graphics& g, juce::Rectangle<float> column, int i, bool strong, juce::Colour strongColour)
{
    g.setColour (strong ? strongColour : ((i % 4) == 0 ? col::inkSoft : col::inkFaint));
    g.setFont (font (8.5f, strong || (i % 4) == 0));
    g.drawText (juce::String (i + 1), column.withTop (column.getBottom() - kNumberRow + 2.0f), juce::Justification::centred, false);
}
} // namespace

//==============================================================================
SpliceLane::SpliceLane (SpoolProcessor& p)
    : onParam (*p.apvts.getParameter ("splice_on")),
      onAttach (onParam, [this] (float) { repaint(); }, nullptr)
{
    for (int i = 0; i < kSteps; ++i)
    {
        params[i] = p.apvts.getParameter ("splice" + juce::String (i + 1) + "_type");
        jassert (params[i] != nullptr);
        attach[i] = std::make_unique<juce::ParameterAttachment> (*params[i], [this, i] (float) { repaint(); if (i == hoverCell) hintFor (i); }, nullptr);
    }
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

juce::StringArray SpliceLane::getParameterIds() const
{
    juce::StringArray ids;
    for (int i = 0; i < kSteps; ++i) ids.add ("splice" + juce::String (i + 1) + "_type");
    return ids;
}

void SpliceLane::setActiveStep (int step, int type)
{
    if (step != active || type != activeType) { active = step; activeType = type; repaint(); }
}

juce::Rectangle<float> SpliceLane::cellArea (int i) const { return laneColumn (getLocalBounds().toFloat(), i); }
int SpliceLane::cellAt (juce::Point<float> p) const { return columnAt (getLocalBounds().toFloat(), p); }
int SpliceLane::typeOf (int i) const { return juce::jlimit (0, 6, plainInt (*params[i])); }

void SpliceLane::setType (int i, int type)
{
    type = juce::jlimit (0, 6, type);
    if (type != typeOf (i)) attach[i]->setValueAsCompleteGesture ((float) type);
}

void SpliceLane::hintFor (int i)
{
    auto* h = PopupHost::find (*this);
    if (h == nullptr) return;
    if (i < 0) h->setHint ({}, {});
    else h->setHint (params[i]->getName (64), params[i]->getCurrentValueAsText() + "   (click to choose, wheel to step)");
}

void SpliceLane::paint (juce::Graphics& g)
{
    const bool laneOn = onParam.getValue() > 0.5f;
    for (int i = 0; i < kSteps; ++i)
    {
        const auto column = cellArea (i);
        const auto cell = column.withTrimmedBottom (kNumberRow);
        const int type = typeOf (i);
        const bool isActive = i == active, hot = i == hoverCell, firing = isActive && activeType != 0;
        const auto colour = col::splice (type);
        const float fade = laneOn ? 1.0f : 0.55f;

        if (type == 0)
        {
            g.setColour (hot ? col::panelHi : col::well);
            g.fillRoundedRectangle (cell, 4.0f);
            g.setColour (hot ? col::lineStrong : col::line);
            g.drawRoundedRectangle (cell.reduced (0.5f), 4.0f, 1.0f);
            g.setColour (col::lineStrong);
            g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (cell.getCentre()));
        }
        else
        {
            g.setColour (colour.withAlpha ((firing ? 1.0f : (hot ? 0.92f : 0.84f)) * fade));
            g.fillRoundedRectangle (cell, 4.0f);

            // glyph: what the edit does to the audio
            const auto fg = juce::Colours::white.withAlpha (0.95f);
            auto glyph = cell.reduced (4.0f, 5.0f).withTrimmedBottom (13.0f);
            g.setColour (fg);
            if (type >= (int) SpliceType::repeat8 && type <= (int) SpliceType::repeat32)
            {
                const int bars = type == (int) SpliceType::repeat8 ? 2 : (type == (int) SpliceType::repeat16 ? 4 : 7);
                const float bw = glyph.getWidth() / (float) bars;
                for (int k = 0; k < bars; ++k)
                    g.fillRoundedRectangle (glyph.getX() + (float) k * bw + 0.6f, glyph.getY(), juce::jmax (1.0f, bw - 1.4f), glyph.getHeight(), 1.0f);
            }
            else if (type == (int) SpliceType::reverse)
            {
                juce::Path p;
                p.addTriangle (glyph.getX(), glyph.getCentreY(), glyph.getRight(), glyph.getY(), glyph.getRight(), glyph.getBottom());
                g.fillPath (p);
            }
            else if (type == (int) SpliceType::drop)
            {
                juce::Path p;
                p.startNewSubPath (glyph.getX(), glyph.getY() + 1.0f);
                p.quadraticTo (glyph.getRight(), glyph.getY() + 1.0f, glyph.getRight(), glyph.getBottom());
                g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            else
            {
                const float bw = glyph.getWidth() / 3.0f;
                g.fillRoundedRectangle (glyph.getX(), glyph.getY(), bw - 1.0f, glyph.getHeight(), 1.0f);
                g.fillRoundedRectangle (glyph.getX() + 2.0f * bw + 1.0f, glyph.getY(), bw - 1.0f, glyph.getHeight(), 1.0f);
            }
            g.setFont (font (8.6f, true, 0.02f));
            drawFitted (g, kSpliceShort[type], cell.withTop (cell.getBottom() - 15.0f).reduced (1.0f, 1.0f), juce::Justification::centred, 0.6f);
        }
        if (isActive)
        {
            g.setColour (firing ? col::ink : accent);
            g.drawRoundedRectangle (cell.reduced (0.75f), 4.0f, 1.6f);
        }
        drawStepNumber (g, column, i, isActive, col::ink);
    }
}

void SpliceLane::openList (int i)
{
    auto* host = PopupHost::find (*this);
    if (host == nullptr || i < 0 || i >= kSteps) return;
    std::vector<ListItem> items;
    const int cur = typeOf (i);
    for (int t = 0; t < 7; ++t)
        items.push_back ({ params[i]->getText ((float) t / 6.0f, 64), t, false, t == cur, false });
    juce::Component::SafePointer<SpliceLane> safe (this);
    host->showList (*this, cellArea (i).withTrimmedBottom (kNumberRow).toNearestInt(), std::move (items),
                    [safe, i] (int id) { if (safe != nullptr) safe->setType (i, id); });
}

void SpliceLane::mouseDown (const juce::MouseEvent& e)
{
    pressed = -1;
    const int i = cellAt (e.position);
    if (i < 0) return;
    if (e.mods.isPopupMenu())
    {
        showHostContextMenu (*this, *params[i], e);
        return;
    }
    pressed = i;
}

void SpliceLane::mouseUp (const juce::MouseEvent& e)
{
    const int i = pressed;
    pressed = -1;
    if (i >= 0 && cellAt (e.position) == i) openList (i);
}

void SpliceLane::mouseMove (const juce::MouseEvent& e)
{
    const int i = cellAt (e.position);
    if (i != hoverCell) { hoverCell = i; hintFor (i); repaint(); }
}

void SpliceLane::mouseExit (const juce::MouseEvent&)
{
    if (hoverCell != -1) { hoverCell = -1; hintFor (-1); repaint(); }
}

void SpliceLane::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int i = cellAt (e.position);
    if (i < 0) return;
    wheelAccum += (std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
    const float step = 0.08f;
    int delta = 0;
    while (wheelAccum > step) { wheelAccum -= step; ++delta; }
    while (wheelAccum < -step) { wheelAccum += step; --delta; }
    if (delta != 0) setType (i, typeOf (i) + delta);
}

} // namespace sp::ui
