// CPU benchmark for the Spool engine.
#include "dsp/Engine.h"
#include <chrono>
#include <cstdio>
#include <memory>

static double run (double sr, int notes, int heads, bool heavy, bool printing)
{
    auto e = std::make_unique<sp::Engine>(); e->prepare (sr, 256);
    sp::SpParams p;
    p.heads = heads; p.levelB = 0.5f; p.metal = 0.3f; p.levelSub = 0.3f; p.wear = 0.5f; p.dropouts = 0.5f; p.hiss = 0.3f;
    p.splitAmount = 0.5f; p.wow = 0.6f; p.flutter = 0.6f; p.loopDivision = printing ? 0 : 7;   // a whole bar (always printing) or 1/8
    if (heavy)
    {
        p.echoOn = p.revOn = p.pulseOn = true; p.revShimmer = 0.3f;
        p.spliceOn = true; for (int i = 0; i < sp::kSteps; ++i) p.spliceType[i] = 1 + i % 6;
    }
    qs::TransportInfo t; t.playing = true; t.hasPpq = true; t.bpm = 125;
    std::vector<float> l (256), r (256);
    const int blocks = (int) (sr * 10 / 256);
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b)
    {
        sp::MidiEvent ev[40]; int ne = 0;
        // re-strike every 1.5 s so "printing" runs keep the record head busy
        if (b % (int) (sr * 1.5 / 256) == 1)
            for (int k = 0; k < notes; ++k) { ev[ne++] = { 2, 0x80, (uint8_t) (40 + 4 * k), 0 }; ev[ne++] = { 3, 0x90, (uint8_t) (40 + 4 * k), 100 }; }
        t.ppq = (double) b * 256 / sr * 125.0 / 60.0;
        e->process (l.data(), r.data(), 256, ev, ne, t, p);
    }
    return std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 10.0 * 100.0;
}

int main()
{
    std::printf ("48 kHz,  8 notes x 2 heads, all fx:           %5.1f %% of one core\n", run (48000, 8, 2, true, false));
    std::printf ("48 kHz, 16 notes x 4 heads, all fx:           %5.1f %%\n", run (48000, 16, 4, true, false));
    std::printf ("48 kHz, 16 notes x 4 heads, always printing:  %5.1f %%\n", run (48000, 16, 4, true, true));
    std::printf ("48 kHz,  1 note  x 1 head,  no fx:            %5.1f %%\n", run (48000, 1, 1, false, false));
    std::printf ("48 kHz,  no notes,          all fx:           %5.1f %%\n", run (48000, 0, 1, true, false));
    std::printf ("96 kHz,  8 notes x 2 heads, all fx:           %5.1f %%\n", run (96000, 8, 2, true, false));
    std::printf ("192 kHz, 8 notes x 2 heads, all fx:           %5.1f %%\n", run (192000, 8, 2, true, false));
}
