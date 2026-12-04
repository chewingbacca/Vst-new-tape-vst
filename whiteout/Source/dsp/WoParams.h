// Plain parameter block handed to the engine every block.
#pragma once
#include "dsp/Clock.h"
#include "dsp/Util.h"

namespace wo
{
using namespace qs;

inline constexpr int kSteps = 16;
inline constexpr int kVoices = 8;
enum Lane { LaneArp = 0, LaneGate, kNumLanes };
enum { ARest = 0, ANote, AUp, ADown, ARatchet, kAValues };   // arp lane: rest, note, octave up, octave down, two hits
enum { GShut = 0, GOpen, GHalf, kGValues };                  // gate lane: shut, open, open for the first half
inline constexpr int kLaneValues[kNumLanes] = { kAValues, kGValues };

struct Params
{
#define WO_F(id, name, mn, mx, def, unit, mid, group) float id = def;
#define WO_C(id, name, choices, def, group) int id = def;
#define WO_B(id, name, def, group) bool id = def;
#define WO_I(id, name, mn, mx, def, unit, group) int id = def;
#include "WoParams.def"
#undef WO_F
#undef WO_C
#undef WO_B
#undef WO_I
    int lane[kNumLanes][kSteps] = {
        { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 },
        { 1, 0, 1, 1, 1, 0, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1 } };
};

struct MidiEvent { int offset; uint8_t status, d1, d2; };

} // namespace wo
