#include "Popups.h"

namespace sp::ui
{
namespace
{
constexpr float kRowH = 24.0f, kHeaderH = 25.0f, kPad = 6.0f;
}

PopupLayer::PopupLayer()
{
    setVisible (false);
    setWantsKeyboardFocus (true);

    editor.setMultiLine (false);
    editor.setPopupMenuEnabled (false);
    editor.setSelectAllWhenFocused (true);
    editor.setInputRestrictions (48);
    editor.setFont (font (13.0f));
    editor.setIndents (2, 3);
    editor.setColour (juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    editor.setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    editor.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    editor.setColour (juce::TextEditor::shadowColourId, juce::Colours::transparentBlack);
    editor.setColour (juce::TextEditor::textColourId, col::ink);
    editor.setColour (juce::TextEditor::highlightedTextColourId, col::ink);
    setAccent (accent);
    editor.addListener (this);
    addChildComponent (editor);

    okButton.setToggled (true);
    okButton.setBold (true);
    okButton.onClick = [this] { acceptPrompt(); };
    cancelButton.onClick = [this] { dismiss(); };
    addChildComponent (okButton);
    addChildComponent (cancelButton);
}

void PopupLayer::setAccent (juce::Colour c)
{
    accent = c;
    editor.setColour (juce::TextEditor::highlightColourId, accent.withAlpha (0.22f));
    editor.setColour (juce::CaretComponent::caretColourId, accent);
    okButton.setAccent (c);
    repaint();
}

void PopupLayer::placePanel (juce::Rectangle<int> anchor, int w, int h)
{
    const auto area = getLocalBounds().reduced (8);
    int x = anchor.getX();
    int y = anchor.getBottom() + 5;
    if (y + h > area.getBottom())
    {
        const int above = anchor.getY() - 5 - h;
        y = above >= area.getY() ? above : area.getBottom() - h;
    }
    x = juce::jlimit (area.getX(), juce::jmax (area.getX(), area.getRight() - w), x);
    y = juce::jmax (area.getY(), y);
    panel = juce::Rectangle<int> (x, y, w, h).toFloat();
}

void PopupLayer::showList (juce::Rectangle<int> anchor, std::vector<ListItem> newItems, std::function<void (int)> onChoose)
{
    dismiss();
    items = std::move (newItems);
    chooseCallback = std::move (onChoose);
    if (items.empty()) return;

    const auto itemFont = font (12.5f), boldFont = font (12.5f, true);
    float colW = (float) juce::jmax (96, anchor.getWidth());
    for (auto& it : items)
        colW = juce::jmax (colW, textWidth (boldFont, it.text) + 40.0f);
    colW = std::ceil (colW);

    // flow into columns
    const float maxH = (float) getHeight() - 16.0f - 2.0f * kPad;
    itemBounds.assign (items.size(), {});
    float x = 0.0f, y = 0.0f, usedH = 0.0f;
    int columns = 1;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const float h = items[i].header ? kHeaderH : kRowH;
        // keep a header together with at least its first entry
        const float need = items[i].header ? h + kRowH : h;
        if (y > 0.0f && y + need > maxH)
        {
            x += colW + kPad;
            y = 0.0f;
            ++columns;
        }
        itemBounds[i] = { x, y, colW, h };
        y += h;
        usedH = juce::jmax (usedH, y);
    }

    const int w = juce::roundToInt ((float) columns * colW + (float) (columns - 1) * kPad + 2.0f * kPad);
    const int h = juce::roundToInt (usedH + 2.0f * kPad);
    placePanel (anchor, w, h);
    for (auto& r : itemBounds)
        r = r.translated (panel.getX() + kPad, panel.getY() + kPad);

    mode = Mode::list;
    hoverItem = -1;
    setVisible (true);
    toFront (false);
    if (isShowing()) grabKeyboardFocus();
    repaint();
}

void PopupLayer::showPrompt (juce::Rectangle<int> anchor, const juce::String& title, const juce::String& initialText,
                             std::function<void (const juce::String&)> onAccept)
{
    dismiss();
    promptTitle = title;
    acceptCallback = std::move (onAccept);
    placePanel (anchor, 286, 116);
    mode = Mode::prompt;

    auto r = panel.toNearestInt().reduced (14, 0);
    editor.setBounds (r.getX() + 6, r.getY() + 36, r.getWidth() - 12, 28);
    editor.setText (initialText, false);
    editor.setVisible (true);
    okButton.setBounds (r.getRight() - 78, r.getY() + 76, 78, 26);
    cancelButton.setBounds (r.getRight() - 78 - 8 - 78, r.getY() + 76, 78, 26);
    okButton.setVisible (true);
    cancelButton.setVisible (true);

    setVisible (true);
    toFront (false);
    if (isShowing()) editor.grabKeyboardFocus();
    repaint();
}

void PopupLayer::dismiss()
{
    if (mode == Mode::none) return;
    mode = Mode::none;
    editor.setVisible (false);
    okButton.setVisible (false);
    cancelButton.setVisible (false);
    items.clear();
    itemBounds.clear();
    chooseCallback = nullptr;
    acceptCallback = nullptr;
    setVisible (false);
}

void PopupLayer::acceptPrompt()
{
    const auto text = editor.getText().trim();
    auto cb = std::move (acceptCallback);
    dismiss();
    if (cb && text.isNotEmpty()) cb (text);
}

int PopupLayer::itemAt (juce::Point<float> p) const
{
    for (size_t i = 0; i < itemBounds.size(); ++i)
        if (! items[i].header && ! items[i].hint && itemBounds[i].contains (p))
            return (int) i;
    return -1;
}

void PopupLayer::paint (juce::Graphics& g)
{
    if (mode == Mode::none) return;
    softShadow (g, panel, 9.0f, 14.0f, 0.16f, 5.0f);
    g.setColour (col::panelHi);
    g.fillRoundedRectangle (panel, 9.0f);
    g.setColour (col::lineStrong.withAlpha (0.8f));
    g.drawRoundedRectangle (panel.reduced (0.5f), 9.0f, 1.0f);

    if (mode == Mode::list)
    {
        for (size_t i = 0; i < items.size(); ++i)
        {
            const auto& it = items[i];
            const auto r = itemBounds[i];
            if (it.header)
            {
                g.setColour (col::inkFaint);
                g.setFont (font (9.5f, true, 0.12f));
                g.drawText (it.text.toUpperCase(), r.withTrimmedLeft (10.0f).withTrimmedTop (5.0f), juce::Justification::centredLeft, false);
                g.setColour (col::line);
                g.fillRect (r.getX() + 10.0f, r.getBottom() - 2.0f, r.getWidth() - 20.0f, 1.0f);
                continue;
            }
            if (it.hint)
            {
                g.setColour (col::inkFaint);
                g.setFont (font (11.5f));
                g.drawText (it.text, r.withTrimmedLeft (10.0f).withTrimmedRight (8.0f), juce::Justification::centredLeft, true);
                continue;
            }
            const bool hot = (int) i == hoverItem;
            if (hot)
            {
                g.setColour (col::well);
                g.fillRoundedRectangle (r.reduced (0.0f, 1.0f), 5.0f);
            }
            if (it.ticked)
            {
                g.setColour (accent);
                g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ r.getX() + 11.0f, r.getCentreY() }));
            }
            g.setColour (it.ticked ? accent.darker (0.2f) : (hot ? col::ink : col::ink.withAlpha (0.82f)));
            g.setFont (font (12.5f, it.ticked));
            g.drawText (it.text, r.withTrimmedLeft (22.0f).withTrimmedRight (8.0f), juce::Justification::centredLeft, true);
        }
    }
    else
    {
        auto r = panel.reduced (14.0f, 0.0f);
        g.setColour (col::inkSoft);
        g.setFont (font (10.0f, true, 0.12f));
        g.drawText (promptTitle.toUpperCase(), r.withHeight (34.0f).withTrimmedTop (4.0f), juce::Justification::centredLeft, false);
        const auto field = editor.getBounds().toFloat().expanded (6.0f, 0.0f);
        g.setColour (col::well);
        g.fillRoundedRectangle (field, 6.0f);
        g.setColour (accent.withAlpha (0.75f));
        g.drawRoundedRectangle (field.reduced (0.5f), 6.0f, 1.2f);
    }
}

void PopupLayer::mouseDown (const juce::MouseEvent& e)
{
    if (! panel.contains (e.position))
        dismiss();
}

void PopupLayer::mouseMove (const juce::MouseEvent& e)
{
    if (mode != Mode::list) return;
    const int h = itemAt (e.position);
    if (h != hoverItem) { hoverItem = h; repaint (panel.toNearestInt()); }
}

void PopupLayer::mouseExit (const juce::MouseEvent&)
{
    if (hoverItem != -1) { hoverItem = -1; repaint(); }
}

void PopupLayer::mouseUp (const juce::MouseEvent& e)
{
    if (mode != Mode::list) return;
    const int i = itemAt (e.position);
    if (i < 0) return;
    const int id = items[(size_t) i].id;
    auto cb = std::move (chooseCallback);
    dismiss();
    if (cb) cb (id);
}

bool PopupLayer::keyPressed (const juce::KeyPress& k)
{
    if (mode == Mode::none) return false;
    if (k == juce::KeyPress::escapeKey) { dismiss(); return true; }
    if (mode != Mode::list) return false;

    auto step = [this] (int dir)
    {
        const int n = (int) items.size();
        int i = hoverItem;
        if (i < 0)
            for (int j = 0; j < n; ++j)
                if (items[(size_t) j].ticked) { i = j - dir; break; }
        for (int tries = 0; tries < n; ++tries)
        {
            i = ((i + dir) % n + n) % n;
            if (! items[(size_t) i].header && ! items[(size_t) i].hint) break;
        }
        hoverItem = i;
        repaint();
    };
    if (k == juce::KeyPress::downKey) { step (1); return true; }
    if (k == juce::KeyPress::upKey) { step (-1); return true; }
    if (k == juce::KeyPress::returnKey && hoverItem >= 0)
    {
        const int id = items[(size_t) hoverItem].id;
        auto cb = std::move (chooseCallback);
        dismiss();
        if (cb) cb (id);
        return true;
    }
    return false;
}

} // namespace sp::ui
