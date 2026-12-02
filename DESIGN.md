# Quicksilver — design

A granular multi-effect that turns any input into "liquid metal": pitched,
glossy droplets that split, merge, roll and bounce in time with the host.

## 1. Layout

```
Source/
  dsp/            Pure C++20, no JUCE. Everything the audio thread runs.
    Util.h          fast math, smoothers, RNG/hash, biquads, delay lines
    Scale.h         keys, scales, chords, interval quantiser, arpeggiator
    Clock.h         host/internal musical clock, grid steps, swing
    CaptureBuffer.h rolling stereo buffer with band-limited "mip" copies
    Grain.h         grain voice + block renderer
    GrainStream.h   one layer: scheduler + split / roll / bounce
    Mercury.h       wobble (transient-driven jelly) and tilt (2-D liquid inertia)
    Fx*.h           resonator, chorus, ping-pong, reverb, pulse, EQ, width, limiter
    Engine.h/.cpp   owns all of the above; process(in, out, n, transport, params)
    EngineParams.h  plain struct of *effective* values handed to the engine
  Params.h/.cpp   parameter IDs, ranges, APVTS layout, macro mapping -> EngineParams
  Presets.*       factory presets (table in code) + user preset files
  PluginProcessor.*  JUCE glue: transport, state, programs, viz bridge
  ui/             custom-drawn editor (blob renderer, knobs, pages, preset browser)
tests/            unit tests (engine only, no JUCE) + CPU benchmark
tools/            qs_render: offline "host" that renders test signals through the
                  real AudioProcessor; qa.py: measurements + spectrograms
```

The engine has no JUCE dependency, so unit tests and the benchmark compile in
seconds and the DSP could be reused under another framework.

## 2. Signal flow

```
in ─┬───────────────────────────────────────────────────────── dry ──┐
    │  DC block                                                      │
    ├─► transient detector ─► Wobble                                 │
    ▼                                                                │
 CaptureBuffer (≈10.9 s, freeze)  ◄── feedback (normalised, HP)  ◄┐ │
    │  + 2 low-passed copies (fs/4, fs/8) for pitched-up grains    │ │
    ▼                                                              │ │
 4 × GrainStream ─► grain pool (192 voices) ─► stream bus ─────────┤ │
    ▼                                                                │
 Resonator ─► Chorus ─► Ping-pong ─► Reverb ─► Tilt EQ ─► Width ─► Pulse
    ▼                                                                │
   wet ───────────────────────────────── mix ◄───────────────────────┘
                                          ▼
                                   output gain ─► soft limiter ─► out
```

Zero latency: there is no look-ahead anywhere, the dry path is untouched and
the plugin reports 0 samples.

## 3. Capture buffer

* Power-of-two stereo ring sized for 10 s at the current rate (+ margin for
  slow/reversed grains).
* Parallel band-limited copies (8th-order Butterworth low-passes; two at
  44.1/48 kHz, more at high rates). A grain picks the copy that matches its
  playback ratio, so transposing up never folds content over Nyquist
  (measured: −67 dB residual at +24 st). Costs memory, not CPU per grain.
* Freeze stops writes. To keep the seam inaudible the write gain ramps to zero
  over 5 ms when freezing and back up when thawing, so the join is silence to
  silence and no grain can read across a step.
* Grains never cross the write head: the start delay is clamped at spawn using
  the worst-case read rate over the grain's life.

## 4. Grain scheduler

The engine cuts every host block into chunks of at most 32 samples aligned to
an absolute 32-sample control tick, so the output does not depend on the host
buffer size (verified to 1e-4 across sizes 1…8192 and random sizes).

Per stream, sample-accurate, run once per chunk before rendering:

* **Free mode** — a phase accumulator at `density` Hz. `jitter` blends between
  metronomic intervals and exponentially distributed (Poisson) ones, which is
  what removes the pitched buzz of a periodic trigger.
* **Sync mode** — the Clock holds a musical position in quarter notes. While
  the host plays it is re-seeded from the host PPQ at the start of every block
  (so loops and jumps are followed exactly); when the host is stopped, or
  there is no playhead (standalone), it free-runs at the last tempo. A stream
  with division `D` owns an integer `nextStep`; step `n` fires at
  `(n + swing·½·[n odd])·D`. For each block we emit every step whose time
  falls in `[ppq0, ppq1)` at sample offset `(t − ppq0)/ppqPerSample`. On a
  discontinuity or a division change `nextStep` is recomputed, so nothing
  double-fires or is skipped. Step probability uses a hash of the step index,
  so a looped region plays the same pattern every pass.
* A trigger asks the stream for a `GrainSpec` (position, length, pitch
  trajectory, pan trajectory, window, gain) and allocates from the shared
  preallocated pool (192 voices, at most 56 per stream). If the pool is full
  the new grain is dropped — at that density one grain in fifty is inaudible,
  whereas stealing a sounding voice would need a fade and still thin the cloud.
* Overlap normalisation: grain gain is `1/sqrt(max(1, density·size))` times a
  make-up for the window shape, so level stays put as size/density move.

### Grain voice

Reads the capture buffer with 4-point Hermite interpolation. Per sample:
`rate = target + delta·c`, with `c` decaying linearly and/or exponentially —
this one mechanism implements Roll, the Split/Merge glides and Bubble (a
pitch chirp inside each grain, the droplet "bloop"). Pan gains ramp
linearly from start to end values. The window is branch-free:
`smoothstep(attack) · smoothstep(release) · (1 + pluck·(q⁴ − 1))`; the `shape`
parameter moves from Hann-like, through Tukey, to a fast-attack pluck (the
deliberately clicky droplet).

## 5. Pitch

Transposition intervals are quantised to the chosen key/scale (interval
quantisation, as in other granular effects — the plugin does not track the
input's pitch). Modes per stream: Free, Scale, Chord (random chord tone in
range), Arp up / down / up-down / random (walks chord tones; in sync mode the
arp index is the grid step, so it is locked to song position). The chrome
resonator is tuned to *absolute* notes of the same key and chord, which pulls
arbitrary input towards the key.

## 6. Mercury behaviours

1. **Split & merge** (per stream). A split LFO with period `rate` produces an
   envelope `s(t)`: burst apart, hold, glide back, rest. While `s > 0` each
   trigger spawns `voices` droplets with scale-quantised pitch offsets and
   pan positions scaled by `s`; each droplet's pitch/pan trajectory over its
   own lifetime follows `s(t)`, so sounding grains audibly converge.
2. **Roll** (per stream). Portamento between successive grain pitches: a
   grain starts at the stream's current gliding pitch and rolls to its own
   target with `glide` time and `curve` (linear ↔ exponential).
3. **Bounce** (per stream). With probability `p` a grain launches a chain of
   repeats of the *same* buffer slice: interval `i·r^k`, gain `g^k`. `r < 1`
   accelerates like a ball coming to rest, `r > 1` decelerates. The whole
   chain is scaled to fit inside one trigger interval, so chains never pile
   up across grid steps.
4. **Wobble** (global). Transients (fast/slow envelope ratio) kick a damped
   2-pole resonator. Its displacement modulates the read rate of *all* live
   grains (pitch wobble) and the grain bus gain (amplitude wobble).
5. **Tilt** (global). The X/Y control is the slope of the dish; the blob is a
   mass on a damped spring `ẍ = ω²(tilt − x) − 2ζω·ẋ`, plus an optional slow
   autonomous drift. Blob X drives pan and buffer position, Y drives pitch
   (quantised if the stream quantises). Fast blob motion also feeds wobble.

## 7. Effects

All have a bypass (click-free: the wet gain is ramped, and state is cleared
once silent) and a mix/amount.

* **Chrome resonator** — 5 voices tuned to chord tones: damped feedback combs
  blended with 3-partial inharmonic modal resonators; optional *ping*: every
  grain trigger strikes the modal voice nearest its pitch with a 0.25 ms
  mallet pulse, sample-accurately. Resonators ring far louder on in-tune
  material than on noise, so the wet signal passes a gentle 3:1 leveller.
* **Glassy chorus** — 3 taps per side, Hermite, wet high-passed.
* **Ping-pong delay** — tempo-synced, cross-fed, loop HP/LP, soft-clipped
  loop; time changes are slewed (tape-style glide).
* **Reverb** — 8-line FDN, Hadamard mix, input allpass diffusion, modulated
  lines; Plate and Space voicings; shimmer = band-limited octave-up shifter
  in a soft-limited outer feedback loop.
* **Pulse** — PPQ-locked volume shaper (sidechain-style duck). The duck
  starts slightly before the beat so the floor lands exactly on it, and the
  edge is smoothed so it cannot click.
* **Tilt EQ**, **Width** (M/S), **Limiter** (peak follower above 0.93 + a
  soft-knee clip that guarantees |out| ≤ 0.995; transparent below the knee).

Every feedback path (grain feedback, combs, delay, FDN, shimmer) has loop
gain < 1 and/or a soft clipper, so nothing can run away. Grain feedback is the
subtle one: a dense cloud re-recorded into the buffer has gain well above 1,
so the feedback send is divided by the cloud's expected gain
(`sqrt(written time / grain time)`), which keeps the loop gain at or below the
Feedback setting whatever the density. Worst case (95 %, every effect at
maximum) decays by 36 dB in 35 s with the limiter off.

## 8. Parameters and macros

Parameters live in an `AudioProcessorValueTreeState`. Once per block the
processor reads the atomics and builds `EngineParams`, applying the seven
macros (Viscosity, Droplets, Flow, Chrome, Pulse, Space; Mix is direct) as
offsets/multipliers on the detail values — macros are neutral at 50 %.
Continuous engine values are smoothed inside the engine (per-sample for
gains/mixes, per-control-tick for the rest); grain parameters are latched at
spawn, which is inherently click-free.

## 9. Threading

* **Audio thread**: everything in `dsp/`. No allocation, locks or I/O after
  `prepare()`. Denormals disabled.
* **Message thread**: editor, preset browser, state load/save. Parameter
  changes reach the audio thread only through APVTS atomics.
* **Audio → UI**: `VizState` — a handful of `std::atomic<float>` (blob
  position, wobble, split amounts, pulse gain, levels) plus a lock-free SPSC
  ring of grain-spawn events. The editor polls at display rate.
* Preset loads set parameters on the message thread; the engine sees them as
  ordinary parameter moves and smooths them.

## 10. Verification

`qs_render` instantiates the real `AudioProcessor`, feeds it a simulated
playhead (tempo, PPQ, loops, odd block sizes) and synthesised test signals,
and writes WAVs plus a JSON log of grain triggers. `tools/qa.py`
checks NaN/Inf, peak, DC, click detection, onset timing against the grid,
pitch against the scale, aliasing, tail decay and silence, measures each
behaviour and effect, renders every preset, and draws spectrograms.
Unit tests cover the clock/scheduler, quantiser, grain window, capture
buffer, every effect's stability, block-size invariance and fuzzed
parameters. pluginval runs at strictness 10.
