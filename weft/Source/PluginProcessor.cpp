#include "PluginProcessor.h"
#include "PluginEditor.h"

WeftProcessor::WeftProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "WeftState", wf::createLayout()),
      presets (apvts),
      reader (apvts)
{
    midiEvents.resize (1024);
    formats.registerBasicFormats();
    loadBuiltInSample();
    presets.loadFactory (0);
    startTimerHz (8);
}

WeftProcessor::~WeftProcessor() { stopTimer(); }

//==============================================================================
std::shared_ptr<const wf::Sample> WeftProcessor::finish (std::shared_ptr<wf::Sample> s)
{
    const auto& l = s->audio.l; const auto& r = s->audio.r;
    const size_t n = l.size(), bins = 1024;
    s->peaks.assign (bins, 0.0f);
    for (size_t b = 0; b < bins && n > 0; ++b)
    {
        const size_t a = b * n / bins, e = std::max (a + 1, (b + 1) * n / bins);
        float pk = 0.0f;
        for (size_t i = a; i < e && i < n; ++i) pk = std::max (pk, std::max (std::abs (l[i]), std::abs (r[i])));
        s->peaks[b] = pk;
    }
    s->seconds = s->audio.rate > 0.0 ? (double) n / s->audio.rate : 0.0;
    return s;
}

void WeftProcessor::install (std::shared_ptr<const wf::Sample> s)
{
    shown = s;
    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);
        pending = std::move (s);
    }
    sendChangeMessage();
}

void WeftProcessor::loadBuiltInSample()
{
    auto s = std::make_shared<wf::Sample>();
    s->audio = wf::makeBuiltInSource();
    s->name = "Built-in: Loom";
    install (finish (std::move (s)));
}

bool WeftProcessor::canLoad (const juce::File& f)
{
    return f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3;bwf;w64");
}

juce::String WeftProcessor::loadSampleFile (const juce::File& file)
{
    if (! file.existsAsFile()) return "File not found";
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr) return "Not an audio file this build can read";
    if (reader->lengthInSamples < 64 || reader->sampleRate <= 0.0) return "File is empty";
    // long files are the point, but memory is finite: keep the first ten minutes
    const auto len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 600.0));
    juce::AudioBuffer<float> buf (2, len);
    if (! reader->read (&buf, 0, len, 0, true, true)) return "Could not read the file";
    auto s = std::make_shared<wf::Sample>();
    s->audio.rate = reader->sampleRate;
    s->audio.l.assign (buf.getReadPointer (0), buf.getReadPointer (0) + len);
    if (reader->numChannels > 1) s->audio.r.assign (buf.getReadPointer (1), buf.getReadPointer (1) + len);
    else s->audio.r = s->audio.l;
    for (auto* ch : { &s->audio.l, &s->audio.r })
        for (auto& v : *ch) if (! std::isfinite (v)) v = 0.0f;
    s->name = file.getFileName();
    s->path = file.getFullPathName();
    install (finish (std::move (s)));
    return {};
}

void WeftProcessor::timerCallback()
{
    std::shared_ptr<const wf::Sample> dead;
    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);
        dead = std::move (retired); retired.reset();
    }
    // `dead` is freed here, on the message thread
}

//==============================================================================
static bool inScene (const wf::ParamInfo& info) { return info.id != juce::String ("hold") && info.id != juce::String ("out_gain"); }

void WeftProcessor::storeScene (int index)
{
    if (index < 0 || index >= wf::kNumScenes) return;
    auto& sc = scenes[(size_t) index]; sc.clear();
    for (auto& info : wf::allParams())
        if (auto* p = apvts.getParameter (info.id)) sc.push_back (p->getValue());
    currentScene = index;
    sendChangeMessage();
}

bool WeftProcessor::recallScene (int index)
{
    if (! hasScene (index)) return false;
    const auto& sc = scenes[(size_t) index];
    size_t i = 0;
    for (auto& info : wf::allParams())
    {
        auto* p = apvts.getParameter (info.id);
        if (p == nullptr) continue;
        if (i < sc.size() && inScene (info) && std::abs (p->getValue() - sc[i]) > 1.0e-7f)
        {
            p->beginChangeGesture(); p->setValueNotifyingHost (sc[i]); p->endChangeGesture();
        }
        ++i;
    }
    currentScene = index;
    sendChangeMessage();
    return true;
}

void WeftProcessor::clearScene (int index)
{
    if (index < 0 || index >= wf::kNumScenes) return;
    scenes[(size_t) index].clear();
    if (currentScene == index) currentScene = -1;
    sendChangeMessage();
}

bool WeftProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void WeftProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);
        if (pending != nullptr) { if (retired == nullptr) retired = std::move (active); active = std::move (pending); pending.reset(); }
        if (active != nullptr) engine.setSource (active->audio.l.data(), active->audio.r.data(), (int) active->audio.l.size(), active->audio.rate);
    }
    keyboardState.reset();
    setLatencySamples (0);
}

void WeftProcessor::reset()
{
    engine.reset();
}

void WeftProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    keyboardState.processNextMidiBuffer (midi, 0, n, true);
    if (n == 0 || buffer.getNumChannels() < 2) return;

    {   // a new sample waiting? take it, if the lock is free and the last one we let go has been collected
        const juce::SpinLock::ScopedTryLockType lock (sampleLock);
        if (lock.isLocked() && pending != nullptr && retired == nullptr)
        {
            retired = std::move (active);
            active = std::move (pending); pending.reset();
            engine.setSource (active->audio.l.data(), active->audio.r.data(), (int) active->audio.l.size(), active->audio.rate);
        }
    }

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

juce::AudioProcessorEditor* WeftProcessor::createEditor() { return wf::createWeftEditor (*this); }

//==============================================================================
int WeftProcessor::getNumPrograms() { return juce::jmax (1, presets.getNumFactory()); }
int WeftProcessor::getCurrentProgram() { return juce::jmax (0, presets.getCurrentFactoryIndex()); }
void WeftProcessor::setCurrentProgram (int index)
{
    if (index != presets.getCurrentFactoryIndex()) presets.loadFactory (index);
}
const juce::String WeftProcessor::getProgramName (int index) { return presets.getFactoryName (index); }

void WeftProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", presets.getCurrentName(), nullptr);
    state.setProperty ("presetFactoryIndex", presets.getCurrentFactoryIndex(), nullptr);
    state.setProperty ("editorWidth", editorWidth.load(), nullptr);
    state.setProperty ("editorHeight", editorHeight.load(), nullptr);
    state.setProperty ("stateVersion", 1, nullptr);
    state.setProperty ("samplePath", shown != nullptr ? shown->path : juce::String(), nullptr);
    state.setProperty ("currentScene", currentScene, nullptr);
    state.removeChild (state.getChildWithName ("Scenes"), nullptr);
    juce::ValueTree sc ("Scenes");
    for (int i = 0; i < wf::kNumScenes; ++i)
    {
        if (scenes[(size_t) i].empty()) continue;
        juce::ValueTree one ("Scene");
        one.setProperty ("index", i, nullptr);
        juce::StringArray vals; for (float v : scenes[(size_t) i]) vals.add (juce::String (v, 7));
        one.setProperty ("values", vals.joinIntoString (" "), nullptr);
        sc.appendChild (one, nullptr);
    }
    state.appendChild (sc, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void WeftProcessor::setStateInformation (const void* data, int sizeInBytes)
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
            for (auto& s : scenes) s.clear();
            const auto sc = tree.getChildWithName ("Scenes");
            for (const auto& one : sc)
            {
                const int i = (int) one.getProperty ("index", -1);
                if (i < 0 || i >= wf::kNumScenes) continue;
                juce::StringArray vals; vals.addTokens (one.getProperty ("values").toString(), " ", "");
                if (vals.size() != (int) wf::allParams().size()) continue;
                for (auto& v : vals) scenes[(size_t) i].push_back (juce::jlimit (0.0f, 1.0f, v.getFloatValue()));
            }
            currentScene = (int) tree.getProperty ("currentScene", -1);
            if (! hasScene (currentScene)) currentScene = -1;
            tree.removeChild (sc, nullptr);
            const juce::String path = tree.getProperty ("samplePath").toString();
            const juce::String have = shown != nullptr ? shown->path : juce::String();
            if (path != have)
            {
                if (path.isEmpty() || loadSampleFile (juce::File (path)).isNotEmpty()) { if (have.isNotEmpty() || shown == nullptr) loadBuiltInSample(); }
            }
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

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WeftProcessor(); }
