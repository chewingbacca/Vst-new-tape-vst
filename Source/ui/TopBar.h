// Top bar: wordmark, preset browser, key / scale / chord, freeze, tempo and meters.
#pragma once
#include "Controls.h"
#include "Dish.h"

namespace qs::ui
{
class TopBar final : public juce::Component,
                     private juce::ChangeListener
{
public:
    explicit TopBar (QuicksilverProcessor&);
    ~TopBar() override;

    void update (const FrameData&, float dt);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshPreset(); }
    void refreshPreset();
    void openBrowser();
    void openSavePrompt();
    void deleteCurrent();

    QuicksilverProcessor& proc;
    FlatButton prevButton { {}, FlatButton::Icon::prev }, nextButton { {}, FlatButton::Icon::next };
    FlatButton nameButton { "Init", FlatButton::Icon::chevron };
    FlatButton saveButton { "Save" }, deleteButton { {}, FlatButton::Icon::trash };
    Selector keySel, scaleSel, chordSel;
    Toggle freezeToggle;
    LevelBar inBar { false }, outBarL { false }, outBarR { false }, grBar { false };
    juce::Rectangle<int> wordmarkArea, bpmArea, meterArea;
    float shownBpm = -1.0f;
};

} // namespace qs::ui
