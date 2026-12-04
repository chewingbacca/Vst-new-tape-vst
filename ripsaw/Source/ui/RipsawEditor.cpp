#include "../PluginEditor.h"
namespace rs { juce::AudioProcessorEditor* createRipsawEditor (RipsawProcessor& p) { return new juce::GenericAudioProcessorEditor (p); } }
