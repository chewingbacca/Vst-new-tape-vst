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
- [x] Effects, macros, 109 factory presets (41 original + 68 in a second volume), user presets, state
- [x] Offline host `am_render`, QA suite, unit tests, benchmark
- [x] pluginval strictness 10
- [x] Custom UI
- [x] CI: Windows and macOS installers

## Measured (48 kHz unless noted; `python3 amalgam/tools/qa.py`, 57 checks)
- **Timing:** MIDI notes start within 1 sample of their timestamp at
  44.1–192 kHz with buffers of 32–2048 and random sizes; audio onset within
  0.05 ms. Pattern steps within 1 sample of the host grid at five tempo / rate
  / swing combinations and across host loop jumps.
- **Pitch:** worst error 0.05 cents over eight octaves at three sample rates;
  tune, bend and octave exact; split droplets land on scale notes.
- **Aliasing:** a 2.1 kHz saw or square leaves −63 dB (44.1 kHz) to −66 dB of
  inharmonic content below 16 kHz.
- **Clicks:** a 110 Hz sine shows −74 dB above 6 kHz at note-on, −70 dB when
  voices are stolen, −64 dB across glitch splices. Effect on/off toggles are
  below the steady signal. Of 21 parameter jumps the worst is the droplet
  count (1 → 6), just under the 4× limit: new droplets fade in over one
  control tick, which is the first thing to soften if it is ever heard.
- **Buffer size:** output is bit-identical for buffers of 1, 17, 64, 1024 and
  random sizes (after the effects' first 15 ms start-up ramp).
- **Stability:** every feedback path at maximum decays (−8 → −47 dB over
  40 s with delay feedback 93 %, 20 s reverb, shimmer, full resonance and
  Tube); output never exceeds 0 dBFS; a parameter + MIDI fuzz at 44.1, 96 and
  192 kHz stays finite and falls silent afterwards.
- **State:** saving and restoring mid-render continues identically;
  pluginval strictness 10 passes (including its state and automation tests).
- **CPU** (one core of this machine, `am_bench`): 8 notes × 4 droplets with
  every effect and the glitch lane busy 10.5 % at 48 kHz (target < 15 %) and
  12.3 % at 96 kHz; worst case 16 notes × 6 droplets 27.5 %; effects alone
  1.6 %; one plain voice 0.7 %. Factory presets use 0.4–6 %.
- **UI:** stage paint 2.6 ms, full repaint 9.8 ms at 1100×720 under Xvfb;
  every one of the 189 parameters has a control; 12 open/close rounds with
  preset, tab and size changes complete without leaks or assertions.

## Against the sound brief (measured, not heard)
- Bright but not harsh: preset brightness (amplitude-weighted centroid) has a
  median of 1.6 kHz and tops out at 5.5 kHz.
- Controlled low end: basses sit at a 210 Hz centroid and are mono.
- Wide but mono-safe: pads 0.52 side/mid; no preset above 0.64.
- Everything pulses with the beat: pulse dips land every 500 ms at 120 bpm;
  the self-playing presets' strongest rhythmic period is within 0.5 % of the
  1/16 grid.
- Glitch is tidy: only the programmed steps change, splices do not click.
- Instant loops: all seven Sequences / Glitch presets play from a held chord.
- Level: presets sit within a 6.8 dB window (loudest 400 ms).

## Cut or simplified
- MPE, user wavetables, audio input / sidechain.
- Glitch cells have a type only; chance and mix are per lane.
- One pattern per preset; no pattern chaining or per-step velocity.
- No oversampling in the output limiter.
- Quicksilver and Amalgam share the effect code but not one UI library: the
  widgets were copied into `amalgam/Source/ui` and adapted.

## Could not be verified without ears, a DAW or the game's music
- Whether it sounds like the game. Only written descriptions were available
  (reviews, artist blurbs); no audio was heard or analysed, and nothing
  written was found about the user's favourite track at all. The presets are
  built from the brief's adjectives and checked by measurement.
- Musical quality of each preset: envelope feel, how the bells' Metal ratios
  sound across the keyboard, whether the glitch lanes are charming or
  annoying, reverb and chorus taste.
- Loudness by ear (only RMS and peak were balanced).
- Real hosts: only pluginval and the offline host were run. Windows and macOS
  builds compile and pass unit tests in CI but were never opened.
- The UI on a real display, HiDPI, and under real mouse and keyboard input.

## Next (what to tune first)
1. Play every preset from a keyboard and retune by ear, bells and pads first:
   Metal amounts, B-oscillator ratios, filter envelope depth, release times.
2. With a description of (or a listen to) the favourite track, re-voice
   "Meniscus" and "Moth Light" toward it and add a few siblings.
3. Glitch lane: Tape Drop depth and Reverse window length are guesses; per-cell
   chance would make lanes less predictable.
4. Wobble and Bounce defaults against real playing dynamics.
5. Fade new droplets in over ~10 ms when the count changes.
6. SIMD across droplets to cut voice cost; oversample the limiter.
