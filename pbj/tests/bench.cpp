// CPU check: eight pad voices, bass, a busy jam, every effect on.
#include "dsp/Engine.h"
#include <chrono>
#include <cstdio>
#include <memory>
using namespace pbj;
int main()
{
    auto e = std::make_unique<Engine>(); e->prepare (48000, 512);
    Params p; p.echo_on = true; p.jam_on = true; p.toast = 0.5f;
    for (int i = 0; i < kSteps; ++i) { p.lane[LanePB][i] = 1; p.lane[LaneCrumbs][i] = 1 + i % 3; }
    std::vector<float> l (512), r (512);
    MidiEvent on[8]; for (int i = 0; i < 8; ++i) on[i] = { 0, 0x90, (uint8_t) (48 + i * 3), 100 };
    TransportInfo t; t.playing = true; t.hasPpq = true;
    e->process (l.data(), r.data(), 512, on, 8, t, p);
    const int blocks = 48000 * 20 / 512;
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b) { t.ppq = (b + 1) * 512.0 / 48000.0 * 2.0; e->process (l.data(), r.data(), 512, nullptr, 0, t, p); }
    const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("8 pad voices + bass + jam + fx: %.2f %% of one core at 48 kHz\n", 100.0 * s / 20.0);
}
