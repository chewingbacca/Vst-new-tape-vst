// The built-in source: about 24 seconds of synthesized material that changes all the way through, so that
// different places in it sound different. Nothing is sampled; it is here so WEFT makes a sound before
// you drop a file on it, and so the tests have something to chew on.
#pragma once
#include "dsp/Util.h"
#include <vector>

namespace wf
{
struct SourceAudio { std::vector<float> l, r; double rate = 48000.0; };

inline SourceAudio makeBuiltInSource (double rate = 48000.0)
{
    using namespace qs;
    SourceAudio s; s.rate = rate;
    const int n = (int) (24.0 * rate);
    s.l.assign ((size_t) n, 0.0f); s.r.assign ((size_t) n, 0.0f);
    Rng rng; rng.seed (0x7E57u);
    const float two = 6.2831853f;
    // eight sections, each a chord of soft partials that swells and fades into the next
    static const int chords[8][4] = { { 45, 52, 57, 60 }, { 43, 50, 59, 62 }, { 48, 55, 60, 64 }, { 41, 53, 57, 65 },
                                      { 50, 57, 62, 66 }, { 45, 55, 64, 71 }, { 38, 50, 53, 69 }, { 47, 54, 59, 74 } };
    for (int c = 0; c < 8; ++c)
        for (int k = 0; k < 4; ++k)
            for (int h = 1; h <= 5; ++h)
            {
                const float hz = 440.0f * std::exp2 ((float) (chords[c][k] - 69) / 12.0f) * (float) h * (1.0f + 0.002f * (rng.uni() - 0.5f));
                if (hz > 9000.0f) continue;
                const float amp = 0.11f / (float) (h * h) * (0.6f + 0.8f * rng.uni()), pan = rng.uni(), ph0 = two * rng.uni(), vib = 0.2f + 0.6f * rng.uni();
                const int a = (int) (((float) c * 3.0f - 0.9f) * rate), b = (int) (((float) c * 3.0f + 3.9f) * rate);
                for (int i = std::max (0, a); i < std::min (n, b); ++i)
                {
                    const float t = (float) (i - a) / (float) (b - a), env = std::sin (3.14159265f * t); 
                    const float ts = (float) i / (float) rate;
                    const float v = amp * env * env * std::sin (two * hz * ts + ph0 + 1.5f * std::sin (two * vib * ts));
                    s.l[(size_t) i] += v * (1.0f - pan); s.r[(size_t) i] += v * pan;
                }
            }
    // plucked notes scattered through it, denser towards the end
    for (int p = 0; p < 70; ++p)
    {
        const float u = rng.uni(), at = 24.0f * std::sqrt (u);
        const int c = std::min (7, (int) (at / 3.0f));
        const float hz = 440.0f * std::exp2 ((float) (chords[c][(int) (rng.uni() * 4.0f) & 3] + 12 * (int) (rng.uni() * 3.0f) - 69) / 12.0f);
        const float pan = rng.uni(), amp = 0.12f + 0.15f * rng.uni(), dec = 3.0f + 9.0f * rng.uni();
        const int a = (int) (at * rate);
        for (int i = a; i < std::min (n, a + (int) (1.5 * rate)); ++i)
        {
            const float ts = (float) (i - a) / (float) rate;
            const float v = amp * std::exp (-dec * ts) * (std::sin (two * hz * ts) + 0.4f * std::sin (two * 2.0f * hz * ts + 2.0f * std::exp (-20.0f * ts)));
            s.l[(size_t) i] += v * (1.0f - pan); s.r[(size_t) i] += v * pan;
        }
    }
    // breath: band-passed noise that opens and closes
    float lp1 = 0, lp2 = 0, rp1 = 0, rp2 = 0;
    for (int i = 0; i < n; ++i)
    {
        const float ts = (float) i / (float) rate;
        const float open = 0.5f + 0.5f * std::sin (two * 0.07f * ts + 1.0f), a = 0.02f + 0.25f * open * open;
        const float g = 0.035f * (0.3f + 0.7f * (0.5f + 0.5f * std::sin (two * 0.11f * ts)));
        lp1 += a * (rng.bi() - lp1); lp2 += 0.02f * (lp1 - lp2);
        rp1 += a * (rng.bi() - rp1); rp2 += 0.02f * (rp1 - rp2);
        s.l[(size_t) i] += g * (lp1 - lp2) * 4.0f; s.r[(size_t) i] += g * (rp1 - rp2) * 4.0f;
    }
    // loop seam: the end fades out and the start fades in, so a grain crossing the seam does not click
    const int x = (int) (0.05 * rate);
    for (int i = 0; i < x; ++i)
    {
        const float t = (float) i / (float) x; const size_t e = (size_t) (n - x + i);
        s.l[e] *= 1.0f - t; s.r[e] *= 1.0f - t;
        s.l[(size_t) i] *= t; s.r[(size_t) i] *= t;
    }
    return s;
}
} // namespace wf
