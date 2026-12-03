// Plain struct of effective values handed to the Amalgam engine once per block.
#pragma once
#include "dsp/Util.h"

namespace am
{
inline constexpr int kMaxVoices = 16;
inline constexpr int kMaxDroplets = 6;
inline constexpr int kSteps = 16;
inline constexpr int kModSlots = 8;

enum class StepType { rest = 0, note, accent, tie, count };
enum class GlitchType { off = 0, repeat8, repeat16, repeat32, reverse, drop, gate, count };
enum class PatMode { off = 0, up, down, upDown, random, chord, sequence, count };
enum class VoiceMode { poly = 0, mono, legato, count };
enum class LfoShape { sine = 0, triangle, saw, square, sampleHold, count };
enum class ModSrc { off = 0, env2, env3, lfo1, lfo2, velocity, keyTrack, modWheel, aftertouch, tiltX, tiltY, wobble, random, pulse, count };
enum class ModDst { off = 0, pitch, shapeA, shapeB, metal, sheen, cutoff, reso, morph, level, pan, split, pitchB, noise, count };

struct EnvParams { float a = 0.005f, d = 0.3f, s = 0.7f, r = 0.3f; };
struct LfoParams { float rate = 2.0f; bool sync = false; int division = 4; int shape = 0; };
struct ModSlot { int src = 0, dst = 0; float amount = 0.0f; };

struct AmParams
{
    // --- voice
    float shapeA = 2.0f, shapeB = 0.0f;      // 0 sine, 1 triangle, 2 saw, 3 square, 4 narrow pulse
    int octaveA = 0;
    float semiB = 0.0f, fineB = 0.0f;        // semitones, cents
    float levelA = 1.0f, levelB = 0.0f, levelSub = 0.0f, levelNoise = 0.0f;
    int subOctave = 1;                        // 1 or 2 octaves down
    float metal = 0.0f, sheen = 0.0f;
    float cutoff = 2000.0f, reso = 0.2f, morph = 0.0f, envAmount = 0.4f, keyTrack = 0.5f, tube = 0.0f;
    EnvParams env1, env2, env3;
    LfoParams lfo[2];
    ModSlot mod[kModSlots];
    float velSens = 0.6f;
    int voiceMode = 0;
    float bendRange = 2.0f;
    float masterTune = 0.0f;                  // cents

    // --- liquid behaviours
    int droplets = 1;
    float detune = 12.0f;                     // cents, steady unison spread
    float spread = 0.6f;                      // stereo spread of droplets
    float splitAmount = 0.0f;                 // 0..1: how far droplets fan out onto chord tones
    int splitCycle = 0;                       // 0 = at note-on, 1.. = tempo period index + 1
    float splitTime = 0.4f;                   // seconds to merge (note-on mode)
    float glide = 0.0f, glideCurve = 0.5f;    // seconds, -1..1
    bool bounceOn = false;
    int bounceCount = 5, bounceDivision = 4;
    float bounceAccel = 0.6f, bounceDecay = 0.75f;
    float wobPitch = 0.0f, wobFilter = 0.0f, wobAmp = 0.0f, wobRate = 6.0f, wobDamp = 0.35f;
    float tiltX = 0.0f, tiltY = 0.0f, tiltInertia = 0.5f, tiltSlosh = 0.5f, driftRate = 0.2f, driftDepth = 0.0f;
    float tiltToShape = 0.0f, tiltToCutoff = 0.0f, tiltToSheen = 0.0f, tiltToPan = 0.0f;
    int key = 0, scale = 1, chord = 0;

    // --- pattern player
    int patMode = 0, patDivision = 10, patOctaves = 1, patLength = 16;
    float patSwing = 0.0f, patGate = 0.6f, patProb = 1.0f;
    int stepType[kSteps];
    int stepPitch[kSteps];                    // scale degrees, sequence mode

    // --- glitch
    bool glitchOn = false;
    int glitchDivision = 10;
    float glitchProb = 1.0f, glitchMix = 1.0f;
    int glitchType[kSteps];

    // --- effects
    float drive = 0.0f;
    bool choOn = false; float choMix = 0.4f, choRate = 0.4f, choDepth = 0.4f;
    bool dlyOn = false; float dlyMix = 0.25f; int dlyDivision = 6; float dlyFeedback = 0.4f, dlyTone = 0.6f, dlyWidth = 1.0f;
    bool revOn = false; int revMode = 0; float revMix = 0.25f, revDecay = 2.0f, revSize = 0.5f, revBright = 0.7f, revShimmer = 0.0f;
    bool pulseOn = false; float pulseDepth = 0.5f; int pulseDivision = 4; float pulseShape = 0.5f, pulseFilter = 0.0f;
    float eqTilt = 0.0f, width = 1.0f, outGain = 1.0f;
    bool limOn = true;

    AmParams()
    {
        for (int i = 0; i < kSteps; ++i) { stepType[i] = 1; stepPitch[i] = 0; glitchType[i] = 0; }
    }
};

struct MidiEvent
{
    int offset = 0;
    uint8_t status = 0, d1 = 0, d2 = 0;
};

} // namespace am
