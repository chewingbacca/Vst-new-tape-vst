# WEFT — weaving granular

A multi-location granular synth. Drop in a long sample — a jam, a field
recording, a forgotten bounce — and up to **nine grain streams** read different
places in it at the same time. The streams travel through the sound, cross over
each other, follow each other and duck under each other, so one file keeps
turning into new combinations of itself.

![WEFT](docs/screenshots/main.png)

VST3 and standalone on Windows, macOS and Linux; AU on macOS. It is an
instrument plug-in (it makes sound from a sample you give it; it does not
process a track's audio). A synthesized 24-second sample is built in so it
makes sound before you load anything; no recorded audio ships with it.

## Install

Download the installer from the repository's **Actions** tab (latest green
*Build installers* run → **Installers-Windows** or **Installers-macOS**), run
`Weft-…-Windows-Setup.exe` or `Weft-…-macOS.pkg`, then rescan plug-ins in your
DAW. The plug-in appears as **Weft** by Meniscus Audio, under instruments.

To build it yourself, see the [root README](../README.md); the same
`./build.sh` builds WEFT.

## Two minutes to sound

1. Put Weft on an instrument track.
2. Drag an audio file onto the window (WAV, AIFF, FLAC, OGG, MP3), or press
   **LOAD SAMPLE**. Files up to ten minutes are kept whole.
3. Press **HOLD**. The grains start and keep going. With Hold off, Weft plays
   while a key is down instead, and the key transposes it (C3 = original pitch;
   several keys share the grains between them).
4. Step through the presets, then drag the dot in **REACH** until you find a
   sweet spot. Record the output — that is the intended way to use it.

Presets change the sound but never switch Hold, so you can flip through them
while it plays.

## What is on the panel

**LOOM** — the sample, with one coloured thread per stream at the place it is
reading right now. Underneath is the "cloth": where each thread has been over
the last few seconds, so you can see them cross. Threads brighten when their
stream is sounding. Drag sideways in the display to move Position.

**REACH** — an XY pad: across is *Position* (where in the sample the group of
streams sits), up is *Spread* (how far apart they are; at the top they cover
the whole file). Below it are four **scenes**, A–D: right-click (or
shift-click, or click an empty one) stores the whole sound, click recalls it,
alt-click clears it. **GLIDE** is how long the sound takes to travel to a
recalled scene or to any changed setting — up to ten seconds. Scenes are saved
with the project.

**STREAMS** — how many (1–9), and the same Position and Spread as the pad.

**GRAINS** — *Size* (10 ms – 2 s), *Density* (grains per second, per stream),
*Scatter* (how far a grain may land from its stream's position), *Edge* (soft
to hard grain fades), *Pitch*, *Detune* (random per grain), *Octaves* (chance a
grain plays an octave up or down), *Reverse* (chance a grain plays backwards).

**MOTION** — how the streams travel.
- *Wave*: each stream swings back and forth around its home, each one out of
  step with the next, so they pass each other.
- *Swell*: the streams fan out from the centre and come back together.
- *Free*: each stream wanders on its own.

*Sync* locks the cycle to the host: 1/16 bar up to 64 bars. With Sync off,
*Free Rate* sets it in Hz. *Amount* is how far they travel. *Drift* slowly
carries the whole group forward through the file, so nothing repeats.

**COUPLING** — *Follow* pulls each stream toward the one before it, late, so a
movement ripples down the line like a braid. *React* makes a stream duck when
its neighbour is loud, so they take turns instead of piling up.

**BURST** — instead of a steady stream, grains fire in groups. *Sync* puts the
bursts on a note value (they start on the grid, sample-accurately); otherwise
*Free Rate*. *Length* is how much of each step is filled, *Density* multiplies
the grain rate inside a burst, *Chance* skips bursts at random, *Stagger*
offsets each stream's burst so they answer each other.

**SPACE** — *Width* spreads the streams across the stereo field, *Tone* tilts
everything dark or bright, *Tone Spread* gives each stream a different tilt.
*Fade In / Fade Out* apply when Hold or a key starts and stops the sound. Then
a reverb and a limiter.

Every control is a host parameter and can be automated or mapped.

## Presets

37, in six groups: **Weave** (streams crossing), **Cloud** (dense and slow),
**Burst**, **Drone** (nearly still), **Rhythm** (short grains on a grid),
**Broken** (reversed, shredded, pitched apart). They are settings for moving
through *your* sample, so each one sounds different on every file. Save your
own from the preset menu.

## Checks

- `build/weft/wf_tests` — 102 checks on the engine (where each stream reads,
  motion shapes, follow / react, bursts, pitch, keys, glide, block sizes,
  sample rates, random-setting fuzz).
- `python3 weft/tools/qa.py` — 25 checks through the real plug-in: every
  preset, host sync at several tempos, loop jumps, loading files, save /
  restore, parameter jumps, limiter.
- pluginval at strictness 10 passes on the VST3.

See [NOTES.md](NOTES.md) for how it works and what has not been verified.
