#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

class QuicksilverProcessor;

namespace qs
{
/// Creates the plugin editor (implemented in ui/).
juce::AudioProcessorEditor* createQuicksilverEditor (QuicksilverProcessor&);
}
