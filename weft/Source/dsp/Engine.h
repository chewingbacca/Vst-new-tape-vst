// WEFT engine: up to nine grain streams reading different places in one sample, moving, and reacting to each other.
//   Streams   each stream has a home in the sample (Position, Spread) and scatters grains around wherever it is now
//   Motion    Wave (streams cross over each other), Swell (they fan out and return), Free (each wanders); Rate, Amount, Drift
//   Coupling  Follow: each stream is pulled towards the one before it, late, so they braid. React: a stream ducks under its neighbour
//   Burst     grains only fire in bursts, tempo-locked or free, the streams taking turns
//   Space     per-stream pan and tone, then reverb and a limiter
#pragma once
#include "WfParams.h"
#include "dsp/FxDynamics.h"
#include "dsp/FxSpace.h"
#include <atomic>
#include <vector>

namespace wf
{
struct Viz
{
    std::atomic<float> pos[kMaxStreams], env[kMaxStreams];
    std::atomic<int> open[kMaxStreams];
    std::atomic<int> streams { 0 }, grains { 0 };
    std::atomic<float> gate { 0 }, outL { 0 }, outR { 0 }, limiterGR { 1 }, bpm { 120 };
    Viz() { for (auto& p : pos) p.store (0.0f); for (auto& e : env) e.store (0.0f); for (auto& o : open) o.store (0); }
};

/// Test hook. kind 3 = a grain started; value = stream, pos = where in the source (0..1), ratio = playback speed.
struct LogEvent { int64_t sample; int kind; int value; float pos; float ratio; };

class Engine
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    /// Audio thread only. The memory must stay valid until the next setSource. Stops all grains.
    void setSource (const float* left, const float* right, int length, double sourceRate) noexcept;
    void process (float* outL, float* outR, int n, const MidiEvent* midi, int numMidi,
                  const TransportInfo& transport, const Params& params) noexcept;
    void enableLog (size_t capacity) { log.clear(); log.reserve (capacity); logOn = true; }
    const std::vector<LogEvent>& getLog() const noexcept { return log; }
    Viz viz;

private:
    struct Grain { bool on = false; int stream = 0, delay = 0; double pos = 0, inc = 1; float ph = 0, phInc = 0, gl = 0, gr = 0; };

    void controlTick (const Params& p) noexcept;
    void handleMidi (const MidiEvent& e) noexcept;
    void render (int from, int to) noexcept;
    void spawn (int stream, int at) noexcept;

    double sr = 48000.0;
    float srf = 48000.0f;
    int64_t now = 0;
    int tickPhase = 0;
    bool firstBlock = true;

    Clock clock;
    const float* srcL = nullptr;
    const float* srcR = nullptr;
    int srcLen = 0;
    double srcRate = 48000.0;

    bool keyDown[128] {}, keySus[128] {};
    int held[16] {}, heldCount = 0, keyTurn = 0;
    bool sustain = false;

    Params g;                                  // the parameters as the engine hears them: glided
    static constexpr int kNumGlide = 23;
    float glideState[kNumGlide] {};
    int numStreams = 0;

    Grain grain[kMaxGrains];
    int activeGrains = 0;
    Rng rng[kMaxStreams];
    float wait[kMaxStreams] {}, interval[kMaxStreams] {};
    bool open[kMaxStreams] {};
    float posRaw[kMaxStreams] {}, streamPos[kMaxStreams] {}, lane[kMaxStreams] {};
    float env[kMaxStreams] {}, reactGain[kMaxStreams] {}, reactTarget[kMaxStreams] {};
    float lpA[kMaxStreams] {}, hpA[kMaxStreams] {}, lpS[kMaxStreams][2] {}, hpS[kMaxStreams][2] {};
    float busL[kMaxStreams][kControlInterval] {}, busR[kMaxStreams][kControlInterval] {};
    float mixL[kControlInterval] {}, mixR[kControlInterval] {};

    float freePhase = 0, burstPhase = 0, driftTravel = 0, ampG = 0.3f, edge = 0.3f;
    float gateEnv = 0, gateTarget = 0, atkCoef = 0, relCoef = 0, envA = 0, envR = 0;
    float revWet = 0;
    Smooth outGainS;
    float dcL = 0, dcR = 0, dcXl = 0, dcXr = 0, dcCoef = 0.999f;
    Reverb reverb;
    Limiter limiter;
    float peakL = 0, peakR = 0;

    std::vector<LogEvent> log;
    bool logOn = false;
};

} // namespace wf
