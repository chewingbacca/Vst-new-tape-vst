# Amalgam — working notes

The hand-over document: decisions, what is done, what was measured, what was
cut, what to do next. Research and design are in RESEARCH.md and DESIGN.md.

## Environment used
- Ubuntu 24.04, g++ 13.3, CMake 3.28, Ninja. JUCE 9.0.6.
- pluginval 1.0.4 under `xvfb-run`; Python 3 with numpy / scipy / matplotlib.
- Windows and macOS builds come from GitHub Actions only (compiled and
  unit-tested there, never opened in a host).
- Not available here: a DAW, a MIDI keyboard, and ears.

## Decisions
- **Hybrid synth**, not an effect: the brief is about notes (bells, bass,
  stabs, loops), so the plug-in has to make them. The pattern player and the
  glitch lane cover the "one key gives eight bars" side; with both off it is
  an ordinary polyphonic synth.
- Presets and defaults lean toward the chilled cut-up side of the brief (soft
  bells, warm pads, small tidy glitches) because that is the track the user
  named as their favourite. Nothing written describes that track; the lean is
  based on the artist's general description only (see RESEARCH.md, Gaps).
- Zero latency. Voices are oversampled 2× at 44.1/48 kHz only; from 88.2 kHz
  up the host rate already has the headroom, which keeps CPU flat.
- The engine works in ≤ 32-sample chunks on an absolute control tick and
  splits them at every event (MIDI, pattern step, pattern note-off, bounce
  re-strike), so timing is sample-accurate and output does not depend on the
  host's buffer size.
- Step and glitch lanes are ordinary parameters (32 + 16), so they automate,
  save and restore with everything else.
- Oscillator shapes are all given the same fundamental polarity so morphing
  between neighbours (or layering the sub) never cancels the fundamental. A
  unit test found the original triangle/saw blend lost 6 dB half-way.
- Mixer levels, Tube and Drive move over ~25 ms so host automation steps and
  preset changes do not click; an 8 Hz DC blocker follows the voices because
  asymmetric shapes through the folder and drive leave an offset.
- Voice stealing: oldest released voice, else oldest; 2 ms fade, then the new
  note starts on the same voice.
- UI is software-rendered (no OpenGL), like Quicksilver.

## Status
- [x] Engine: oscillators, Metal, Sheen, filter, Tube, 3 envelopes, 2 LFOs,
      8-slot mod matrix, 16 voices × 6 droplets
- [x] Liquid behaviours: Split & Merge, Roll, Bounce, Wobble, Tilt / Drift
- [x] Pattern player (arp ×4, chord, 16-step sequence with ties and accents)
- [x] Glitch lane (repeat ×3, reverse, tape drop, gate)
- [x] Effects, macros, 41 factory presets, user presets, state
- [x] Offline host `am_render`, QA suite, unit tests, benchmark
- [x] pluginval strictness 10
- [x] Custom UI
- [x] CI: Windows and macOS installers
