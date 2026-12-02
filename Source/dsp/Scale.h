// Keys, scales, chords, interval quantisation and arpeggio helpers.
#pragma once
#include "Util.h"

namespace qs
{
struct ScaleDef
{
    const char* name;
    int n;
    int deg[12];
};

inline constexpr ScaleDef kScales[] = {
    { "Chromatic",      12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
    { "Major",           7, { 0, 2, 4, 5, 7, 9, 11 } },
    { "Minor",           7, { 0, 2, 3, 5, 7, 8, 10 } },
    { "Dorian",          7, { 0, 2, 3, 5, 7, 9, 10 } },
    { "Lydian",          7, { 0, 2, 4, 6, 7, 9, 11 } },
    { "Mixolydian",      7, { 0, 2, 4, 5, 7, 9, 10 } },
    { "Phrygian",        7, { 0, 1, 3, 5, 7, 8, 10 } },
    { "Harmonic Minor",  7, { 0, 2, 3, 5, 7, 8, 11 } },
    { "Major Pentatonic",5, { 0, 2, 4, 7, 9 } },
    { "Minor Pentatonic",5, { 0, 3, 5, 7, 10 } },
    { "Whole Tone",      6, { 0, 2, 4, 6, 8, 10 } },
    { "Fifths",          2, { 0, 7 } },
    { "Octaves",         1, { 0 } },
};
inline constexpr int kNumScales = (int) (sizeof (kScales) / sizeof (kScales[0]));

/// Chords are stacks of scale *degrees*, so they stay diatonic in any scale.
struct ChordDef
{
    const char* name;
    int n;
    int degree[5];
};
inline constexpr ChordDef kChords[] = {
    { "Triad",   3, { 0, 2, 4 } },
    { "Seventh", 4, { 0, 2, 4, 6 } },
    { "Ninth",   5, { 0, 2, 4, 6, 8 } },
    { "Sus2",    3, { 0, 1, 4 } },
    { "Sus4",    3, { 0, 3, 4 } },
    { "Sixth",   4, { 0, 2, 4, 5 } },
    { "Power",   2, { 0, 4 } },
    { "Octaves", 1, { 0 } },
};
inline constexpr int kNumChords = (int) (sizeof (kChords) / sizeof (kChords[0]));

enum class PitchMode { free = 0, scale, chord, arpUp, arpDown, arpUpDown, arpRandom, count };

/// Semitone interval of scale degree d (any integer, octaves wrap).
inline int scaleDegreeToSemis (int scale, int d) noexcept
{
    const auto& s = kScales[clampv (scale, 0, kNumScales - 1)];
    int oct = d / s.n, idx = d % s.n;
    if (idx < 0) { idx += s.n; --oct; }
    return oct * 12 + s.deg[idx];
}

/// Nearest interval (in semitones, relative to the root) that belongs to the scale.
inline float quantizeToScale (float semis, int scale) noexcept
{
    const auto& s = kScales[clampv (scale, 0, kNumScales - 1)];
    const float oct = std::floor (semis / 12.0f);
    const float rel = semis - oct * 12.0f; // [0, 12)
    float best = 0.0f, bestDist = 1.0e9f;
    for (int i = 0; i <= s.n; ++i)
    {
        const float cand = i == s.n ? 12.0f : (float) s.deg[i];
        const float d = std::abs (cand - rel);
        if (d < bestDist - 1.0e-4f) { bestDist = d; best = cand; }
    }
    return oct * 12.0f + best;
}

/// Pitch classes (0..11, relative to the root) of the current chord within the scale.
struct ChordTones
{
    int n = 1;
    int semis[5] = { 0, 0, 0, 0, 0 }; // ascending, may exceed 11 (e.g. ninth)

    void build (int scale, int chord) noexcept
    {
        const auto& c = kChords[clampv (chord, 0, kNumChords - 1)];
        n = 0;
        for (int i = 0; i < c.n; ++i)
        {
            const int v = scaleDegreeToSemis (scale, c.degree[i]);
            bool dup = false;
            for (int j = 0; j < n; ++j)
                if ((semis[j] % 12) == (v % 12)) dup = true;
            if (! dup) semis[n++] = v;
        }
        if (n == 0) { n = 1; semis[0] = 0; }
    }

    /// k-th chord tone counted upward from the root (k may be negative).
    int tone (int k) const noexcept
    {
        int oct = k / n, idx = k % n;
        if (idx < 0) { idx += n; --oct; }
        return oct * 12 + semis[idx];
    }

    /// Nearest chord tone to an interval.
    float nearest (float x) const noexcept
    {
        float best = 0.0f, bestDist = 1.0e9f;
        const int oct = (int) std::floor (x / 12.0f);
        for (int o = oct - 1; o <= oct + 1; ++o)
            for (int i = 0; i < n; ++i)
            {
                const float cand = (float) (o * 12 + (semis[i] % 12));
                const float d = std::abs (cand - x);
                if (d < bestDist - 1.0e-4f) { bestDist = d; best = cand; }
            }
        return best;
    }

    /// Collect chord tones (as pitch classes spread over octaves) inside [lo, hi]. Returns count.
    int inRange (float lo, float hi, float* out, int maxOut) const noexcept
    {
        int count = 0;
        const int o0 = (int) std::floor (lo / 12.0f) - 1, o1 = (int) std::floor (hi / 12.0f) + 1;
        // gather then insertion-sort (tiny)
        for (int o = o0; o <= o1; ++o)
            for (int i = 0; i < n; ++i)
            {
                const float v = (float) (o * 12 + (semis[i] % 12));
                if (v >= lo - 0.01f && v <= hi + 0.01f && count < maxOut)
                {
                    int j = count++;
                    while (j > 0 && out[j - 1] > v) { out[j] = out[j - 1]; --j; }
                    out[j] = v;
                }
            }
        return count;
    }
};

} // namespace qs
