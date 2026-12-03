#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Params.h"
#include "Presets.h"
#include "dsp/Synth.h"

class AmalgamProcessor final : public juce::AudioProcessor
{
public:
    AmalgamProcessor();
    ~AmalgamProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Amalgam"; }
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
    am::PresetManager presets;

    /// Notes clicked on the editor's on-screen keyboard are merged into the MIDI stream here.
    juce::MidiKeyboardState keyboardState;

    am::AmViz& getViz() noexcept { return engine.viz; }
    am::Synth& getEngine() noexcept { return engine; }

    /// Editor size persisted with the session.
    std::atomic<int> editorWidth { 0 }, editorHeight { 0 };

private:
    am::Synth engine;
    am::ParamReader reader;
    am::AmParams engineParams;
    std::vector<am::MidiEvent> midiEvents;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AmalgamProcessor)
};
