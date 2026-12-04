#pragma once
#include "PluginProcessor.h"

namespace rs
{
/// Implemented in ui/.
juce::AudioProcessorEditor* createRipsawEditor (RipsawProcessor&);
}
