#pragma once
#include "PluginProcessor.h"

namespace pbj
{
/// Implemented in ui/.
juce::AudioProcessorEditor* createPbjEditor (PbjProcessor&);
}
