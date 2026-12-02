// Temporary: replaced by the custom editor.
#include "../PluginEditor.h"
#include "../PluginProcessor.h"
namespace qs
{
juce::AudioProcessorEditor* createQuicksilverEditor (QuicksilverProcessor& p) { return new juce::GenericAudioProcessorEditor (p); }
}
