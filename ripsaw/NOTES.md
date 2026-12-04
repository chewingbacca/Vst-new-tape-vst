# RIPSAW — design notes and honest status

## What it is made of

- `Source/dsp/RsParams.def` is the single list of parameters; the engine struct, the host
  parameters and the reader are all generated from it. Five step lanes of 16 are added in code
  (145 parameters in total).
- `Source/dsp/Engine.cpp` is all of the sound: synth voices, the shared distortion and cabinet,
  the drum synthesis, rolls and chaos, then glitch → echo → hall → crusher → clipper → limiter.
  The echo, hall, limiter and glitcher are shared with the other plug-ins in this repository.
- The engine works in pieces of at most 32 samples, split exactly at every MIDI event and every
  drum step, so timing does not depend on the host's block size.
- Chaos and glitch chance are decided from the step number, not from a running random generator,
  so a song renders the same every time.

## What has been verified (by measurement)

- 60 engine checks and 22 plug-in checks pass; pluginval passes at strictness 10.
- Every drum hit lands within one sample of the host grid at 90–190 BPM, with and without swing.
- Output is identical at block sizes 64 and 1024, and within reverb-fade tolerance at random sizes.
- Synth pitch and level match at 44.1, 48 and 96 kHz.
- Every preset is finite, stays under the limiter ceiling, has no DC, goes silent after release,
  and sits within about 2 dB of the others (−16 to −14 dB RMS with the limiter off).
- CPU is about 1–2 % of one core per preset, 3.4 % in the worst case tested (Linux, x86-64).
- All 145 parameters have a control in the editor.

## What has NOT been verified

- **Nobody has listened to it.** It was built and tested on a machine with no audio output.
  Whether the kick hits hard enough, whether the snare is convincing as a break snare, whether
  "Shred" presets pass for guitars — these are judged from spectra and waveforms only.
- It has not been opened in a DAW. pluginval and an off-screen render of the editor are the
  only hosts it has met. The Windows and macOS builds come from CI and have not been run.
- The installers are unsigned; macOS and Windows will warn on first run.

## Known compromises

- The drums are synthesized, not sampled. They are tuned towards a crunchy break kit, but a real
  sampled break has ghost notes, room and swing that a synth kit only suggests. This was a
  deliberate choice: no sampled breaks are shipped.
- The sync "Scream" oscillator is not band-limited when sync is on. It aliases at high notes; in
  this style that is close to the point, but it is not clean.
- The distortion is not oversampled. Fold and Rectify alias audibly on high chords.
- The vowel filter is two formants morphed A-E-I-O-U by Cutoff. It suggests a choir; it will not pass for one.
- The glitch lane runs at its own rate and has no moving step marker in the editor.
- Changing a step while it plays takes effect on the next step.

## What I would tune first with ears

1. Kick and snare: body versus click, and how much the break drive adds.
2. Level of drums against the synth in each preset group (now set by measurement).
3. Cabinet voicing: the 2.3 kHz peak and 4.2 kHz roll-off are guesses at a closed-back 4×12.
4. Chaos: whether 50 % is "exciting" or already "broken".
5. 2× oversampling on the amp if the aliasing is unpleasant rather than characterful.
