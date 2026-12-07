// CPU cost of the worst case: nine streams, long overlapping grains, bursts, reverb.
#include "dsp/Engine.h"
#include "dsp/Source.h"
#include <chrono>
#include <cstdio>
#include <memory>
using namespace wf;

static double bench (const Params& p, const SourceAudio& src, double sr, int block, double seconds)
{
    auto e = std::make_unique<Engine>();
    e->prepare (sr, block);
    e->setSource (src.l.data(), src.r.data(), (int) src.l.size(), src.rate);
    std::vector<float> l ((size_t) block), r ((size_t) block);
    const int blocks = (int) (seconds * sr / block);
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b)
    {
        TransportInfo t; t.playing = true; t.hasPpq = true; t.bpm = 120; t.ppq = (double) b * block / sr * 2.0;
        e->process (l.data(), r.data(), block, nullptr, 0, t, p);
    }
    const double el = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    return 100.0 * el / seconds;
}

int main()
{
    const SourceAudio src = makeBuiltInSource();
    Params typical; typical.hold = true;
    Params worst; worst.hold = true; worst.streams = 9; worst.density = 60; worst.size = 2000; worst.burst_on = true; worst.burst_boost = 8; worst.octaves = 1; worst.reverse = 0.5f;
    worst.react = 1; worst.couple = 1; worst.tone_spread = 1;
    std::printf ("default patch          48k/128: %5.2f %% of one core\n", bench (typical, src, 48000, 128, 20));
    std::printf ("all 160 grains, 9 streams 48k/128: %5.2f %%\n", bench (worst, src, 48000, 128, 20));
    std::printf ("all 160 grains, 9 streams 96k/64 : %5.2f %%\n", bench (worst, src, 96000, 64, 20));
    return 0;
}
