# PB&J — Pads, Bass & Jams

A synthesizer built like a peanut butter and jelly sandwich. Hold a chord and you
get three layers that are made to work together:

- **Jelly** is the pad: eight voices, wide, sweet and wobbly.
- **Peanut butter** is the bass: one voice that takes its note from the chord you
  are holding, smooth or crunchy.
- **Jam** is the groove: a 16-step pattern, locked to the host tempo, with a lane
  for the bass rhythm, a lane that chops the pad, and a lane of *crumbs*
  (seed ticks, crunch bursts and a low thump tuned to the bass note).
- **Bread** is what holds it together: the controls that make the bass and the
  pad react to each other.

![PB&J](docs/screenshots/main.png)

VST3 and standalone on Windows, macOS and Linux; AU on macOS.

## Install

Download the installer from the repository's **Actions** tab (latest green
*Build installers* run → **Installers-Windows** or **Installers-macOS**), run
`PBJ-…-Windows-Setup.exe` or `PBJ-…-macOS.pkg`, then rescan plug-ins in your DAW.
The plug-in appears as **PBJ** by Meniscus Audio.

To build it yourself, see the [root README](../README.md); the same `./build.sh`
builds PB&J.

## Playing it

Hold a chord. That is the whole idea: the pad plays the chord, the bass finds its
own note underneath, and the jam plays both in time.

| Bass follows | What the bass plays |
|---|---|
| **Chord Root** (default) | The root of the chord, whatever inversion you play. C–E–G, E–G–C and G–C–E all give a C bass. |
| **Lowest Note** | The lowest key you hold, moved into the bass octave. |
| **Split** | Keys below the split point play the bass directly; keys above play the pad. |

When the host is stopped the groove starts on your first note. When the host
plays, it stays on the host's grid.

## The layers

**The sandwich** (top slice): how much **Peanut Butter**, **Jelly** and **Jam**
you want, and how much **Bread**, which scales all the interactions below. The
little cross-section shows it live: the jelly is pressed flat by every bass hit.

**Jelly**: Shape (saw to triangle), Octave, Detune, Sweet (an octave shimmer),
filter Cutoff and Reso, Attack / Decay / Sustain / Release, Wobble and its Rate
(slow pitch and filter movement), Chorus, Width.

**Jam**: click a step to cycle it, right-click to clear, drag to paint.

| Lane | Step values |
|---|---|
| PB | rest · note · accent (**!**) · octave up (**8**) · tie (holds the note) |
| Jelly | closed · open · open with a filter bump (dot) |
| Crumbs | none · seed (small dot) · crunch (four dots) · thump (big dot) |

Rate, Length (2–16 steps, so odd lengths work), Swing, **Mess** (randomly drops
and softens hits, the same way every time round), Chop (how far the pad closes),
Gate (how long each open step lasts), and the crumbs' level, Tone and Decay.

**Peanut butter**: Follows, Split, Octave, Shape (saw to square), **Crunch**
(smooth to gritty), Sub, filter Cutoff / Reso / Env, Decay, Sustain, Release,
Glide, and how much of the bass goes To FX.

**Bread** (bottom slice):

| Control | What it does |
|---|---|
| **Squish** | Every bass hit (and every thump) ducks the pad, so they pump together. |
| **Carve** | While the bass plays, the pad's low end is cut away just above the bass note. |
| **Spread** | Every bass hit pushes the pad's filter open. |
| **Stick** | The fuller the chord, the more the bass filter opens. |
| **Toast** | Saturation on the whole sandwich. |
| **Crust** | Left: soft and dull. Right: bright and crisp. |

Then the plate: **Echo** (tempo-synced), **Room** (reverb) and a **Limit**er.

## Presets

40 factory presets: **Sandwiches** (all three layers), **Jams** (groove first),
**Jelly** (pad first), **Peanut Butter** (bass first), **Leftovers** (odd ones)
and *Plain Bread* to start from. Save your own from the preset menu.

## Checks

```bash
./build.sh --qa
```

runs the unit tests (70 engine checks) and `pbj/tools/qa.py` (18 checks through
the real plug-in: every preset, tempo lock, block sizes, sample rates, state,
clicks). See [NOTES.md](NOTES.md) for results and what is not verified.
