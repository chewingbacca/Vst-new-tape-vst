# Spool — working notes

The hand-over document: decisions, what is done, what was measured, what was
cut, what to do next. The design is in DESIGN.md; the sound brief the series
shares is in ../amalgam/RESEARCH.md.

## Environment used
- Ubuntu 24.04, g++ 13.3, CMake 3.28, Ninja. JUCE 9.0.6.
- pluginval 1.0.4 under `xvfb-run`; Python 3 with numpy / scipy / matplotlib.
- Windows and macOS builds come from GitHub Actions only (compiled and
  unit-tested there, never opened in a host).
- Not available here: a DAW, a MIDI keyboard, and ears.

## Decisions
- **A tape-loop synth in the series' theme**: chrome "mercury tape", clean and
  bright by default, tempo-locked. It is not a model of any tape machine.
- One print pass per note, then the tape is the only source. Loop length is
  latched at note-on (tempo changes affect new notes).
- Wear is destructive and in place (the tape really changes); fade is applied
  at the heads so heads at other speeds never cross a level step.
- 6 ms cross-faded splice. Tones that do not fit the loop get a soft dip per
  pass; that is accepted as the instrument's pulse, not hidden.
- Pitch after the print is tape speed everywhere (bend, glide, legato, LFO,
  tilt, wobble, split). Loop period follows pitch. Detuned and split heads
  therefore drift or run polyrhythms against the grid; head 1 stays locked.
- Split amounts pick scale degrees, so partial amounts are still in key.
- Engine works in ≤ 32-sample chunks on an absolute control tick and splits at
  MIDI events: sample-accurate and independent of the host buffer size. Each
  loop has its own noise generator for the same reason.
- No oversampling: band-limited source, one soft non-linearity before the
  tape, Hermite reads. Zero latency.
- Oscillators and the splice lane are Amalgam's code; effects, clock and
  scales are Quicksilver's.

## Status
- [x] Tape voice: print, loop, splice, wear, fade, dropouts, hiss, wow,
      flutter, drift, four heads, split, varispeed
- [x] Engine: 16 voices, poly / mono-legato, pedal, splice lane, echo, reverb,
      pulse, tilt EQ, width, limiter
- [x] 113 parameters, six macros, 39 factory presets, user presets, state
- [x] Offline host `sp_render`, QA suite (62 checks), unit tests, benchmark
- [x] Custom UI (five pages, loop stage, preset browser), snapshot tool
- [x] pluginval strictness 10: SUCCESS
- [x] CI: Windows and macOS installers

## Measured (48 kHz unless noted; `python3 spool/tools/qa.py`, 62 / 62)
- **Timing:** MIDI notes start within 1 sample at 44.1–192 kHz with buffers
  of 32–2048 and random sizes; audio onset within 0.1 ms with wow and flutter
  at maximum.
- **Loop length:** pass-to-pass error ≤ 0.12 ms over five tempo / division /
  sample-rate cases, no drift. The splice moves the peak of an attack at the
  loop start about 3 ms later on passes after the first.
- **Pitch:** worst error 0.03 cents over six octaves at three rates; holds to
  0.00 cents on later passes; tune, bend up (+1200) and bend down during the
  print (−700) within 0.1 cents.
- **Splice:** a tone that fits the loop: 0.06 dB ripple. Worst case (phase
  flips): below −3 dB for 4.3 ms per pass, −85 dB above 6 kHz (no click).
- **Tape:** no wear → identical after 16 passes. Wear 80 %: centroid 2458 →
  739 Hz over 15 passes. Fade 70 %: −3.02 dB every pass. Wow at full: ±22
  cents at 1.05 Hz; flutter ±6.7 cents at 10.8 Hz. Drift 0: two unison loops
  ripple 0.2 dB; drift 1: 30 dB (they beat). Record level: third harmonic −56
  dB → −10 dB. Hiss −41 dB while a tape runs, silent otherwise.
- **Heads:** spacing exact (0 / 250 / 500 ms on a 1 s loop); split lands on
  scale notes (C → C, G, C) only after the print.
- **Varispeed:** legato octave halves the loop period (500 → 250 ms); glide
  reaches the interval exactly.
- **Clicks:** note on/off −65 / −85 dB above 6 kHz; stealing −63 dB; 20
  parameter jumps and 5 effect switches at most 1.4× the steady HF level;
  preset switching while playing under 3.5× the steady state.
- **Stability:** everything at maximum decays (−8 → −45 dB in 40 s) and never
  exceeds 0 dBFS; a held chord stays bounded for 30 s; release reaches digital
  silence.
- **Block size:** bit-identical output for buffers of 1 / 17 / 64 / 1024 /
  random.
- **Sample rates:** level within 0.1 dB and centroid within 3 % from 44.1 to
  192 kHz.
- **Presets:** all 39 finite, DC-free, within a 3.6 dB loudness spread, tails
  decay. Median centroid 1.2 kHz (darker than Amalgam, as intended); bass
  centred, pads and textures wide (side/mid 0.64 / 0.66), widest 0.71.
  Five Loops presets with a clear pulse sit within 0.008 of a grid step.
  18 of 23 held presets are at least 10 % duller after 10 s (median 22 %).
- **Unit tests:** 14 553 checks pass (`build/spool/sp_tests`).
- **CPU** (`sp_bench`, one core of the build machine, whole engine): 8 notes
  × 2 heads with all effects 3.7 %; 16 × 4 heads 5.9 %; idle with effects
  0.8 %; 96 kHz 6.1 %; 192 kHz 11.4 %. Targets were 8 % and 15 %.
- **UI:** 113 of 113 parameters reachable; stage paint 3.5 ms per frame at
  1100×720 with a busy scene (software renderer); 12 open/close rounds clean.

## Could not verify without ears or a host
- Whether it sounds good: the tape character, the wear curve, whether the
  splice dip reads as a pleasant pulse or as a flaw on pads, preset taste.
- Loudness balance is by RMS of a test phrase, not perceived loudness.
- Real hosts: only pluginval and the offline host were run. Windows and macOS
  binaries were compiled and unit-tested in CI but never opened.
- UI feel (drag response, text size on real displays); it was only seen as
  rendered PNGs.
- JUCE's leak detector was not run in a Debug build.

## Known limits
- Upward pitch moves during the print wait until the print ends.
- Loop length does not follow tempo changes for notes already sounding.
- Two seconds of tape per note; longer note values are halved.
- Parameter changes on the Signal page do not affect sounding notes.
- The stage draws head positions under Split and the amount of tarnish from
  the parameters, not from the actual tape state.

## What I would tune next
1. Listen to the splice on pads and decide between the current dip, a longer
   equal-power fade, or an optional "fit loop to pitch" mode.
2. The wear curve (currently 0.8 × wear^1.5 blend of a ~2.7 kHz low-pass per
   pass) and its interaction with the Age macro, by ear.
3. Preset levels and the Keys presets' fade times by ear.
4. Overdub / sound-on-sound: let a held loop be re-printed by new notes.
5. Per-head phases in the visualiser so head markers are exact under Split.
6. Let sounding loops follow tempo changes (re-latch speed, not length).
