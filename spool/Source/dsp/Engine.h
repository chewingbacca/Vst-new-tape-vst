// Spool engine: MIDI -> 16 tape-loop voices -> splice lane -> echo -> reverb -> pulse -> output.
#pragma once
#include "SpParams.h"
#include "Tape.h"
#include "../../../amalgam/Source/dsp/Glitch.h"
#include "dsp/FxDynamics.h"
#include "dsp/FxResonator.h"
#include "dsp/FxSpace.h"
#include <atomic>
#include <vector>

namespace sp
{
/// Audio -> UI, lock-free.
struct SpViz
{
    struct VoiceViz
    {
        std::atomic<int> note { -1 }, passes { 0 }, heads { 1 };
        std::atomic<float> level { 0 }, loopPhase { 0 }, split { 0 }, speed { 0 };
        std::atomic<bool> printing { false };
    };
    VoiceViz voice[kMaxVoices];
    std::atomic<float> tiltX { 0 }, tiltY { 0 }, pulseGain { 1 }, beatPhase { 0 }, bpm { 120 };
    std::atomic<float> outLevelL { 0 }, outLevelR { 0 }, limiterGR { 1 }, lfo { 0 }, wow { 0 };
    std::atomic<int> spliceStep { -1 }, spliceType { 0 }, activeVoices { 0 };
};

/// Test hook: every note the engine starts (legato = retuned without a new print).
struct NoteLogEvent { int64_t sample; int note; float velocity; bool legato; };

class Engine
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset();
    void process (float* outL, float* outR, int n, const MidiEvent* midi, int numMidi,
                  const TransportInfo& transport, const SpParams& params) noexcept;

    void enableNoteLog (size_t capacity) { noteLog.clear(); noteLog.reserve (capacity); logEnabled = true; }
    const std::vector<NoteLogEvent>& getNoteLog() const noexcept { return noteLog; }
    int activeVoices() const noexcept;

    SpViz viz;

private:
    void controlTick (const SpParams& p) noexcept;
    void handleMidi (const MidiEvent& e, const SpParams& p) noexcept;
    void startNote (int note, float vel, bool legato, const SpParams& p) noexcept;
    void releaseNote (int note, const SpParams& p) noexcept;
    void allNotesOff (bool hard) noexcept;

    double sr = 48000.0;
    float srf = 48000.0f;
    int64_t now = 0;
    int tickPhase = 0, chunkStart = 0;
    bool firstBlock = true;

    Clock clock;
    Voice voices[kMaxVoices];
    VoiceContext ctx;
    uint64_t ageCounter = 0;
    Rng rng, noiseRng;

    bool keyDown[128] {};
    float keyVel[128] {};
    bool sustain = false;
    int monoStack[16] {};
    int monoCount = 0;
    float bendNorm = 0.0f;
    Smooth bendS;

    float lfoPhase = 0.0f, lfoHold = 0.0f, wowPh = 0.0f, fluPh = 0.0f;
    Tilt tilt;
    Smooth tiltXs, tiltYs;

    float busL[kControlInterval] {}, busR[kControlInterval] {};
    float dcL = 0.0f, dcR = 0.0f, dcXl = 0.0f, dcXr = 0.0f, dcR1 = 0.999f;
    am::Glitch splice;
    am::AmParams spliceParams;
    PingPongDelay echo;
    Reverb reverb;
    Pulse pulse;
    TiltEQ tiltEq;
    Limiter limiter;
    float echoWet = 0, revWet = 0, pulseDepth = 0, eqTilt = 0, widthS = 1.0f;
    Smooth outGainS;
    float pulseGainNow = 1.0f, outPeakL = 0, outPeakR = 0;

    std::vector<NoteLogEvent> noteLog;
    bool logEnabled = false;
};

} // namespace sp
