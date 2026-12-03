// The Spool plugin editor.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../PluginProcessor.h"

namespace sp::ui
{
class SpoolEditor final : public juce::AudioProcessorEditor
{
public:
    explicit SpoolEditor (SpoolProcessor&);
    ~SpoolEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    //==============================================================================
    // Deterministic hooks (used by tools/ui_snapshot; the live editor is driven by the display's vblank).

    /// Reads the audio->UI bridge once and advances every animation by dt seconds.
    void advanceFrame (double dtSeconds);
    void setTab (int index);          // 0 signal, 1 tape, 2 motion, 3 splice, 4 space
    /// Mean cost in milliseconds of one complete repaint of the stage (floor, tiles, loops, overlays).
    double benchmarkStage (int frames, float pixelScale);
    /// Ids of every parameter that has a control somewhere in the editor (all tabs).
    juce::StringArray getReachableParameterIds() const;
    /// Opens the preset browser, a selector's drop-down or a splice cell's list (for screenshots).
    void showPresetBrowser();
    void showSelectorList (const juce::String& parameterId);
    void showSpliceList (int step);
    /// Shows the accent a preset of the given category would bring (for screenshots).
    void previewCategoryAccent (const juce::String& category);

private:
    class Root;
    class Grip;

    SpoolProcessor& proc;
    std::unique_ptr<Root> root;
    std::unique_ptr<Grip> grip;
    double lastVBlank = 0.0, pendingDt = 0.0;
    bool skipToggle = false;
    juce::VBlankAttachment vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpoolEditor)
};

} // namespace sp::ui
