// Plain parameter block handed to the engine every block.
#pragma once
#include "dsp/Clock.h"
#include "dsp/Util.h"

namespace wf
{
using namespace qs;

inline constexpr int kMaxStreams = 9;
inline constexpr int kMaxGrains = 160;
inline constexpr float kMotionBars[11] = { 0.0625f, 0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f, 32.0f, 64.0f };

struct Params
{
#define WF_F(id, name, mn, mx, def, unit, mid, group) float id = def;
#define WF_C(id, name, choices, def, group) int id = def;
#define WF_B(id, name, def, group) bool id = def;
#define WF_I(id, name, mn, mx, def, unit, group) int id = def;
#include "WfParams.def"
#undef WF_F
#undef WF_C
#undef WF_B
#undef WF_I
};

struct MidiEvent { int offset; uint8_t status, d1, d2; };

} // namespace wf
