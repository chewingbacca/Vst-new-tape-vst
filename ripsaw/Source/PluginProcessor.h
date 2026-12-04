#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Params.h"
#include "Presets.h"
#include "dsp/Engine.h"

class RipsawProcessor final : public juce::AudioProcessor
{
public:
    RipsawProcessor();
    ~RipsawProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Ripsaw"; }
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
    rs::PresetManager presets;

    /// Notes clicked on the editor's on-screen keyboard are merged into the MIDI stream here.
    juce::MidiKeyboardState keyboardState;

    rs::Viz& getViz() noexcept { return engine.viz; }
    rs::Engine& getEngine() noexcept { return engine; }

    /// Editor size persisted with the session.
    std::atomic<int> editorWidth { 0 }, editorHeight { 0 };

private:
    rs::Engine engine;
    rs::ParamReader reader;
    rs::Params engineParams;
    std::vector<rs::MidiEvent> midiEvents;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RipsawProcessor)
};
