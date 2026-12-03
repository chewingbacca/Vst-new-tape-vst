// In-editor popups (drop-down lists and the "save preset" prompt). Everything is drawn inside
// the editor on an overlay component: no extra native windows, no modal loops.
#pragma once
#include "Controls.h"

namespace am::ui
{
class PopupLayer final : public juce::Component,
                         public AccentClient,
                         private juce::TextEditor::Listener
{
public:
    PopupLayer();

    void showList (juce::Rectangle<int> anchor, std::vector<ListItem> items, std::function<void (int)> onChoose);
    void showPrompt (juce::Rectangle<int> anchor, const juce::String& title, const juce::String& initialText,
                     std::function<void (const juce::String&)> onAccept);
    void dismiss();
    bool isActive() const { return mode != Mode::none; }
    void setAccent (juce::Colour) override;

    void paint (juce::Graphics&) override;
    void resized() override { dismiss(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    enum class Mode { none, list, prompt };
    void textEditorReturnKeyPressed (juce::TextEditor&) override { acceptPrompt(); }
    void textEditorEscapeKeyPressed (juce::TextEditor&) override { dismiss(); }
    void acceptPrompt();
    int itemAt (juce::Point<float>) const;
    void placePanel (juce::Rectangle<int> anchor, int w, int h);

    Mode mode = Mode::none;
    juce::Rectangle<float> panel;
    std::vector<ListItem> items;
    std::vector<juce::Rectangle<float>> itemBounds;
    std::function<void (int)> chooseCallback;
    std::function<void (const juce::String&)> acceptCallback;
    int hoverItem = -1;
    juce::String promptTitle;
    juce::Colour accent { col::cobalt };
    juce::TextEditor editor;
    FlatButton okButton { "Save" }, cancelButton { "Cancel" };
};

} // namespace am::ui
