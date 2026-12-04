// Plain parameter block handed to the engine every block.
#pragma once
#include "dsp/Clock.h"
#include "dsp/Util.h"

namespace rs
{
using namespace qs;

inline constexpr int kSteps = 16;
inline constexpr int kVoices = 8;
enum Lane { LaneKick = 0, LaneSnare, LaneHat, LaneChop, LaneGlitch, kNumLanes };
enum { KNone = 0, KKick, KHard, kKValues };                       // kick lane
enum { SNone = 0, SSnare, SGhost, SRim, kSValues };               // snare lane
enum { HNone = 0, HClosed, HOpen, HRide, kHValues };              // hat lane
enum { XNone = 0, XRoll2, XRoll3, XRoll4, XBuzz, XDrop, kXValues }; // chop lane: what happens to the hits on that step
inline constexpr int kGValues = 7;                                // glitch lane: off, repeat 1/8, 1/16, 1/32, reverse, tape drop, gate
inline constexpr int kLaneValues[kNumLanes] = { kKValues, kSValues, kHValues, kXValues, kGValues };

struct Params
{
#define RS_F(id, name, mn, mx, def, unit, mid, group) float id = def;
#define RS_C(id, name, choices, def, group) int id = def;
#define RS_B(id, name, def, group) bool id = def;
#define RS_I(id, name, mn, mx, def, unit, group) int id = def;
#include "RsParams.def"
#undef RS_F
#undef RS_C
#undef RS_B
#undef RS_I
    int lane[kNumLanes][kSteps] = {
        { 1, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0 },
        { 0, 0, 0, 0, 1, 0, 0, 2, 0, 2, 0, 0, 1, 0, 0, 2 },
        { 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0 },
        { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
        { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } };
};

struct MidiEvent { int offset; uint8_t status, d1, d2; };

} // namespace rs
