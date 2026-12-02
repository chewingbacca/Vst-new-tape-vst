#include "PluginProcessor.h"
#include "PluginEditor.h"

QuicksilverProcessor::QuicksilverProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "QuicksilverState", qs::createLayout()),
      presets (apvts),
      reader (apvts)
{
    presets.loadFactory (0);   // open on the showcase patch; "Init" is the plain starting point
}

bool QuicksilverProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void QuicksilverProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (0);
}

void QuicksilverProcessor::reset()
{
    engine.reset();
}

void QuicksilverProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0 || buffer.getNumChannels() < 2) return;

    qs::TransportInfo t;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            t.playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) t.bpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) { t.ppq = *ppq; t.hasPpq = true; }
        }

    reader.read (engineParams);
    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);
    engine.process (l, r, l, r, n, t, engineParams);
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, n);
}

juce::AudioProcessorEditor* QuicksilverProcessor::createEditor() { return qs::createQuicksilverEditor (*this); }

//==============================================================================
int QuicksilverProcessor::getNumPrograms() { return juce::jmax (1, presets.getNumFactory()); }
int QuicksilverProcessor::getCurrentProgram() { return juce::jmax (0, presets.getCurrentFactoryIndex()); }
void QuicksilverProcessor::setCurrentProgram (int index)
{
    if (index != presets.getCurrentFactoryIndex()) presets.loadFactory (index);
}
const juce::String QuicksilverProcessor::getProgramName (int index) { return presets.getFactoryName (index); }

void QuicksilverProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", presets.getCurrentName(), nullptr);
    state.setProperty ("presetFactoryIndex", presets.getCurrentFactoryIndex(), nullptr);
    state.setProperty ("editorWidth", editorWidth.load(), nullptr);
    state.setProperty ("editorHeight", editorHeight.load(), nullptr);
    state.setProperty ("stateVersion", 1, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void QuicksilverProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        if (tree.isValid() && tree.hasType (apvts.state.getType()))
        {
            editorWidth = (int) tree.getProperty ("editorWidth", 0);
            editorHeight = (int) tree.getProperty ("editorHeight", 0);
            const juce::String name = tree.getProperty ("presetName", "Init").toString();
            const int idx = (int) tree.getProperty ("presetFactoryIndex", -1);
            apvts.replaceState (tree);
            // Discrete parameters can hold an unsnapped normalised value (e.g. a switch at 0.87) that
            // maps to the same stored state, in which case replaceState leaves them untouched.
            // Push the restored values through explicitly so host-visible values match the state.
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                {
                    const float want = rp->convertTo0to1 (apvts.getRawParameterValue (rp->getParameterID())->load());
                    if (std::abs (want - rp->getValue()) > 1.0e-6f) rp->setValueNotifyingHost (want);
                }
            presets.setCurrentName (name, idx);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new QuicksilverProcessor(); }
