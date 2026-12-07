// wf_render: a tiny offline host for WEFT. Instantiates the real plugin processor, plays
// MIDI into it with a simulated transport and writes a WAV plus a JSON log of every note the
// engine triggered
// ("notes": [sample, kind, value] with kind 2 synth note, value = MIDI note).
//
//   wf_render OUT.wav [--notes "T:NOTE:VEL:DUR,..."] [--phrase NAME] [--seconds S] [--tail S]
//             [--sr HZ] [--block N|rand] [--bpm B] [--preset NAME|INDEX] [--set id=value]... [--sample FILE]
//   --phrase hold (the default) switches Hold on for --seconds and off for the tail; other phrases play keys
//             [--at T:id=value]... [--at T:preset=NAME] [--cc "T:CC:VAL,..."] [--bend "T:VAL,..."]
//             [--no-transport] [--loop A,B] [--json FILE] [--state-roundtrip T]
//             [--list-presets] [--list-params]
// Times are seconds, or beats when suffixed with "b" (e.g. 2b). Phrases: single, chord, run,
// held, legato, stack, scale, none.
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace
{
struct Host final : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override
    {
        if (! enabled) return {};
        PositionInfo p;
        p.setBpm (bpm);
        p.setIsPlaying (playing);
        p.setPpqPosition (ppq);
        p.setTimeInSamples (samples);
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        return p;
    }
    bool enabled = true, playing = true;
    double bpm = 120.0, ppq = 0.0;
    juce::int64 samples = 0;
};

struct Event { double time = 0.0; juce::String id, value; };
struct Midi { double time; juce::MidiMessage msg; };

bool setParam (WeftProcessor& proc, const juce::String& id, const juce::String& value)
{
    if (id == "preset")
    {
        auto& pm = proc.presets;
        for (int i = 0; i < pm.getNumFactory(); ++i)
            if (pm.getFactoryName (i).equalsIgnoreCase (value)) { pm.loadFactory (i); return true; }
        if (value.containsOnly ("0123456789")) { pm.loadFactory (value.getIntValue()); return true; }
        std::cerr << "unknown preset: " << value << "\n";
        return false;
    }
    auto* p = proc.apvts.getParameter (id);
    if (p == nullptr) { std::cerr << "unknown parameter: " << id << "\n"; return false; }
    p->setValueNotifyingHost (p->convertTo0to1 (value.getFloatValue()));
    return true;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::StringArray args (argv + 1, argc - 1);

    WeftProcessor proc;
    if (args.contains ("--list-presets"))
    {
        for (int i = 0; i < proc.presets.getNumFactory(); ++i)
            std::cout << i << "\t" << proc.presets.getFactoryCategory (i) << "\t" << proc.presets.getFactoryName (i) << "\n";
        return 0;
    }
    if (args.contains ("--list-params"))
    {
        for (auto& p : wf::allParams())
            std::cout << p.id << "\t" << p.name << "\t" << p.min << "\t" << p.max << "\t" << p.def << "\t" << p.choices.joinIntoString ("|") << "\n";
        return 0;
    }
    if (args.contains ("--sample"))
    {
        const auto err = proc.loadSampleFile (juce::File::getCurrentWorkingDirectory().getChildFile (args[args.indexOf ("--sample") + 1]));
        if (err.isNotEmpty()) { std::cerr << "sample: " << err << "\n"; return 2; }
    }
    if (args.isEmpty()) { std::cerr << "usage: wf_render OUT.wav [options]\n"; return 2; }

    const juce::File outFile = juce::File::getCurrentWorkingDirectory().getChildFile (args[0]);
    auto opt = [&args] (const char* name, juce::String def)
    {
        const int i = args.indexOf (name);
        return (i >= 0 && i + 1 < args.size()) ? args[i + 1] : def;
    };
    const double sr = opt ("--sr", "48000").getDoubleValue();
    const double seconds = opt ("--seconds", "8").getDoubleValue();
    const double tail = opt ("--tail", "0").getDoubleValue();
    const double bpm = opt ("--bpm", "120").getDoubleValue();
    const juce::String blockOpt = opt ("--block", "256");
    const double roundTripAt = opt ("--state-roundtrip", "-1").getDoubleValue();
    double loopA = -1, loopB = -1;
    if (args.contains ("--loop"))
    {
        const auto parts = juce::StringArray::fromTokens (opt ("--loop", ""), ",", "");
        loopA = parts[0].getDoubleValue(); loopB = parts[1].getDoubleValue();
    }
    auto toSeconds = [bpm] (const juce::String& s) { return s.endsWithChar ('b') ? s.dropLastCharacters (1).getDoubleValue() * 60.0 / bpm : s.getDoubleValue(); };

    std::vector<Event> events;
    if (! args.contains ("--preset")) events.push_back ({ -1.0, "preset", "0" });
    std::vector<Midi> midi;
    auto addNote = [&] (double t, int note, int vel, double dur)
    {
        midi.push_back ({ t, juce::MidiMessage::noteOn (1, note, (juce::uint8) vel) });
        midi.push_back ({ t + dur, juce::MidiMessage::noteOff (1, note) });
    };
    for (int i = 1; i < args.size() - 1; ++i)
    {
        if (args[i] == "--preset") events.push_back ({ -1.0, "preset", args[i + 1] });
        if (args[i] == "--set") events.push_back ({ -1.0, args[i + 1].upToFirstOccurrenceOf ("=", false, false), args[i + 1].fromFirstOccurrenceOf ("=", false, false) });
        if (args[i] == "--at")
        {
            const auto t = toSeconds (args[i + 1].upToFirstOccurrenceOf (":", false, false));
            const auto kv = args[i + 1].fromFirstOccurrenceOf (":", false, false);
            events.push_back ({ t, kv.upToFirstOccurrenceOf ("=", false, false), kv.fromFirstOccurrenceOf ("=", false, false) });
        }
        if (args[i] == "--notes")
            for (auto& tok : juce::StringArray::fromTokens (args[i + 1], ",", ""))
            {
                const auto f = juce::StringArray::fromTokens (tok, ":", "");
                if (f.size() >= 4) addNote (toSeconds (f[0]), f[1].getIntValue(), f[2].getIntValue(), toSeconds (f[3]));
            }
        if (args[i] == "--cc")
            for (auto& tok : juce::StringArray::fromTokens (args[i + 1], ",", ""))
            {
                const auto f = juce::StringArray::fromTokens (tok, ":", "");
                if (f.size() >= 3) midi.push_back ({ toSeconds (f[0]), juce::MidiMessage::controllerEvent (1, f[1].getIntValue(), f[2].getIntValue()) });
            }
        if (args[i] == "--bend")
            for (auto& tok : juce::StringArray::fromTokens (args[i + 1], ",", ""))
            {
                const auto f = juce::StringArray::fromTokens (tok, ":", "");
                if (f.size() >= 2) midi.push_back ({ toSeconds (f[0]), juce::MidiMessage::pitchWheel (1, juce::jlimit (0, 16383, 8192 + (int) (f[1].getDoubleValue() * 8191.0))) });
            }
    }
    const juce::String phrase = opt ("--phrase", args.contains ("--notes") ? "none" : "hold");
    const double beat = 60.0 / bpm;
    if (phrase == "hold") { events.push_back ({ -1.0, "hold", "1" }); events.push_back ({ seconds, "hold", "0" }); }
    else if (phrase == "single") addNote (0.25, 57, 100, seconds - 0.5);
    else if (phrase == "chord") for (int n : { 48, 55, 60, 64, 67 }) addNote (0.25, n, 100, seconds - 0.5);
    else if (phrase == "held") for (int n : { 57, 60, 64 }) addNote (0.0, n, 100, seconds);
    else if (phrase == "run") for (int i = 0; i * beat * 0.25 < seconds - 0.3; ++i) addNote (i * beat * 0.25, 48 + (i * 7) % 25, 70 + (i * 13) % 50, beat * 0.2);
    else if (phrase == "legato") for (int i = 0; i * beat < seconds - 1.0; ++i) addNote (i * beat, 48 + (i * 5) % 19, 100, beat * 1.15);
    else if (phrase == "stack") for (int i = 0; i < 24; ++i) addNote (0.1 + i * 0.05, 36 + i * 2, 110, seconds - 1.0);
    else if (phrase == "scale") for (int i = 0; i * beat * 0.5 < seconds - 0.5; ++i) addNote (i * beat * 0.5, 60 + i % 13, 100, beat * 0.4);
    std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.time < b.time; });
    std::stable_sort (midi.begin(), midi.end(), [] (const Midi& a, const Midi& b) { return a.time < b.time; });

    const int total = (int) ((seconds + tail) * sr);
    const int maxBlock = blockOpt == "rand" ? 2048 : blockOpt.getIntValue();
    juce::AudioBuffer<float> out (2, total);

    Host host;
    host.bpm = bpm;
    host.enabled = ! args.contains ("--no-transport");
    proc.setPlayHead (&host);
    proc.setRateAndBufferSizeDetails (sr, maxBlock);
    proc.prepareToPlay (sr, maxBlock);
    proc.getEngine().enableLog (200000);

    size_t ev = 0, mi = 0;
    while (ev < events.size() && events[ev].time < 0) { if (! setParam (proc, events[ev].id, events[ev].value)) return 2; ++ev; }

    juce::Random blockRnd (99);
    juce::AudioBuffer<float> block (2, maxBlock);
    juce::String jumps;
    int pos = 0, maxVoices = 0;
    bool roundTripped = false;
    const double ppqPerSample = bpm / (60.0 * sr);
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    while (pos < total)
    {
        int n = blockOpt == "rand" ? 1 + blockRnd.nextInt (maxBlock) : maxBlock;
        n = std::min (n, total - pos);
        const double tNow = pos / sr;
        while (ev < events.size() && events[ev].time <= tNow) { if (! setParam (proc, events[ev].id, events[ev].value)) return 2; ++ev; }
        if (roundTripAt >= 0 && tNow >= roundTripAt && ! roundTripped)
        {
            juce::MemoryBlock mb;
            proc.getStateInformation (mb);
            proc.setStateInformation (mb.getData(), (int) mb.getSize());
            roundTripped = true;
        }
        if (host.playing && loopB > loopA && host.ppq < loopB)
            n = std::max (1, std::min (n, (int) std::ceil ((loopB - host.ppq) / ppqPerSample - 1.0e-9)));

        juce::MidiBuffer mb;
        while (mi < midi.size() && (int) std::llround (midi[mi].time * sr) < pos + n)
        {
            mb.addEvent (midi[mi].msg, std::max (0, (int) std::llround (midi[mi].time * sr) - pos));
            ++mi;
        }
        juce::AudioBuffer<float> view (block.getArrayOfWritePointers(), 2, n);
        view.clear();
        proc.processBlock (view, mb);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, view, c, 0, n);
        maxVoices = std::max (maxVoices, proc.getViz().grains.load());
        pos += n;
        host.samples += n;
        if (host.playing)
        {
            host.ppq += n * ppqPerSample;
            if (loopB > loopA && host.ppq >= loopB - 1.0e-9)
            {
                host.ppq = loopA + (host.ppq - loopB);
                if (host.ppq < loopA) host.ppq = loopA;
                jumps << (jumps.isEmpty() ? "" : ",") << pos;
            }
        }
    }
    const double elapsed = (juce::Time::getMillisecondCounterHiRes() - t0) * 0.001;

    outFile.deleteFile();
    juce::WavAudioFormat wav;
    if (auto stream = outFile.createOutputStream())
    {
        std::unique_ptr<juce::OutputStream> os (stream.release());
        auto writer = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (32)
                                                   .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        if (writer == nullptr) { std::cerr << "cannot create wav writer\n"; return 1; }
        writer->writeFromAudioSampleBuffer (out, 0, total);
    }
    else { std::cerr << "cannot write " << outFile.getFullPathName() << "\n"; return 1; }

    const juce::String jsonPath = opt ("--json", "");
    if (jsonPath.isNotEmpty())
    {
        juce::String js;
        js << "{\n\"sr\": " << sr << ", \"bpm\": " << bpm << ", \"seconds\": " << seconds << ", \"tail\": " << tail
           << ", \"cpu\": " << elapsed / (seconds + tail) << ", \"maxGrains\": " << maxVoices
           << ", \"latency\": " << proc.getLatencySamples() << ", \"jumps\": [" << jumps << "],\n\"grains\": [\n";
        const auto& log = proc.getEngine().getLog();
        for (size_t i = 0; i < log.size(); ++i)
            js << "[" << log[i].sample << "," << log[i].value << "," << log[i].pos << "," << log[i].ratio << "]" << (i + 1 < log.size() ? ",\n" : "\n");
        js << "]\n}\n";
        juce::File::getCurrentWorkingDirectory().getChildFile (jsonPath).replaceWithText (js);
    }
    proc.setPlayHead (nullptr);
    return 0;
}
