# Amalgam

A liquid-metal synthesizer: bright bells and plucks, rounded basses, drifting
pads and self-playing sequences whose notes split into droplets, merge, roll,
bounce and wobble in time with the host, with a beat-locked glitch lane that
cuts the result up. VST3 and Standalone (plus AU when built on macOS).

Amalgam was designed from a written study of the sound and feel of a 2011
puzzle game about rolling a blob of mercury over strobing tiles
([RESEARCH.md](RESEARCH.md) has the sources and the sound brief,
[DESIGN.md](DESIGN.md) the reasoning). It captures the character only: no
audio, music or artwork from the game is sampled, recreated or included.

It is a hybrid: play it from a keyboard like any synth, or hold one chord and
let the pattern player, the liquid behaviours and the glitch lane turn it into
an eight-bar loop.

![Amalgam](docs/screenshots/main.png)

## Install

Installers for Windows and macOS are built by GitHub Actions on every push.
Open the repository's **Actions** tab, pick the latest green **Build
installers** run and download **Installers-Windows** or **Installers-macOS**;
each contains `Amalgam-<version>-…` next to the Quicksilver installer. The
steps (and the unsigned-installer warnings you will see) are the same as for
Quicksilver: see the *Install* section of the [top-level README](../README.md).

| | VST3 | AU | Standalone |
|---|---|---|---|
| Windows | `C:\Program Files\Common Files\VST3\Amalgam.vst3` | – | Start menu → Meniscus Audio |
| macOS | `/Library/Audio/Plug-Ins/VST3/Amalgam.vst3` | `/Library/Audio/Plug-Ins/Components/Amalgam.component` | `/Applications/Amalgam.app` |
| Linux (built here) | `~/.vst3/Amalgam.vst3` | – | `build/amalgam/Amalgam_artefacts/Release/Standalone/Amalgam` |

Rescan plug-ins in your DAW; Amalgam is an **instrument** under **Meniscus
Audio**. Put it on an instrument/MIDI track.

## Build

One command from the repository root builds both plug-ins, their tests and
tools, and runs the unit tests:

```bash
./build.sh
```

```bash
./build.sh --install
```

```bash
./build.sh --qa
```

`--install` also copies the VST3s into your user plug-in folder; `--qa` also
runs the render test suites (Python 3 with numpy, scipy and, for spectrograms,
matplotlib). Requirements are those of Quicksilver (CMake 3.22+, a C++20
compiler, and on Linux the usual JUCE packages — listed in the
[top-level README](../README.md#build)). JUCE is fetched by CMake; set
`JUCE_DIR=/path/to/JUCE` to use a local checkout.

Outputs: `build/amalgam/Amalgam_artefacts/Release/VST3/Amalgam.vst3` and
`…/Standalone/`.

## Quick start

1. Load Amalgam on an instrument track and press play in the host (the pattern
   player, pulse, glitch lane and delay follow the host's tempo and position;
   with the transport stopped they free-run at the last tempo).
2. The plug-in opens on **Meniscus**. Hold a three- or four-note chord.
3. Turn **Droplets** up: each note splits into more voices that fan out over
   the scale and merge back. Turn **Glitch** up for more cut-ups, **Space**
   for longer tails, **Pulse** for more pump. **Viscosity** makes everything
   slower and heavier, **Chrome** brighter and glassier.
4. Drag the blob's dish to tilt the sound (left/right: waveform and pan,
   up/down: brightness).
5. Open the preset browser for the other 108 presets. Basses, leads, plucks,
   bells, pads and stabs play like a normal synth; *Sequences* and *Glitch*
   presets play themselves from a held chord.

## How it works

```
MIDI ─▶ pattern player ─▶ 16 voices × up to 6 droplets ─▶ drive ─▶ glitch lane
        (arp / chord /      osc A + B (phase-mod "Metal"),          (repeat, reverse,
         16-step sequence)  sub, noise ─▶ "Sheen" folder ─▶         tape drop, gate)
                            morphing filter ─▶ "Tube" comb ─▶ amp
     ─▶ chorus ─▶ ping-pong delay ─▶ reverb ─▶ pulse ─▶ tilt EQ ─▶ width ─▶ limiter
```

Voices run at twice the sample rate (at 44.1/48 kHz) with band-limited
oscillators, and come down through an elliptic filter. Latency is zero.

## Parameter guide

### Macros
All six are neutral at 50 % and work in both directions on top of the preset.

| Macro | Down | Up |
|---|---|---|
| Viscosity | snappier attacks, quicker glides and merges, tighter wobble | slow attacks and releases, long glides, lazy tilt |
| Droplets | fewer droplets, less detune and split | more droplets, wider, more split; past 80 % notes also bounce |
| Chrome | darker filter, no fold | brighter filter, more Metal and Sheen, brighter echoes and reverb |
| Glitch | thins the glitch lane out | more steps fire; switches the lane on by itself |
| Pulse | less pump | more pump; switches the pulse on by itself |
| Space | drier, shorter | more delay and reverb, longer decay |

### Sound
- **Osc A / Osc B** — *Shape* morphs sine → triangle → saw → square → narrow
  pulse. A has an octave switch; B has semitone and fine tuning and its own
  level. **Sub** is a sine one or two octaves down. **Noise** adds breath.
- **Metal** — B phase-modulates A. With B at an octave or a fifth-plus-octave
  this is the bell and "struck metal" control.
- **Sheen** — a smooth wavefolder after the mixer; adds glossy upper partials.
- **Filter** — *Cutoff*, *Resonance*, *Morph* (low-pass → band-pass →
  high-pass), *Env* (filter envelope amount, either direction), *Key*
  (tracking). **Tube** mixes in a comb tuned to the note: hollow, glassy.
- **Envelopes** — 1 is the amplifier, 2 the filter envelope, 3 a free
  modulation envelope.

### Liquid
- **Droplets / Detune / Spread** — up to six copies of each note, detuned and
  spread across the stereo field.
- **Split & Merge** — *Amount* fans the droplets out to other notes of the
  key and scale (thirds, fifths, octaves around the played note). With *Cycle*
  at "At note" they burst apart on each note and merge back over *Time*; any
  other setting splits and merges in a tempo-locked cycle.
- **Roll** — *Glide* time and *Curve*; droplets arrive one after another. In
  Legato mode only overlapping notes glide.
- **Bounce** — each note re-strikes *Count* times inside *Division*, the gaps
  shrinking (*Accel*) and the level falling (*Decay*), like a ball settling.
- **Wobble** — every strike kicks a damped spring that bends *Pitch*,
  *Filter* and *Amp* at *Rate* until *Damping* stops it. Harder velocity,
  bigger wobble.
- **Tilt** — *X* leans the waveform and pan, *Y* the cutoff and Sheen (the
  four "Tilt >" amounts set how far). *Inertia* and *Slosh* give the motion
  weight and overshoot; *Drift* moves the tilt slowly by itself.
- **LFO 1 / 2** and the **mod matrix** — eight slots of source → destination
  with a bipolar amount. Sources: both envelopes, both LFOs, velocity, key
  tracking, mod wheel, aftertouch, tilt X/Y, wobble, a random value per note,
  and the pulse.

### Pattern & Glitch
- **Pattern** — Off, four arpeggiator modes, *Chord* (re-strikes the held
  chord) and *Sequence* (plays the held notes with a pitch offset per step,
  in scale degrees). *Rate*, *Octaves*, *Length* (1–16), *Swing*, *Gate*,
  *Chance*. Each step is a rest, a note, an accent or a tie (ties slide to the
  next pitch without re-striking).
- **Glitch lane** — sixteen cells that follow the host position at *Rate*.
  Each cell is off or one of: Repeat 1/8, 1/16 or 1/32 (stutter the audio
  just played), Reverse, Tape Drop (pitch falls away), Gate (chopped).
  *Chance* decides how often an armed cell fires; *Mix* blends it. Every
  splice is cross-faded.

### Space
Drive; chorus; tempo-synced ping-pong delay; reverb (Plate or Space, with
Shimmer); **Pulse** (tempo-synced ducking with a shape control, and "Pulse >
Filter" to close the filter with it); tilt EQ; stereo width; output gain; a
limiter that keeps the output at or below 0 dBFS. Also here: key, scale,
voice mode (Poly, Mono, Legato), bend range, tuning and velocity sensitivity.

### MIDI
Notes with velocity, pitch bend (range 0–24 st), mod wheel and channel
aftertouch (both through the mod matrix), sustain pedal, all-notes-off and
all-sound-off. 16 notes of polyphony; when they run out the oldest released
note (or, failing that, the oldest held one) is faded over 2 ms and reused.

### Presets
109 factory presets: Sequences 15, Glitch 8, Bass 14, Lead 12, Pluck 14, Bells &
Keys 14, Pads 15, Stabs 10, Textures 6 and *Init*. User presets are saved as `.ampreset`
files from the browser, in the user application-data folder under
`Meniscus Audio/Amalgam/Presets` (`%APPDATA%` on Windows, `~/Library` on
macOS, `~/.config` on Linux).

## Testing

```bash
build/amalgam/am_tests
```

```bash
python3 amalgam/tools/qa.py --plots
```

```bash
build/amalgam/am_bench
```

- `am_tests`: 313 000 assertions on the oscillators, envelope, filter,
  decimator, scale helpers, polyphony, pattern player, block-size
  independence and a parameter/MIDI fuzz at three sample rates.
- `qa.py` drives `am_render`, an offline host that feeds the real plug-in
  tempo, transport, loops and MIDI and writes WAVs. It checks timing, pitch,
  aliasing, clicks, tails, state, sample rates, every behaviour and effect,
  every preset, and the presets' measured character against the sound brief.
  Results land in `out/am_qa/` (`results.txt`, `presets.csv`, `plots/`).
- pluginval at strictness 10:

```bash
xvfb-run -a pluginval --strictness-level 10 --validate-in-process --validate build/amalgam/Amalgam_artefacts/Release/VST3/Amalgam.vst3
```

Measured results and what could not be checked are in [NOTES.md](NOTES.md).

## Credits and licences

All DSP and UI code in this repository was written for this project. Amalgam
shares its effects (chorus, delay, reverb, pulse, tilt EQ, limiter), clock and
scale code with Quicksilver in `../Source/dsp`.

- [JUCE](https://juce.com) 9 (plug-in framework; AGPLv3 or commercial
  licence — a closed-source release needs a JUCE licence).
- VST is a trademark of Steinberg Media Technologies GmbH.
- Techniques used are textbook ones: polyBLEP band-limiting (Välimäki &
  Huovilainen), the zero-delay-feedback state-variable filter (Zavalishin,
  *The Art of VA Filter Design*; Simper), an elliptic half-band decimator
  designed with SciPy. No third-party DSP source was copied.
- Not affiliated with, or endorsed by, the makers or publishers of any game.
