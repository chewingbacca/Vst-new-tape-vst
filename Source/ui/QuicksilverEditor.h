// The Quicksilver plugin editor.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../PluginProcessor.h"

namespace qs::ui
{
class QuicksilverEditor final : public juce::AudioProcessorEditor
{
public:
    explicit QuicksilverEditor (QuicksilverProcessor&);
    ~QuicksilverEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    //==============================================================================
    // Deterministic hooks (used by tools/ui_snapshot; the live editor is driven by the display's vblank).

    /// Reads the audio->UI bridge once, drains the grain events and advances every animation by dt seconds.
    void advanceFrame (double dtSeconds);
    void setTab (int index);          // 0 grains, 1 mercury, 2 chrome, 3 space
    void setStream (int index);       // 0..3
    /// Mean cost in milliseconds of building + rendering one blob frame at the given pixel scale.
    double benchmarkBlob (int frames, float pixelScale);
    /// Ids of every parameter that has a control on the currently shown page / top bar / centre.
    juce::StringArray getVisibleParameterIds() const;
    /// Opens the preset browser, or the drop-down of the selector bound to the given parameter (for screenshots).
    void showPresetBrowser();
    void showSelectorList (const juce::String& parameterId);

private:
    class Root;
    class Grip;

    QuicksilverProcessor& proc;
    std::unique_ptr<Root> root;
    std::unique_ptr<Grip> grip;
    double lastVBlank = 0.0, pendingDt = 0.0;
    bool skipToggle = false;
    juce::VBlankAttachment vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (QuicksilverEditor)
};

} // namespace qs::ui
