#pragma once
#include "PluginProcessor.h"

namespace am
{
/// Implemented in ui/.
juce::AudioProcessorEditor* createAmalgamEditor (AmalgamProcessor&);
}
