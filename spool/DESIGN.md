# Spool — design

Third in the series after Quicksilver (granular effect) and Amalgam (synth).
Same world — the chrome blob, the strobing tiles, everything locked to the
host's beat ([sound brief](../amalgam/RESEARCH.md)) — seen through a different
machine: **a synthesizer whose notes are loops of tape**. The "tape" here is
mercury tape: a chrome ribbon, so it stays clean and bright where a real one
would be muddy, and it ages on purpose rather than by accident.

Nothing from the game is sampled, recreated or included; Spool only shares the
character the series was built around.

## 1. The idea in one paragraph

When a key goes down, a small synth voice plays once onto a loop of tape whose
length is a note value at the host tempo. After that single pass the source
stops and the note *is* the tape: playback heads read the loop round and
round, the transport wows and flutters, and every pass wears the recording a
little — duller, quieter, scuffed. Extra heads read the same loop from other
places (canons) or at other speeds (harmonies that are also polyrhythms,
because on tape pitch and time are one thing). Pitch bend, glide and legato are
varispeed. A splice lane cuts the result on the grid.

## 2. Why this and not another synth

| | Quicksilver | Amalgam | Spool |
|---|---|---|---|
| Source | the input, as grains | oscillators, live | oscillators, printed once per note |
| Signature | grain cloud | droplets that split and merge | loops that repeat and age |
| Time | grains on the grid | pattern player | the note itself is a tempo-locked loop |
| Pitch moves | grain pitch | glide | tape speed (time moves with it) |

Amalgam's sound is alive because it is being synthesised the whole time. A
Spool note is a recording of a moment, so what changes is the *medium*: that
is the new behaviour, and it gives the series its slow, hazy member — the
chilled, cut-and-paste side of the brief more than the electro side.

## 3. Mapping the brief

| Brief | Spool |
|---|---|
| Liquid metal, glossy, clean | sine / triangle sources with phase-mod "Metal", bright head tone by default, saturation is a soft tape curve (odd harmonics only), no noise unless asked for |
| Everything pulses with the beat | loop length, echo, pulse, splice lane and LFO are host-synced; a held chord is a self-playing pattern |
| Split and merge | **Heads**: up to four per loop, fanning out to scale notes after the print |
| Roll and tilt | **Tilt** X/Y with inertia, slosh and drift: pan, head tone and tape speed |
| Wobble | a strike kicks a damped spring on the tape speed; wow and flutter are the same idea, continuous |
| Small tidy glitches | **Splice** lane: repeat, reverse, tape stop, gate — literal tape edits |
| Chilled, warm | wear and fade: sounds soften the longer they are held |

## 4. Signal path

```
MIDI ─▶ 16 voices, each:
          osc A + B ("Metal" phase mod), sub, noise ─▶ low-pass ─▶ print envelope
            ─▶ record head (soft saturation) ─▶ TAPE LOOP (≤ 2 s)
          wear pointer (dulls, scuffs)  ·  transport (wow, flutter, varispeed)
          up to 4 playback heads (position, speed, pan) ─▶ fade ─▶ head tone ─▶ hiss ─▶ amp
     ─▶ DC blocker ─▶ splice lane ─▶ echo ─▶ reverb ─▶ pulse ─▶ tilt EQ ─▶ width ─▶ limiter
```

- **Print.** The first pass is heard live through the playback heads, which
  follow three samples behind the record head, so a note starts on its sample.
  The loop length is latched at note-on: a note value at the host tempo, or
  free milliseconds. Lengths over two seconds are halved until they fit.
- **Splice.** The print runs 6 ms past the loop end; on later passes that tail
  is cross-faded into the loop start. A tone whose period divides the loop is
  seamless; any other has a phase step there, which a 6 ms fade turns into a
  soft dip instead of a click. That dip *is* the loop's pulse and is kept.
- **Wear** is done to the tape, in place, by a pointer that travels with it:
  a gentle low-pass blended in on each pass, plus dropouts that stay where
  they fell. **Fade** is applied at the heads (level × a per-pass factor) so
  heads at other speeds never see a level step.
- **Wow and flutter** are a bounded delay on the head position (never ahead of
  the record head), faded in over the first half second so the attack is on
  time. "Drift" sets how much of it is shared (one capstan) and how much each
  loop's own.
- **Varispeed.** Bend, mono glide, LFO, tilt and wobble all change head speed;
  loop period changes with pitch. During the print a head cannot overtake the
  record head, so upward moves wait until the print is done.
- **Heads.** Head *n* starts `offset × n` of a loop late (a canon); after the
  print, "Split" slews heads 2–4 to a fifth, an octave and a fourth below in
  the current key and scale (the amount picks nearer or further scale notes,
  always on a scale note). A head a fifth up laps the loop 3:2.
- Zero latency, no oversampling (the source is band-limited; the tape is read
  with 4-point Hermite interpolation; the only non-linearity is before the
  tape and soft).

## 5. Controls

Six macros, neutral at 50 %: **Age** (record level, head tone, wear,
dropouts, hiss), **Wobble** (wow, flutter, drift, strike wobble), **Heads**
(count, detune, split, spread), **Splice**, **Pulse**, **Space**.

Pages: **Signal** (what gets printed), **Tape** (loop, wear, transport,
heads), **Motion** (wobble, tilt, LFO), **Splice** (lane, pulse, key and
scale), **Space** (echo, reverb, output). The stage draws each sounding note
as a chrome ribbon loop with its heads, tarnishing as it wears. 39 factory presets: Loops, Keys, Pads, Bass, Lead,
Textures, Splice.

## 6. Engineering targets

- Real-time safe: no allocation, locks or I/O on the audio thread; tapes are
  allocated in `prepare`.
- Sample-accurate MIDI and host sync; identical output at any buffer size.
- 44.1–192 kHz; nothing can run away (the tape has no feedback path; echo
  feedback ≤ 0.93; limiter last).
- No clicks on parameter jumps, preset changes, head switching or stealing.
- CPU target: under 8 % of one core for 8 notes × 2 heads with all effects at
  48 kHz, under 15 % for the worst case (16 notes × 4 heads).

## 7. As built

Built as designed. Differences found on the way:

- Fade was first written onto the tape; heads crossing the wear pointer then
  saw a step. It moved to the heads.
- The splice cross-fade started at 20 ms; it softened attacks at the loop
  start too much and went down to 6 ms.
- Partial split amounts first gave in-between pitches; they now pick scale
  degrees.
- Wow depth, drift and head gains are slewed, and each loop has its own noise
  generator, after the render tests found clicks and a block-size dependence.
- The UI has five pages instead of four: splice lane and effects did not fit
  on one.
- Measured results are in [NOTES.md](NOTES.md).
