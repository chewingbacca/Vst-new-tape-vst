#include "PluginProcessor.h"
#include "PluginEditor.h"

WhiteoutProcessor::WhiteoutProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "WhiteoutState", wo::createLayout()),
      presets (apvts),
      reader (apvts)
{
    midiEvents.resize (1024);
    presets.loadFactory (0);
}

bool WhiteoutProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void WhiteoutProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    keyboardState.reset();
    setLatencySamples (0);
}

void WhiteoutProcessor::reset()
{
    engine.reset();
}

void WhiteoutProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    keyboardState.processNextMidiBuffer (midi, 0, n, true);
    if (n == 0 || buffer.getNumChannels() < 2) return;

    qs::TransportInfo t;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            t.playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) t.bpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) { t.ppq = *ppq; t.hasPpq = true; }
        }

    int ne = 0;
    for (const auto meta : midi)
    {
        if (ne >= (int) midiEvents.size()) break;
        const auto m = meta.getMessage();
        const auto* raw = m.getRawData();
        if (m.getRawDataSize() < 1 || raw[0] < 0x80 || raw[0] >= 0xF0) continue;
        auto& e = midiEvents[(size_t) ne++];
        e.offset = juce::jlimit (0, n - 1, meta.samplePosition);
        e.status = raw[0];
        e.d1 = m.getRawDataSize() > 1 ? raw[1] : 0;
        e.d2 = m.getRawDataSize() > 2 ? raw[2] : 0;
    }

    reader.read (engineParams);
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, midiEvents.data(), ne, t, engineParams);
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, n);
}

juce::AudioProcessorEditor* WhiteoutProcessor::createEditor() { return wo::createWhiteoutEditor (*this); }

//==============================================================================
int WhiteoutProcessor::getNumPrograms() { return juce::jmax (1, presets.getNumFactory()); }
int WhiteoutProcessor::getCurrentProgram() { return juce::jmax (0, presets.getCurrentFactoryIndex()); }
void WhiteoutProcessor::setCurrentProgram (int index)
{
    if (index != presets.getCurrentFactoryIndex()) presets.loadFactory (index);
}
const juce::String WhiteoutProcessor::getProgramName (int index) { return presets.getFactoryName (index); }

void WhiteoutProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", presets.getCurrentName(), nullptr);
    state.setProperty ("presetFactoryIndex", presets.getCurrentFactoryIndex(), nullptr);
    state.setProperty ("editorWidth", editorWidth.load(), nullptr);
    state.setProperty ("editorHeight", editorHeight.load(), nullptr);
    state.setProperty ("stateVersion", 1, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void WhiteoutProcessor::setStateInformation (const void* data, int sizeInBytes)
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
            // Discrete parameters can hold an unsnapped normalised value that maps to the same stored
            // state; push the restored values through so host-visible values match.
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

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WhiteoutProcessor(); }
