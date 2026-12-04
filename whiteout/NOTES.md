# WHITEOUT — design notes and honest status

## Where the design came from

The brief named two artists' synth sound. I did not copy any recording. I read
how producers describe making this style (it is usually labelled electroclash,
"bloghouse meets cloud rap", or jerk) and built the recipe they describe:
start with a bright synth, add delay and reverb for width, put a quarter-note
sidechain on it "almost like a gate", and finish with heavy distortion. Glitchy
arpeggios and bit-crushed, circuit-bent tones are the other recurring
ingredients. WHITEOUT hard-wires that order and adds the multiband squash that
gives the style its everything-is-loud finish.

I could find reliable descriptions for one of the two names; for the other I
found only "type beat" listings that pair the two, so I treated them as the
same family of sound. If that second artist's sound differs in a way you can
describe, the presets are the place to adjust.

## What it is made of

- `Source/dsp/WoParams.def` is the single list of parameters (56, plus two lanes
  of 16 steps: 88 in total).
- `Source/dsp/Engine.cpp` is the synth, the arp, and the chain
  chorus → echo → reverb → gate → pump → distortion → crush → squash → limiter.
- The engine works in pieces of at most 32 samples, split at every MIDI event,
  arp step, ratchet and note-off, so timing does not depend on block size.
- Pump and gate are computed per sample from the song position.

## What has been verified (by measurement)

- 98 engine checks and 23 plug-in checks pass; pluginval passes at strictness 10.
- Arp notes land within one sample of the host grid at 90–174 BPM, with swing.
- Output is identical at block sizes 64, 1024 and random sizes.
- Pitch and level match at 44.1, 48 and 96 kHz.
- The reverb tail really is pumped: across a beat it drops 18 dB with Pump at
  full and not at all with Pump off.
- Squash narrows a loud-to-quiet gap of 18 dB to 8 dB.
- No clicks on preset changes or parameter jumps while holding a chord.
- Every preset is finite, under the limiter ceiling, DC-free and ends in silence.
- CPU is about 1–2 % of one core per preset, 2.8 % worst case (Linux, x86-64).
- All 88 parameters have a control in the editor.

## What has NOT been verified

- **Nobody has listened to it.** It was built on a machine with no audio
  output. Whether it actually sounds like the records you have in mind is the
  one thing none of the checks above can say.
- It has not been opened in a DAW. pluginval and an off-screen render of the
  editor are the only hosts it has met. The Windows and macOS builds come from
  CI and have not been run.
- The installers are unsigned; macOS and Windows will warn on first run.

## Known compromises

- The distortion is not oversampled and the Chip wave is not band-limited.
  Both alias. In this style that is part of the texture, but it is not clean.
- Squash is a simple three-band compressor with fixed crossovers and times,
  not a clone of any particular multiband plug-in.
- The pump has one curve shape (fast drop, curved recovery) with a release
  control; there is no curve editor.
- Preset loudness is matched by measurement (loudest 400 ms), so short plucks
  and long pads may still feel uneven by ear.
- 39 presets, all made without hearing them.

## What I would tune first with ears

1. Squash: band targets and release time decide whether it "glitters" or "hisses".
2. Pump curve and depth in the Leads group.
3. Reverb brightness before the distortion (bright reverb into clipping gets harsh fast).
4. Super-saw detune curve and the level of the octave layer.
5. How much Glitch is musical in the Arps group.
