// Rolling stereo capture buffer with band-limited copies for alias-free upward transposition.
#pragma once
#include "Util.h"

namespace qs
{
class CaptureBuffer
{
public:
    static constexpr int kMaxLevels = 4;

    void prepare (double sampleRate, double seconds = 10.0)
    {
        sr = (float) sampleRate;
        size = nextPow2 ((int) std::ceil (sampleRate * seconds));
        mask = size - 1;

        // Level 0 is full band and safe while fs/(2*ratio) stays above ~19 kHz.
        // Each further level halves the bandwidth. We need to cover ratios up to 8.
        baseRatio = std::max (1.25f, sr / 38400.0f);
        numLevels = 1;
        while (baseRatio * (float) (1 << (numLevels - 1)) < 8.0f && numLevels < kMaxLevels) ++numLevels;

        for (int l = 0; l < kMaxLevels; ++l)
            for (int c = 0; c < 2; ++c)
            {
                if (l < numLevels) data[l][c].assign ((size_t) size + 4, 0.0f);
                else { data[l][c].clear(); data[l][c].shrink_to_fit(); }
            }

        for (int l = 1; l < numLevels; ++l)
        {
            // Reading level l at ratio R = baseRatio * 2^l keeps content below ~0.45 fs.
            const float fc = 0.44f * sr / (baseRatio * (float) (1 << l));
            static constexpr float q[4] = { 0.50979558f, 0.60134489f, 0.89997622f, 2.5629154f }; // 8th-order Butterworth
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < 4; ++s)
                {
                    lp[l][c][s].setLowpass (fc, q[s], sr);
                    lp[l][c][s].reset();
                }
        }
        writePos = size; // keep absolute positions comfortably positive
        fadeStep = 1.0f / (0.005f * sr);
        writeGain = 1.0f;
        frozen = false;
    }

    void clear() noexcept
    {
        for (int l = 0; l < numLevels; ++l)
            for (int c = 0; c < 2; ++c)
                std::fill (data[l][c].begin(), data[l][c].end(), 0.0f);
        for (auto& a : lp) for (auto& b : a) for (auto& f : b) f.reset();
        writePos = size;
        writeGain = 1.0f;
        frozen = false;
    }

    void setFreeze (bool shouldFreeze) noexcept { frozen = shouldFreeze; }
    /// True once writes have actually stopped (after the fade-out).
    bool isHolding() const noexcept { return frozen && writeGain <= 0.0f; }

    /// Write one stereo frame (or nothing, if frozen).
    void write (float l, float r) noexcept
    {
        if (frozen)
        {
            if (writeGain <= 0.0f) return;
            writeGain = std::max (0.0f, writeGain - fadeStep);
        }
        else if (writeGain < 1.0f)
            writeGain = std::min (1.0f, writeGain + fadeStep);

        const float g = writeGain * writeGain * (3.0f - 2.0f * writeGain);
        l *= g;
        r *= g;
        const size_t i = (size_t) (writePos & mask);
        data[0][0][i] = l;
        data[0][1][i] = r;
        for (int lev = 1; lev < numLevels; ++lev)
        {
            float a = l, b = r;
            for (int s = 0; s < 4; ++s)
            {
                a = lp[lev][0][s].process (a);
                b = lp[lev][1][s].process (b);
            }
            data[lev][0][i] = a;
            data[lev][1][i] = b;
        }
        ++writePos;
    }

    /// Pick the copy to read for a given (absolute) playback ratio.
    int levelForRatio (float ratio) const noexcept
    {
        int l = 0;
        float lim = baseRatio;
        while (ratio > lim && l < numLevels - 1) { ++l; lim *= 2.0f; }
        return l;
    }

    const float* channel (int level, int ch) const noexcept { return data[level][ch].data(); }
    int64_t head() const noexcept { return writePos; }  // absolute index of the next write
    int getSize() const noexcept { return size; }
    int getMask() const noexcept { return mask; }
    int getNumLevels() const noexcept { return numLevels; }
    float seconds() const noexcept { return (float) size / sr; }

private:
    std::vector<float> data[kMaxLevels][2];
    Biquad lp[kMaxLevels][2][4];
    int size = 0, mask = 0, numLevels = 1;
    int64_t writePos = 0;
    float sr = 48000.0f, baseRatio = 1.25f;
    float writeGain = 1.0f, fadeStep = 0.01f;
    bool frozen = false;
};

} // namespace qs
