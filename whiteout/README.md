# WHITEOUT — blown-out leads

A synth for the glittering, over-exposed lead and arp sound of current
underground electroclash / cloud-rap / jerk beats: bright detuned saws and
chip tones, soaked in echo and reverb, pumping on the beat, clipped and
squashed until the reverb is as loud as the notes.

The whole character comes from one decision about **order**:

1. **SPACE** — chorus, echo and reverb come *first*.
2. **PUMP** — then the entire wash, tails included, ducks on the beat. No kick
   or sidechain routing is needed; it follows the host tempo.
3. **BLOWOUT** — then all of it is distorted, bit-crushed and run through
   **SQUASH**, a three-band compressor that drags every quiet detail up front.

In a normal synth the effects sit politely after the distortion. Here the
reverb tail gets cut up and crushed along with the notes.

![WHITEOUT](docs/screenshots/main.png)

VST3 and standalone on Windows, macOS and Linux; AU on macOS. Everything is
synthesized; there are no samples and nothing taken from any artist's records.
Preset names are original.

## Install

Download the installer from the repository's **Actions** tab (latest green
*Build installers* run → **Installers-Windows** or **Installers-macOS**), run
`Whiteout-…-Windows-Setup.exe` or `Whiteout-…-macOS.pkg`, then rescan plug-ins
in your DAW. The plug-in appears as **Whiteout** by Meniscus Audio.

To build it yourself, see the [root README](../README.md); the same `./build.sh`
builds WHITEOUT.

## The parts

- **SNOW**, the synth. Eight voices. *Super Saw* is seven detuned saws per
  voice; *Pulse* is three pulses with a width control; *Chip* is a 4-bit
  stepped triangle like an old console, aliasing left in on purpose. *Layer*
  adds a saw an octave up, *Wobble* is slow tape-like pitch drift.
- **FLURRY**, the arp and the gate. The arp lane has rest, note, octave up,
  octave down and ratchet per step. **Glitch** makes steps jump octaves, jump a
  fifth, ratchet or repeat at random, but chosen from the bar position so
  the song plays back the same every time. In *Mono* with **Length** at
  full, arp notes slide into each other. The gate lane chops the wet sound into
  a rhythm.
- **SPACE / PUMP / BLOWOUT**, as above. *Bits* and *Rate* are the lo-fi crush.

## Playing it

1. Load **Whiteout** (Leads) and play a three-note chord high on the keyboard.
   That is the sound. Turn **Pump** down to hear how much of it is the pump.
2. Load **Flurry** or **Broken Sequencer** (Arps) and hold a chord.
3. Turn **Squash** and **Drive** up until it hurts, then back a little.
4. With the host stopped, the arp, gate and pump all start from the first key.

### Preset groups

| Group | What it is for |
|---|---|
| **Leads** (8) | The main event: wide, pumped, clipped saws. |
| **Arps** (8) | Glitching sequences from a held chord. |
| **Plucks** (5) | Short notes into a lot of echo. |
| **Pads** (6) | Washes that breathe or stutter with the beat. |
| **Chip** (5) | 8-bit tones through the same chain. |
| **Bass** (4) | Distorted mono basses that pump. |
| **Dry** (2) + **Init** | The synth with the weather turned off. |

## Checks

`whiteout/tests` (98 engine checks) and `whiteout/tools/qa.py` (23 checks
through the real plug-in) run from `./build.sh --qa`. See [NOTES.md](NOTES.md)
for what has and has not been verified.
