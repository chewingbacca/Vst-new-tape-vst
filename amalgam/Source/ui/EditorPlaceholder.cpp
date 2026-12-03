// Temporary generic editor; replaced by the custom UI.
#include "../PluginEditor.h"

namespace am
{
juce::AudioProcessorEditor* createAmalgamEditor (AmalgamProcessor& p) { return new juce::GenericAudioProcessorEditor (p); }
}
