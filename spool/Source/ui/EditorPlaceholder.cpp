// Temporary generic editor; replaced by the custom UI.
#include "../PluginEditor.h"

namespace sp
{
juce::AudioProcessorEditor* createSpoolEditor (SpoolProcessor& p) { return new juce::GenericAudioProcessorEditor (p); }
}
