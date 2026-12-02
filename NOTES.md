# Quicksilver — working notes

The hand-over document: decisions, what is done, what was cut, what to do next.

## Environment used
- Ubuntu 24.04, g++ 13.3, CMake 3.28, Ninja, ccache. JUCE 9.0.6.
- pluginval 1.0.4 (run under `xvfb-run -a` on a headless machine).
- Python 3 with numpy / scipy / matplotlib for `tools/qa.py`.
- Build: `./build.sh` (set `JUCE_DIR` to reuse a local JUCE checkout).
- Not available here: macOS (AU is configured in CMake but never built),
  Windows, a DAW, and ears.

## Decisions
- Name stays "Quicksilver"; company "Meniscus Audio"; codes Mnsc / Qslv.
- Zero latency: no look-ahead anywhere, the plug-in reports 0 samples.
- The engine is JUCE-free and works in ≤32-sample chunks on an absolute
  control tick, so output is identical for any host buffer size.
- Pitch quantise is interval quantise (no input pitch tracking). The resonator
  is tuned to absolute notes of the key, which is what pulls arbitrary input
  into the key.
- Pool exhaustion drops the new grain instead of stealing a sounding one.
- Grain feedback is normalised by the cloud's expected gain so the loop gain
  never exceeds the Feedback setting.
- Macros are neutral at 50 % and bipolar; presets leave them centred so every
  preset has the same amount of travel in both directions.
- The blob is software-rendered (metaball field, per-pixel shading into an
  image), not OpenGL: JUCE on Linux uses EGL and GL inside plug-in windows is
  fragile across hosts; the software path measured fast enough for 60 fps.
- The plug-in opens on the "Quicksilver" preset; "Init" is the neutral patch
  and what the test tools start from.
- Resonator pings are 0.25 ms mallet pulses, not impulses (an impulse put a
  one-sample step in the output).

## Status
- [x] Scaffold, CMake, VST3 + Standalone (AU target on macOS)
- [x] DSP engine: capture buffer + freeze, 4 streams, grain pool, sync /
      swing / probability, scale / chord / arp, feedback
- [x] Mercury behaviours: Split & Merge, Roll, Bounce, Wobble, Tilt (+ Bubble,
      Drift as additions)
- [x] Effects: resonator, chorus, ping-pong, plate + space reverb with
      shimmer, pulse, tilt EQ, width, limiter — all with click-free bypass
- [x] Macros, 37 factory presets, user presets, state save / restore
- [x] Offline render host (`qs_render`) + QA suite (`tools/qa.py`): 112 checks
- [x] Unit tests (35k assertions) and CPU benchmark
- [x] pluginval strictness 10
- [x] Custom UI with live blob, pages, preset browser
- [x] README, DESIGN.md

## Measured (48 kHz unless noted)
- Grid timing: ≤ 1 sample from the ideal position at 44.1–192 kHz, any buffer
  size, through host loops; audio onsets within 0.04 ms.
- Pitch: 0.0 cents from the scale; +24 st aliasing residual −67 dB.
- Clicks: grain edges below −135 dB HF residual with smooth windows; no
  parameter change, bypass, freeze or preset switch exceeds the steady state.
- Block-size dependence: 9e-5 max difference between buffer sizes.
- Feedback at 95 % with everything at maximum decays; tails reach silence.
- CPU: presets use 1–5 % of one core; the worst case (pool saturated at 189
  grains, all four streams, every effect) is about 16 % at 48 kHz, 32 % at
  96 kHz and 65 % at 192 kHz.

## Cut or simplified
- OpenGL rendering (see Decisions).
- Input pitch tracking: quantising works on intervals, so input that is out
  of key stays out of key unless the resonator pulls it in.
- No MIDI input (playing grains or the key from a keyboard).
- No per-stream effect sends; the four streams share one effect chain.
- No oversampling in the limiter's soft clip (it only engages above −0.6 dBFS).
- AU and Windows builds are configured but untested.
- CPU target (< 20 % at 48 kHz with 4 streams busy) is met at 48 kHz only;
  192 kHz at full saturation is well above it.

## Could not be verified without ears / a DAW
- Whether it actually sounds like liquid metal. Level, timing, pitch and
  spectra are measured; taste is not.
- Preset balance beyond RMS (8 dB window across presets at their own Mix).
- Behaviour in real hosts (only pluginval and the offline host were run):
  automation feel, loop edges in an actual DAW, offline bounce.
- UI at real display rates and on HiDPI screens; only Xvfb screenshots.

## Next (what to tune first)
1. Listen to every preset on real material and rebalance: Tilt EQ amounts,
   resonator Mix / Brightness and Ping level are the likeliest to be off.
2. Wobble depth scaling and detector sensitivity on dense mixes.
3. Bubble depth curve (currently ±6 st at full) and Split voicings.
4. Pulse shape feel against a real kick; consider a sidechain input.
5. Reverb shimmer tone; Space mode modulation depth.
6. SIMD for the grain renderer to bring high sample rates under budget.
7. MIDI: notes set the key / chord, or trigger grains.
