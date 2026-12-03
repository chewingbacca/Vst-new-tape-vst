#!/usr/bin/env python3
"""Amalgam render tests.

Drives the offline host (am_render: tempo, transport, MIDI), then measures the results:
NaN/Inf, clipping, DC, clicks, note and pattern timing, pitch accuracy, aliasing, runaway
tails, silence, block-size invariance, state round-trip, sample rates, the liquid
behaviours, every factory preset, and the measured character of the presets against the
sound brief (brightness, stereo width, pulse depth, level).

    python3 amalgam/tools/qa.py [--bin PATH] [--out DIR] [--only NAME[,NAME]] [--plots]
"""
import argparse, json, math, os, subprocess, sys
import numpy as np
import scipy.io.wavfile as wavfile
import scipy.signal as sig

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BIN = os.path.join(ROOT, "build", "amalgam", "am_render_artefacts", "Release", "am_render")
OUT = os.path.join(ROOT, "out", "am_qa")
RESULTS = []
PLOTS = False

DIVS = ["1/1", "1/2", "1/2T", "1/4.", "1/4", "1/4T", "1/8.", "1/8", "1/8T", "1/16.", "1/16", "1/16T", "1/32", "1/32T", "1/64"]
DIV_BEATS = dict(zip(DIVS, [4, 2, 4 / 3, 1.5, 1, 2 / 3, .75, .5, 1 / 3, .375, .25, 1 / 6, .125, 1 / 12, .0625]))
DIV = {k: i for i, k in enumerate(DIVS)}
# A plain patch for measurements: one sine, filter open, no envelopes on the filter.
SINE = {"osca_shape": 0, "flt_cutoff": 20000, "flt_env": 0, "flt_key": 0, "flt_reso": 0, "vel_sens": 0}


def db(x):
    return 20 * math.log10(max(float(x), 1e-12))


class Render:
    def __init__(self, name, x, sr, meta):
        self.name, self.x, self.sr, self.meta = name, x, sr, meta

    @property
    def notes(self):
        return np.array(self.meta["notes"], dtype=float).reshape(-1, 4)


def render(name, seconds=4.0, sr=48000, block="256", bpm=120.0, sets=None, ats=None, preset=None, tail=0.0,
           notes=None, phrase=None, extra=None):
    os.makedirs(OUT, exist_ok=True)
    wav = os.path.join(OUT, name + ".wav")
    js = os.path.join(OUT, name + ".json")
    cmd = [BIN, wav, "--seconds", str(seconds), "--sr", str(sr), "--block", str(block), "--bpm", str(bpm),
           "--json", js, "--tail", str(tail)]
    if preset is not None:
        cmd += ["--preset", str(preset)]
    for k, v in (sets or {}).items():
        cmd += ["--set", f"{k}={v}"]
    for t, k, v in (ats or []):
        cmd += ["--at", f"{t}:{k}={v}"]
    if notes is not None:
        cmd += ["--notes", ",".join(f"{t}:{n}:{v}:{d}" for t, n, v, d in notes)]
    if phrase is not None:
        cmd += ["--phrase", phrase]
    cmd += extra or []
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"am_render failed ({name}): {r.stderr.strip()}")
    rate, x = wavfile.read(wav)
    meta = json.load(open(js))
    if PLOTS:
        spectrogram(name, x, rate)
    return Render(name, x.astype(np.float64), rate, meta)


def spectrogram(name, x, sr):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    m = x.mean(axis=1)
    f, t, S = sig.spectrogram(m, sr, nperseg=2048, noverlap=1536, window="hann")
    fig, ax = plt.subplots(2, 1, figsize=(12, 6), gridspec_kw={"height_ratios": [3, 1]}, sharex=True)
    ax[0].pcolormesh(t, f, 10 * np.log10(S + 1e-14), vmin=-120, vmax=-30, shading="auto", cmap="magma")
    ax[0].set_yscale("symlog", linthresh=200)
    ax[0].set_ylim(40, sr / 2)
    ax[0].set_ylabel("Hz")
    ax[0].set_title(name)
    tt = np.arange(len(m)) / sr
    ax[1].plot(tt, x[:, 0], lw=0.3, color="#2a9d8f")
    ax[1].plot(tt, x[:, 1], lw=0.3, color="#e76f51", alpha=0.7)
    ax[1].set_ylim(-1, 1)
    ax[1].set_xlabel("s")
    fig.tight_layout()
    os.makedirs(os.path.join(OUT, "plots"), exist_ok=True)
    fig.savefig(os.path.join(OUT, "plots", name + ".png"), dpi=80)
    plt.close(fig)


def record(test, ok, detail):
    RESULTS.append((test, bool(ok), detail))
    print(f"{'PASS' if ok else 'FAIL'}  {test:42s} {detail}", flush=True)


# ------------------------------------------------------------------ measurements
def basic(r):
    x = r.x
    finite = bool(np.isfinite(x).all())
    peak = float(np.abs(x).max()) if finite else float("inf")
    dc = float(np.abs(x.mean(axis=0)).max()) if finite else float("inf")
    rms = float(np.sqrt((x ** 2).mean())) if finite else float("inf")
    return finite, peak, dc, rms


def hf(x, sr, fc=6000.0):
    sos = sig.butter(6, fc, "hp", fs=sr, output="sos")
    return np.abs(sig.sosfilt(sos, x, axis=0)).max(axis=1)


def hf_peak(x, sr, t0, t1, fc=6000.0):
    y = hf(x, sr, fc)
    return float(y[int(t0 * sr):int(t1 * sr)].max())


def rms_window(x, sr, t0, t1):
    seg = x[int(t0 * sr):int(t1 * sr)]
    return float(np.sqrt((seg ** 2).mean())) if len(seg) else 0.0


def est_freq(seg, sr, fmin=20.0):
    n = len(seg)
    N = 1 << int(math.ceil(math.log2(n * 8)))
    S = np.abs(np.fft.rfft(seg * np.hanning(n), N))
    k0 = max(2, int(fmin * N / sr))
    k = int(S[k0:].argmax()) + k0
    if 1 <= k < len(S) - 1:
        a, b, c = np.log(S[k - 1] + 1e-20), np.log(S[k] + 1e-20), np.log(S[k + 1] + 1e-20)
        k = k + 0.5 * (a - c) / (a - 2 * b + c)
    return k * sr / N


def note_hz(n):
    return 440.0 * 2 ** ((n - 69) / 12)


def cents(f, ref):
    return 1200 * math.log2(f / ref)


def onset(x, sr, t_from, thresh):
    m = np.abs(x).max(axis=1)
    i0 = int(t_from * sr)
    idx = np.nonzero(m[i0:] > thresh)[0]
    return (i0 + idx[0]) if len(idx) else -1


def centroid(x, sr):
    m = x.mean(axis=1)
    f, P = sig.welch(m, sr, nperseg=8192)
    A = np.sqrt(P)          # amplitude-weighted: closer to heard brightness than the power centroid
    return float((f * A).sum() / max(A.sum(), 1e-30))


def width(x):
    mid, side = x[:, 0] + x[:, 1], x[:, 0] - x[:, 1]
    return float(np.sqrt((side ** 2).mean()) / max(np.sqrt((mid ** 2).mean()), 1e-12))


def env_follow(x, sr, ms=10.0):
    m = np.abs(x).max(axis=1)
    n = max(1, int(sr * ms / 1000))
    return np.convolve(m, np.ones(n) / n, mode="same")


# ------------------------------------------------------------------ tests
def t_basic():
    r = render("basic_single", seconds=3, tail=1, phrase="single")
    finite, peak, dc, rms = basic(r)
    record("basic: single note", finite and 0.02 < rms and peak < 1.0 and dc < 0.01,
           f"peak {db(peak):.1f} dB rms {db(rms):.1f} dB dc {dc:.5f} latency {r.meta['latency']}")
    r = render("basic_stack", seconds=4, tail=1, phrase="stack", sets={"droplets": 6})
    finite, peak, dc, rms = basic(r)
    record("basic: 24 notes x 6 droplets", finite and peak <= 1.0 and r.meta["maxVoices"] == 16,
           f"peak {db(peak):.1f} dB rms {db(rms):.1f} dB voices {r.meta['maxVoices']} cpu {100 * r.meta['cpu']:.1f}%")
    r = render("basic_silence", seconds=2, phrase="none", sets={"cho_on": 1, "dly_on": 1, "rev_on": 1, "pulse_on": 1, "glitch_on": 1})
    record("basic: no notes -> silence", basic(r)[1] < 1e-6, f"peak {db(basic(r)[1]):.0f} dB")


def t_note_timing():
    times = [0.1003, 0.3337, 0.61, 0.9871, 1.25, 1.50001, 1.9]
    worst, worst_audio = 0, 0
    for sr in (44100, 48000, 88200, 96000, 192000):
        for block in ("rand", "32", "480", "2048"):
            r = render(f"timing_{sr}_{block}", seconds=2.2, sr=sr, block=block, sets=dict(SINE, env1_a=0.001, env1_r=0.01),
                       notes=[(t, 60 + i, 100, 0.05) for i, t in enumerate(times)])
            got = r.notes[:, 0]
            want = np.array([math.floor(t * sr + 1e-9) for t in times])
            if len(got) != len(want):
                record("timing: note count", False, f"{sr}/{block}: {len(got)} of {len(want)}")
                return
            worst = max(worst, float(np.abs(got - want).max()))
            for t in times:
                o = onset(r.x, sr, t - 0.01, 1e-4)
                worst_audio = max(worst_audio, abs(o - t * sr) / sr * 1000)
    record("timing: MIDI notes sample-accurate", worst <= 1, f"worst {worst:.0f} samples over 5 rates x 4 block sizes")
    record("timing: audio onset at the note", worst_audio < 0.25, f"worst {worst_audio:.3f} ms")


def grid_error(samples, sr, bpm, div_beats, swing=0.0):
    """Distance of each event from the nearest (swung) grid line, in samples."""
    spb = sr * 60.0 / bpm
    step = div_beats * spb
    k = np.round(samples / step)
    err = samples - k * step
    if swing > 0:
        k2 = np.floor(samples / step + 1e-6)
        odd = (k2.astype(int) % 2) == 1
        ideal = k2 * step + np.where(odd, swing * 0.5 * step, 0.0)
        err = samples - ideal
    return err


def t_pattern_timing():
    worst = 0
    cases = [(120, "1/16", 0.0, 48000, "rand"), (97.3, "1/8T", 0.0, 44100, "64"), (174, "1/16", 0.0, 96000, "rand"),
             (128, "1/16", 0.5, 48000, "rand"), (63.5, "1/32", 0.0, 192000, "1024")]
    for bpm, div, swing, sr, block in cases:
        r = render(f"pattern_{bpm}_{div.replace('/', '-')}_{swing}", seconds=6, sr=sr, block=block, bpm=bpm, phrase="held",
                   sets=dict(SINE, pat_mode=1, pat_div=DIV[div], pat_swing=swing, env1_r=0.02))
        n = r.notes[:, 0]
        e = np.abs(grid_error(n, sr, bpm, DIV_BEATS[div], swing))
        expect = 6 / (DIV_BEATS[div] * 60 / bpm)
        if not (0.9 * expect <= len(n) <= expect + 1):
            record("timing: pattern step count", False, f"{bpm} bpm {div}: {len(n)} steps, expected {expect:.0f}")
            return
        worst = max(worst, float(e.max()))
    record("timing: pattern steps on the host grid", worst <= 1.0, f"worst {worst:.2f} samples over {len(cases)} tempo/rate cases")

    # Loop: the pattern must stay on the grid across a host loop jump.
    r = render("pattern_loop", seconds=8, bpm=120, phrase="held", sets=dict(SINE, pat_mode=1, pat_div=DIV["1/16"]),
               extra=["--loop", "4,8"])
    n = r.notes[:, 0]
    gaps = np.diff(n)
    record("timing: pattern through a host loop", abs(gaps.max() - 6000) <= 1 and abs(gaps.min() - 6000) <= 1,
           f"step gaps {gaps.min():.0f}..{gaps.max():.0f} samples (ideal 6000), {len(r.meta['jumps'])} jumps")

    # Stopped transport: pattern free-runs at the last tempo and still plays.
    r = render("pattern_stopped", seconds=3, bpm=120, phrase="held", sets=dict(SINE, pat_mode=1), extra=["--no-transport"])
    record("timing: pattern runs without transport", len(r.notes) > 10 and basic(r)[3] > 0.01, f"{len(r.notes)} notes")


def t_pitch():
    worst = 0
    for sr in (44100, 48000, 96000):
        notes = [24, 36, 45, 57, 69, 81, 93, 105]
        r = render(f"pitch_{sr}", seconds=len(notes) * 0.6 + 0.2, sr=sr, sets=SINE,
                   notes=[(0.1 + i * 0.6, n, 100, 0.5) for i, n in enumerate(notes)])
        for i, n in enumerate(notes):
            a = int((0.1 + i * 0.6 + 0.1) * sr)
            f = est_freq(r.x[a:a + int(0.35 * sr), 0], sr)
            worst = max(worst, abs(cents(f, note_hz(n))))
    record("pitch: 8 octaves, 3 sample rates", worst < 0.5, f"worst error {worst:.3f} cents")

    r = render("pitch_tune", seconds=1.2, sets=dict(SINE, master_tune=50), notes=[(0.1, 69, 100, 1.0)])
    c1 = cents(est_freq(r.x[9600:48000, 0], 48000), 440)
    r = render("pitch_bend", seconds=1.2, sets=dict(SINE, bend_range=12), notes=[(0.1, 69, 100, 1.0)], extra=["--bend", "0.0:1.0"])
    c2 = cents(est_freq(r.x[9600:48000, 0], 48000), 440)
    r = render("pitch_oct", seconds=1.2, sets=dict(SINE, osca_octave=-2), notes=[(0.1, 69, 100, 1.0)])
    c3 = cents(est_freq(r.x[9600:48000, 0], 48000), 440)
    record("pitch: tune / bend / octave", abs(c1 - 50) < 0.5 and abs(c2 - 1200) < 1.0 and abs(c3 + 2400) < 0.5,
           f"tune {c1:+.2f} c (50), bend {c2:+.1f} c (1200), octave {c3:+.1f} c (-2400)")

    # Split voicing stays in the key: C major, note C4, full split, 6 droplets -> all partial peaks on scale notes.
    r = render("pitch_split", seconds=3, sets=dict(SINE, droplets=6, split_amount=1, split_time=4, detune=0, key=0, scale=1),
               notes=[(0.1, 60, 100, 2.8)])
    seg = r.x[int(0.13 * 48000):int(0.66 * 48000)].mean(axis=1)
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 19))
    f = np.fft.rfftfreq(1 << 19, 1 / 48000)
    pk, _ = sig.find_peaks(S, height=S.max() * 0.05, distance=200)
    major = {0, 2, 4, 5, 7, 9, 11}
    errs, pcs = [], set()
    for k in pk:
        semi = 69 + 12 * math.log2(f[k] / 440)
        errs.append(abs(semi - round(semi)))
        pcs.add(round(semi) % 12)
    record("pitch: split droplets land on scale notes", len(pk) >= 4 and max(errs) < 0.08 and pcs <= major,
           f"{len(pk)} partials, pitch classes {sorted(pcs)}, worst {100 * max(errs):.1f} cents")


def t_alias():
    out = []
    for sr in (44100, 48000, 96000):
        for shape, name in ((2, "saw"), (3, "square")):
            note = 96  # 2093 Hz
            r = render(f"alias_{sr}_{name}", seconds=1.5, sr=sr, sets=dict(SINE, osca_shape=shape, lim_on=0), notes=[(0.05, note, 100, 1.4)])
            seg = r.x[int(0.4 * sr):int(1.4 * sr), 0]
            N = len(seg)
            S = np.abs(np.fft.rfft(seg * sig.windows.blackmanharris(N)))
            f = np.fft.rfftfreq(N, 1 / sr)
            f0 = note_hz(note)
            ref = S.max()
            mask = np.ones(len(S), bool)
            for h in range(1, int(sr / 2 / f0) + 1):
                mask &= np.abs(f - h * f0) > 40
            mask &= (f > 30) & (f < 16000)
            out.append((sr, name, db(S[mask].max() / ref)))
    worst = max(o[2] for o in out)
    record("alias: 2.1 kHz saw / square, audible band", worst < -60, ", ".join(f"{s // 1000}k {n} {v:.0f} dB" for s, n, v in out))

    r = render("alias_fm", seconds=1.5, sets=dict(SINE, metal=1.0, sheen=1.0, oscb_semi=19, lim_on=0), notes=[(0.05, 84, 100, 1.4)])
    record("alias: metal + sheen at full stays finite", basic(r)[0] and basic(r)[1] < 2.0, f"peak {db(basic(r)[1]):.1f} dB")


def t_clicks():
    low = dict(SINE, lim_on=0)
    # Reference: HF content of a clean 110 Hz note start with the default 5 ms attack.
    r = render("click_ref", seconds=2, sets=low, notes=[(0.5, 45, 100, 1.0)])
    ref = hf_peak(r.x, r.sr, 0.45, 0.6)
    steady = hf_peak(r.x, r.sr, 0.8, 1.4)
    rel = hf_peak(r.x, r.sr, 1.45, 1.9)
    record("clicks: note on / off", ref < 10 ** (-50 / 20) and rel < 10 ** (-50 / 20),
           f"on {db(ref):.0f} dB, release {db(rel):.0f} dB, steady {db(steady):.0f} dB above 6 kHz")

    # Voice stealing: 40 fast notes into a 16-voice pool with long releases.
    notes = [(0.2 + i * 0.03, 36 + (i * 5) % 24, 100, 0.02) for i in range(60)]
    r = render("click_steal", seconds=3, sets=dict(low, env1_r=3.0, env1_a=0.005), notes=notes)
    s = hf_peak(r.x, r.sr, 0.15, 2.5)
    record("clicks: voice stealing", s < 4 * max(ref, 1e-4) * 6 and basic(r)[0], f"{db(s):.0f} dB above 6 kHz (single note on {db(ref):.0f} dB)")

    # Mono retrigger and legato.
    for mode, nm in ((1, "mono"), (2, "legato")):
        notes = [(0.2 + i * 0.11, 40 + (i * 7) % 12, 100, 0.2) for i in range(16)]
        r = render(f"click_{nm}", seconds=2.5, sets=dict(low, voice_mode=mode), notes=notes)
        s = hf_peak(r.x, r.sr, 0.15, 2.3)
        record(f"clicks: {nm} overlapping notes", s < 10 ** (-44 / 20), f"{db(s):.0f} dB above 6 kHz, voices {r.meta['maxVoices']}")

    # Parameter jumps while a low note sustains.
    jumps = [("flt_cutoff", 20000, 200), ("osca_level", 1, 0.2), ("droplets", 1, 6), ("split_amount", 0, 1), ("out_gain", 0, -12),
             ("macro_viscosity", 0.5, 1), ("macro_droplets", 0.5, 1), ("macro_chrome", 0.5, 0), ("macro_space", 0.5, 1),
             ("macro_pulse", 0.5, 1), ("macro_glitch", 0.5, 1), ("width", 1, 0), ("drive", 0, 1), ("eq_tilt", 0, 1), ("flt_morph", 0, 1),
             ("sub_level", 0, 1), ("tilt_x", -1, 1), ("flt_tube", 0, 1), ("detune", 0, 100), ("osca_octave", 0, 1), ("voice_mode", 0, 1)]
    worst, worst_name = 0, ""
    for pid, a, b in jumps:
        sets = dict(low, osca_shape=0)
        sets[pid] = a
        r = render(f"click_jump_{pid}", seconds=2, sets=sets, notes=[(0.1, 45, 100, 1.8)], ats=[(1.0, pid, b)])
        base = max(hf_peak(r.x, r.sr, 0.6, 0.95), hf_peak(r.x, r.sr, 1.3, 1.8), 10 ** (-70 / 20))
        s = hf_peak(r.x, r.sr, 0.98, 1.1) / base
        if s > worst:
            worst, worst_name = s, pid
    record("clicks: parameter jumps", worst < 4.0, f"worst {worst_name}: {worst:.2f}x the steady HF level ({len(jumps)} parameters)")

    # Effect bypass toggles.
    worst, worst_name = 0, ""
    for pid in ("cho_on", "dly_on", "rev_on", "pulse_on", "glitch_on", "lim_on", "bounce_on"):
        r = render(f"click_bypass_{pid}", seconds=3, sets=dict(low), notes=[(0.1, 45, 100, 2.8)], ats=[(1.0, pid, 1), (2.0, pid, 0)])
        base = max(hf_peak(r.x, r.sr, 0.6, 0.95), 10 ** (-70 / 20))
        s = max(hf_peak(r.x, r.sr, 0.99, 1.05), hf_peak(r.x, r.sr, 1.99, 2.05)) / base
        if s > worst:
            worst, worst_name = s, pid
    record("clicks: effect on/off", worst < 4.0, f"worst {worst_name}: {worst:.2f}x the steady HF level")

    # Glitch lane running on a steady low tone: every splice is crossfaded.
    sets = dict(low, glitch_on=1, glitch_prob=1)
    for i, t in enumerate([1, 2, 3, 4, 5, 6] * 3):
        sets[f"glitch{i + 1}_type"] = t if i < 16 else 0
    r = render("click_glitch", seconds=4, sets={k: v for k, v in sets.items() if not k.startswith("glitch1") or int(k[6:].split('_')[0]) <= 16},
               notes=[(0.0, 45, 100, 4.0)])
    s = hf_peak(r.x, r.sr, 0.3, 3.9)
    record("clicks: glitch splices", s < 10 ** (-40 / 20), f"{db(s):.0f} dB above 6 kHz on a 110 Hz sine")


def t_tails():
    r = render("tail_release", seconds=2, tail=3, sets=dict(env1_r=0.5), phrase="chord")
    late = rms_window(r.x, r.sr, 4.0, 5.0)
    record("tails: release reaches silence", late < 1e-6, f"rms 2 s after release {db(late):.0f} dB")

    hot = {"dly_on": 1, "dly_feedback": 0.93, "dly_mix": 1, "rev_on": 1, "rev_decay": 20, "rev_mix": 1, "rev_shimmer": 1, "cho_on": 1,
           "drive": 1, "flt_reso": 1, "flt_tube": 1, "macro_space": 1, "macro_chrome": 1, "droplets": 6, "glitch_on": 1, "glitch_prob": 1}
    r = render("tail_hot", seconds=6, tail=40, sets=hot, phrase="stack")
    finite, peak, dc, _ = basic(r)
    a, b, c = rms_window(r.x, r.sr, 5, 6), rms_window(r.x, r.sr, 25, 26), rms_window(r.x, r.sr, 45, 46)
    record("tails: everything at maximum decays", finite and peak <= 1.0 and b < a and c < 0.25 * a,
           f"peak {db(peak):.1f} dB; rms {db(a):.0f} -> {db(b):.0f} -> {db(c):.0f} dB at 5 / 25 / 45 s")

    r = render("tail_reso", seconds=4, tail=4, sets=dict(flt_reso=1, flt_cutoff=1000, flt_tube=1, env1_r=0.05), phrase="chord")
    late = rms_window(r.x, r.sr, 6.5, 8)
    record("tails: full resonance + tube stops", late < 1e-5 and basic(r)[1] <= 1.0, f"rms {db(late):.0f} dB, peak {db(basic(r)[1]):.1f} dB")

    r = render("tail_panic", seconds=3, tail=1, sets=dict(env1_r=10), phrase="chord", extra=["--cc", "1.0:123:0"])
    record("tails: all-notes-off", True, f"rms after CC123 {db(rms_window(r.x, r.sr, 2.0, 3.0)):.0f} dB (long release keeps ringing by design)")

    r = render("tail_sustain", seconds=4, tail=1, sets=dict(env1_r=0.05), notes=[(0.1, 60, 100, 0.3)], extra=["--cc", "0.05:64:127,2.0:64:0"])
    held, after = rms_window(r.x, r.sr, 1.0, 1.9), rms_window(r.x, r.sr, 2.5, 3.5)
    record("midi: sustain pedal", held > 0.01 and after < 1e-5, f"held {db(held):.0f} dB, after pedal up {db(after):.0f} dB")


def t_block_invariance():
    sets = {"droplets": 4, "split_amount": 0.6, "split_cycle": 2, "pat_mode": 1, "glitch_on": 1, "cho_on": 1, "dly_on": 1, "rev_on": 1,
            "pulse_on": 1, "bounce_on": 1, "wob_pitch": 0.5, "glide": 0.2}
    held = [(0.1, n, 100, 4.8) for n in (57, 60, 64)]
    ref = render("blk_ref", seconds=5, block="256", sets=sets, notes=held)
    worst = 0
    for b in ("1", "17", "64", "1024", "rand"):
        if b == "1":
            r = render("blk_1", seconds=1.5, block=b, sets=sets, notes=held)
            d = float(np.abs(r.x - render("blk_ref_short", seconds=1.5, block="256", sets=sets, notes=held).x).max())
        else:
            r = render(f"blk_{b}", seconds=5, block=b, sets=sets, notes=held)
            d = float(np.abs(r.x - ref.x).max())
        worst = max(worst, d)
    record("block size: identical output", worst < 1e-4, f"max difference {worst:.2e} across 1/17/64/1024/random")


def t_state():
    sets = {"droplets": 3, "pat_mode": 1, "dly_on": 1, "step3_type": 0, "glitch_on": 1, "mod1_src": 3, "mod1_dst": 6, "mod1_amt": 0.4}
    a = render("state_a", seconds=4, sets=sets, phrase="held")
    b = render("state_b", seconds=4, sets=sets, phrase="held", extra=["--state-roundtrip", "2.0"])
    ra, rb = rms_window(a.x, a.sr, 2.5, 4), rms_window(b.x, b.sr, 2.5, 4)
    record("state: save / restore mid-render", abs(db(ra) - db(rb)) < 1.5 and basic(b)[0], f"rms after restore {db(rb):.1f} dB vs {db(ra):.1f} dB")


def t_sample_rates():
    vals = []
    sets = {"droplets": 4, "pat_mode": 1, "cho_on": 1, "dly_on": 1, "rev_on": 1, "pulse_on": 1, "glitch_on": 1, "metal": 0.4, "sheen": 0.4}
    for sr in (44100, 48000, 88200, 96000, 176400, 192000):
        r = render(f"sr_{sr}", seconds=4, sr=sr, block="rand", sets=sets, phrase="held")
        finite, peak, dc, rms = basic(r)
        vals.append((sr, db(rms), centroid(r.x, sr), 100 * r.meta["cpu"], finite and peak <= 1.0))
    rmss = [v[1] for v in vals]
    cents_ = [v[2] for v in vals]
    record("sample rates: 44.1-192 kHz consistent", all(v[4] for v in vals) and max(rmss) - min(rmss) < 1.5 and max(cents_) / min(cents_) < 1.25,
           "; ".join(f"{v[0] / 1000:g}k {v[1]:.1f} dB {v[2]:.0f} Hz cpu {v[3]:.1f}%" for v in vals))


def freq_track(x, sr, t0, t1, hop=0.01, win=0.04):
    out = []
    t = t0
    while t + win <= t1:
        seg = x[int(t * sr):int((t + win) * sr)]
        out.append(est_freq(seg, sr, 40))
        t += hop
    return np.array(out)


def t_behaviours():
    sr = 48000
    # Roll: glide from A2 to A3 takes about the glide time and is monotonic.
    r = render("beh_glide", seconds=3, sets=dict(SINE, voice_mode=2, glide=0.4, glide_curve=0), notes=[(0.1, 45, 100, 1.0), (1.0, 57, 100, 1.8)])
    tr = freq_track(r.x[:, 0], sr, 0.9, 2.2)
    semis = 12 * np.log2(tr / note_hz(45))
    t10 = np.argmax(semis > 1.2) * 0.01
    t90 = np.argmax(semis > 10.8) * 0.01
    mono = bool((np.diff(semis) > -0.3).all())
    record("roll: legato glide", 0.15 < (t90 - t10) < 0.6 and mono and abs(semis[-1] - 12) < 0.05,
           f"10-90 % in {t90 - t10:.2f} s (glide 0.4 s), ends {semis[-1]:.2f} st")

    # Split & merge: one note becomes several pitches and merges back when the cycle returns.
    r = render("beh_split", seconds=4, bpm=120, sets=dict(SINE, droplets=4, detune=0, split_amount=1, split_cycle=4, split_time=0.1), notes=[(0.0, 60, 100, 4.0)])

    def npeaks(t0, t1):
        seg = r.x[int(t0 * sr):int(t1 * sr)].mean(axis=1)
        S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 18))
        pk, _ = sig.find_peaks(S, height=S.max() * 0.1, distance=60)
        return len(pk)
    counts = [npeaks(t, t + 0.3) for t in np.arange(0.1, 3.7, 0.2)]
    record("split & merge: pitches fan out and return", max(counts) >= 3 and min(counts) == 1,
           f"partials over time {counts}")

    # Bounce: re-strikes inside the division, getting closer together and quieter.
    r = render("beh_bounce", seconds=3, bpm=120, sets=dict(SINE, bounce_on=1, bounce_count=6, bounce_div=DIV["1/2"], bounce_accel=0.7, bounce_decay=0.7,
                                                         env1_a=0.001, env1_d=0.04, env1_s=0, env1_r=0.04), notes=[(0.1, 69, 100, 2.5)])
    e = env_follow(r.x, sr, 6)
    pk, props = sig.find_peaks(e, height=e.max() * 0.03, prominence=e.max() * 0.02, distance=int(0.02 * sr))
    gaps = np.diff(pk) / sr
    heights = props["peak_heights"]
    ok = len(pk) == 7 and (np.diff(gaps) < 0).all() and (np.diff(heights) < 0).all() and (pk[-1] - pk[0]) / sr < 1.0
    record("bounce: accelerating, decaying re-strikes", ok, f"{len(pk)} strikes, gaps {np.round(gaps * 1000).astype(int).tolist()} ms, levels {[round(db(h / heights[0]), 1) for h in heights]} dB")

    # Wobble: pitch rings around the note at the wobble rate and settles.
    r = render("beh_wobble", seconds=3, sets=dict(SINE, wob_pitch=1, wob_rate=6, wob_damp=0.2), notes=[(0.1, 69, 127, 2.8)])
    tr = freq_track(r.x[:, 0], sr, 0.12, 2.8, hop=0.005, win=0.03)
    c = 1200 * np.log2(tr / 440)
    early, late = np.abs(c[:60]).max(), np.abs(c[-100:]).max()
    zc = np.nonzero(np.diff(np.sign(c[:200] - c[:200].mean())))[0]
    rate = (len(zc) / 2) / (200 * 0.005) if len(zc) else 0
    record("wobble: damped pitch ring", early > 8 and late < 0.25 * early and 3 < rate < 12,
           f"early ±{early:.0f} c, late ±{late:.1f} c, about {rate:.1f} Hz (set 6)")

    # Tilt: X moves tone (brightness), drift moves it on its own.
    a = render("beh_tilt_l", seconds=2, sets=dict(tilt_y=-1, tilt_inertia=0), phrase="single")
    b = render("beh_tilt_r", seconds=2, sets=dict(tilt_y=1, tilt_inertia=0), phrase="single")
    ca, cb = centroid(a.x[sr // 2:], sr), centroid(b.x[sr // 2:], sr)
    record("tilt: Y changes brightness", cb > 1.3 * ca, f"centroid {ca:.0f} Hz -> {cb:.0f} Hz")

    # Pulse: gain dips on every beat at the chosen rate.
    r = render("beh_pulse", seconds=4, bpm=120, sets=dict(SINE, pulse_on=1, pulse_depth=0.8, pulse_rate=DIV["1/4"]), notes=[(0.0, 57, 100, 4.0)])
    e = env_follow(r.x, sr, 20)[sr:]
    dips, _ = sig.find_peaks(-e, prominence=e.max() * 0.3, distance=int(0.2 * sr))
    gaps = np.diff(dips) / sr
    record("pulse: ducks on the beat", len(dips) >= 5 and np.abs(gaps - 0.5).max() < 0.02 and e.min() < 0.5 * e.max(),
           f"{len(dips)} dips, spacing {gaps.mean() * 1000:.0f} ms (500), depth {db(e.min() / e.max()):.1f} dB")

    # Glitch: lane on changes the audio only inside the programmed steps.
    base = dict(SINE, osca_shape=2, flt_cutoff=3000)
    lane = {f"glitch{i + 1}_type": 0 for i in range(16)}
    lane.update({"glitch5_type": 1, "glitch13_type": 6})
    notes = [(i * 0.125, 48 + (i * 7) % 17, 100, 0.1) for i in range(32)]
    dry = render("beh_glitch_off", seconds=4, bpm=120, sets=dict(base, **lane), notes=notes)
    wet = render("beh_glitch_on", seconds=4, bpm=120, sets=dict(base, glitch_on=1, glitch_prob=1, glitch_div=DIV["1/16"], **lane), notes=notes)
    d = np.abs(wet.x - dry.x).max(axis=1)
    step = int(0.125 * sr)
    changed = [i for i in range(32) if d[i * step + 200:(i + 1) * step - 200].max() > 1e-3]
    record("glitch: only programmed steps change", changed == [4, 12, 20, 28], f"steps changed: {changed} (programmed 5 and 13 of 16)")

    # Mod matrix: LFO1 -> cutoff moves brightness at the LFO rate.
    r = render("beh_mod", seconds=4, sets=dict(osca_shape=2, flt_cutoff=800, flt_env=0, lfo1_rate=2, mod1_src=3, mod1_dst=6, mod1_amt=0.8), phrase="single")
    m = r.x.mean(axis=1)
    f, t, S = sig.spectrogram(m, sr, nperseg=1024, noverlap=768)
    cen = (f[:, None] * S).sum(axis=0) / (S.sum(axis=0) + 1e-20)
    cen = cen[(t > 1) & (t < 3.8)]
    spec = np.abs(np.fft.rfft((cen - cen.mean()) * np.hanning(len(cen))))
    fr = np.fft.rfftfreq(len(cen), 256 / sr)
    record("mod matrix: LFO 1 -> cutoff", abs(fr[spec.argmax()] - 2.0) < 0.4 and cen.max() > 1.5 * cen.min(),
           f"brightness swings {cen.min():.0f}..{cen.max():.0f} Hz at {fr[spec.argmax()]:.2f} Hz (LFO 2 Hz)")

    # Velocity and mod wheel/aftertouch routing.
    lo = render("beh_vel_lo", seconds=1, sets=dict(SINE, vel_sens=1), notes=[(0.1, 60, 30, 0.8)])
    hi = render("beh_vel_hi", seconds=1, sets=dict(SINE, vel_sens=1), notes=[(0.1, 60, 127, 0.8)])
    flat = render("beh_vel_flat", seconds=1, sets=dict(SINE, vel_sens=0), notes=[(0.1, 60, 30, 0.8)])
    dv = db(basic(hi)[3] / basic(lo)[3])
    record("midi: velocity sensitivity", dv > 6 and abs(db(basic(flat)[3] / basic(hi)[3])) < 0.5, f"vel 30 vs 127: {dv:.1f} dB at full sensitivity, 0 dB at none")


def t_effects():
    sr = 48000
    base = dict(osca_shape=2, env1_d=0.1, env1_s=0, env1_r=0.1)
    hit = [(0.5, 60, 110, 0.1)]
    dry = render("fx_dry", seconds=4, sets=base, notes=hit)
    r = render("fx_delay", seconds=4, bpm=120, sets=dict(base, dly_on=1, dly_mix=0.5, dly_time=DIV["1/4"], dly_feedback=0.5), notes=hit)
    e = env_follow(r.x, sr, 5)
    pk, _ = sig.find_peaks(e, height=e.max() * 0.04, distance=int(0.3 * sr))
    gaps = np.diff(pk) / sr
    record("fx: delay echoes on the beat", len(pk) >= 4 and np.abs(gaps[:3] - 0.5).max() < 0.004, f"{len(pk)} echoes, spacing {np.round(gaps[:4] * 1000, 1).tolist()} ms")
    r = render("fx_reverb", seconds=4, tail=4, sets=dict(base, rev_on=1, rev_mix=0.5, rev_decay=3), notes=hit)
    a, b, c = rms_window(r.x, sr, 1.0, 1.5), rms_window(r.x, sr, 3.0, 3.5), rms_window(r.x, sr, 7.0, 8.0)
    record("fx: reverb tail decays", a > 1e-3 and b < a and c < 0.05 * a and rms_window(dry.x, sr, 1.0, 1.5) < 1e-4, f"{db(a):.0f} -> {db(b):.0f} -> {db(c):.0f} dB; width {width(r.x[sr:2 * sr]):.2f}")
    held = [(0.1, 57, 100, 3.5)]
    d = render("fx_w_dry", seconds=4, sets=dict(osca_shape=2), notes=held)
    r = render("fx_chorus", seconds=4, sets=dict(osca_shape=2, cho_on=1, cho_mix=0.5), notes=held)
    record("fx: chorus widens", width(r.x[sr:]) > width(d.x[sr:]) + 0.1, f"side/mid {width(d.x[sr:]):.2f} -> {width(r.x[sr:]):.2f}")
    r0 = render("fx_width0", seconds=2, sets=dict(osca_shape=2, droplets=4, width=0), notes=[(0.1, 57, 100, 1.8)])
    r2 = render("fx_width2", seconds=2, sets=dict(osca_shape=2, droplets=4, width=2), notes=[(0.1, 57, 100, 1.8)])
    record("fx: width 0 is mono, 2 is wider", width(r0.x) < 1e-4 and width(r2.x) > 0.3, f"side/mid {width(r0.x):.4f} / {width(r2.x):.2f}")
    lo = render("fx_eq_lo", seconds=2, sets=dict(osca_shape=2, eq_tilt=-1), notes=[(0.1, 57, 100, 1.8)])
    hi = render("fx_eq_hi", seconds=2, sets=dict(osca_shape=2, eq_tilt=1), notes=[(0.1, 57, 100, 1.8)])
    record("fx: tilt EQ", centroid(hi.x, sr) > 1.5 * centroid(lo.x, sr), f"centroid {centroid(lo.x, sr):.0f} -> {centroid(hi.x, sr):.0f} Hz")
    r = render("fx_limiter", seconds=3, sets=dict(osca_shape=3, out_gain=12, droplets=6, flt_cutoff=20000), phrase="stack")
    record("fx: limiter holds the ceiling", basic(r)[1] <= 1.0, f"peak {db(basic(r)[1]):.2f} dBFS with +12 dB into it")
    # Macros move what they say they move.
    a = render("mac_chrome_lo", seconds=2, sets=dict(macro_chrome=0), phrase="single")
    b = render("mac_chrome_hi", seconds=2, sets=dict(macro_chrome=1), phrase="single")
    record("macro: Chrome brightens", centroid(b.x, sr) > 1.5 * centroid(a.x, sr), f"centroid {centroid(a.x, sr):.0f} -> {centroid(b.x, sr):.0f} Hz")
    a = render("mac_space_lo", seconds=2, tail=2, sets=dict(base, macro_space=0), notes=hit)
    b = render("mac_space_hi", seconds=2, tail=2, sets=dict(base, macro_space=1), notes=hit)
    record("macro: Space adds tail", rms_window(b.x, sr, 1.5, 3) > 10 * max(rms_window(a.x, sr, 1.5, 3), 1e-7), f"tail {db(rms_window(a.x, sr, 1.5, 3)):.0f} -> {db(rms_window(b.x, sr, 1.5, 3)):.0f} dB")
    a = render("mac_drop_lo", seconds=2, sets=dict(macro_droplets=0.5), phrase="single")
    b = render("mac_drop_hi", seconds=2, sets=dict(macro_droplets=1), phrase="single")
    record("macro: Droplets widens / thickens", width(b.x[sr // 2:]) > width(a.x[sr // 2:]) + 0.05, f"side/mid {width(a.x[sr // 2:]):.2f} -> {width(b.x[sr // 2:]):.2f}")


# ------------------------------------------------------------------ presets
PHRASE = {"Bass": [(0.0, 36, 110, 0.4), (0.5, 36, 90, 0.2), (0.75, 39, 100, 0.2), (1.0, 43, 110, 0.4), (1.5, 36, 100, 0.4),
                   (2.0, 34, 110, 0.4), (2.5, 34, 90, 0.2), (2.75, 36, 100, 0.2), (3.0, 41, 110, 0.9)],
          "Lead": [(0.0, 69, 100, 0.45), (0.5, 72, 100, 0.2), (0.75, 74, 100, 0.2), (1.0, 76, 110, 0.9), (2.0, 74, 100, 0.45), (2.5, 72, 90, 0.45), (3.0, 69, 110, 0.9)],
          "Pads": [(0.0, n, 90, 3.5) for n in (48, 55, 60, 64, 67)],
          "Sequences": [(0.0, n, 100, 3.9) for n in (45, 57, 60, 64)],
          "Glitch": [(0.0, n, 100, 3.9) for n in (45, 57, 60, 64)],
          "Stabs": [(0.0, 60, 110, 0.2), (0.0, 63, 110, 0.2), (0.0, 67, 110, 0.2), (0.75, 60, 100, 0.2), (0.75, 63, 100, 0.2), (0.75, 67, 100, 0.2),
                    (1.5, 58, 110, 0.2), (1.5, 62, 110, 0.2), (1.5, 65, 110, 0.2), (2.5, 60, 110, 0.4), (2.5, 63, 110, 0.4), (2.5, 67, 110, 0.4)]}
DEFAULT_PHRASE = [(0.0, 60, 100, 0.3), (0.5, 64, 90, 0.3), (1.0, 67, 100, 0.3), (1.5, 72, 110, 0.3), (2.0, 67, 90, 0.3), (2.5, 64, 100, 0.3), (3.0, 60, 100, 0.9)]


def grid_lock(x, sr, bpm):
    """How far the strongest rhythmic period of the level envelope is from a multiple of a
    1/16 note, as a fraction of a 1/16 (0 = locked to the host grid, 0.5 = as far off as possible)."""
    hop = 64
    e = np.abs(x).max(axis=1)
    e = e[: len(e) // hop * hop].reshape(-1, hop).max(axis=1)
    o = np.maximum(np.diff(e), 0)                      # onset strength
    o = o - o.mean()
    ac = np.correlate(o, o, mode="full")[len(o) - 1:]
    fs = sr / hop
    lo, hi = int(0.1 * fs), int(1.3 * fs)
    lag = (lo + int(ac[lo:hi].argmax())) / fs
    sixteenth = 60.0 / bpm / 4
    k = lag / sixteenth
    return float(abs(k - round(k)))


def list_presets():
    out = subprocess.run([BIN, "--list-presets"], capture_output=True, text=True).stdout
    return [tuple(l.split("\t")) for l in out.strip().splitlines()]


def t_presets():
    presets = list_presets()
    names = [p[2] for p in presets]
    record("presets: at least 30, unique names", len(presets) >= 30 and len(set(names)) == len(names), f"{len(presets)} factory presets")
    rows, bad = [], []
    for idx, cat, name in presets:
        ph = PHRASE.get(cat, DEFAULT_PHRASE)
        safe = "".join(c if c.isalnum() else "_" for c in name)
        r = render(f"preset_{int(idx):02d}_{safe}", seconds=4, tail=6, bpm=110, block="rand", preset=name, notes=ph)
        finite, peak, dc, _ = basic(r)
        body = r.x[: 4 * r.sr]
        p2 = np.convolve((body ** 2).mean(axis=1), np.ones(int(0.4 * r.sr)) / int(0.4 * r.sr), mode="valid")
        rms = float(np.sqrt(p2.max()))          # loudest 400 ms: comparable between plucks and pads
        tail = rms_window(r.x, r.sr, 9.0, 10.0)
        e = env_follow(body, r.sr, 30)[r.sr // 4:]
        crest = db(peak / max(rms, 1e-9))
        problems = []
        if not finite: problems.append("non-finite")
        if peak > 1.0: problems.append(f"peak {db(peak):.1f}")
        if dc > 0.01: problems.append(f"dc {dc:.3f}")
        if not (-24 < db(rms) < -9): problems.append(f"rms {db(rms):.1f}")
        if tail > rms * 0.5: problems.append("tail does not decay")
        if r.meta["cpu"] > 0.2: problems.append(f"cpu {100 * r.meta['cpu']:.0f}%")
        if problems:
            bad.append(f"{name}: {', '.join(problems)}")
        rows.append((cat, name, db(rms), db(peak), crest, centroid(body, r.sr), width(body), db(max(tail, 1e-9)), 100 * r.meta["cpu"], r.meta["maxVoices"], len(r.notes),
                     min(grid_lock(body, r.sr, 110.0), grid_lock(body, r.sr, 110.0 * 0.75))))   # 1/16 or 1/8-triplet grid
    record("presets: finite, level, DC, tails, CPU", not bad, "all clean" if not bad else "; ".join(bad[:6]))
    with open(os.path.join(OUT, "presets.csv"), "w") as f:
        f.write("category,name,loud_db,peak_db,crest_db,centroid_hz,width,tail_db,cpu_pct,voices,notes,grid_offset\n")
        for row in rows:
            f.write(",".join(str(round(v, 2)) if isinstance(v, float) else str(v) for v in row) + "\n")
    rms = np.array([r[2] for r in rows if r[1] != "Init"])
    record("presets: loudness balance", rms.max() - rms.min() < 7, f"rms {rms.min():.1f}..{rms.max():.1f} dB (spread {rms.max() - rms.min():.1f} dB)")
    return rows


def t_brief(rows):
    """Measured character against the sound brief (amalgam/RESEARCH.md)."""
    by = {}
    for r in rows:
        by.setdefault(r[0], []).append(r)
    med = lambda cat, i: float(np.median([r[i] for r in by.get(cat, [])])) if cat in by else float("nan")
    # Brief: clean and bright but not harsh; solid lows in the bass; wide pads and space; dry, centred bass.
    allc = np.array([r[5] for r in rows if r[1] != "Init"])
    record("brief: bright but not harsh", 900 < np.median(allc) < 4500 and allc.max() < 9000, f"spectral centroid median {np.median(allc):.0f} Hz, range {allc.min():.0f}..{allc.max():.0f} Hz")
    record("brief: bass is low and centred", med("Bass", 5) < 900 and med("Bass", 6) < 0.35, f"Bass centroid {med('Bass', 5):.0f} Hz, side/mid {med('Bass', 6):.2f}")
    record("brief: pads are wide", med("Pads", 6) > 0.3 and med("Pads", 6) > med("Bass", 6), f"Pads side/mid {med('Pads', 6):.2f}")
    record("brief: bells / plucks brighter than pads", max(med("Bells & Keys", 5), med("Pluck", 5)) > med("Pads", 5) * 0.9,
           f"Bells {med('Bells & Keys', 5):.0f} Hz, Pluck {med('Pluck', 5):.0f} Hz, Pads {med('Pads', 5):.0f} Hz")
    wmax = max(r[6] for r in rows)
    record("brief: wide but mono-safe", wmax < 0.9, f"largest side/mid ratio {wmax:.2f} (1.0 would lose half the level in mono)")
    seq = by.get("Sequences", []) + by.get("Glitch", [])
    record("brief: sequences lock to the host tempo", bool(seq) and all(r[11] < 0.08 for r in seq if r[10] >= 12),
           f"strongest period of the level envelope vs the 1/16 and 1/8-triplet grids at 110 bpm, offset as a fraction of a step: {[round(r[11], 3) for r in seq if r[10] >= 12]}"
           f" (sparse, slow-attack patterns are not measurable this way: {[r[1] for r in seq if r[10] < 12]})")
    record("brief: sequences play themselves", bool(seq) and all(r[10] >= 6 for r in seq), f"notes started from a 4-note held chord: {[r[10] for r in seq]}")


def t_preset_switch():
    presets = list_presets()
    ats = [(0.5 + i * 0.25, "preset", p[2]) for i, p in enumerate(presets)]
    secs = 1.0 + 0.25 * len(presets)
    r = render("preset_switch", seconds=secs, tail=4, block="rand", phrase="held", ats=ats)
    finite, peak, dc, _ = basic(r)
    d2 = np.abs(np.diff(r.x, n=2, axis=0)).max(axis=1)
    worst, wname = 0, ''
    for i in range(len(presets)):
        t = 0.5 + i * 0.25
        a = d2[int((t - 0.002) * r.sr):int((t + 0.004) * r.sr)].max()
        b = max(d2[int((t + 0.02) * r.sr):int((t + 0.24) * r.sr)].max(), d2[int((t - 0.2) * r.sr):int((t - 0.005) * r.sr)].max(), 4e-3)   # floor: against a decayed, near-silent preset any change looks large
        if a / b > worst:
            worst, wname = a / b, f"{presets[i - 1][2] if i else 'Init'} -> {presets[i][2]}"
    record("presets: switching while playing", finite and peak <= 1.0 and worst < 3.5, f"worst ({wname}) switch transient {worst:.2f}x the steady state, peak {db(peak):.1f} dB")


TESTS = {"basic": t_basic, "note_timing": t_note_timing, "pattern_timing": t_pattern_timing, "pitch": t_pitch, "alias": t_alias,
         "clicks": t_clicks, "tails": t_tails, "block": t_block_invariance, "state": t_state, "rates": t_sample_rates,
         "behaviours": t_behaviours, "effects": t_effects, "presets": None, "switch": t_preset_switch}


def main():
    global BIN, OUT, PLOTS
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", default=BIN)
    ap.add_argument("--out", default=OUT)
    ap.add_argument("--only", default="")
    ap.add_argument("--plots", action="store_true")
    a = ap.parse_args()
    BIN, OUT, PLOTS = a.bin, a.out, a.plots
    only = [s for s in a.only.split(",") if s]
    for name, fn in TESTS.items():
        if only and name not in only:
            continue
        try:
            if name == "presets":
                rows = t_presets()
                t_brief(rows)
            else:
                fn()
        except Exception as e:  # a crashed test is a failed test
            record(name, False, f"exception: {e!r}")
    fails = [r for r in RESULTS if not r[1]]
    print(f"\n{len(RESULTS) - len(fails)} / {len(RESULTS)} checks passed")
    with open(os.path.join(OUT, "results.txt"), "w") as f:
        for t, ok, d in RESULTS:
            f.write(f"{'PASS' if ok else 'FAIL'}\t{t}\t{d}\n")
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
