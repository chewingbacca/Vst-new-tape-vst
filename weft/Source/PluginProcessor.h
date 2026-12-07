#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Params.h"
#include "Presets.h"
#include "dsp/Engine.h"
#include "dsp/Source.h"

namespace wf
{
/// A loaded sample: audio the grains read, plus what the display needs. Immutable once built.
struct Sample
{
    SourceAudio audio;
    juce::String name, path;          // path is empty for the built-in source
    std::vector<float> peaks;         // |peak| per display bin
    double seconds = 0.0;
};
constexpr int kNumScenes = 4;
}

class WeftProcessor final : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Timer
{
public:
    WeftProcessor();
    ~WeftProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Weft"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    juce::AudioProcessorValueTreeState apvts;
    wf::PresetManager presets;

    /// Notes clicked on the editor's on-screen keyboard are merged into the MIDI stream here.
    juce::MidiKeyboardState keyboardState;

    wf::Viz& getViz() noexcept { return engine.viz; }
    wf::Engine& getEngine() noexcept { return engine; }

    //==============================================================================
    /// Message thread. Reads an audio file (anything the basic JUCE formats cover) and hands it to the audio thread.
    /// Returns an empty string on success, otherwise what went wrong.
    juce::String loadSampleFile (const juce::File&);
    void loadBuiltInSample();
    std::shared_ptr<const wf::Sample> getSample() const { return shown; }
    static bool canLoad (const juce::File&);

    /// Scenes: four snapshots of the sound (everything but Hold and Output). Recalling one glides there at the Glide time.
    void storeScene (int index);
    bool recallScene (int index);
    bool hasScene (int index) const { return index >= 0 && index < wf::kNumScenes && ! scenes[(size_t) index].empty(); }
    void clearScene (int index);
    int getCurrentScene() const { return currentScene; }

    /// Editor size persisted with the session.
    std::atomic<int> editorWidth { 0 }, editorHeight { 0 };

private:
    void timerCallback() override;
    void install (std::shared_ptr<const wf::Sample>);
    static std::shared_ptr<const wf::Sample> finish (std::shared_ptr<wf::Sample>);

    // sample hand-over: message thread writes `pending`, audio thread moves it to `active` and parks the old one in
    // `retired` for the message thread to free. Guarded by a spin lock the audio thread only ever tries.
    juce::SpinLock sampleLock;
    std::shared_ptr<const wf::Sample> pending, active, retired, shown;
    std::array<std::vector<float>, wf::kNumScenes> scenes;
    int currentScene = -1;
    juce::AudioFormatManager formats;

    wf::Engine engine;
    wf::ParamReader reader;
    wf::Params engineParams;
    std::vector<wf::MidiEvent> midiEvents;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WeftProcessor)
};
