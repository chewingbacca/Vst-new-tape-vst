// CPU check: eight super-saw voices, a glitching arp and every effect on.
#include "dsp/Engine.h"
#include <chrono>
#include <cstdio>
#include <memory>
using namespace wo;
int main()
{
    auto e = std::make_unique<Engine>(); e->prepare (48000, 512);
    Params p; p.arp_on = true; p.arp_mode = 5; p.arp_glitch = 1; p.gate_on = true; p.rev_shimmer = 0.5f; p.crush_bits = 0.3f; p.crush_rate = 0.3f; p.squash = 1; p.blow_drive = 0.8f; p.osc_layer = 1; p.osc_sub = 1;
    std::vector<float> l (512), r (512);
    MidiEvent on[8]; for (int i = 0; i < 8; ++i) on[i] = { 0, 0x90, (uint8_t) (40 + i * 3), 100 };
    TransportInfo t; t.playing = true; t.hasPpq = true; t.bpm = 180;
    e->process (l.data(), r.data(), 512, on, 8, t, p);
    const int blocks = 48000 * 20 / 512;
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b) { t.ppq = (b + 1) * 512.0 / 48000.0 * 3.0; e->process (l.data(), r.data(), 512, nullptr, 0, t, p); }
    const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("8 super-saw voices + glitching chord arp + every effect: %.2f %% of one core at 48 kHz\n", 100.0 * s / 20.0);
}
