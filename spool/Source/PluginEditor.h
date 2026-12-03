#pragma once
#include "PluginProcessor.h"

namespace sp
{
/// Implemented in ui/.
juce::AudioProcessorEditor* createSpoolEditor (SpoolProcessor&);
}
