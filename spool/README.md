# Spool

A tape-loop synthesizer. Every note is printed once onto a loop of "mercury
tape" and then played back from it, round and round, in time with the host:
the loop wears, wobbles and fades as it runs, extra heads turn it into canons
and harmonies, and a splice lane cuts it up. VST3 and Standalone (plus AU when
built on macOS).

Spool is the third plug-in in this repository's series, after
[Quicksilver](../README.md) and [Amalgam](../amalgam/README.md), and shares
their liquid-metal character and effects ([DESIGN.md](DESIGN.md) has the
reasoning). It captures a character only: no audio, music or artwork from any
game is sampled, recreated or included.

![Spool](docs/screenshots/main.png)

## Install

Installers for Windows and macOS are built by GitHub Actions on every push.
Open the repository's **Actions** tab, pick the latest green **Build
installers** run and download **Installers-Windows** or **Installers-macOS**;
each contains `Spool-<version>-…` next to the Quicksilver and Amalgam
installers. The steps (and the unsigned-installer warnings) are the same as
for Quicksilver: see the *Install* section of the
[top-level README](../README.md).

| | VST3 | AU | Standalone |
|---|---|---|---|
| Windows | `C:\Program Files\Common Files\VST3\Spool.vst3` | – | Start menu → Meniscus Audio |
| macOS | `/Library/Audio/Plug-Ins/VST3/Spool.vst3` | `/Library/Audio/Plug-Ins/Components/Spool.component` | `/Applications/Spool.app` |
| Linux (built here) | `~/.vst3/Spool.vst3` | – | `build/spool/Spool_artefacts/Release/Standalone/Spool` |

Rescan plug-ins in your DAW; Spool is an **instrument** under **Meniscus
Audio**. Put it on an instrument/MIDI track.

## Build

One command from the repository root builds all three plug-ins, their tests
and tools, and runs the unit tests:

```bash
./build.sh
```

```bash
./build.sh --install
```

```bash
./build.sh --qa
```

Requirements and options are in the
[top-level README](../README.md#build). Outputs:
`build/spool/Spool_artefacts/Release/VST3/Spool.vst3` and `…/Standalone/`.

## Quick start

1. Load Spool on an instrument track and press play in the host (loop length,
   echo, pulse, splice lane and synced LFO follow the host tempo; with the
   transport stopped they use the last tempo).
2. The plug-in opens on **Silver Ribbon**. Hold a three- or four-note chord
   and keep holding: each note is a half-bar loop read by three heads, and it
   gets softer and duller as it goes round.
3. Turn **Age** up for a more worn tape (darker, scuffed, hissy) or down for
   a new one. **Wobble** loosens the transport. **Heads** adds heads and
   spreads them to other notes of the scale. **Splice** fires more cuts,
   **Pulse** pumps, **Space** adds echo and reverb.
4. Play the *Keys*, *Bass* and *Lead* presets like a normal synth. In the mono
   presets, overlapping notes do not start a new sound: the tape changes speed
   to reach the new note, so the loop gets faster as it gets higher.
5. Use the pitch wheel: it is the varispeed control.

## How it works

```
MIDI ─▶ 16 voices, each:  oscillators ─▶ filter ─▶ record head ─▶ tape loop
                          ─▶ up to 4 playback heads ─▶ head tone ─▶ amp
     ─▶ splice lane ─▶ echo ─▶ reverb ─▶ pulse ─▶ tilt EQ ─▶ width ─▶ limiter
```

A note has two lives. For one pass of the loop (the *print*) you hear a small
synth voice while it is recorded. From then on the synth is silent and you
hear the recording, so the controls on the Signal page only affect what the
next note prints, and the controls on the Tape page change notes that are
already sounding. Latency is zero.

## Parameter guide

### Macros
All six are neutral at 50 % and work in both directions on top of the preset.

| Macro | Down | Up |
|---|---|---|
| Age | new tape: clean, bright, no wear | hot record level, dull heads, more wear, dropouts, hiss |
| Wobble | steady transport | more wow and flutter, loops drift apart, strikes wobble |
| Heads | fewer heads, tighter | more heads, more detune, wider split and spread |
| Splice | thins the splice lane out | more steps fire; switches the lane on by itself |
| Pulse | less pump | more pump; switches the pulse on by itself |
| Space | drier, shorter | more echo and reverb, longer decay |

### Signal (what is printed)
- **Osc A / Osc B** — *Shape* morphs sine → triangle → saw → square → narrow
  pulse. A has an octave switch; B has semitone and fine tuning and a level.
  **Sub** is a sine an octave down, **Noise** adds breath, **Metal** lets B
  phase-modulate A (bells, struck metal).
- **Filter** — low-pass *Cutoff* and *Resonance*, *Env* amount with its own
  attack / decay / sustain, *Key* tracking.
- **Print envelope** — the level over the printed pass. A short decay with no
  sustain prints a pluck (the loop is then a rhythm); full sustain prints a
  steady tone (the loop is then a pad).

### Tape
- **Loop** — *Sync* on: a note value at the host tempo. Off: *Length* in
  milliseconds. The length is fixed when the note starts. The tape holds two
  seconds; longer lengths are halved until they fit.
- **Rec Level** — how hard the record head is driven: clean at zero, soft
  saturation above.
- **Tone** — playback head low-pass.
- **Wear** — highs lost on every pass. **Fade** — level lost on every pass
  (the same number of dB each time round). At zero a loop never changes.
- **Dropouts** — scuffs that appear on the tape and stay there.
  **Hiss** — only while a tape is running.
- **Wow** (depth, *Rate*) and **Flutter** — slow and fast speed wander.
  **Drift** — at zero all loops share one transport; at full each has its own,
  so unisons beat and chords shimmer.
- **Heads** — one to four. *Spacing* delays each extra head along the loop
  (25 % with a half-bar loop puts them an eighth-note apart). *Detune* is in
  cents and, being tape speed, slowly slides the heads against each other.
  *Split* sends the extra heads to other scale notes once the print is done
  (a fifth up, an octave up, a fourth down at full; nearer notes below that),
  arriving over *Split Time*. *Spread* pans them.
- **Attack / Release** — the amplifier around the whole loop.

### Motion
- **Wobble** — each strike kicks a damped spring on the pitch (*Rate*,
  *Damping*); harder velocity, bigger wobble.
- **Tilt** — *X* leans the pan and tape speed, *Y* the head tone (three
  "Tilt >" amounts set how far). *Inertia* and *Slosh* give it weight and
  overshoot; *Drift* moves it slowly by itself.
- **LFO** — free or synced, five shapes, to filter cutoff (heard on the next
  print), tape speed and level.

### Splice and Space
- **Splice lane** — sixteen cells that follow the host position at *Rate*.
  Each is off or one of: Repeat 1/8, 1/16, 1/32, Reverse, Tape Stop, Gate.
  *Chance* decides how often an armed cell fires; *Mix* blends it.
- **Echo** — tempo-synced ping-pong ("sound on sound"). **Reverb** — Plate or
  Space, with Shimmer. **Pulse** — tempo-synced ducking with a shape control.
- Tilt EQ, stereo width, output gain, and a limiter that keeps the output at
  or below 0 dBFS. Also here: key, scale, voice mode (Poly, Mono), glide, bend
  range, tuning and velocity sensitivity.

### MIDI
Notes with velocity, pitch bend (0–24 semitones, as tape speed), sustain
pedal, all-notes-off and all-sound-off. 16 notes; when they run out the oldest
released note (or the oldest held one) is faded over 2 ms and reused.

### Things that are true of tape and therefore of Spool
- Pitch and time are one control. Bending up makes the loop shorter.
- During the print, pitch can go down but not up (a playback head cannot pass
  the record head); upward bends and legato jumps take effect when the print
  ends.
- Changing the oscillators or filter does nothing to a note that is already
  on tape.
- A sustained tone whose period does not fit the loop has a soft dip at the
  splice once per pass.

### Presets
39 factory presets: Loops 7, Keys 6, Pads 6, Bass 5, Lead 4, Textures 5,
Splice 5 and *Init*. *Loops* and *Splice* presets play themselves from held
notes. User presets are saved as `.sppreset` files from the browser, in the
user application-data folder under `Meniscus Audio/Spool/Presets`.

## Testing

```bash
build/spool/sp_tests
```

```bash
python3 spool/tools/qa.py --plots
```

```bash
build/spool/sp_bench
```

- `sp_tests`: 14 500 assertions on the scale helpers, loop repetition and
  length, fade and wear, polyphony, mono legato, pedal, block-size
  independence, and a parameter/MIDI fuzz at three sample rates.
- `qa.py` drives `sp_render`, an offline host that feeds the real plug-in
  tempo, transport and MIDI and writes WAVs. 62 checks: timing, pitch, loop
  length against tempo, every tape behaviour, clicks, tails, state, sample
  rates, effects, macros, every preset, and the presets' measured character
  against the brief. Results land in `out/sp_qa/`.
- pluginval at strictness 10:

```bash
xvfb-run -a pluginval --strictness-level 10 --validate-in-process --validate build/spool/Spool_artefacts/Release/VST3/Spool.vst3
```

Measured results and what could not be checked are in [NOTES.md](NOTES.md).

## Credits and licences

All DSP and UI code in this repository was written for this project. Spool
shares its oscillators and splice lane with Amalgam and its effects, clock and
scale code with Quicksilver.

- [JUCE](https://juce.com) 9 (AGPLv3 or commercial licence — a closed-source
  release needs a JUCE licence).
- VST is a trademark of Steinberg Media Technologies GmbH.
- Techniques are textbook ones: polyBLEP oscillators, a zero-delay-feedback
  state-variable filter, Hermite interpolation, cross-faded loop splices. No
  third-party DSP source was copied and no tape machine was modelled or
  sampled.
- Not affiliated with, or endorsed by, the makers or publishers of any game.
