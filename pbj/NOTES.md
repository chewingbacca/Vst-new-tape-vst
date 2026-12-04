# PB&J — notes

## How it is built

- `Source/dsp/Engine.*`: the whole sound engine, plain C++ with no framework.
  It reuses the clock, echo, reverb, chorus, tilt EQ and limiter from the
  repository's shared `Source/dsp`.
- `Source/dsp/PbParams.def`: one table of every parameter; the engine's
  parameter block, the host parameters and the reader are all generated from it.
- `Source/ui/PbjEditor.cpp`: the editor, drawn in code (no image files).
- `Source/FactoryPresets.cpp`: the bank; jam lanes are written as strings such
  as `"x..x..x.x..x..x."`.

Signal path: pad voices → carve high-pass → squish and chop gains → chorus;
bass and crumbs join; pad, crumbs and the chosen share of the bass go through
echo and room; then toast, DC blocker, crust, output gain, limiter.

Real-time: no allocation, locks or file access on the audio thread. Jam steps
and MIDI are handled on their exact sample. Zero latency.

## Results (Linux, this build)

| Check | Result |
|---|---|
| Unit tests | 70 / 70 |
| `tools/qa.py` | 18 / 18 |
| pluginval, strictness 10 | SUCCESS |
| CPU, 8 pad voices + bass + busy jam + all effects, 48 kHz | about 2.4 % of one core |
| Presets | 40, all within 1 dB of the same loudness on a held chord |
| Controls | all 111 parameters reachable from the editor |

Measured, not just assumed: jam triggers land within one sample of the host
grid at 90 / 120 / 127 / 174 BPM with and without swing; the same audio comes
out at any block size; bass pitch is right at 44.1 / 48 / 96 kHz; chord-root
detection for triads, inversions and sevenths; squish, carve, stick and chop
each change the audio the way their name says.

## Not verified

- **By ear.** Nothing here was listened to. Levels are balanced by meter and the
  interactions are measured, but whether a preset is *good* needs ears.
- **In a DAW.** pluginval passes; no real host was run. The Windows and macOS
  builds are compiled and packaged by CI but were not opened.
- **AU validation** (`auval`) is not run.

## What I would tune next, with ears

1. The crumbs: three simple synthesized hits. Their tone ranges and level
   against the pad are the most likely thing to want changing.
2. Squish release time (fixed at about 130 ms): it sets the pump feel and
   probably wants to follow the tempo.
3. Chord Root on unusual chords (sus, clusters, slash chords) falls back to
   the lowest note when in doubt; it may want a "hold last root" option.
4. Bass octave folding: the bass stays inside one octave, so a line that walks
   from B to C drops instead of rising.
