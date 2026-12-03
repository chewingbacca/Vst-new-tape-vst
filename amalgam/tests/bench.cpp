// CPU benchmark: 8 notes x 4 droplets with every effect, pattern and glitch lane running.
#include "dsp/Synth.h"
#include <chrono>
#include <cstdio>

static double run (double sr, int notes, int droplets, bool heavy)
{
    am::Synth s; s.prepare (sr, 256);
    am::AmParams p;
    p.droplets = droplets; p.levelB = 0.6f; p.metal = 0.3f; p.sheen = 0.4f; p.levelSub = 0.3f; p.levelNoise = 0.1f; p.tube = 0.3f;
    p.splitAmount = 0.5f; p.wobPitch = 0.3f; p.env1.s = 1.0f;
    if (heavy)
    {
        p.choOn = p.dlyOn = p.revOn = p.pulseOn = true; p.revShimmer = 0.3f; p.drive = 0.3f;
        p.glitchOn = true; for (int i = 0; i < am::kSteps; ++i) p.glitchType[i] = 1 + i % 6;
    }
    qs::TransportInfo t; t.playing = true; t.hasPpq = true; t.bpm = 125;
    std::vector<float> l (256), r (256);
    const int blocks = (int) (sr * 10 / 256);
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b)
    {
        am::MidiEvent ev[16]; int ne = 0;
        if (b == 1) for (int k = 0; k < notes; ++k) ev[ne++] = { 3, 0x90, (uint8_t) (40 + 4 * k), 100 };
        t.ppq = (double) b * 256 / sr * 125.0 / 60.0;
        s.process (l.data(), r.data(), 256, ev, ne, t, p);
    }
    return std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 10.0 * 100.0;
}

int main()
{
    std::printf ("48 kHz,  8 notes x 4 droplets, all fx: %5.1f %% of one core\n", run (48000, 8, 4, true));
    std::printf ("48 kHz, 16 notes x 6 droplets, all fx: %5.1f %%\n", run (48000, 16, 6, true));
    std::printf ("48 kHz,  1 note  x 1 droplet,  no fx:  %5.1f %%\n", run (48000, 1, 1, false));
    std::printf ("48 kHz,  8 notes x 4 droplets, no fx:  %5.1f %%\n", run (48000, 8, 4, false));
    std::printf ("48 kHz,  8 notes x 1 droplet,  no fx:  %5.1f %%\n", run (48000, 8, 1, false));
    std::printf ("48 kHz,  no notes,             all fx: %5.1f %%\n", run (48000, 0, 1, true));
    std::printf ("96 kHz,  8 notes x 4 droplets, all fx: %5.1f %%\n", run (96000, 8, 4, true));
}
