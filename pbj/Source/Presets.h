// Factory presets (defined in code) and user presets (XML files on disk).
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace pbj
{
struct FactoryPreset
{
    juce::String name, category;
    std::vector<std::pair<juce::String, float>> values;   // parameter id -> plain (un-normalised) value
};

const std::vector<FactoryPreset>& factoryPresets();

/// Message-thread preset management. Broadcasts a change whenever the current preset changes.
class PresetManager final : public juce::ChangeBroadcaster
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState&);

    int getNumFactory() const;
    juce::String getFactoryName (int index) const;
    juce::String getFactoryCategory (int index) const;
    void loadFactory (int index);

    static juce::File getUserDirectory();
    juce::StringArray getUserPresetNames() const;
    bool saveUser (const juce::String& name);
    bool loadUser (const juce::String& name);
    bool deleteUser (const juce::String& name);

    /// Step through factory then user presets.
    void step (int delta);

    juce::String getCurrentName() const { return currentName; }
    int getCurrentFactoryIndex() const { return currentFactory; }   // -1 when a user preset / unsaved state is loaded
    void setCurrentName (const juce::String& n, int factoryIndex);

    /// Reset every parameter to its default, then apply the given overrides.
    void applyValues (const std::vector<std::pair<juce::String, float>>& values);

private:
    juce::AudioProcessorValueTreeState& state;
    juce::String currentName { "Init" };
    int currentFactory = 0;
};

} // namespace pbj
