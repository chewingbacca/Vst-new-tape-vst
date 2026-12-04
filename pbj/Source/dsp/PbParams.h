// Plain parameter block handed to the engine every block.
#pragma once
#include "dsp/Clock.h"
#include "dsp/Util.h"

namespace pbj
{
using namespace qs;

inline constexpr int kSteps = 16;
inline constexpr int kPadVoices = 8;
enum Lane { LanePB = 0, LaneJelly = 1, LaneCrumbs = 2, kNumLanes = 3 };
// Peanut butter lane: rest, note, accent, octave up, tie (hold the last note).
enum { PbRest = 0, PbNote, PbAccent, PbOctave, PbTie, kPbValues };
// Jelly lane: closed, open, open with a filter bump.
enum { JRest = 0, JOpen, JAccent, kJValues };
// Crumbs lane: nothing, seed (tick), crunch (noise burst), thump (low drum tuned to the bass).
enum { CNone = 0, CSeed, CCrunch, CThump, kCValues };
inline constexpr int kLaneValues[kNumLanes] = { kPbValues, kJValues, kCValues };

struct Params
{
#define PBJ_F(id, name, mn, mx, def, unit, mid, group) float id = def;
#define PBJ_C(id, name, choices, def, group) int id = def;
#define PBJ_B(id, name, def, group) bool id = def;
#define PBJ_I(id, name, mn, mx, def, unit, group) int id = def;
#include "PbParams.def"
#undef PBJ_F
#undef PBJ_C
#undef PBJ_B
#undef PBJ_I
    int lane[kNumLanes][kSteps] = {
        { 1, 0, 0, 1, 0, 0, 1, 0, 1, 0, 0, 1, 0, 0, 1, 0 },
        { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 },
        { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } };
};

struct MidiEvent { int offset; uint8_t status, d1, d2; };

} // namespace pbj
