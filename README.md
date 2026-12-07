# Quicksilver

A granular multi-effect that makes any input sound like liquid metal: glossy,
chrome-bright droplets that split, merge, roll, bounce and wobble in time with
the host. VST3 and Standalone (plus AU when built on macOS).

Quicksilver records the last ten seconds of its input and replays it as up to
four streams of pitched grains. The grains can be locked to the host's tempo
grid, quantised to a key and scale, and pushed around by five "mercury"
behaviours; a chain of bright effects (tuned resonator, chorus, ping-pong
delay, two reverbs, a tempo-synced pulse) finishes the sound. The centre of the
editor is a reflective blob that draws the grain cloud as it plays.

![Quicksilver](docs/screenshots/main.png)

> **Also in this repository** — two instruments in the same series, built on
> the same effects, with the same build command and installer downloads:
> **[Amalgam](amalgam/README.md)**, a liquid-metal synthesizer, and
> **[Spool](spool/README.md)**, a tape-loop synthesizer where every note is a
> loop of "mercury tape" that wears as it plays.
>
> **[PB&J](pbj/README.md)** is a separate, sandwich-themed synthesizer in the same repository: **P**ads, **B**ass and **J**ams,
> where the bass takes its notes from the chord you hold and the two make room for each other.
>
> **[RIPSAW](ripsaw/README.md)** is a breakcore instrument: a distorted synth, a synthesized breakbeat machine with rolls and
> chaos, beat-locked glitching and a cathedral hall, for fast, violent, game-soundtrack-style music.
>
> **[WHITEOUT](whiteout/README.md)** is a lead and arp synth for blown-out electroclash / cloud-rap beats: a wide detuned synth is
> drowned in echo and reverb first, and only then pumped, gated, distorted and squashed.
>
> **[WEFT](weft/README.md)** is a multi-location granular synth: drop in a long sample and up to nine grain streams read
> different places in it at once, travelling, crossing and reacting to each other.

## Install (Windows and macOS)

Installers are built by GitHub Actions on every push
(`.github/workflows/build.yml`). To get them: open the repository's
**Actions** tab, pick the latest green **Build installers** run, and download
the **Installers-Windows** or **Installers-macOS** artifact at the bottom of
the page (each holds the Quicksilver, Amalgam, Spool, PB&J, RIPSAW, WHITEOUT and WEFT installers). Pushing a tag such as `v1.0.0` also publishes them as a GitHub
Release.

There is also a **[preset bank for Serum 2](serum2/README.md)** in the same character: 96 presets, download
[`serum2/Mercury-Series-Serum2.zip`](serum2/Mercury-Series-Serum2.zip).

**Windows (64-bit)** — run `Quicksilver-<version>-Windows-Setup.exe`. It
installs the VST3 to `C:\Program Files\Common Files\VST3\` and, optionally,
the standalone app. The installer is not code-signed, so SmartScreen shows
"Windows protected your PC": click **More info → Run anyway**.

**macOS (10.15+, Apple silicon and Intel)** — open
`Quicksilver-<version>-macOS.pkg`. It installs the VST3 and Audio Unit for all
users (`/Library/Audio/Plug-Ins/VST3` and `/Components`) and the standalone
app in `/Applications`. The package is not notarised, so double-clicking is
blocked: **right-click the .pkg → Open**, or allow it under
**System Settings → Privacy & Security → Open Anyway**.

Each download also has a `-manual.zip` with the bare plug-in files if you
would rather copy them yourself (locations are in the table below). On macOS,
files copied by hand from a download need the quarantine flag cleared:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Quicksilver.vst3
```

After installing, rescan plug-ins in your DAW; Quicksilver appears under
**Meniscus Audio**.

## Build

Requirements: CMake 3.22+, a C++20 compiler (GCC 11+, Clang 14+, Xcode 14+,
Visual Studio 2022) and git. JUCE 9.0.6 is fetched automatically on the first
configure. Ninja is used when it is installed.

Linux also needs the usual JUCE development packages:

```bash
sudo apt install build-essential cmake ninja-build pkg-config libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev libxrender-dev libgl1-mesa-dev libcurl4-openssl-dev
```

Then, from a clean checkout:

```bash
./build.sh
```

That configures, builds the plug-in, the unit tests and the offline render
tool, and runs the unit tests. Options:

| Command | What it does |
|---|---|
| `./build.sh --install` | also copies the plug-in into your user plug-in folder |
| `./build.sh --qa` | also runs the offline render test suite (needs Python 3 with numpy, scipy, matplotlib) |
| `JUCE_DIR=/path/to/JUCE ./build.sh` | use an existing JUCE checkout instead of downloading |

On Windows, or without bash, the same thing by hand:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build --config Release --parallel
```

### Where things end up

Built products are in `build/Quicksilver_artefacts/Release/`:

* `VST3/Quicksilver.vst3`
* `Standalone/Quicksilver` (`.exe` / `.app`)
* `AU/Quicksilver.component` (macOS only)

With `--install` (CMake option `-DQS_COPY_AFTER_BUILD=ON`) the plug-in is
copied to the standard per-user location, which is also where to put it by
hand:

| OS | VST3 | AU |
|---|---|---|
| Linux | `~/.vst3/` | – |
| macOS | `~/Library/Audio/Plug-Ins/VST3/` | `~/Library/Audio/Plug-Ins/Components/` |
| Windows | `C:\Program Files\Common Files\VST3\` | – |

User presets are saved as `*.qspreset` files in
`~/.config/Meniscus Audio/Quicksilver/Presets` (Linux),
`~/Library/Meniscus Audio/Quicksilver/Presets` (macOS) or
`%APPDATA%\Meniscus Audio\Quicksilver\Presets` (Windows).

## Quick start

1. Put Quicksilver on a track with something playing through it and press
   play. It opens on the **Quicksilver** preset; **Init** is the plain
   starting point (one free-running stream, no effects).
2. Turn **Mix** up, then try the six macros. They sit at 50 % in every
   preset; left of centre is less, right is more.
3. Drag the blob (or the Tilt X/Y parameters) to slosh the cloud around.
4. Press **Freeze** to hold the buffer and play what is in it.
5. Tempo-synced streams, the delay and Pulse follow the host's tempo and song
   position. With the transport stopped (or in the standalone) the clock
   free-runs at the last known tempo, 120 BPM by default.

## Parameter guide

Every parameter is automatable and smoothed.

### Macros

| Macro | Left of centre | Right of centre |
|---|---|---|
| **Viscosity** | short, plucky grains; fast, tight wobble | long, smooth grains (up to 4×), longer Roll glides, heavier Tilt inertia, slow loose wobble |
| **Droplets** | sparser: lower density and step probability, less split and bounce | denser (up to 4×), more Split and Bounce on every stream |
| **Flow** | static | more Tilt drift, wider pan and position movement, more spray, deeper wobble |
| **Chrome** | darker, shorter resonance | brings in the resonator and chorus, longer brighter ringing, brighter delay and reverb |
| **Pulse** | no ducking | brings in the tempo-synced pulse and deepens it |
| **Space** | drier, shorter | brings in reverb and delay, longer and larger |
| **Mix** | dry | wet |

### Global

| Parameter | Range | Notes |
|---|---|---|
| Input / Output | ±24 dB / −24…+12 dB | Input gain is before the capture buffer |
| Freeze | on/off | stops recording with a 5 ms fade; grains keep playing the held buffer |
| Feedback | 0–95 % | feeds the grain output back into the buffer; normalised so it cannot run away |
| Key, Scale, Chord | 12 keys, 13 scales, 8 chords | used by pitch quantising, arpeggios, Split and the resonator |

### Streams 1–4

Each stream is an independent grain layer reading the same buffer.

| Parameter | Range | Notes |
|---|---|---|
| On, Level, Pan | | |
| Size | 1 ms – 1 s | grain length |
| Density | 0.25–200 Hz | grains per second when not synced |
| Jitter | 0–100 % | regular → random (Poisson) timing; removes the buzz of a periodic trigger |
| Position | 0–9.5 s | how far back in the buffer grains start |
| Spray | 0–100 % | random spread of the position |
| Pitch, Scatter | ±24 st, 0–24 st | transposition and its random range |
| Pitch Mode | Free, Scale, Chord, Arp Up / Down / Up-Down / Random | Scale and Chord quantise the interval; Arp modes walk the chord tones across the Scatter range (locked to the grid when synced) |
| Reverse | 0–100 % | probability a grain plays backwards |
| Stereo Spread | 0–100 % | random pan per grain |
| Window Shape | 0–100 % | smooth Hann-like → flat-topped → clicky pluck |
| Bubble | ±100 % | pitch chirp inside each grain: positive rises into the note (droplet "bloop"), negative falls |
| Sync, Division | 1/1 … 1/64 incl. dotted and triplet | lock triggers to the host grid, sample-accurately |
| Swing | 0–100 % | delays every second step |
| Probability | 0–100 % | chance each step plays; repeatable per bar position, so loops stay the same |

### Mercury behaviours

| Behaviour | Parameters | What it does |
|---|---|---|
| **Split & Merge** (per stream) | Amount, Rate (½ beat – 8 bars), Droplets (2–6) | on each cycle the stream bursts into several droplets at scale-quantised pitches and pan positions, which then glide back into one |
| **Roll** (per stream) | Glide (0–2 s), Curve | each grain slides from the previous grain's pitch to its own; Curve goes from late (−) through linear to early, settling (+) |
| **Bounce** (per stream) | Probability, Count (1–16), Accel, Decay | a grain repeats the same slice like a dropped ball: Accel > 0 speeds up, < 0 slows down; each repeat is quieter by Decay. Chains always fit inside one trigger interval |
| **Wobble** (global) | Pitch, Amp, Rate (1–16 Hz), Damping, Sensitivity | transients in the input kick a damped oscillator that bends the pitch and level of the whole cloud, like jelly being tapped |
| **Tilt** (global) | X, Y, Inertia, Slosh, → Position, → Pitch, → Pan, Drift Rate, Drift Depth | X/Y tilt the dish; the blob follows as a mass on a damped spring (Inertia = weight, Slosh = overshoot). Its position moves buffer position, pitch (quantised when the stream is) and pan. Drift moves it on its own |

### Effects

In this order; each has an on/off switch and a mix or amount, and all switch
without clicks.

| Effect | Parameters | Notes |
|---|---|---|
| **Chrome Resonator** | Mix, Decay, Brightness, Structure, Ping, Octave | five voices tuned to the chord in the chosen key. Structure blends string-like combs (0) with inharmonic metal/glass modes (1). Ping makes every grain strike the nearest voice like a mallet |
| **Glass Chorus** | Mix, Rate, Depth | six modulated taps, wet signal high-passed so it adds sheen, not mud |
| **Ping-Pong Delay** | Mix, Time (division), Feedback, Tone, Ping-Pong | tempo-synced; time changes glide like tape |
| **Reverb** | Mode (Plate / Space), Mix, Decay, Size, Brightness, Shimmer | Shimmer feeds an octave-up copy back into the tail |
| **Pulse** | Depth, Rate (division), Shape | tempo-locked ducking, lowest exactly on the beat. Shape: slow swell → sharp pump |
| **Tilt EQ** | Tilt | negative darker, positive brighter |
| **Width** | 0–200 % | mid/side width of the wet signal |
| **Limiter** | on/off | soft limiter on the output; the ceiling is −0.04 dBFS |

### Presets

37 factory presets in seven groups — Flow, Droplets, Rhythm, Chrome, Shimmer,
Space, Utility — also exposed to the host as programs. They range from a faint
sheen (*Meniscus*, *Thin Film*, *Distilled*) to full rhythm machines
(*Centrifuge*, *Reagent Sixteen*, *Half-Life*).

## Testing

```bash
./build.sh --qa
```

runs three layers:

* **Unit tests** (`build/tests/qs_tests`, also via `ctest`) — scale and chord
  maths, the grid scheduler, capture buffer, grain voice, each behaviour and
  effect, block-size invariance, fuzzing with random parameters, NaN input.
* **Render suite** (`tools/qa.py`) — drives `qs_render`, an offline host that
  runs the real plug-in with a simulated transport, and measures the WAVs:
  NaN/clipping/DC, clicks at grain edges and on every kind of parameter
  change, trigger timing against the grid (including host loops, swing, odd
  tempi and random buffer sizes), pitch against the scale, aliasing, runaway
  tails, silence, state round-trip, 44.1–192 kHz, every behaviour, every
  effect and every preset. `--plots` writes spectrograms to `out/qa/plots`.
* **pluginval** at strictness 10:

```bash
pluginval --strictness-level 10 --validate build/Quicksilver_artefacts/Release/VST3/Quicksilver.vst3
```

`build/tests/qs_bench` prints CPU use for a worst-case patch.

`qs_render` is useful on its own for auditioning without a DAW:

```bash
build/tools/qs_render_artefacts/Release/qs_render out.wav --input drums --seconds 16 --bpm 120 --preset "Centrifuge"
```

## Project layout

See [DESIGN.md](DESIGN.md) for the architecture and [NOTES.md](NOTES.md) for
decisions, status and what to tune next. In short: `Source/dsp` is a
framework-free C++20 engine, `Source/ui` the custom-drawn editor, `tests` and
`tools` the verification harness.

## Credits and licences

* Built with [JUCE](https://juce.com) 9 (AGPLv3 / commercial). Distributing
  binaries means complying with JUCE's licence terms.
* All DSP was written for this project. The design was informed by reading
  about existing granular effects and, for the open-source ones, their
  published source: Mutable Instruments Clouds and Beads by Émilie Gillet
  (MIT). No code was copied. Notes are in [docs/RESEARCH.md](docs/RESEARCH.md).
* Textbook building blocks: RBJ biquad formulas (Robert Bristow-Johnson's
  Audio EQ Cookbook), Catmull-Rom interpolation, feedback delay network
  reverberation (Jot; Stautner & Puckette).
* The name, sound and look are original. The plug-in takes its mood from
  liquid-metal imagery in general and contains no audio, music or artwork
  from any game.
