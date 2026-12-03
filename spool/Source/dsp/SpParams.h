// Spool — effective engine parameters (after macros), plain values.
#pragma once
#include "dsp/Util.h"
#include <cstdint>

namespace sp
{
using namespace qs;

inline constexpr int kMaxVoices = 16;
inline constexpr int kMaxHeads = 4;
inline constexpr int kSteps = 16;
inline constexpr float kMaxLoopSeconds = 2.0f;

enum class VoiceMode { poly = 0, mono, count };
enum class SpliceType { off = 0, repeat8, repeat16, repeat32, reverse, drop, gate, count };   // matches am::GlitchType
enum class LfoShape { sine = 0, triangle, saw, square, sampleHold, count };

struct SpParams
{
    float outGain = 1.0f;
    int key = 0, scale = 1;
    int voiceMode = 0;
    float bendRange = 2.0f, masterTune = 0.0f, velSens = 0.6f, glide = 0.08f;

    // ---- signal: what gets printed to tape
    float shapeA = 1.0f; int octaveA = 0;
    float shapeB = 0.0f, semiB = 12.0f, fineB = 0.0f, levelB = 0.0f;
    float levelSub = 0.0f, levelNoise = 0.0f, metal = 0.0f;
    float cutoff = 3000.0f, reso = 0.1f, envAmount = 0.3f, keyTrack = 0.5f;
    float printA = 0.005f, printD = 0.4f, printS = 0.6f;       // level over the printed pass
    float fltA = 0.005f, fltD = 0.3f, fltS = 0.2f;

    // ---- tape
    bool loopSync = true; int loopDivision = 4; float loopMs = 500.0f;
    float recLevel = 0.3f;        // saturation at the record head
    float tone = 9000.0f;         // playback head low-pass
    float wear = 0.2f;            // highs lost per pass
    float fade = 0.1f;            // level lost per pass
    float dropouts = 0.0f, hiss = 0.0f;
    float wow = 0.2f, wowRate = 0.7f, flutter = 0.1f, drift = 0.6f;   // drift: how independent each voice's transport is

    // ---- heads
    int heads = 1;
    float headOffset = 0.25f;     // spacing along the loop, as a fraction of it per head
    float headDetune = 4.0f;      // cents
    float splitAmount = 0.0f, splitTime = 1.0f, spread = 0.6f;

    // ---- voice
    float attack = 0.003f, release = 0.4f;

    // ---- liquid
    float wobPitch = 0.0f, wobRate = 6.0f, wobDamp = 0.35f;
    float tiltX = 0.0f, tiltY = 0.0f, tiltInertia = 0.5f, tiltSlosh = 0.5f, driftRate = 0.2f, driftDepth = 0.0f;
    float tiltToPan = 0.3f, tiltToTone = 0.5f, tiltToSpeed = 0.0f;    // speed in semitones at full tilt

    // ---- lfo
    float lfoRate = 0.5f; bool lfoSync = false; int lfoDivision = 4, lfoShape = 0;
    float lfoToCutoff = 0.0f, lfoToSpeed = 0.0f, lfoToLevel = 0.0f;

    // ---- splice lane
    bool spliceOn = false; int spliceDivision = 10; float spliceProb = 0.6f, spliceMix = 1.0f;
    int spliceType[kSteps] {};

    // ---- echo (sound on sound), reverb, pulse, output
    bool echoOn = false; float echoMix = 0.3f; int echoDivision = 4; float echoFeedback = 0.5f, echoTone = 0.5f, echoWidth = 1.0f;
    bool revOn = false; int revMode = 0; float revMix = 0.25f, revDecay = 2.0f, revSize = 0.5f, revBright = 0.7f, revShimmer = 0.0f;
    bool pulseOn = false; float pulseDepth = 0.5f; int pulseDivision = 4; float pulseShape = 0.5f;
    float eqTilt = 0.0f, width = 1.0f;
    bool limOn = true;
};

struct MidiEvent { int offset; uint8_t status, d1, d2; };

} // namespace sp
