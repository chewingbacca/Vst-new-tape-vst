// PB&J engine. Three layers and the bread that holds them:
//   Peanut butter  one bass voice that takes its note from the chord you hold
//   Jelly          an eight-voice pad
//   Jams           a host-locked 16-step groove: a bass lane, a pad-chop lane, a crumbs (percussion) lane
//   Bread          the bass ducks and carves the pad, opens its filter; the pad's body opens the bass
#pragma once
#include "PbParams.h"
#include "dsp/FxDynamics.h"
#include "dsp/FxSpace.h"
#include <atomic>
#include <vector>

namespace pbj
{
/// Audio -> UI, lock-free.
struct Viz
{
    std::atomic<int> step { -1 }, bassNote { -1 }, padVoices { 0 };
    std::atomic<float> bassEnv { 0 }, padLevel { 0 }, duck { 1 }, chop { 1 }, wobble { 0 };
    std::atomic<float> outL { 0 }, outR { 0 }, limiterGR { 1 }, bpm { 120 };
    std::atomic<uint32_t> crumbHits[3] { { 0 }, { 0 }, { 0 } }, bassHits { 0 };
};

/// Test hook: everything the engine triggered.
struct LogEvent { int64_t sample; int kind; int value; };   // kind 0 bass trigger (value = note), 1 crumb (value = type), 2 pad note, 3 bass retarget

/// Trapezoidal state-variable filter.
struct Svf
{
    float ic1 = 0, ic2 = 0, a1 = 1, a2 = 0, a3 = 0, k = 1;
    void reset() noexcept { ic1 = ic2 = 0; }
    void set (float hz, float kDamp, float sr) noexcept
    {
        const float g = std::tan (kPi * clampv (hz, 10.0f, sr * 0.45f) / sr);
        k = kDamp; a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    struct Out { float lp, bp, hp; };
    Out tick (float x) noexcept
    {
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        return { v2, v1, x - k * v1 - v2 };
    }
};

/// Attack / decay / sustain / release with a short re-attack from wherever it is.
struct Adsr
{
    enum Stage { Idle, Attack, Decay, Release };
    Stage stage = Idle;
    float y = 0, aInc = 1, dCoef = 0, rCoef = 0, sus = 1;
    void set (float a, float d, float s, float r, float sr) noexcept
    {
        aInc = 1.0f / std::max (1.0f, a * sr);
        dCoef = 1.0f - std::exp (-4.6f / std::max (1.0f, d * sr));
        rCoef = 1.0f - std::exp (-4.6f / std::max (1.0f, r * sr));
        sus = s;
    }
    void on() noexcept { stage = Attack; }
    void off() noexcept { if (stage != Idle) stage = Release; }
    void kill() noexcept { stage = Idle; y = 0; }
    bool active() const noexcept { return stage != Idle; }
    float tick() noexcept
    {
        switch (stage)
        {
            case Attack:  y += aInc; if (y >= 1.0f) { y = 1.0f; stage = Decay; } break;
            case Decay:   y += dCoef * (sus - y); break;
            case Release: y -= rCoef * y; if (y < 1.0e-4f) { y = 0; stage = Idle; } break;
            case Idle:    break;
        }
        return y;
    }
};

class Engine
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    void process (float* outL, float* outR, int n, const MidiEvent* midi, int numMidi,
                  const TransportInfo& transport, const Params& params) noexcept;

    void enableLog (size_t capacity) { log.clear(); log.reserve (capacity); logOn = true; }
    const std::vector<LogEvent>& getLog() const noexcept { return log; }

    /// Which pitch class a set of held notes is "about" (used for Chord Root).
    static int chordRoot (const bool* held) noexcept;

    Viz viz;

private:
    struct PadVoice
    {
        int note = -1, pending = -1;
        float vel = 1, pendingVel = 1;
        uint64_t age = 0;
        bool held = false;
        Adsr env;
        float ph[3] {}, phSweet = 0;
        Svf fl, fr;
    };
    struct Bass
    {
        float note = 36, target = 36, vel = 1, accent = 0, octave = 0;
        bool gate = false;
        Adsr env;
        float fenv = 0, burst = 0, ph = 0, phSub = 0, cutSm = 500;
        int64_t trigSample = -1000000;
        Rng rng;
        Svf f1, f2;
    };
    struct Crumb { float env = 0, target = 0, dec = 0, penv = 0, ph = 0, pan = 0, gain = 0; Svf f; Rng rng; };

    void controlTick (const Params& p) noexcept;
    void handleMidi (const MidiEvent& e, const Params& p, int pos) noexcept;
    void handleStep (int64_t step, const Params& p) noexcept;
    void render (int from, int to, const Params& p) noexcept;
    void padNoteOn (int note, float vel, const Params& p) noexcept;
    void padNoteOff (int note) noexcept;
    void updateBassNote (const Params& p, bool noteOn) noexcept;
    void triggerBass (bool accent, bool octave) noexcept;
    void triggerCrumb (int type, float vel, int64_t step, const Params& p) noexcept;
    void allOff (bool hard) noexcept;
    bool anyHeld() const noexcept { return heldCount > 0; }
    void logEvent (int kind, int value) noexcept { if (logOn && log.size() < log.capacity()) log.push_back ({ now + curPos, kind, value }); }

    double sr = 48000.0;
    float srf = 48000.0f;
    int64_t now = 0;
    int tickPhase = 0, curPos = 0;
    bool firstBlock = true, hostPlaying = false;

    Clock clock;
    GridStepper stepper;
    bool havePending = false;
    int pendOff = 0;
    int64_t pendStep = 0;

    // keys
    bool keyDown[128] {}, keySus[128] {}, sounding[128] {};
    uint64_t keyStamp[128] {};
    float keyVel[128] {};
    uint64_t stamp = 0;
    int heldCount = 0;
    bool sustain = false;
    float bend = 0;
    Smooth bendS;

    PadVoice pad[kPadVoices];
    uint64_t ageCounter = 0;
    Bass bass;
    Crumb crumb[3];
    Rng rng;

    // per-tick values
    float padCut = 2000, padCutSm = 2000, padK = 1, padDet = 0, padOctMul = 1, tuneMul = 1;
    float wobPh = 0, wobNow = 0, padAccent = 0;
    float bassCutTarget = 500, bassK = 1;
    float carveHz = 20, carveSm = 20;
    Svf carveL, carveR;
    float follow = 0, followA = 0, followR = 0, padBody = 0;
    float chopTarget = 1, chopSm = 1, chopUp = 1, chopDn = 1;
    int chopClose = -1;
    Smooth mixPb, mixJelly, mixJam, toastS, outGainS, squishS, chopDepthS, widthS, spaceS;
    float echoWet = 0, revWet = 0, crustDb = 0, chorusWet = 0;

    float padL[kControlInterval] {}, padR[kControlInterval] {}, bassB[kControlInterval] {};
    float crL[kControlInterval] {}, crR[kControlInterval] {};
    float dcL = 0, dcR = 0, dcXl = 0, dcXr = 0, dcCoef = 0.999f;
    Chorus chorus;
    PingPongDelay echo;
    Reverb reverb;
    TiltEQ tilt;
    Limiter limiter;
    float peakL = 0, peakR = 0;

    std::vector<LogEvent> log;
    bool logOn = false;
};

} // namespace pbj
