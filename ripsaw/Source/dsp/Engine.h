// RIPSAW engine: a synth and a drum machine built for fast, violent, broken music.
//   Blade   8 voices of detuned saws / squares / hard-sync "scream", sub, noise; low-pass, band-pass or vowel filter
//   Gore    one distortion and cabinet for the whole synth, so chords intermodulate like an overdriven amp
//   Break   synthesized kick, snare and hats on a host-locked grid, with a chop lane (rolls, buzzes, drops) and chaos
//   Glitch  beat-locked repeats / reverses / drops on the full mix; then echo, hall, bit and rate crush, clip, limiter
#pragma once
#include "RsParams.h"
#include "dsp/FxDynamics.h"
#include "dsp/FxSpace.h"
#include "../../../amalgam/Source/dsp/Glitch.h"
#include <atomic>
#include <vector>

namespace rs
{
inline constexpr int kScope = 512;

struct Viz
{
    std::atomic<int> step { -1 }, voices { 0 }, glitchType { 0 };
    std::atomic<float> kick { 0 }, outL { 0 }, outR { 0 }, limiterGR { 1 }, bpm { 120 };
    std::atomic<float> scope[kScope];
    std::atomic<int> scopePos { 0 };
    std::atomic<uint32_t> hits[3] { { 0 }, { 0 }, { 0 } };
    Viz() { for (auto& s : scope) s.store (0.0f); }
};

/// Test hook. kind 0 = drum hit (value 1 kick, 2 snare, 3 hat), kind 2 = synth note on.
struct LogEvent { int64_t sample; int kind; int value; };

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

/// Sample-and-hold rate reduction plus bit reduction.
struct Crusher
{
    float hl = 0, hr = 0, ctr = 0;
    void reset() noexcept { hl = hr = ctr = 0; }
    void process (float* l, float* r, int n, float rateAmt, float bitsAmt, float sr) noexcept
    {
        if (rateAmt <= 0.001f && bitsAmt <= 0.001f) { ctr = 0; if (n > 0) { hl = l[n - 1]; hr = r[n - 1]; } return; }
        const float period = 1.0f + 40.0f * rateAmt * rateAmt * sr / 48000.0f;
        const float levels = std::exp2 (15.0f - 12.5f * bitsAmt), inv = 1.0f / levels;
        for (int i = 0; i < n; ++i)
        {
            ctr += 1.0f;
            if (ctr >= period) { ctr -= period; hl = l[i]; hr = r[i]; }
            l[i] = bitsAmt > 0.001f ? std::round (hl * levels) * inv : hl;
            r[i] = bitsAmt > 0.001f ? std::round (hr * levels) * inv : hr;
        }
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
    Viz viz;

private:
    struct Voice
    {
        int note = -1, pending = -1;
        float vel = 1, pendingVel = 1, cur = 60, target = 60, fenv = 0, penv = 0;
        uint64_t age = 0;
        bool held = false;
        Adsr env;
        float ph[3] {}, slave[3] {}, phSub = 0;
        Svf f[2][2];
        Rng rng;
    };
    struct Drum { float env = 0, target = 0, dec = 0, env2 = 0, dec2 = 0, penv = 0, pm = 1, amp = 0, ph[6] {}; int kind = 0; Svf f; Rng rng; };
    struct Roll { int left = 0, interval = 0, ctr = 0, k = 0, s = 0, h = 0; float pm = 1, pmMul = 1, vel = 1, velMul = 1; int64_t step = 0; };

    void controlTick (const Params& p) noexcept;
    void handleMidi (const MidiEvent& e, const Params& p, int pos) noexcept;
    void handleStep (int64_t step, const Params& p) noexcept;
    void hit (int k, int s, int h, float pm, float vel, int64_t step, const Params& p) noexcept;
    void render (int from, int to, const Params& p) noexcept;
    void noteOn (int note, float vel, const Params& p) noexcept;
    void noteOff (int note, const Params& p) noexcept;
    void startVoice (Voice& v, int note, float vel, bool legato) noexcept;
    void allOff (bool hard) noexcept;
    bool breakRunning (const Params& p) const noexcept { return p.brk_run == 0 ? heldCount > 0 : (p.brk_run == 1 && hostPlaying); }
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

    bool keyDown[128] {}, keySus[128] {};
    float keyVel[128] {};
    int heldCount = 0, monoStack[16] {}, monoCount = 0;
    bool sustain = false;
    float bend = 0;
    Smooth bendS;

    Voice voice[kVoices];
    uint64_t ageCounter = 0;
    Drum kick, snare, hat;
    Roll roll;
    float kickFollow = 0, followA = 0, followR = 0;

    // per tick
    float tuneMul = 1, octMul = 1, det = 0, wub = 0, fltK = 1, glideCoef = 1, penvCoef = 0, fenvCoef = 0;
    float goreGain = 1, goreNorm = 1, toneA = 1, brkGain = 1, brkNorm = 1, loudGain = 1;
    float toneL[2] {}, toneR[2] {}, cabHpL = 0, cabHpR = 0;
    Svf cabPkL, cabPkR, cabLpL, cabLpR;
    Smooth synthLvl, brkLvl, pumpS, cabS, outGainS;
    Smooth goreS, loudS;
    int goreNow = 0, gorePrev = 0;
    float goreFade = 1.0f, goreFadeStep = 0.001f;
    float echoWet = 0, revWet = 0, crushRate = 0, crushBits = 0, brkCrush = 0;
    Crusher brkCrusher, masterCrusher;

    float synL[kControlInterval] {}, synR[kControlInterval] {}, drm[kControlInterval] {}, drmR[kControlInterval] {};
    float dcL = 0, dcR = 0, dcXl = 0, dcXr = 0, dcCoef = 0.999f;
    am::Glitch glitch;
    am::AmParams glitchParams;
    PingPongDelay echo;
    Reverb reverb;
    Limiter limiter;
    float peakL = 0, peakR = 0;
    int scopeDecim = 0;

    std::vector<LogEvent> log;
    bool logOn = false;
};

} // namespace rs
