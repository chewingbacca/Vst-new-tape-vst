#pragma once
#include "PluginProcessor.h"

namespace wo
{
/// Implemented in ui/.
juce::AudioProcessorEditor* createWhiteoutEditor (WhiteoutProcessor&);
}
