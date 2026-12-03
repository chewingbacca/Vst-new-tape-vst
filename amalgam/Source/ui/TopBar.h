// Top bar: wordmark, preset browser with save / delete, tempo, voice count and the output meter.
#pragma once
#include "Controls.h"
#include "../PluginProcessor.h"

namespace am::ui
{
class TopBar final : public juce::Component,
                     public AccentClient,
                     private juce::ChangeListener
{
public:
    explicit TopBar (AmalgamProcessor&);
    ~TopBar() override;

    void update (const FrameData&, float dt);
    void setAccent (juce::Colour c) override { accent = c; repaint(); }
    void openBrowser();
    /// Fired after the current preset (and with it possibly the accent) changed.
    std::function<void()> onPresetChanged;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refreshPreset();
    void openSavePrompt();
    void deleteCurrent();

    AmalgamProcessor& proc;
    juce::Colour accent { col::cobalt };
    FlatButton prevButton { {}, FlatButton::Icon::prev }, nextButton { {}, FlatButton::Icon::next };
    FlatButton nameButton { "Init", FlatButton::Icon::chevron };
    FlatButton saveButton { "Save" }, deleteButton { {}, FlatButton::Icon::trash };
    LevelBar outBarL, outBarR, grBar;
    juce::Rectangle<int> wordmarkArea, categoryArea, bpmArea, voiceArea, meterArea;
    juce::String category;
    float shownBpm = -1.0f;
    int shownVoices = -1;
};

} // namespace am::ui
