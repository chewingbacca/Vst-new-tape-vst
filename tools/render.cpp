// qs_render: a tiny offline host. Instantiates the real plugin processor, feeds it a
// synthesised test signal with a simulated transport, and writes a WAV plus a JSON log
// of every grain the engine spawned (ground truth for the analysis scripts).
//
//   qs_render OUT.wav [--input NAME] [--seconds S] [--sr HZ] [--block N|rand] [--bpm B]
//             [--preset NAME|INDEX] [--set id=value]... [--at T:id=value]... [--at T:preset=NAME]
//             [--loop A,B] [--stop T] [--start T] [--no-transport] [--tail S] [--json FILE]
//             [--state-roundtrip T] [--list-presets] [--list-params]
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

struct Event
{
    double time = 0.0;
    juce::String id, value;
};

//============================================================================== test signals
struct Synth
{
    double sr = 48000.0, bpm = 120.0;
    juce::Random rnd { 12345 };

    static float env (double t, double a, double d) { return t < 0 ? 0.0f : (float) (std::min (1.0, t / a) * std::exp (-std::max (0.0, t - a) / d)); }

    void render (const juce::String& name, juce::AudioBuffer<float>& buf, double activeSeconds)
    {
        const int n = buf.getNumSamples();
        const int active = (int) std::min ((double) n, activeSeconds * sr);
        buf.clear();
        auto* L = buf.getWritePointer (0);
        auto* R = buf.getWritePointer (1);
        const double beat = 60.0 / bpm;

        if (name == "silence") return;
        if (name == "impulse")
        {
            for (int i = 0; i < active; i += (int) sr) { L[i] = 0.9f; R[i] = 0.9f; }
        }
        else if (name == "sine" || name == "sine220")
        {
            for (int i = 0; i < active; ++i) L[i] = R[i] = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * i / sr);
        }
        else if (name == "sine1k")
        {
            for (int i = 0; i < active; ++i) L[i] = R[i] = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / sr);
        }
        else if (name == "sweep")
        {
            const double T = active / sr, f0 = 20.0, f1 = 20000.0, k = std::log (f1 / f0);
            for (int i = 0; i < active; ++i)
            {
                const double t = i / sr;
                const double ph = juce::MathConstants<double>::twoPi * f0 * T / k * (std::exp (t / T * k) - 1.0);
                L[i] = R[i] = 0.5f * (float) std::sin (ph);
            }
        }
        else if (name == "noise")
        {
            for (int i = 0; i < active; ++i) { L[i] = 0.25f * (rnd.nextFloat() * 2 - 1); R[i] = 0.25f * (rnd.nextFloat() * 2 - 1); }
        }
        else if (name == "burst")
        {
            // one second of rich signal, then nothing: for tail / runaway tests
            const int len = std::min (active, (int) sr);
            for (int i = 0; i < len; ++i)
            {
                const double t = i / sr;
                const float s = 0.4f * (float) (std::sin (6.2831853 * 220 * t) + 0.5 * std::sin (6.2831853 * 554.37 * t) + 0.3 * std::sin (6.2831853 * 1318.5 * t));
                const float w = (float) std::min (1.0, std::min (t / 0.005, (1.0 - t) / 0.005));
                L[i] = R[i] = s * w + 0.05f * (rnd.nextFloat() * 2 - 1) * w;
            }
        }
        else if (name == "melodic")
        {
            // 8th-note pluck line in C major with a bass note per bar; slightly detuned saw pair through a decaying low-pass
            static const int notes[16] = { 60, 64, 67, 72, 71, 67, 64, 67, 57, 60, 64, 69, 67, 64, 62, 59 };
            static const int bass[4] = { 36, 33, 41, 43 };
            const double step = beat * 0.5;
            for (int k = 0; k * step < active / sr; ++k)
                addPluck (L, R, active, k * step, notes[k % 16], 0.22f, 0.28, (k % 2) ? 0.3f : -0.3f);
            for (int k = 0; k * beat * 4 < active / sr; ++k)
                addPluck (L, R, active, k * beat * 4, bass[k % 4], 0.3f, 1.2, 0.0f);
        }
        else if (name == "drums")
        {
            const double step = beat * 0.25;
            for (int k = 0; k * step < active / sr; ++k)
            {
                const double t0 = k * step;
                const int s16 = k % 16;
                if (s16 % 4 == 0 || s16 == 10) addKick (L, R, active, t0);
                if (s16 == 4 || s16 == 12) addSnare (L, R, active, t0);
                addHat (L, R, active, t0, (s16 % 2) ? 0.07f : 0.13f, s16 == 14 ? 0.12 : 0.025);
            }
        }
        else if (name == "voice")
        {
            // glottal pulse train through three formant resonators, vowels gliding a-e-i-o-u
            static const double F[5][3] = { { 800, 1150, 2900 }, { 400, 1700, 2600 }, { 280, 2250, 2900 }, { 450, 800, 2830 }, { 325, 700, 2700 } };
            double ph = 0.0, z[3][2] = {};
            for (int i = 0; i < active; ++i)
            {
                const double t = i / sr;
                const double f0 = 130.0 * std::pow (2.0, (std::sin (t * 0.9) * 3.0 + 0.3 * std::sin (t * 34.0)) / 12.0);
                ph += f0 / sr;
                if (ph >= 1.0) ph -= 1.0;
                const double src = (2.0 * ph - 1.0) * 0.6 + 0.05 * (rnd.nextDouble() * 2 - 1);
                const double vpos = std::fmod (t * 0.8, 5.0);
                const int v0 = (int) vpos, v1 = (v0 + 1) % 5;
                const double fr = vpos - v0;
                double out = 0.0;
                for (int k = 0; k < 3; ++k)
                {
                    const double fc = F[v0][k] * (1 - fr) + F[v1][k] * fr;
                    const double w = juce::MathConstants<double>::twoPi * fc / sr, r = std::exp (-juce::MathConstants<double>::pi * (60.0 + 30.0 * k) / sr);
                    const double y = src * (1 - r) + 2 * r * std::cos (w) * z[k][0] - r * r * z[k][1];
                    z[k][1] = z[k][0]; z[k][0] = y;
                    out += y * (k == 0 ? 1.0 : (k == 1 ? 0.6 : 0.3));
                }
                const double phrase = std::fmod (t, 2.4);
                const float gate = (float) (std::min (1.0, phrase / 0.05) * std::min (1.0, std::max (0.0, (2.0 - phrase) / 0.15)));
                L[i] = R[i] = (float) (out * 6.0) * gate;
            }
        }
        else
        {
            std::cerr << "unknown input: " << name << "\n";
        }
        // steady tones fade in so the test signal itself has no onset click
        if (name.startsWith ("sine") || name == "noise" || name == "sweep")
            for (int i = 0; i < std::min (active, (int) (0.03 * sr)); ++i)
            {
                const float g = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (float) i / (float) (0.03 * sr));
                L[i] *= g; R[i] *= g;
            }
        // short fade at the end of the active region so the input itself has no click
        const int fade = std::min (active, (int) (0.01 * sr));
        if (active < n || true)
            for (int i = 0; i < fade; ++i)
            {
                const float g = (float) i / (float) fade;
                L[active - 1 - i] *= g; R[active - 1 - i] *= g;
            }
        const float peak = buf.getMagnitude (0, n);
        if (peak > 0.89f) buf.applyGain (0.89f / peak);
    }

    void addPluck (float* L, float* R, int n, double t0, int midi, float amp, double decay, float pan)
    {
        const double f = 440.0 * std::pow (2.0, (midi - 69) / 12.0);
        const int i0 = (int) (t0 * sr), len = (int) (decay * 5.0 * sr);
        double p1 = 0, p2 = 0, lp = 0;
        for (int i = 0; i < len && i0 + i < n; ++i)
        {
            const double t = i / sr;
            p1 += f / sr; p2 += f * 1.006 / sr;
            if (p1 >= 1) p1 -= 1;
            if (p2 >= 1) p2 -= 1;
            const double saw = (p1 + p2 - 1.0);
            const double cutoff = 300.0 + 5000.0 * std::exp (-t / (decay * 0.4));
            lp += (1.0 - std::exp (-6.2831853 * cutoff / sr)) * (saw - lp);
            const float s = amp * (float) lp * env (t, 0.003, decay);
            L[i0 + i] += s * (1.0f - pan) ;
            R[i0 + i] += s * (1.0f + pan);
        }
    }
    void addKick (float* L, float* R, int n, double t0)
    {
        const int i0 = (int) (t0 * sr);
        double ph = 0;
        for (int i = 0; i < (int) (0.35 * sr) && i0 + i < n; ++i)
        {
            const double t = i / sr;
            ph += (48.0 + 160.0 * std::exp (-t / 0.03)) / sr;
            const float s = 0.8f * (float) std::sin (6.2831853 * ph) * env (t, 0.001, 0.11);
            L[i0 + i] += s; R[i0 + i] += s;
        }
    }
    void addSnare (float* L, float* R, int n, double t0)
    {
        const int i0 = (int) (t0 * sr);
        double hp = 0;
        for (int i = 0; i < (int) (0.25 * sr) && i0 + i < n; ++i)
        {
            const double t = i / sr;
            const double nz = rnd.nextDouble() * 2 - 1;
            hp += 0.2 * (nz - hp);
            const float s = (float) (0.35 * (nz - hp) * env (t, 0.001, 0.07) + 0.3 * std::sin (6.2831853 * 190 * t) * env (t, 0.001, 0.04));
            L[i0 + i] += s; R[i0 + i] += s;
        }
    }
    void addHat (float* L, float* R, int n, double t0, float amp, double decay)
    {
        const int i0 = (int) (t0 * sr);
        double prev = 0;
        for (int i = 0; i < (int) (decay * 6 * sr) && i0 + i < n; ++i)
        {
            const double nz = rnd.nextDouble() * 2 - 1;
            const float s = amp * (float) (nz - prev) * env (i / sr, 0.0005, decay);
            prev = nz;
            L[i0 + i] += s * 0.8f; R[i0 + i] += s * 1.2f;
        }
    }
};

bool setParam (QuicksilverProcessor& proc, const juce::String& id, const juce::String& value)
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

    QuicksilverProcessor proc;
    if (args.contains ("--list-presets"))
    {
        for (int i = 0; i < proc.presets.getNumFactory(); ++i)
            std::cout << i << "\t" << proc.presets.getFactoryCategory (i) << "\t" << proc.presets.getFactoryName (i) << "\n";
        return 0;
    }
    if (args.contains ("--list-params"))
    {
        for (auto& p : qs::allParams())
            std::cout << p.id << "\t" << p.name << "\t" << p.min << "\t" << p.max << "\t" << p.def << "\t" << p.choices.joinIntoString ("|") << "\n";
        return 0;
    }
    if (args.isEmpty()) { std::cerr << "usage: qs_render OUT.wav [options]\n"; return 2; }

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
    const juce::String input = opt ("--input", "melodic");
    const double stopAt = opt ("--stop", "-1").getDoubleValue();
    const double startAt = opt ("--start", "-1").getDoubleValue();
    const double roundTripAt = opt ("--state-roundtrip", "-1").getDoubleValue();
    double loopA = -1, loopB = -1;
    if (args.contains ("--loop"))
    {
        const auto parts = juce::StringArray::fromTokens (opt ("--loop", ""), ",", "");
        loopA = parts[0].getDoubleValue(); loopB = parts[1].getDoubleValue();
    }

    std::vector<Event> events;
    if (! args.contains ("--preset")) events.push_back ({ -1.0, "preset", "Init" });   // tests start from parameter defaults
    for (int i = 1; i < args.size() - 1; ++i)
    {
        if (args[i] == "--preset") events.push_back ({ -1.0, "preset", args[i + 1] });
        if (args[i] == "--set") events.push_back ({ -1.0, args[i + 1].upToFirstOccurrenceOf ("=", false, false), args[i + 1].fromFirstOccurrenceOf ("=", false, false) });
        if (args[i] == "--at")
        {
            const auto t = args[i + 1].upToFirstOccurrenceOf (":", false, false).getDoubleValue();
            const auto kv = args[i + 1].fromFirstOccurrenceOf (":", false, false);
            events.push_back ({ t, kv.upToFirstOccurrenceOf ("=", false, false), kv.fromFirstOccurrenceOf ("=", false, false) });
        }
    }
    std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b) { return a.time < b.time; });

    const int total = (int) ((seconds + tail) * sr);
    const int maxBlock = blockOpt == "rand" ? 2048 : blockOpt.getIntValue();
    juce::AudioBuffer<float> in (2, total), out (2, total);
    Synth synth;
    synth.sr = sr; synth.bpm = bpm;
    synth.render (input, in, seconds);

    Host host;
    host.bpm = bpm;
    host.enabled = ! args.contains ("--no-transport");
    host.playing = startAt < 0;
    proc.setPlayHead (&host);
    proc.setRateAndBufferSizeDetails (sr, maxBlock);
    proc.prepareToPlay (sr, maxBlock);
    proc.getEngine().enableGrainLog (400000);

    size_t ev = 0;
    while (ev < events.size() && events[ev].time < 0) { if (! setParam (proc, events[ev].id, events[ev].value)) return 2; ++ev; }

    juce::Random blockRnd (99);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> block (2, maxBlock);
    juce::String jumps;
    int pos = 0;
    bool roundTripped = false;
    const double ppqPerSample = bpm / (60.0 * sr);
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    while (pos < total)
    {
        int n = blockOpt == "rand" ? 1 + blockRnd.nextInt (maxBlock) : maxBlock;
        n = std::min (n, total - pos);
        const double tNow = pos / sr;
        while (ev < events.size() && events[ev].time <= tNow) { if (! setParam (proc, events[ev].id, events[ev].value)) return 2; ++ev; }
        if (stopAt >= 0 && tNow >= stopAt && (startAt < stopAt || tNow < startAt)) host.playing = false;
        if (startAt >= 0 && tNow >= startAt && startAt > stopAt) host.playing = true;
        if (startAt >= 0 && stopAt < 0 && tNow >= startAt) host.playing = true;
        if (roundTripAt >= 0 && tNow >= roundTripAt && ! roundTripped)
        {
            juce::MemoryBlock mb;
            proc.getStateInformation (mb);
            proc.setStateInformation (mb.getData(), (int) mb.getSize());
            roundTripped = true;
        }
        // hosts split blocks at loop boundaries
        if (host.playing && loopB > loopA && host.ppq < loopB)
            n = std::max (1, std::min (n, (int) std::ceil ((loopB - host.ppq) / ppqPerSample - 1.0e-9)));

        for (int c = 0; c < 2; ++c) block.copyFrom (c, 0, in, c, pos, n);
        juce::AudioBuffer<float> view (block.getArrayOfWritePointers(), 2, n);
        proc.processBlock (view, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, view, c, 0, n);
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

    if (args.contains ("--write-input"))
    {
        const auto inFile = outFile.getSiblingFile (outFile.getFileNameWithoutExtension() + "_in.wav");
        inFile.deleteFile();
        std::unique_ptr<juce::OutputStream> os (inFile.createOutputStream().release());
        if (auto writer = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (32)
                                                       .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint)))
            writer->writeFromAudioSampleBuffer (in, 0, total);
    }

    const juce::String jsonPath = opt ("--json", "");
    if (jsonPath.isNotEmpty())
    {
        juce::String js;
        js << "{\n\"sr\": " << sr << ", \"bpm\": " << bpm << ", \"seconds\": " << seconds << ", \"tail\": " << tail
           << ", \"input\": \"" << input << "\", \"cpu\": " << elapsed / ((seconds + tail)) << ", \"dropped\": " << proc.getEngine().droppedGrains()
           << ", \"latency\": " << proc.getLatencySamples() << ", \"jumps\": [" << jumps << "],\n\"grains\": [\n";
        const auto& log = proc.getEngine().getGrainLog();
        for (size_t i = 0; i < log.size(); ++i)
        {
            const auto& g = log[i];
            js << "[" << g.sample << "," << g.stream << "," << g.flags << "," << juce::String (g.pitchStart, 4) << "," << juce::String (g.pitchEnd, 4) << ","
               << juce::String (g.lengthSec, 5) << "," << juce::String (g.pan, 3) << "," << juce::String (g.gain, 4) << "," << juce::String (g.delaySec, 4) << "]"
               << (i + 1 < log.size() ? ",\n" : "\n");
        }
        js << "]\n}\n";
        juce::File::getCurrentWorkingDirectory().getChildFile (jsonPath).replaceWithText (js);
    }
    proc.setPlayHead (nullptr);
    return 0;
}
