// The Amalgam plugin editor.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../PluginProcessor.h"

namespace am::ui
{
class AmalgamEditor final : public juce::AudioProcessorEditor
{
public:
    explicit AmalgamEditor (AmalgamProcessor&);
    ~AmalgamEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    //==============================================================================
    // Deterministic hooks (used by tools/ui_snapshot; the live editor is driven by the display's vblank).

    /// Reads the audio->UI bridge once and advances every animation by dt seconds.
    void advanceFrame (double dtSeconds);
    void setTab (int index);          // 0 sound, 1 liquid, 2 pattern, 3 space
    /// Mean cost in milliseconds of one complete repaint of the stage (floor, tiles, blob, overlays).
    double benchmarkStage (int frames, float pixelScale);
    /// Ids of every parameter that has a control somewhere in the editor (all tabs).
    juce::StringArray getReachableParameterIds() const;
    /// Opens the preset browser, a selector's drop-down or a glitch cell's list (for screenshots).
    void showPresetBrowser();
    void showSelectorList (const juce::String& parameterId);
    void showGlitchList (int step);
    /// Shows the accent a preset of the given category would bring (for screenshots).
    void previewCategoryAccent (const juce::String& category);

private:
    class Root;
    class Grip;

    AmalgamProcessor& proc;
    std::unique_ptr<Root> root;
    std::unique_ptr<Grip> grip;
    double lastVBlank = 0.0, pendingDt = 0.0;
    bool skipToggle = false;
    juce::VBlankAttachment vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmalgamEditor)
};

} // namespace am::ui
