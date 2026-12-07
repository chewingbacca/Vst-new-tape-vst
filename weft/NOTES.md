# WEFT — notes

## Where this came from

The request was for a VST3 in the manner of a Max for Live device described as
a "multi location granular synth": up to nine grain streams in one sample, a
motion engine (wave / swell / free with rate, amount and drift), coupling
between streams, bursts, per-stream space and tone, a view of the streams
moving, presets and scenes with gliding, and an XY control.

WEFT was built from that written feature list only. I could not open the
product page or its walkthrough video, so I have not seen or heard the original
device. The name, look, preset names and all the DSP are my own; where the
description did not say how something behaves (what exactly "wave" and "swell"
do, how streams "follow and react"), I chose a behaviour that fits the words.
It should be read as an original instrument on the same idea, not a clone.

## How it works

- **Source.** The sample is held in memory (stereo, original sample rate, up to
  ten minutes). Loading happens on the message thread; the audio thread picks
  the new buffer up with a try-lock and the old one is freed back on the
  message thread, so swapping files never blocks or allocates in the audio
  callback.
- **Streams.** Each stream has a position (0–1 through the file) computed every
  32 samples: home (Position ± Spread) + drift + motion, then pulled toward the
  previous stream's position through a lag (Follow). Positions wrap around the
  ends of the file.
- **Grains.** Up to 160 at once, shared by the streams. Each grain reads the
  file with 4-point Hermite interpolation under a smooth window whose slope is
  set by Edge. Grain timing is counted in samples, so the output is the same at
  any host block size (verified to 5e-9).
- **Bursts.** A per-stream window on the host's beat position (or a free
  clock); the first grain of a burst fires on the grid.
- **React.** Each stream has an envelope follower; a stream's gain is reduced
  by its neighbour's envelope.
- **Glide.** 23 continuous settings pass through one smoother whose time is
  the Glide knob; that is what makes scene recalls travel instead of jump.
- **Output.** Per-stream pan and tilt filter, reverb, DC blocker, limiter at
  −0.04 dBFS.

## Measured

- Engine tests 102 / 102, plug-in QA 25 / 25, pluginval strictness 10: pass.
- CPU (one core, this build machine): default patch 1.7 %; worst case (160
  two-second grains, nine streams, bursts) 8.7 % at 48 kHz, 21 % at 96 kHz.
- Presets on the built-in sample: loudest two seconds within −19.3 … −16.0
  dBFS RMS, all stereo (side/mid 0.64 – 0.90), all fall silent after Hold is
  released.

## Not verified

- **Nobody has listened to it.** Everything above is measurement. Whether the
  presets are musical on real material, whether Follow and React feel like
  "weaving", and whether the motion shapes are the useful ones can only be
  judged by ear.
- **Not opened in a DAW.** pluginval loads, automates and fuzzes it, and the
  editor is exercised off-screen, but drag-and-drop from a real file browser,
  the file dialog, and host behaviour in Live / FL / Logic are untested.
- **Windows and macOS builds** are compiled and unit-tested in CI but never
  launched there. The installers are unsigned (see the root README).
- **MP3 / OGG / FLAC loading** depends on the JUCE codecs in the build; WAV is
  the only format the automated checks load.

## Differences from the device that inspired it

- **Stereo, not multichannel.** The original is described as multi-channel;
  WEFT has one stereo output. Streams are spread across the stereo field.
- **Nothing folds away.** All sections are always visible.
- **Scenes** are four slots (A–D); there is no morph position between two
  scenes, only a timed glide to the one you recall.
- **Loaded samples are referenced by file path** in the project, not embedded.
  If the file moves, the project falls back to the built-in sample.

## What I would tune next

1. Listen on three or four real long files and re-voice the presets —
   especially grain sizes and reverb amounts, which were chosen on a
   synthesized sample.
2. Level: output depends on the source file's loudness. An auto-gain on load
   would make presets behave the same on quiet and hot files.
3. Multi-channel output (one bus per stream) for hosts that support it.
4. A scene morph control (A↔B position) in addition to timed glide.
5. Tempo-aware grain size, and a "freeze the motion" switch for capturing a
   sweet spot exactly.
