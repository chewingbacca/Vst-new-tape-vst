#pragma once
#include "PluginProcessor.h"

namespace wf
{
/// Implemented in ui/.
juce::AudioProcessorEditor* createWeftEditor (WeftProcessor&);
}
