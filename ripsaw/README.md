# RIPSAW — a breakcore engine

One instrument for fast, violent, distorted music in the style of the
breakcore / industrial / metal soundtracks of arena shooters such as ULTRAKILL:
a screaming synth, a breakbeat machine, an amp that grinds chords together,
beat-locked glitching, and a cathedral hall for the quiet before it all starts.

Hold a key and you get both halves at once:

- **BLADE** is the synth: eight voices, three detuned oscillators each, a hard-sync
  *Scream*, a sub, a pitch *Dive*, and a filter (low, band or vowel) that can
  *wub* in time with the song.
- **GORE** is one distortion and one speaker cabinet for the whole synth, so
  fifths and octaves grind against each other the way a guitar amp makes them.
- **BREAK** is a synthesized drum kit on a 16-step grid: kick, snare, hat, a
  *chop* lane for rolls (x2, x3, x4, a rising buzz, a pitched-down drop) and a
  *Chaos* knob that reshuffles and re-chops the pattern more the further you turn it.
- **GLITCH** repeats, reverses, drops or gates everything on chosen steps.
- **RAGE** is the big knob: it pushes the amp, the drum drive and the final
  clipper all at once.

![RIPSAW](docs/screenshots/main.png)

VST3 and standalone on Windows, macOS and Linux; AU on macOS.

Everything is synthesized. There are no samples of any kind in the plug-in: no
drum breaks, no audio or artwork from any game. Names and presets are original.

## Install

Download the installer from the repository's **Actions** tab (latest green
*Build installers* run → **Installers-Windows** or **Installers-macOS**), run
`Ripsaw-…-Windows-Setup.exe` or `Ripsaw-…-macOS.pkg`, then rescan plug-ins in
your DAW. The plug-in appears as **Ripsaw** by Meniscus Audio.

To build it yourself, see the [root README](../README.md); the same `./build.sh`
builds RIPSAW.

## Playing it

1. Set your project to 150–190 BPM. The break follows the host tempo exactly.
2. Load a preset from **Breaks** and hold one low note. The drums start on the
   key and the reese sits under them, ducking on every kick (*Pump*).
3. Turn **RAGE** up.
4. Turn **Chaos** up for a break that never plays the same bar twice in a row
   (it is still the same every time you play the song back).
5. Click steps in the grid to change them; right-click clears; drag paints.
   The CHOP lane turns the drum on that step into a roll.

**Runs** chooses when the break plays: *With Keys* (while you hold a note; this is
the default, and works with the host stopped), *With Host* (whenever the host
plays) or *Off* (synth only).

### Preset groups

| Group | What it is for |
|---|---|
| **Breaks** (9) | Drums first with a bass under them. Start here. |
| **Bass** (7) | Mono reese, wub and sub basses. |
| **Shred** (6) | Chords through the amp: play fifths and octaves low on the keyboard. |
| **Scream** (6) | Sync and fold leads that cut through. |
| **Cathedral** (6) | Choir, organ and pads with a long hall, mostly without drums: intros and the calm between fights. |
| **Acid** (5) | One resonant voice that slides. Play overlapping notes. |
| **Init** (1) | *Blank Slate*, a starting point. |

### Controls worth knowing

- **Scream** above zero turns on hard sync; higher is brighter and nastier.
- **Dive** bends each note in from above or below; small times make laser zaps and kick-like thumps.
- **Wub** closes the filter in time with the song at **Wub Rate**.
- **Cabinet** is what makes distortion sound like a guitar amp rather than a fuzz box.
- **Crush** on the break and **Bits / Rate** at the end are two separate crushers.
- **Loud** is the final clipper; the limiter after it keeps the output under 0 dB.

## Checks

`ripsaw/tests` (60 engine checks) and `ripsaw/tools/qa.py` (22 checks through the
real plug-in: every preset, the grid at up to 190 BPM, block sizes, sample rates,
state, clicks) run from `./build.sh --qa`. See [NOTES.md](NOTES.md) for what
has and has not been verified.
