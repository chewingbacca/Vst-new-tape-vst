#include "../PluginEditor.h"
namespace pbj { juce::AudioProcessorEditor* createPbjEditor (PbjProcessor& p) { return new juce::GenericAudioProcessorEditor (p); } }
