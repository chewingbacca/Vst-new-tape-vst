# Amalgam — design

Working name. A liquid-metal **synthesizer with a built-in glitch and effect
engine**, for the vibe described in [RESEARCH.md](RESEARCH.md). Lives beside
Quicksilver in this repository and shares its tested effect code.

## 1. Effect, synth or hybrid?

| Option | Empty project → "that sounds like Mercury Hg" |
|---|---|
| Effect | Needs source material first, and the result depends on what is fed in. Quicksilver already covers this. |
| Synth | One note makes the sound. Covers bass, leads, plucks and pads — the things the soundtrack is made of. Lacks the "glitch & paste" half by itself. |
| **Hybrid: synth + built-in glitch/effect engine + pattern player** | One held chord gives a pulsing, glitching, in-key loop. Covers both poles of the brief. |

**Decision: hybrid.** The soundtrack is heard as short loops of chilled electro
and upbeat dance; the fastest route there is an instrument that makes the
timbre, the rhythm and the edits itself. The effect chain and granular
capture code from Quicksilver are reused, so the new work goes into the voice,
the liquid behaviours, the pattern player and the glitch sequencer.

## 2. Signal flow

```
MIDI ─► Pattern player (arp / step sequence, optional) ─► voice allocator
                                                             │
  16 voices × up to 6 "droplets" (unison)                    ▼
  ┌──────────────────────────────────────────────────────────────┐
  │ Osc A ─┐                                                     │
  │ Osc B ─┼─► mix ─► Sheen (wavefold) ─► Liquid filter ─► amp   │
  │ Sub, Noise ┘        Metal (FM A↔B)     (SVF + comb)          │
  └──────────────────────────────────────────────────────────────┘
        │ stereo bus
        ▼
  Glitch sequencer (beat-locked repeat / reverse / drop / gate on a capture buffer)
        ▼
  Drive ─► Chorus ─► Ping-pong delay ─► Reverb (plate / space) ─► Pulse ─► Tilt EQ ─► Width ─► Limiter
```

Zero latency. Audio input is not used (pure instrument).

## 3. Sound engine

* **Oscillators A and B** — one continuous *Shape* control each:
  sine → triangle → saw → square → narrow pulse, band-limited (polyBLEP) and
  2× oversampled together with the waveshaping stages. B has ratio and fine
  tune for intervals and inharmonic bell ratios.
* **Metal** — through-zero phase modulation of A by B. With inharmonic ratios
  this is the bell / struck-metal family; with integer ratios, electro bass.
* **Sheen** — a smooth wavefolder after the mix: adds the glossy top the brief
  asks for without harsh clipping.
* **Sub** (sine/triangle, −1 or −2 octaves) and **Noise** (white through the
  filter) for weight and breath.
* **Liquid filter** — stereo state-variable filter, continuous
  low-pass → band-pass → high-pass morph, self-limiting resonance, plus a
  short tuned comb ("Tube") in parallel for hollow, vial-like colour.
* **Modulation** — 3 envelopes (amp, filter, free), 2 LFOs (free or
  tempo-synced, with a sample-and-hold shape), velocity, key track, mod wheel,
  aftertouch, pitch bend; an 8-slot matrix. MPE is out of scope.

## 4. Signature features (liquid behaviours, as an instrument)

| Feature | What it does | Brief trait |
|---|---|---|
| **Split & Merge** | each note is up to 6 droplets. *Split* spreads them in pitch (detune, or onto chord tones of the chosen scale) and pan; they fan out at note-on or on a tempo cycle and glide back into one. | splits and merges like the blob |
| **Roll** | portamento with a curve control and legato mode; droplets arrive slightly staggered. | rolls between notes |
| **Bounce** | a note re-strikes itself with accelerating (or slowing) spacing and falling level, fitted inside a beat division. | bounces to rest; ratchets |
| **Wobble** | note-ons kick a damped spring that bends pitch, filter and level; harder velocity, bigger wobble. | jelly when struck |
| **Tilt** | an X/Y pad with inertia. X morphs oscillator shape and pan drift, Y opens the filter and Sheen; assignable. Optional slow drift. | leaning the level |
| **Pulse** | beat-locked pump on level and/or filter, floor exactly on the beat. | tiles strobing to the beat |
| **Glitch** | a 16-step lane; each step can be *repeat* (1/8…1/64), *reverse*, *tape-drop*, *gate* or *off*, with per-step probability. Acts on a capture of the synth's own output, crossfaded so edits never click. | "glitch & paste" |
| **Pattern** | arpeggiator (up, down, up-down, random, chord) and a 16-step sequence with per-step pitch offset, tie, velocity and probability, quantised to key/scale. Swing. Locked to host position, sample-accurate. | instant loop from one key |

## 5. Macros

**Viscosity** (attack, glide, wobble speed, filter softness) ·
**Droplets** (unison count and spread, bounce amount) ·
**Chrome** (Sheen, Metal, filter openness, air) ·
**Glitch** (probability of all glitch steps) ·
**Pulse** (pump depth) · **Space** (delay and reverb) · **Tilt X/Y**.
Neutral at 50 %, automatable, smoothed.

## 6. UI concept

Same family as Quicksilver: white lab surface, solid accent colours, chrome
blob in a dish. Here the blob is the **voices**: each held note is a droplet
coloured by pitch class, splitting, bouncing and wobbling with the sound; the
dish floor is a tile grid that strobes with Pulse and lights up glitch steps.
Drag the dish to tilt. Below: tabs for *Sound*, *Liquid*, *Pattern & Glitch*
(step editors) and *Space*. Resizable. Preset browser with categories. The
blob renderer and control widgets from Quicksilver are reused.

## 7. Presets (40 planned, 41 built; expanded to 109 later)

Bass 6 · Lead 5 · Pluck 6 · Bells & Keys 6 · Pads 6 · Stabs & Chords 4 ·
Sequences (one-key loops, both chilled and upbeat) 5 · Glitch 2. Original
lab-themed names. Each category spans the brief's range from "soothing" to
"thumping".

## 8. Architecture and threading

* `amalgam/Source/dsp` — JUCE-free C++20 engine: voices, behaviours, pattern
  player, glitch sequencer. Reuses `Source/dsp` (effects, clock, scales,
  capture buffer, utilities) from Quicksilver.
* Engine works in ≤32-sample chunks on an absolute control tick, MIDI events
  split blocks at their sample offsets → output independent of host buffer
  size; note timing sample-accurate.
* Audio thread: no allocation, locks or I/O. Voices and droplets are
  preallocated; voice stealing fades over 2 ms.
* Step-lane data (pattern and glitch) lives in parameters, so it automates
  and saves with the state like everything else.
* Audio → UI through lock-free atomics and a small event queue, as in
  Quicksilver.
* Top-level CMake builds both plug-ins; CI packages both into the Windows and
  macOS installers.

## 9. Targets

* **CPU:** under 15 % of one core at 48 kHz for 8 notes × 4 droplets with
  every effect on; measured by a benchmark and reported.
* **Latency:** 0 samples. **Polyphony:** 16 notes, 96 droplets.
* 44.1–192 kHz, any buffer size; all feedback paths bounded.

## 10. Verification

Offline host renders MIDI test phrases (single notes, chords, fast runs,
held chord with the pattern player) through every preset and checks: NaN,
clipping, DC, clicks at note on/off/steal and on parameter and preset
changes, pitch accuracy in cents, aliasing, note timing against the grid,
tails, silence after all notes off, state round-trip. Measured brightness,
stereo width and rhythmic pulse are compared with the sound brief. Unit
tests for each DSP block; pluginval at strictness 10.

## 11. Cuts, and how the build differs from this plan

Cut: MPE, user wavetables, audio input / sidechain, per-step glitch
parameters beyond the type (chance and mix are global to the lane), more than
one pattern per preset.

Differences from the plan above:

* Voices are oversampled 2× only below 70 kHz; at 88.2 kHz and above they run
  at the host rate (same headroom, and CPU stays flat instead of doubling).
* An 8 Hz DC blocker was added after the voices.
* Bounce re-strikes are scheduled as sample-accurate events, like notes.
* Measured CPU for the target case (8 notes × 4 droplets, every effect, glitch
  lane busy, 48 kHz) is about 10.5 % of one core here, against the 15 % target;
  see NOTES.md for the full table.
