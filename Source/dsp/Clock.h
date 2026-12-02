// Musical clock: follows the host while it plays, free-runs otherwise.
#pragma once
#include "Util.h"

namespace qs
{
struct TransportInfo
{
    bool playing = false;   // host transport is rolling
    bool hasPpq = false;    // ppq below is valid
    double ppq = 0.0;       // quarter-note position of the first sample of the block
    double bpm = 120.0;
};

/// Note divisions, as lengths in quarter notes.
struct DivisionDef { const char* name; double beats; };
inline constexpr DivisionDef kDivisions[] = {
    { "1/1", 4.0 },        { "1/2", 2.0 },       { "1/2T", 4.0 / 3.0 },
    { "1/4.", 1.5 },       { "1/4", 1.0 },       { "1/4T", 2.0 / 3.0 },
    { "1/8.", 0.75 },      { "1/8", 0.5 },       { "1/8T", 1.0 / 3.0 },
    { "1/16.", 0.375 },    { "1/16", 0.25 },     { "1/16T", 1.0 / 6.0 },
    { "1/32", 0.125 },     { "1/32T", 1.0 / 12.0 }, { "1/64", 0.0625 },
};
inline constexpr int kNumDivisions = (int) (sizeof (kDivisions) / sizeof (kDivisions[0]));
inline double divisionBeats (int idx) noexcept { return kDivisions[clampv (idx, 0, kNumDivisions - 1)].beats; }

/// Periods for slow cyclic behaviours (split/merge), in quarter notes.
struct PeriodDef { const char* name; double beats; };
inline constexpr PeriodDef kPeriods[] = {
    { "1/2 beat", 0.5 }, { "1 beat", 1.0 }, { "2 beats", 2.0 }, { "1 bar", 4.0 },
    { "2 bars", 8.0 },   { "4 bars", 16.0 }, { "8 bars", 32.0 },
};
inline constexpr int kNumPeriods = (int) (sizeof (kPeriods) / sizeof (kPeriods[0]));
inline double periodBeats (int idx) noexcept { return kPeriods[clampv (idx, 0, kNumPeriods - 1)].beats; }

class Clock
{
public:
    void prepare (double sampleRate) noexcept
    {
        sr = sampleRate;
        ppq = 0.0;
        bpm = 120.0;
        ppqPerSample = bpm / (60.0 * sr);
        jumpCounter = 0;
        wasPlaying = false;
    }

    /// Call at the start of each host block.
    void beginBlock (const TransportInfo& t) noexcept
    {
        if (t.bpm > 1.0 && t.bpm < 2000.0) bpm = t.bpm;
        ppqPerSample = bpm / (60.0 * sr);
        if (t.playing && t.hasPpq)
        {
            if (! wasPlaying || std::abs (t.ppq - ppq) > 0.03)
                ++jumpCounter;
            ppq = t.ppq;
        }
        wasPlaying = t.playing && t.hasPpq;
    }

    void advance (int numSamples) noexcept { ppq += ppqPerSample * (double) numSamples; }

    double ppq = 0.0;            // position of the next sample to be processed
    double ppqPerSample = 0.0;
    double bpm = 120.0;
    uint32_t jumpCounter = 0;    // increments on every discontinuity
    double sr = 48000.0;

private:
    bool wasPlaying = false;
};

/// Walks the steps of a (swung) grid inside successive time windows.
struct GridStepper
{
    int64_t nextStep = 0;
    double div = 1.0;
    double swing = 0.0;
    uint32_t seenJump = 0xFFFFFFFFu;
    bool valid = false;

    static double stepTime (int64_t n, double D, double sw) noexcept
    {
        return ((double) n + ((n & 1) ? sw * 0.5 : 0.0)) * D;
    }

    /// Point at the first step at or after `ppq`.
    void resync (double ppq) noexcept
    {
        int64_t n = (int64_t) std::floor (ppq / div) - 1;
        while (stepTime (n, div, swing) < ppq - 1.0e-9) ++n;
        nextStep = n;
        valid = true;
    }

    /// Prepare for a window starting at ppq0 (re-syncs on jumps or grid changes).
    void begin (double ppq0, double newDiv, double newSwing, uint32_t jumpCounter) noexcept
    {
        if (! valid || jumpCounter != seenJump || newDiv != div)
        {
            div = newDiv;
            swing = newSwing;
            seenJump = jumpCounter;
            resync (ppq0);
        }
        swing = newSwing; // swing may move freely; step indices stay monotonic
    }

    /// Pops the next step if its sample offset inside the window [ppq0, ppq0 + n * ppqPerSample)
    /// is below n. The offset is the first sample at or after the step time; a step that
    /// lands exactly on the window's end belongs to the next window (never one sample early).
    bool pop (double ppq0, double ppqPerSample, int n, int& offset, int64_t& step) noexcept
    {
        const double t = stepTime (nextStep, div, swing);
        const double x = std::ceil ((t - ppq0) / ppqPerSample - 1.0e-4);
        if (x >= (double) n) return false;
        offset = x <= 0.0 ? 0 : (int) x;
        step = nextStep++;
        return true;
    }
};

} // namespace qs
