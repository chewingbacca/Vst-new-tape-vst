// CPU benchmark and smoke test for the engine (no JUCE).
#include "dsp/Engine.h"
#include <chrono>
#include <cstdio>

int main (int argc, char** argv)
{
    const double sr = argc > 1 ? atof (argv[1]) : 48000.0;
    const int block = argc > 2 ? atoi (argv[2]) : 256;
    qs::Engine eng;
    eng.prepare (sr, block);
    qs::EngineParams p;
    p.mix = 1.0f;
    for (int s = 0; s < qs::kNumStreams; ++s)
    {
        auto& st = p.stream[s];
        st.on = true; st.sizeMs = 250.0f; st.density = 120.0f; st.pitch = (float) (s * 7 - 7); st.scatter = 12.0f;
        st.pitchMode = 1; st.splitAmount = 0.5f; st.glideMs = 60.0f; st.bounceProb = 0.2f; st.reverse = 0.3f;
    }
    p.resOn = p.choOn = p.dlyOn = p.revOn = p.pulseOn = true;
    p.revShimmer = 0.5f; p.wobPitch = 0.3f; p.wobAmp = 0.3f; p.feedback = 0.4f; p.resPing = 0.5f;
    p.driftDepth = 0.5f; p.tiltToPitch = 7.0f; p.tiltToPan = 0.5f;

    std::vector<float> l ((size_t) block), r ((size_t) block), ol ((size_t) block), orr ((size_t) block);
    qs::Rng rng;
    const int blocks = (int) (sr * 20.0 / block);
    double ph = 0.0;
    float peak = 0.0f;
    long grainSum = 0;
    bool bad = false;
    qs::TransportInfo t; t.playing = true; t.hasPpq = true; t.bpm = 120.0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b)
    {
        for (int i = 0; i < block; ++i)
        {
            ph += 220.0 / sr;
            const float env = ((b * block + i) % (int) (sr / 4)) < (int) (sr / 16) ? 1.0f : 0.1f;
            l[(size_t) i] = env * 0.4f * (float) std::sin (qs::kTwoPiD * ph) + 0.05f * rng.bi();
            r[(size_t) i] = env * 0.4f * (float) std::sin (qs::kTwoPiD * ph * 1.5) + 0.05f * rng.bi();
        }
        t.ppq = (double) b * block * 2.0 / sr;
        eng.process (l.data(), r.data(), ol.data(), orr.data(), block, t, p);
        for (int i = 0; i < block; ++i)
        {
            if (! std::isfinite (ol[(size_t) i]) || ! std::isfinite (orr[(size_t) i])) bad = true;
            peak = std::max (peak, std::max (std::abs (ol[(size_t) i]), std::abs (orr[(size_t) i])));
        }
        grainSum += eng.activeGrains();
    }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("sr %.0f block %d: %.2f%% of one core, avg grains %.1f, dropped %d, peak %.3f%s\n",
                 sr, block, 100.0 * secs / 20.0, (double) grainSum / blocks, eng.droppedGrains(), (double) peak, bad ? "  NON-FINITE OUTPUT" : "");
    return bad ? 1 : 0;
}
