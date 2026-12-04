#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Params.h"
#include "Presets.h"
#include "dsp/Engine.h"

class PbjProcessor final : public juce::AudioProcessor
{
public:
    PbjProcessor();
    ~PbjProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PBJ"; }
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
    pbj::PresetManager presets;

    /// Notes clicked on the editor's on-screen keyboard are merged into the MIDI stream here.
    juce::MidiKeyboardState keyboardState;

    pbj::Viz& getViz() noexcept { return engine.viz; }
    pbj::Engine& getEngine() noexcept { return engine; }

    /// Editor size persisted with the session.
    std::atomic<int> editorWidth { 0 }, editorHeight { 0 };

private:
    pbj::Engine engine;
    pbj::ParamReader reader;
    pbj::Params engineParams;
    std::vector<pbj::MidiEvent> midiEvents;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PbjProcessor)
};
