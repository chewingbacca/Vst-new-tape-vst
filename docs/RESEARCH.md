# Granular effects survey for Quicksilver

Research date: 2026-12-02. Scope: how five existing granular effects capture audio, schedule grains, handle pitch, shape and normalise grains, and what Quicksilver should learn from them.

## How to read this document

Evidence levels differ a lot between products, so each claim falls into one of three tiers:

- **Primary, read directly.** Mutable Instruments Clouds and Beads. The firmware (`github.com/pichenettes/eurorack`) and the manuals (`github.com/pichenettes/mutable-instruments-documentation`, the source of pichenettes.github.io) were cloned and read in full for the relevant files.
- **Primary, via search excerpts only.** Output Portal, Red Panda Particle 2, Ableton Granulator III, Arturia Efx Fragments. The research sandbox could not open the vendor sites (support.output.com, redpandalab.com, roberthenke.com, ableton.com, arturia.com and the manual mirrors were all blocked), so these sections rest on search-engine excerpts of the official pages and manuals plus press reviews. Detail is thinner and numeric ranges are often missing.
- **Unverified.** Marked inline as *(unverified)*. This means no source reached in this session confirmed it; several such items come from general product knowledge and should be checked against the manual before being relied on.

No code was copied. Techniques are described in prose. The Mutable Instruments STM32 firmware (Clouds, Beads) is MIT licensed (copyright Emilie Gillet); hardware files are CC-BY-SA 3.0; "Mutable Instruments" is a trademark that derivatives must not use. The repository README notes the Beads code is "provided as is" and not verified to build. The other four products are closed source.

---

## 1. Mutable Instruments Clouds

### Buffer and capture
- Always recording into a circular buffer; **FREEZE** (button or gate) stops recording. Writes are faded in and out when freeze toggles, so there is no click at the seam.
- Four quality settings trade fidelity for length. Internal rate is 32 kHz; the two low-fidelity settings downsample by 2 (16 kHz) and store 8-bit mu-law. Maximum recording time is 8 s (manual). The per-setting table is an image in the manual; the commonly quoted values are 1 s (16-bit stereo), 2 s (16-bit mono), 4 s (mu-law stereo), 8 s (mu-law mono) *(per-setting durations unverified; 32 kHz, the factor of 2 and the 8 s maximum are confirmed)*.
- Input gain -18 to +6 dB; soft clipping at the output.

### Grain parameters
| Parameter | Behaviour |
|---|---|
| Position | Where in the buffer grains start; clockwise goes further back in time |
| Size | Exponential lookup, 1024 to 16384 samples: about 32 ms to 0.5 s at 32 kHz (doubled in the 16 kHz modes) |
| Pitch | Knob has "notches" at musical intervals within +/-24 semitones (0, 1, 3, 4, 7, 12, 24); with V/oct the total is clamped to +/-48 semitones |
| Density | Bipolar: noon = silence, CCW = constant rate, CW = random |
| Texture | Window shape, then diffuser |
| Blend (4 functions) | Dry/wet, stereo spread, feedback, reverb |

Parameters are sampled once at grain start. The engine itself randomises **only pan**; pitch and position scatter must come from external modulation. The manual explicitly warns that dense clouds with no randomisation sound like "a very resonant feedback comb filter".

### Triggering and density
- The density knob has a dead zone around noon (0.47 to 0.53). Distance from noon becomes an "overlap" value, which is cubed and multiplied by the grain pool size to give a **target number of simultaneous grains**.
- **Deterministic side:** a sample counter fires a grain every `grain size / target` samples, so the rate follows size and overlap stays constant as size changes.
- **Random side:** every sample has a probability `target / grain size` of starting a grain (a Bernoulli/Poisson process), but only while the smoothed active-grain count is below the target. That cap keeps random clouds from bunching up beyond the intended overlap.
- A trigger input starts exactly one grain (at most one per audio block); with density at noon Clouds becomes a triggered micro-sample player.
- Pool size: 32 grains stereo, 40 mono at 32 kHz; 46 and 57 in the low-fidelity modes (manual: "between 40 and 60").
- No tempo sync beyond the external trigger. No probability control.

### Window and overlap normalisation
- The envelope is a triangle phase (0 to 1 to 0) reshaped by one "window shape" value:
  - lower half: the triangle is multiplied by a slope and clipped at 1, giving a trapezoid that approaches a rectangle (boxcar) at the minimum;
  - upper half: the triangle is crossfaded towards a Hann-like table.
- Texture 0 to 0.75 sweeps that shape; 0.75 to 1 instead raises a post-grain all-pass **diffuser** that smears transients.
- **Gain normalisation:** the output is scaled by roughly `1 / sqrt(N - 1)` where N is the active grain count (unity below 3 grains). N is slewed asymmetrically before use and the resulting gain is smoothed per sample with a one-pole filter, so grain births and deaths never step the level.
- **Window compensation:** smooth windows carry less energy than a boxcar, so a make-up gain of 1 to 2 (rising with window smoothness) is applied, scaled by the overlap amount.
- Grains can start mid-block via a per-grain pre-delay (sample-accurate onsets).

### Quality management and aliasing
- Each grain is assigned a quality level at birth based on how full the pool is. Lower levels use cheaper buffer interpolation (zero-order hold, linear, Hermite) and skip the table-based window. Dense clouds therefore get grittier, which masks the cost.
- There is **no anti-aliasing filter** for pitched-up grains. The only protection is shortening a grain when the pitch ratio exceeds 1 so its read head cannot overrun the recorded audio.

### Stereo, feedback, post-effects
- Stereo spread = random pan per grain. Mono input uses equal-power (sine/cosine) pan; stereo input uses a linear balance/cross-mix matrix.
- Feedback path: grain output (before reverb) is high-passed (cutoff rising from about 20 Hz to 120 Hz with feedback amount) to stop DC and sub build-up, soft-limited, and mixed into the input. When frozen, feedback into the buffer is faded out and the feedback knob instead raises the reverb amount.
- Order: grains, diffuser, reverb, equal-power dry/wet, soft clip.

### Signature modes
Hidden alternate modes: (1) pitch-shifter/time-stretcher using two overlapping grains aligned by a correlator to the dominant period (a WSOLA-style splice), (2) looping delay with trigger-synced loop length and a rotary-head style pitch shifter, (3) phase-vocoder "spectral" mode.

### Sources
- https://github.com/pichenettes/eurorack (MIT) - `clouds/dsp/granular_sample_player.h`, `grain.h`, `granular_processor.cc`, `audio_buffer.h`, `clouds/cv_scaler.cc`, `clouds/resources/lookup_tables.py`
- https://pichenettes.github.io/mutable-instruments-documentation/modules/clouds/manual/ (read from https://github.com/pichenettes/mutable-instruments-documentation, `docs/modules/clouds/manual.md` and `secrets.md`)

---

## 2. Mutable Instruments Beads

### Buffer and capture
One fixed 768 kB memory pool, re-divided per quality setting (durations derived from the source constants; the manual's table is an image):

| Setting | Rate | Storage | Stereo | Mono |
|---|---|---|---|---|
| Bright digital | 48 kHz | 16-bit | 4 s | 8 s |
| Cold digital (Clouds-like) | 32 kHz | 12-bit | 8 s | 16 s |
| Sunny tape | 24 kHz buffer, dry stays 48 kHz | 12-bit | about 10.7 s | about 21 s |
| Scorched cassette | 24 kHz | 8-bit mu-law, wow and flutter | 16 s | 32 s |

- Records continuously; **FREEZE** stops writing. Mono/stereo follows the patched inputs.
- Automatic input gain (0 to +32 dB) measured over five seconds, plus a limiter.
- Lower rates are reached with proper down/up sample-rate conversion filters around the whole granular core, so the "lo-fi" character is band-limited, not aliased.

### Grain parameters
| Parameter | Range / behaviour |
|---|---|
| Time | Most recent audio (CCW) to oldest (CW) |
| Pitch | -24 to +24 semitones, virtual notches at intervals |
| Size | Reverse grains on the CCW third, forward beyond; about 30 ms at 11 o'clock up to 4 s; exponential mapping; fully CW = infinite (delay mode) |
| Shape | Rectangular, decaying, bell, reversed (slow attack) |
| Density | Bipolar rate / division / probability (below) |
| Four "attenurandomizers" | Per-parameter random amount, or CV depth when patched |

- Up to 30 simultaneous grains (manual); the source allocates 32 slots.
- All four parameters are latched at grain start.
- **Randomisation distributions:** turning an attenurandomizer one way gives uniform random values; the other way gives a "peaky" distribution clustered near the centre with rare extremes. With CV patched, the CV sets the width of a pseudo-Gaussian spread. Pitch randomisation spans +/-24 semitones and is **unquantised** (no scale).

### Triggering and density
Three generation modes share one trigger generator:

- **Latched (free-running).** Noon = no grains. CCW = constant rate; CW = randomly modulated rate. Rate is exponential in knob travel (16 octaves per half), topping out at the period of C3 (130.8 Hz). On the random side each new interval is drawn afresh from a truncated exponential-like distribution (roughly 0.1x to 2x the nominal period), so intervals are irregular but never pathologically short or long.
- **Clocked.** With a clock on SEED, CCW selects a division (1, 2, 3, 4, 6, 8, 12, 16; the selector has hysteresis so it does not chatter), CW sets the **probability** (0 to 100 %, squared knob law) that each clock tick fires a grain. Above about 48 Hz the clock is tracked with a smoothed free-running phasor so jitter in the incoming clock does not become audible pitch wobble.
- **Gated / triggered.** Grains repeat only while the gate is high; density at noon gives one grain per trigger.
- At audio-rate densities the density CV becomes 1 V/oct FM of the grain rate: grain trains are treated as a pitched oscillator (pulsar/formant-style synthesis).
- **Sub-sample onsets:** the generator reports the fractional sample at which the phasor wrapped; the grain offsets its envelope phase and read position by that fraction. This is what keeps audio-rate grain trains in tune and free of timing jitter.

### Window and overlap normalisation
- Envelope = attack / sustain / release stages whose proportions are derived from the single shape value: all-sustain (square), all-release (decay), symmetric bell, all-attack (reverse). Curves are blended between linear/quartic and a smoothstep, with the smoothest blend at the bell position.
- **Floors on edge times:** attack never shorter than about 0.5 to 2 ms and release never shorter than 10 ms, even on the "rectangular" setting. Clicky, but never a true discontinuity.
- **Gain normalisation:** each grain's amplitude is fixed at birth to `1 / sqrt(active grains + 1)`. There is no global gain riding, so a running grain never changes level; the cloud's total power stays roughly constant because grains are mutually uncorrelated.
- **Voice stealing:** the slot list is ordered by remaining play time. When a grain starts, the few grains closest to finishing are given short linear fade-outs (5 ms "instant", 100 ms "pre-emptive") so that a slot is always free by the next onset without an audible cut. A cheaper rotate-the-list scheme is used when grains arrive faster than every 25 ms.

### Pitch, interpolation, aliasing
- Hermite interpolation with 10-bit fractional read positions.
- Grain length and start delay are trimmed at birth so the read head can never cross the write head; a short fade zone guards the region next to the head.
- No per-grain anti-aliasing filter; mitigation is the +24 semitone ceiling and the band-limited record path.

### Stereo
- Pan is randomised automatically, scaled by the total amount of randomisation in the patch (sum of the four random amounts plus trigger irregularity) and by the number of active grains. A regular, unrandomised stream stays centred; chaos spreads out.
- Pan law is an approximate equal-power curve.

### Feedback and post-effects
- Feedback is taken from the grain output, DC-blocked (about 40 Hz high-pass) and low-passed with a strength that depends on the quality setting (darkest on the 8-bit setting, essentially open on 16-bit).
- Limiting scheme per medium: clean peak limiter on the 16-bit setting, soft-clip saturation with extra drive on the 12-bit and 8-bit settings ("from clean brickwall-limiting to grungy tape saturation", manual). Loop gain can exceed unity; the limiter/saturator is what makes that safe.
- Order: grains, dry/wet (dry fades with a parabolic law, wet gets +3.5 dB make-up), wow/flutter on the cassette setting, limiter, reverb, output limiter. The manual's troubleshooting section admits feedback is hard to hear when grains are sparse or Time is long or randomised.

### Signature behaviour: size-to-delay
- Size fully clockwise (hysteresis around 98 to 99 %) switches, over a 1.5 s crossfade, from the grain engine to a **multitap delay**: one never-ending grain acting as a tap.
- Base delay time comes from the density knob (noon = whole buffer, extremes = audio rate for comb/flanger effects), from tap tempo, or from an external clock. With a clock, density picks a subdivision: binary ratios only on the CCW side (1/2 ... 1/16), a richer set on the CW side (1/3, 1/6, 1/10, 1/12 ...).
- Time selects a multiple of the base delay; with FREEZE on it selects which clock-length slice loops (a beat slicer).
- Pitch engages a rotary-head pitch shifter (two read heads half a window apart, triangular crossfade, about 2048 samples), bypassed by crossfade when pitch is within about 1 % of unity so the unshifted delay has no latency or colouration.
- Shape becomes a tempo-synced amplitude envelope on the repeats.
- Second signature: with nothing patched it granulates internal wavetables (a granular wavetable synth).

### Sources
- https://github.com/pichenettes/eurorack (MIT) - `beads/dsp/granular_player.h`, `grain_envelope.h`, `delay_grain.h`, `delay_granular_player.h`, `trigger_generator.cc`, `randomized_parameter.h`, `granular_processor.h`, `processor.cc`, `processor.h`, `multitap_delay.h`, `tap.h`, `delay_controller.cc`, `limiter.h`, `voice_stealing_envelope.h`
- https://pichenettes.github.io/mutable-instruments-documentation/modules/beads/manual/ (read from https://github.com/pichenettes/mutable-instruments-documentation, `docs/modules/beads/manual.md`)

---

## 3. Output Portal

Evidence: search excerpts of Output's support articles and blog, plus reviews.

### Buffer and capture
- A live-input granular effect (not a sampler): incoming audio is written to a buffer and grains are read from it. Buffer length *(unverified)*. A dedicated freeze control was not found in any source *(unverified whether one exists)*.

### Grain parameters
| Parameter | What the sources say |
|---|---|
| Density | "How often in time grains are sampled from the audio buffer"; has a random amount |
| Grain Size | 0.5 ms to 1 s free, or tempo-synced from 1/64 triplet to 1 bar (review figure, not Output's own spec); random amount; a ratio lock ties it to Density |
| Count | Number of concurrent grains per trigger; maximum *(unverified)* |
| Offset | Shifts the start points of concurrent grains when Count > 1 |
| Pitch / Scale | Per-grain pitch shift; quantised to a chosen scale, interval or chord; the random amount follows the scale. Range in semitones and the scale list *(unverified)* |
| Pan | Per-grain, with random amount |
| Shape | Grain amplitude envelope; available shapes *(unverified)* |
| Stretch (Speed, Retrigger) | Time manipulation of the read position; Stretch is the enable for the Speed and Retrigger controls |
| Reverse | Listed among the grain controls; whether it is a switch or a probability *(unverified)* |
| Time, Feedback | Grain delay: output fed back to the input and re-granulated |

The small "diamond" under Density, Size, Pitch and Pan is a per-grain random amount: one consistent UI idiom for "base value + scatter" on every grain parameter.

### Triggering
- Density-driven, free or tempo-synced. Randomness comes from the diamond amounts rather than a separate stochastic mode. Whether there is a trigger probability *(unverified)*.
- Count + Offset is a different overlap model from Clouds/Beads: each trigger emits a small chord of grains spread in buffer position, so thickness is decoupled from rate.
- The ratio lock keeps size proportional to the trigger interval, so overlap is constant while density is swept (the same idea as Clouds' deterministic mode).

### Feedback
- The grain delay feeds output back to the input "to be granulated" again; Time is the feedback clock and can sync to tempo. Output's own documentation warns that a small Density with a large Grain Size can make feedback very loud: there is evidently no overlap-aware feedback limiting.

### Signature features
- **XY pad** driving two macros, each assignable by drag and drop to any number of parameters; presets ship with these mapped so one gesture morphs the whole patch. Assignment ranges per target *(unverified)*.
- **Scale-quantised pitch**, including for the random component, so scatter stays in key.
- Two modulation sources (LFO/envelope style) *(details unverified)*.

### Post-effects
- Two effect processors in series after the granulator, each with its own in/out level and dry/wet, chosen from seven modules: bit reducer, chorus, distortion, phaser, reverb, filter, and a tempo-synced delay (MusicTech list), followed by a master filter and stereo bus compressor.

### Sources
- https://support.output.com/en/articles/10297851-grain-controls
- https://support.output.com/en/articles/10297849-main-page
- https://output.com/blog/granular-synthesis-101-a-portal-exploration
- https://musictech.com/uncategorised/output-claims-to-have-reinvented-granular-synthesis-with-portal/
- https://www.musicradar.com/reviews/output-portal
- https://theproaudiofiles.com/portal-granular-fx-plugin-by-output/

---

## 4. Red Panda Particle 2

Evidence: search excerpts of the Particle 2 owner's manual (firmware 2.0 to 2.2) and retailer/review pages.

### Buffer and capture
- A delay line of 0 to 2500 ms (the original Particle had up to 900 ms) at a higher sampling rate than v1; exact rate and bit depth *(unverified)*.
- **Freeze:** hold the tap/freeze footswitch for momentary freeze. A *freeze threshold* can also be set (web editor/MIDI) so freezing engages from input level; moving CHOP overwrites that setting. Two freeze behaviours are listed: grain freeze and the v1 style delay freeze.
- Stereo in and out on TRS jacks (one retailer lists single TRS in/out; treat exact routing options as *unverified*).

### Controls
BLEND, CHOP (grain size), DELAY/PITCH, PARAM (mode-dependent), FEEDBACK, mode selector. Chop range in ms *(unverified)*. Grain window shape is not user-facing on the pedal *(unverified whether MIDI exposes one)*.

### Modes (the signature feature)
Five delay modes and three pitch modes; PARAM changes meaning per mode.

| Mode | DELAY/PITCH knob | PARAM |
|---|---|---|
| Delay: DENS | Delay time | Grain density (inter-onset time); low settings break audio into blips |
| Delay: LFO | Delay time | Speed at which the read point sweeps the buffer, 0.25x to 4x (time-stretch); 50 % stops the modulation |
| Delay: REV | Delay time | Probability that each grain plays reversed |
| Delay: PITCH | Delay time | Range of random pitch jumps; jumps land on intervals (fifth up, fifth down, fourth down, octaves up and down) |
| Delay: RND | Maximum delay time | Range of random per-grain delay |
| Pitch: DENS | Pitch shift, +/-1 octave | Grain density; CHOP sets the repeated slice length |
| Pitch: LFO | Pitch-shift range | LFO rate |
| Pitch: DTUNE | Pitch shift | Detune range |

- The modes can be combined and extra parameters reached over MIDI/USB, the web editor or TouchOSC ("expert mode", firmware 2.2).
- Pitch quantisation is selectable: free, semitone steps, or interval steps.

### Triggering and tempo
- Grain rate is deterministic, set by CHOP and (in DENS modes) the inter-onset time. Randomness is applied per grain to one thing at a time: delay position, pitch, or direction.
- Tap tempo with **independent note divisions for delay time, chop, density and LFO rate**. By default only delay time follows tap (quarter notes). MIDI clock is supported.

### Feedback, stereo, post
- Feedback returns the granulated output to the delay line, so pitch-shifted grains cascade (shimmer or descending spirals). Limiting behaviour *(unverified)*.
- No post-effects; wet/dry blend only. Presets via MIDI.

### Sources
- https://www.redpandalab.com/content/docs/Particle%202%20Owners%20Manual.pdf
- https://www.manualslib.com/manual/1573171/Red-Panda-Particle-2.html
- https://www.redpandalab.com/content/particle_instructions.pdf (v1, for the 900 ms figure)
- https://midi.guide/d/red-panda/particle/
- https://www.soundonsound.com/reviews/red-panda-particle-2
- https://reverb.com/news/a-brief-history-of-the-red-panda-particle

---

## 5. Ableton Granulator III (Robert Henke, Max for Live, Live 12 Suite)

Evidence: search excerpts of Robert Henke's page and Ableton's pack page, plus Sound On Sound. Henke's page says full documentation is still to come. Note this is a sample- playing **instrument** with live capture, not an insert effect.

### Buffer and capture
- Plays a loaded sample, or records one with the integrated **Capture** function (real-time audio into the device). Capture length *(unverified)*. No continuous "always recording" buffer and no freeze in the Clouds sense.
- 8-voice polyphony (fixed) plus a monophonic mode. MPE: per-note pitch bend, slide and pressure can drive grain position, size and shape.

### Three playback modes (the signature feature)
| Mode | Grain model |
|---|---|
| Classic | Derived from Granulator II. **Two overlapping grains per stereo channel**, deterministic, with a flexible envelope. Shape morphs from sharp attack with exponential decay to exponential attack with abrupt end |
| Loop | Closer to a normal sampler: crossfading sample playback with random position modulation, so longer sections play unaltered. Shape sets the crossfade length at grain start and end. A Reverse parameter sets the **chance** a grain plays backwards |
| Cloud | Layers of up to **20 non-synchronised grains** (per stereo channel, per note), number set by Density; grains start at random times. Shape is fixed (for CPU reasons). The only mode where transpose can be randomised per grain |

### Parameters
- Grain Size is the central parameter (numeric range *unverified*; tutorials suggest 50 to 100 ms as a pad starting point).
- Position, with a single Scan control that moves it through the sample over time.
- **Variation** (renamed from Spray): one master randomness amount; Position, Grain Size, Transpose and Volume can also be modulated individually.
- Spread: stereo width produced by **detuning left and right grain playback**, i.e. decorrelating the channels in pitch as well as, or instead of, panning.
- Pitch follows the keyboard; no scale quantiser (not needed on a played instrument). Glide *(unverified)*.
- Modulation: LFO with a tempo-sync mode, two envelopes, audio-rate modulation (added in a later update), MPE.

### Triggering
- Classic and Loop are deterministic overlap schemes (the grain rate is implied by grain size and a fixed two-grain overlap). Cloud is stochastic. There is no tempo-synced grain clock; rhythm comes from the tempo-synced LFO on position/size or from notes.

### Post
- Two filters (resonance acts on the main one only). No feedback path, no built-in reverb or delay *(unverified)*.

### Sources
- https://roberthenke.com/technology/granulator3.html
- https://www.ableton.com/en/packs/granulator-iii/
- https://www.soundonsound.com/techniques/ableton-live-12-granulator-iii
- https://cdm.link/robert-henkes-granulator-iii-update/

---

## 6. Arturia Efx Fragments

Evidence: search excerpts of the official manual (v1.0.0, March 2022, 75 pages) and reviews.

### Buffer and capture
- Live input buffer; one review gives 16 s *(single secondary source)*. **Buffer length is set relative to host tempo**, which is what lets tempo-synced parameters line up with the material.
- **Grain Capture** has three read-head models:
  - *Speed*: play head moves at a multiple of the record head speed (time-stretch or compress);
  - *Offset*: play head sits a fixed distance behind the record head (a granular delay);
  - *Manual position / scan*: play head held at a chosen point.
- Capture positions can be quantised to **Transients** or to a tempo **Grid**, so grains start on drum hits instead of mid-decay.
- Freeze *(unverified)*.

### Three grain-release modes (the signature feature)
| Mode | Behaviour |
|---|---|
| Classic | The general-purpose engine: Density, Size (ms, can be randomised), Pitch |
| Texture | Several streams pulled from the buffer and stacked; a Layers macro sets the relationship between size and density for ensemble-style thickening |
| Rhythmic | A step sequencer fires grains; Density is replaced by a sequencer rate (clock division) control and the visualiser by the step grid |

### Rhythmic sequencer
- Each step is silent, plays one grain, or **repeats two or four grains** within the step (ratchets).
- Adjustable pattern length, per-step subdivision, and play direction: forward, reverse, ping-pong, random.

### Other grain parameters
- Pitch with a choice "between quantization and chaos" (review wording); scale list and pitch range *(unverified)*.
- Grain direction/reverse and window shape controls *(unverified)*.
- Grain count limit *(unverified)*.

### Stereo
- A dedicated first module after the engine controls the **pan distribution of grains** (per-grain width); the later effects are ordinary stereo processors, not per-grain.

### Feedback and post-effects
- Two multi-effect slots after the pan module: reverbs, delays, distortion, modulation effects "and more" (exact list *unverified*). The manual itself calls the FX routing "a bit complicated". A feedback path into the buffer *(unverified)*.

### Modulation
- Macro controls; an advanced panel with assignable modulation sources and a separate conventional step sequencer that sets parameter values per step; a 3D grain visualiser in Classic and Texture modes.

### Sources
- https://downloads.arturia.net/products/efx-fragments/manual/efx-fragments_Manual_1_0_0_EN.pdf
- https://www.arturia.com/products/software-effects/efx-fragments/overview
- https://www.soundonsound.com/reviews/arturia-efx-fragments
- https://cdm.link/2022/03/efx-fragments-is-a-granular-processing-loaded-with-modulation-in-latest-arturia-fx-addition/
- https://splice.com/blog/how-to-use-arturia-efx-fragments/
- https://musicradar.com/reviews/arturia-efx-fragments

---

## 7. Comparison at a glance

| | Clouds | Beads | Portal | Particle 2 | Granulator III | Fragments |
|---|---|---|---|---|---|---|
| Capture | Always on, 1-8 s | Always on, 4-32 s | Live buffer | 2.5 s delay line | Sample or Capture | Live buffer, tempo-sized |
| Freeze | Yes | Yes | unverified | Yes, plus threshold | n/a | unverified |
| Max grains | 32-57 | 30 | Count per trigger | unverified | 2 (Classic) / 20 (Cloud) | unverified |
| Scheduling | Constant or random | Constant, random, clock divide, probability, gate | Density + random amount | Deterministic + one random dimension per mode | Fixed overlap or random cloud | Density, layers, or step sequencer |
| Tempo sync | External trigger | Clock, tap, divisions | Size and delay time | Tap, per-parameter divisions | LFO only | Buffer, sequencer, grid |
| Pitch quantise | Knob notches | Knob notches | Scale / interval / chord | Free / semitone / interval | Keyboard | Yes (details unverified) |
| Window | Boxcar-triangle-Hann | Square-decay-bell-reverse | Shape control | Fixed (unverified) | Asymmetric exp shape | unverified |
| Normalisation | 1/sqrt(N), smoothed | 1/sqrt(N) at birth | unknown | unknown | fixed overlap | unknown |
| Feedback | HP + soft limit | Filter + limiter/saturator per medium | Grain delay, can get loud | Yes | No | unverified |
| Post FX | Diffuser, reverb | Reverb | 2 slots of 7, compressor | None | Filters | Pan module + 2 FX slots |

---

## 8. Takeaways for Quicksilver

1. **Normalise by the square root of the overlap, not by the overlap.** Both Mutable engines use about `1/sqrt(N)` because randomised grains are uncorrelated and sum in power. Beads fixes the gain at grain birth (no pumping on running grains); Clouds rides a smoothed global gain. For Quicksilver, compute expected overlap as `density x grain length`, apply `1/sqrt(max(1, overlap))` per grain at birth, and smooth only the parameter, never a live grain.

2. **Compensate for window energy.** A Hann window carries much less energy than a rectangle. Clouds adds up to 2x make-up gain as the window gets smoother. Otherwise the Shape control doubles as an unwanted volume control.

3. **Regular, identical grains are a comb filter.** A fixed interval `T` with identical grains produces a buzz at `1/T` and its harmonics (the Clouds manual says so in as many words). Fixes, in order of subtlety: jitter the onset time by a few percent of the interval, scatter read position by a few ms, add a few cents of pitch scatter, randomise pan. Offer the buzz deliberately as a pitched "pulsar" mode rather than suffering it by accident.

4. **Draw random intervals from a bounded distribution.** Beads draws each interval from a truncated exponential (roughly 0.1x to 2x nominal). Clouds caps random triggering when the active count reaches the target. Unbounded Poisson triggering produces clumps that blow the voice budget and gaps that sound like dropouts.

5. **Tempo-tight grains need sample-accurate onsets and a short attack.** Start grains at the exact sample (Clouds uses a per-grain pre-delay inside the block, Beads a fractional-sample offset). Derive onsets from host PPQ position, not from a free-running counter, so loops and relocations stay aligned. Use an asymmetric window (attack of 1 to 3 ms, long decay): a symmetric Hann puts the energy peak half a grain late and makes synced grains feel behind the beat.

6. **Make rhythm a first-class scheduler, with probability and ratchets.** Beads' clock division (1, 2, 3, 4, 6, 8, 12, 16) plus per-tick probability, Fragments' steps that rest, fire, or repeat 2x/4x, and Particle's separate note divisions for grain size, density and delay time are the three best ideas here. For "bubbly, rhythmic" clouds: a synced grid, per-step probability, ratchet count, and grain length expressed as a fraction of the step.

7. **Lock size to interval when you want constant texture.** Portal's ratio lock and Clouds' deterministic mode both keep overlap constant while rate changes. Expose "overlap" as the musical control in synced modes and derive size from it.

8. **Quantise the random pitch, not just the base pitch.** Portal quantises scatter to a scale/interval/chord; Particle's random pitch lands on fifths, fourths and octaves; Clouds and Beads put notches on the knob. Unquantised scatter of +/-24 semitones (Beads) is only good for noise. Draw a random scale degree, then optionally add a few cents of detune.

9. **Latch parameters at grain birth.** Every engine surveyed samples position, pitch, size and shape once when the grain starts. Knob moves then leave a trail of differing grains with no zipper noise, and no per-sample parameter smoothing is needed inside the grain. Glide, if wanted, should be a per-grain pitch ramp chosen at birth (a downward ramp gives the "droplet" sound; none of the five does this, so it is a real differentiator).

10. **Deal with aliasing explicitly; the hardware units do not.** Neither Clouds nor Beads filters pitched-up grains; they rely on cubic (Hermite) interpolation, a +24 semitone ceiling and a band-limited record path. A plugin at 44.1 kHz with bright input will alias at +12 and above. Options: keep one or two pre-filtered (half-band) copies of the buffer and read from the one matching the pitch ratio, or oversample the grain read. Hermite is the sensible minimum interpolator.

11. **Guard the write head.** Beads trims grain length and start delay at birth so the read head can never cross the write head, and fades reads within a 256-sample zone next to it. Pitched-up grains near "now" are where this bites. Fade writes in and out on freeze as Clouds does.

12. **Feedback needs three things: DC/low-cut, tone, and a nonlinearity.** Clouds high-passes (20 to 120 Hz, rising with amount) and soft-limits; Beads DC-blocks, low-passes and then limits or saturates depending on character, and allows loop gain above 1 because of it. Portal's own manual warns its feedback can get very loud. Take feedback before the reverb, and scale it by the same overlap normalisation as the output.

13. **Steal voices gently.** Beads orders grains by remaining time and gives the ones nearest to finishing a 5 ms or 100 ms fade when a new grain needs a slot. Never cut a grain instantly. Enforce a minimum release (Beads: 10 ms) even on the "square" window setting, and a minimum attack of about 0.5 ms.

14. **Tie stereo width to randomness, and decorrelate more than pan.** Beads scales pan scatter by the total randomisation in the patch, so tight rhythmic settings stay centred and punchy while chaotic ones bloom. Granulator III widens by detuning left against right. Portal offsets read position between concurrent grains. Combining small per-channel position and pitch offsets with equal-power pan gives width that survives mono better than pan alone.

15. **One gesture should cross regimes.** Clouds' bipolar density (regular one way, random the other, silence in the middle), Beads' size knob that runs reverse grains, forward grains, then a clean delay with a 1.5 s crossfade, Portal's XY pad over two many-target macros, and Fragments' three named modes all hide engine complexity behind one control. Quicksilver should have a single morph axis (for example "droplets, stream, pool": sparse synced blips, dense cloud, smeared delay) with crossfaded engine changes and hysteresis at the boundaries.
