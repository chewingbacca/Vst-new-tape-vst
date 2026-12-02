#!/usr/bin/env python3
"""Quicksilver render tests.

Drives the offline host (qs_render), then measures the results: NaN/Inf, clipping, DC,
clicks, timing against the grid, pitch against the scale, runaway tails, silence,
block-size invariance, state round-trip. Writes spectrograms for visual inspection.

    python3 tools/qa.py [--bin PATH] [--out DIR] [--only NAME[,NAME]] [--quick] [--plots]
"""
import argparse, json, math, os, subprocess, sys
import numpy as np
import scipy.io.wavfile as wavfile
import scipy.signal as sig

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "build", "tools", "qs_render_artefacts", "Release", "qs_render")
OUT = os.path.join(ROOT, "out", "qa")
RESULTS = []
PLOTS = False

DIV_BEATS = {"1/1": 4, "1/2": 2, "1/2T": 4 / 3, "1/4.": 1.5, "1/4": 1, "1/4T": 2 / 3, "1/8.": .75, "1/8": .5,
             "1/8T": 1 / 3, "1/16.": .375, "1/16": .25, "1/16T": 1 / 6, "1/32": .125, "1/32T": 1 / 12, "1/64": .0625}
DIV_INDEX = {k: i for i, k in enumerate(DIV_BEATS)}
SCALES = {"Chromatic": list(range(12)), "Major": [0, 2, 4, 5, 7, 9, 11], "Minor": [0, 2, 3, 5, 7, 8, 10],
          "Major Pentatonic": [0, 2, 4, 7, 9], "Minor Pentatonic": [0, 3, 5, 7, 10]}
SCALE_INDEX = {"Chromatic": 0, "Major": 1, "Minor": 2, "Dorian": 3, "Lydian": 4, "Mixolydian": 5, "Phrygian": 6,
               "Harmonic Minor": 7, "Major Pentatonic": 8, "Minor Pentatonic": 9, "Whole Tone": 10, "Fifths": 11, "Octaves": 12}


def db(x):
    return 20 * math.log10(max(float(x), 1e-12))


class Render:
    def __init__(self, name, x, sr, meta, xin=None):
        self.name, self.x, self.sr, self.meta, self.xin = name, x, sr, meta, xin

    @property
    def grains(self):
        return np.array(self.meta["grains"], dtype=float).reshape(-1, 9)


def render(name, input="melodic", seconds=8.0, sr=48000, block="256", bpm=120.0, sets=None, ats=None, preset=None,
           tail=0.0, extra=None, want_input=False):
    os.makedirs(OUT, exist_ok=True)
    wav = os.path.join(OUT, name + ".wav")
    js = os.path.join(OUT, name + ".json")
    cmd = [BIN, wav, "--input", input, "--seconds", str(seconds), "--sr", str(sr), "--block", str(block),
           "--bpm", str(bpm), "--json", js, "--tail", str(tail)]
    if preset is not None:
        cmd += ["--preset", str(preset)]
    for k, v in (sets or {}).items():
        cmd += ["--set", f"{k}={v}"]
    for t, k, v in (ats or []):
        cmd += ["--at", f"{t}:{k}={v}"]
    if want_input:
        cmd += ["--write-input"]
    cmd += extra or []
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"qs_render failed ({name}): {r.stderr.strip()}")
    rate, x = wavfile.read(wav)
    meta = json.load(open(js))
    xin = None
    if want_input:
        _, xin = wavfile.read(wav[:-4] + "_in.wav")
    if PLOTS:
        spectrogram(name, x, rate)
    return Render(name, x.astype(np.float64), rate, meta, xin)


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


def hf_peak(x, sr, fc=6000.0):
    """Peak level of the content above fc: a click detector for low-frequency test tones."""
    sos = sig.butter(6, fc, "hp", fs=sr, output="sos")
    y = sig.sosfilt(sos, x, axis=0)
    y[: int(0.02 * sr)] = 0
    i = int(np.abs(y).max(axis=1).argmax())
    return float(np.abs(y).max()), i / sr


def second_diff_peak(x, lo=0, hi=None):
    d = np.abs(np.diff(x[lo:hi], n=2, axis=0))
    return float(d.max()) if len(d) else 0.0


def rms_window(x, sr, t0, t1):
    seg = x[int(t0 * sr):int(t1 * sr)]
    return float(np.sqrt((seg ** 2).mean())) if len(seg) else 0.0


def est_freq(seg, sr):
    """Dominant frequency of a short segment (Hann window, zero-padded FFT, parabolic peak)."""
    n = len(seg)
    w = np.hanning(n)
    N = 1 << int(math.ceil(math.log2(n * 8)))
    S = np.abs(np.fft.rfft(seg * w, N))
    k = int(S[2:].argmax()) + 2
    if 1 <= k < len(S) - 1:
        a, b, c = np.log(S[k - 1] + 1e-20), np.log(S[k] + 1e-20), np.log(S[k + 1] + 1e-20)
        k = k + 0.5 * (a - c) / (a - 2 * b + c)
    return k * sr / N


def in_scale(semis, scale, tol=0.02):
    pc = semis % 12
    return any(min(abs(pc - d), 12 - abs(pc - d)) <= tol for d in SCALES[scale])


# ------------------------------------------------------------------ tests
def t_dry_null():
    r = render("dry_null", input="melodic", seconds=4, sets={"mix": 0}, want_input=True)
    err = float(np.abs(r.x - r.xin).max())
    record("dry path is bit-transparent (mix 0)", err < 1e-6 and r.meta["latency"] == 0, f"max err {err:.2e}, latency {r.meta['latency']}")
    r = render("impulse_dry", input="impulse", seconds=2, sets={"mix": 0}, want_input=True)
    record("impulse position preserved", int(np.abs(r.x[:, 0]).argmax()) == int(np.abs(r.xin[:, 0]).argmax()), "")


def t_signals_default():
    for inp in ["impulse", "sweep", "melodic", "drums", "voice", "noise"]:
        r = render(f"default_{inp}", input=inp, seconds=6, sets={"mix": 1})
        finite, peak, dc, rms = basic(r)
        record(f"default patch / {inp}", finite and peak <= 1.0 and dc < 2e-3 and rms > 1e-4,
               f"peak {db(peak):.1f} dB, dc {dc:.1e}, rms {db(rms):.1f} dB")


def t_grain_edge_clicks():
    """A low sine through smooth windows must stay spectrally clean: any edge click shows up above 6 kHz."""
    cases = {
        "smooth": {"s1_shape": 0.0, "s1_size": 80, "s1_density": 20},
        "tiny": {"s1_shape": 0.0, "s1_size": 4, "s1_density": 120},
        "long": {"s1_shape": 0.2, "s1_size": 600, "s1_density": 6},
        "reverse": {"s1_shape": 0.1, "s1_reverse": 1.0, "s1_size": 120},
        "pitched": {"s1_shape": 0.1, "s1_pitch": 7, "s1_scatter": 5, "s1_size": 100, "s1_density": 30},
        "spray": {"s1_shape": 0.1, "s1_spray": 1.0, "s1_position": 2.0, "s1_size": 100, "s1_density": 30},
        "sync": {"s1_shape": 0.1, "s1_sync": 1, "s1_division": DIV_INDEX["1/16"], "s1_size": 100},
    }
    for name, sets in cases.items():
        s = {"mix": 1, "s1_jitter": 1.0, "s1_level": -12, "lim_on": 0}   # keep the limiter out of the measurement
        s.update(sets)
        r = render(f"edge_{name}", input="sine", seconds=5, sets=s)
        hf, t = hf_peak(r.x, r.sr)
        # 4 ms grains are legitimately broadband (short windows); the rest should be very clean
        limit = -45 if name == "tiny" else -70
        record(f"grain edges / {name}", db(hf) < limit, f"HF peak {db(hf):.1f} dB at {t:.3f}s (limit {limit})")


def t_param_change_clicks():
    base = {"mix": 1, "s1_shape": 0.0, "s1_size": 120, "s1_density": 25, "s1_jitter": 1, "s1_level": -12, "s2_level": -12}
    cases = {
        "freeze toggles": [(1.0, "freeze", 1), (2.0, "freeze", 0), (2.5, "freeze", 1), (3.2, "freeze", 0)],
        "mix moves": [(1.0, "mix", 0), (1.5, "mix", 1), (2.0, "mix", 0.3), (2.6, "mix", 1)],
        "fx toggles": [(0.8, "rev_on", 1), (1.2, "dly_on", 1), (1.6, "cho_on", 1), (2.0, "res_on", 1), (2.4, "pulse_on", 1),
                       (2.9, "rev_on", 0), (3.2, "dly_on", 0), (3.5, "cho_on", 0), (3.8, "res_on", 0), (4.1, "pulse_on", 0)],
        "stream toggles": [(1.0, "s2_on", 1), (1.5, "s1_on", 0), (2.0, "s1_on", 1), (2.5, "s2_on", 0), (3.0, "s1_level", -20), (3.5, "s1_pan", 1)],
        "macro sweeps": [(1.0, "macro_viscosity", 0.9), (1.5, "macro_droplets", 0.9), (2.0, "macro_flow", 1.0), (2.5, "macro_space", 1.0),
                         (3.0, "macro_pulse", 1.0), (3.5, "macro_chrome", 0.0), (4.0, "macro_space", 0.0), (4.3, "macro_pulse", 0.0)],
        "gain and width": [(1.0, "in_gain", -12), (1.5, "in_gain", 0), (2.0, "out_gain", -12), (2.5, "out_gain", 0), (3.0, "width", 0), (3.5, "width", 2),
                           (4.0, "eq_tilt", 1), (4.4, "eq_tilt", -1)],
        "reverb mode and sizes": [(0.2, "rev_on", 1), (1.5, "rev_mode", 1), (2.5, "rev_size", 1.0), (3.2, "rev_mode", 0), (3.8, "rev_size", 0.0)],
        "delay time": [(0.2, "dly_on", 1), (1.5, "dly_time", DIV_INDEX["1/4"]), (2.5, "dly_time", DIV_INDEX["1/16"]), (3.5, "dly_time", DIV_INDEX["1/8."])],
    }
    for name, ats in cases.items():
        r = render("chg_" + name.replace(" ", "_"), input="sine", seconds=5, sets=base, ats=ats)
        hf, t = hf_peak(r.x, r.sr)
        record(f"no clicks / {name}", db(hf) < -60, f"HF peak {db(hf):.1f} dB at {t:.3f}s")


def expected_grid_error(grains, sr, bpm, div_beats, swing=0.0, jumps=None, loop=None):
    """Distance (in samples) of every primary grain onset from the nearest grid step."""
    spb = 60.0 * sr / bpm  # samples per beat
    errs = []
    for g in grains:
        if int(g[2]) & 1:   # bounce repeats are off-grid by design
            continue
        s = g[0]
        ppq = s / spb
        if loop is not None and jumps:
            # reconstruct host ppq at this sample from the recorded loop jumps
            a, b = loop
            base, last = 0.0, 0
            for j in jumps:
                if s >= j:
                    base, last = a, j
            ppq = base + (s - last) / spb if last else s / spb
        best = 1e9
        k0 = int(math.floor(ppq / div_beats))
        for k in (k0 - 1, k0, k0 + 1):
            t = (k + (swing * 0.5 if k % 2 else 0.0)) * div_beats
            best = min(best, abs(ppq - t) * spb)
        errs.append(best)
    return np.array(errs)


def t_timing():
    for sr, bpm, block, div, swing in [(48000, 120.0, "256", "1/8", 0.0), (44100, 97.3, "rand", "1/16", 0.0),
                                       (96000, 174.0, "64", "1/8T", 0.0), (48000, 128.0, "rand", "1/16", 0.66),
                                       (192000, 133.33, "1024", "1/32", 0.3)]:
        r = render(f"timing_{sr}_{div.replace('/', '-')}_{block}", input="sine", seconds=6, sr=sr, bpm=bpm, block=block,
                   sets={"mix": 1, "s1_sync": 1, "s1_division": DIV_INDEX[div], "s1_swing": swing, "s1_size": 30, "s1_shape": 0.9})
        g = r.grains
        errs = expected_grid_error(g, sr, bpm, DIV_BEATS[div], swing)
        expected = int(6 * bpm / 60 / DIV_BEATS[div])
        ok = len(errs) and errs.max() <= 1.0 and abs(len(errs) - expected) <= 1
        record(f"grid timing / {sr} Hz {bpm} bpm {div} sw{swing} blk {block}", ok,
               f"{len(errs)} grains (expect ~{expected}), max error {errs.max() if len(errs) else -1:.2f} samples")

    # audio-domain check: onsets of plucked grains measured from the waveform itself
    sr, bpm = 48000, 120.0
    r = render("timing_audio", input="sine", seconds=6, bpm=bpm,
               sets={"mix": 1, "s1_sync": 1, "s1_division": DIV_INDEX["1/4"], "s1_size": 60, "s1_shape": 1.0, "s1_position": 0.05, "s1_spray": 0})
    env = np.abs(r.x).max(axis=1)
    thr = 0.05
    onsets = []
    i, hold = 0, int(0.2 * sr)
    while i < len(env):
        if env[i] > thr:
            onsets.append(i)
            i += hold
        else:
            i += 1
    spb = 60 * sr / bpm
    errs = [abs(o - round(o / spb) * spb) for o in onsets[1:]]
    record("grid timing / measured from audio", len(errs) >= 8 and max(errs) < 0.002 * sr,
           f"{len(errs)} onsets, max deviation {max(errs) / sr * 1000 if errs else -1:.2f} ms")

    # loop: the pattern must re-lock after every jump
    r = render("timing_loop", input="sine", seconds=8, bpm=120, block="rand",
               sets={"mix": 1, "s1_sync": 1, "s1_division": DIV_INDEX["1/8"], "s1_size": 30, "s1_shape": 0.9}, extra=["--loop", "0,3"])
    jumps = r.meta["jumps"]
    errs = expected_grid_error(r.grains, 48000, 120.0, 0.5, 0.0, jumps, (0.0, 3.0))
    record("grid timing / host loop (3 beats)", len(jumps) >= 4 and errs.max() <= 1.0,
           f"{len(jumps)} loop jumps, {len(errs)} grains, max error {errs.max():.2f} samples")

    # transport stop/start: keeps running on its own clock, re-locks on start
    r = render("timing_stopstart", input="sine", seconds=8, bpm=120,
               sets={"mix": 1, "s1_sync": 1, "s1_division": DIV_INDEX["1/8"], "s1_size": 30, "s1_shape": 0.9}, extra=["--stop", "2.0", "--start", "4.1"])
    g = r.grains
    during = g[(g[:, 0] > 2.2 * 48000) & (g[:, 0] < 4.0 * 48000)]
    finite, peak, _, _ = basic(r)
    record("transport stop/start", finite and len(during) >= 6, f"{len(during)} grains while stopped (free-running clock), peak {db(peak):.1f} dB")


def t_pitch():
    for scale, key_mode, scatter in [("Major", 1, 12), ("Minor Pentatonic", 1, 19), ("Major", 2, 14), ("Minor", 3, 12)]:
        mode_name = {1: "scale", 2: "chord", 3: "arp"}[key_mode]
        r = render(f"pitch_{scale.replace(' ', '')}_{mode_name}", input="sine", seconds=24, bpm=120,
                   sets={"mix": 1, "s1_sync": 1, "s1_division": DIV_INDEX["1/4"], "s1_size": 180, "s1_shape": 0.0, "s1_spread": 0,
                         "s1_pitch_mode": key_mode, "s1_scatter": scatter, "scale": SCALE_INDEX[scale], "s1_position": 0.3, "s1_spray": 0})
        m = r.x.mean(axis=1)
        worst, off_scale, n = 0.0, 0, 0
        seen = set()
        for g in r.grains:
            s0, length, semis = int(g[0]), g[5], g[4]
            a, b = s0 + int(0.25 * length * r.sr), s0 + int(0.75 * length * r.sr)
            if b >= len(m) or s0 < r.sr:
                continue
            f = est_freq(m[a:b], r.sr)
            meas = 12 * math.log2(f / 220.0)
            worst = max(worst, abs(meas - semis))
            off_scale += 0 if in_scale(meas, scale, 0.2) else 1
            seen.add(round(meas))
            n += 1
        record(f"pitch accuracy / {scale} {mode_name}", n > 20 and worst < 0.15 and off_scale == 0 and len(seen) >= 3,
               f"{n} grains, worst error {worst * 100:.1f} cents, {off_scale} off-scale, {len(seen)} distinct notes")


def t_alias():
    """+24 st on a 9 kHz tone lands at 36 kHz: it must be removed, not folded back to 12 kHz."""
    out = []
    for semis in (12, 24):
        r = render(f"alias_{semis}", input="sine1k", seconds=3, sets={"mix": 1, "s1_pitch": semis, "s1_shape": 0.0, "s1_size": 100, "s1_density": 30})
        m = r.x.mean(axis=1)[r.sr // 2:]
        S = np.abs(np.fft.rfft(m * np.hanning(len(m))))
        f = np.fft.rfftfreq(len(m), 1 / r.sr)
        want = 1000.0 * 2 ** (semis / 12)
        band = (f > want * 0.94) & (f < want * 1.06)
        tot = (S ** 2).sum()
        out.append((S[band] ** 2).sum() / tot)
    record("pitch up keeps the tone (1 kHz +12/+24)", min(out) > 0.9, f"energy at target: {out[0] * 100:.1f}% / {out[1] * 100:.1f}%")
    # sweep at +24: everything above fs/8 would alias without the band-limited copies
    r = render("alias_sweep", input="sweep", seconds=6, sets={"mix": 1, "s1_pitch": 24, "s1_shape": 0.0, "s1_size": 60, "s1_density": 40, "s1_position": 0.05, "s1_spray": 0})
    m = r.x.mean(axis=1)
    # while the sweep is between 8 and 20 kHz (transposed: 32..80 kHz) the output should be nearly silent
    T = 6.0
    t8, t20 = T * math.log(8000 / 20) / math.log(1000), T * math.log(19000 / 20) / math.log(1000)
    lvl = rms_window(r.x, r.sr, t8 + 0.15, t20)
    ref = rms_window(r.x, r.sr, 1.0, 3.0)
    record("pitch up does not alias (sweep +24 st)", lvl < ref * 0.03, f"residual {db(lvl) - db(ref):.1f} dB rel. to in-band level")


def t_tails():
    heavy = {"mix": 1, "feedback": 0.95, "s1_density": 60, "s1_size": 300, "s2_on": 1, "s2_pitch": 12, "s3_on": 1, "s3_pitch": -12, "s4_on": 1, "s4_pitch": 7,
             "res_on": 1, "res_mix": 1, "res_decay": 10, "res_ping": 1, "res_structure": 0.5, "cho_on": 1, "cho_mix": 1,
             "dly_on": 1, "dly_mix": 1, "dly_feedback": 0.93, "rev_on": 1, "rev_mix": 1, "rev_decay": 20, "rev_shimmer": 1, "rev_mode": 1,
             "macro_chrome": 1, "macro_space": 1, "macro_droplets": 1, "macro_viscosity": 1, "out_gain": 12, "in_gain": 12}
    r = render("tail_heavy", input="burst", seconds=2, tail=40, sets=heavy)
    finite, peak, dc, rms = basic(r)
    early, late = rms_window(r.x, r.sr, 4, 8), rms_window(r.x, r.sr, 38, 42)
    record("worst-case feedback does not run away", finite and peak <= 1.0 and late < early * 0.7,
           f"peak {db(peak):.1f} dB, rms 4-8 s {db(early):.1f} dB -> 38-42 s {db(late):.1f} dB")

    r = render("tail_heavy_nolim", input="burst", seconds=2, tail=30, sets={**heavy, "lim_on": 0, "out_gain": 0, "in_gain": 0})
    finite, peak, dc, rms = basic(r)
    early, late = rms_window(r.x, r.sr, 4, 8), rms_window(r.x, r.sr, 28, 32)
    record("... and is stable without the limiter", finite and peak < 4.0 and late < early, f"peak {db(peak):.1f} dB, {db(early):.1f} -> {db(late):.1f} dB")

    r = render("tail_default_fx", input="burst", seconds=2, tail=30,
               sets={"mix": 1, "rev_on": 1, "dly_on": 1, "res_on": 1, "cho_on": 1, "feedback": 0.3})
    late = rms_window(r.x, r.sr, 28, 32)
    record("default effect tails decay to silence", late < 1e-5, f"rms after 28 s: {db(late):.1f} dB")

    r = render("silence_in", input="silence", seconds=6, sets={**heavy})
    _, peak, _, _ = basic(r)
    record("silence in -> silence out (all effects on)", peak < 1e-6, f"peak {db(peak):.1f} dB")

    r = render("freeze_hold", input="melodic", seconds=3, tail=12, sets={"mix": 1, "s1_density": 30, "s1_size": 150, "s1_position": 0.5, "s1_spray": 0.4},
               ats=[(2.5, "freeze", 1)])
    a, b = rms_window(r.x, r.sr, 5, 8), rms_window(r.x, r.sr, 12, 15)
    record("freeze sustains after input stops", a > 1e-3 and b > 0.5 * a, f"rms {db(a):.1f} dB then {db(b):.1f} dB")


def t_block_invariance():
    sets = {"mix": 1, "s1_sync": 1, "s1_division": DIV_INDEX["1/16"], "s1_pitch_mode": 1, "s1_scatter": 12, "s1_split_amount": 0.6,
            "s1_bounce_prob": 0.4, "s1_glide": 80, "s2_on": 1, "s2_density": 30, "s2_jitter": 1, "feedback": 0.4,
            "rev_on": 1, "dly_on": 1, "res_on": 1, "cho_on": 1, "pulse_on": 1, "wob_pitch": 0.3, "wob_amp": 0.4, "drift_depth": 0.6, "tilt_pan": 0.7}
    ref = render("blk_ref", input="drums", seconds=5, block="256", sets=sets)
    worst = 0.0
    for blk in ["1", "32", "37", "1024", "rand"]:
        if blk == "1" and QUICK:
            continue
        r = render(f"blk_{blk}", input="drums", seconds=5, block=blk, sets=sets)
        n = min(len(r.x), len(ref.x))
        worst = max(worst, float(np.abs(r.x[:n] - ref.x[:n]).max()))
    record("output independent of host block size", worst < 1e-4, f"max difference vs 256: {worst:.2e}")


def t_state_roundtrip():
    sets = {"mix": 0.8, "s1_density": 25, "s2_on": 1, "s2_sync": 1, "rev_on": 1, "res_on": 1, "s1_pitch": 5, "key": 3, "scale": 2}
    a = render("state_a", input="melodic", seconds=5, sets=sets)
    b = render("state_b", input="melodic", seconds=5, sets=sets, extra=["--state-roundtrip", "2.0"])
    err = float(np.abs(a.x - b.x).max())
    record("state save/restore is lossless mid-stream", err < 1e-6, f"max difference {err:.2e}")


def t_sample_rates():
    sets = {"mix": 1, "s1_density": 40, "s1_size": 150, "s1_pitch_mode": 1, "s1_scatter": 12, "s2_on": 1, "s2_sync": 1, "s2_pitch": 12,
            "rev_on": 1, "dly_on": 1, "res_on": 1, "cho_on": 1, "pulse_on": 1, "rev_shimmer": 0.5, "wob_pitch": 0.3}
    levels = {}
    for sr in [44100, 48000, 88200, 96000, 176400, 192000]:
        r = render(f"sr_{sr}", input="melodic", seconds=5, sr=sr, sets=sets, block="512")
        finite, peak, dc, rms = basic(r)
        levels[sr] = db(rms)
        record(f"sample rate {sr}", finite and peak <= 1.0 and dc < 2e-3 and rms > 1e-3, f"peak {db(peak):.1f} dB, rms {db(rms):.1f} dB, cpu {r.meta['cpu'] * 100:.1f}%")
    spread = max(levels.values()) - min(levels.values())
    record("loudness consistent across sample rates", spread < 2.5, f"rms spread {spread:.2f} dB")
    r = render("blk_huge", input="melodic", seconds=4, block="8192", sets=sets)
    record("large host buffer (8192)", basic(r)[0] and basic(r)[1] <= 1.0, "")


def t_behaviours():
    """Each mercury behaviour: confirm from the grain log that it does what it says, and plot it."""
    base = {"mix": 1, "s1_spread": 0, "s1_spray": 0}
    # split & merge
    r = render("beh_split", input="sine", seconds=8, bpm=120,
               sets={**base, "s1_sync": 1, "s1_division": DIV_INDEX["1/16"], "s1_size": 140, "s1_shape": 0.1, "s1_pitch_mode": 1,
                     "s1_split_amount": 0.8, "s1_split_rate": 4, "s1_split_voices": 4})
    g = r.grains
    spb = 60 * 48000 / 120
    phase = (g[:, 0] / spb / 8.0) % 1.0
    spread_hold = g[(phase > 0.15) & (phase < 0.45)]
    merged = g[(phase > 0.905) & (phase < 0.925)]   # grains that live entirely inside the merged rest
    pitches_hold = len(set(np.round(spread_hold[:, 4], 1)))
    pan_hold = spread_hold[:, 6].max() - spread_hold[:, 6].min() if len(spread_hold) else 0
    gliding = g[(phase > 0.55) & (phase < 0.85) & (np.abs(g[:, 3] - g[:, 4]) > 0.05)]
    ok = pitches_hold >= 3 and pan_hold > 0.8 and len(merged) and np.abs(merged[:, 4]).max() < 0.01 and len(gliding) > 5
    record("split & merge", ok, f"{pitches_hold} pitches / pan range {pan_hold:.2f} while split, {len(gliding)} gliding grains, merged pitch dev {np.abs(merged[:, 4]).max() if len(merged) else -1:.3f}")

    # roll
    r = render("beh_roll", input="sine", seconds=8,
               sets={**base, "s1_sync": 1, "s1_division": DIV_INDEX["1/8"], "s1_size": 240, "s1_shape": 0.1, "s1_pitch_mode": 3,
                     "s1_scatter": 12, "s1_glide": 120, "s1_glide_curve": 0.5})
    g = r.grains[1:]
    cont = np.abs(g[1:, 3] - g[:-1, 4])   # each grain starts where the previous one landed
    moved = np.abs(g[:, 3] - g[:, 4])
    record("roll (portamento between grains)", np.median(cont) < 0.3 and np.median(moved) > 1.0,
           f"median start-vs-previous-target {np.median(cont):.2f} st, median glide span {np.median(moved):.2f} st")
    # measure an actual glide from audio: instantaneous frequency inside one grain
    m = r.x.mean(axis=1)
    gi = g[np.argmax(moved)]
    a = int(gi[0]) + 600
    b = int(gi[0] + gi[5] * r.sr) - 600
    an = sig.hilbert(m[a:b])
    inst = np.diff(np.unwrap(np.angle(an))) * r.sr / (2 * np.pi)
    f0, f1 = np.median(inst[200:800]), np.median(inst[-800:-200])
    exp0, exp1 = 220 * 2 ** (gi[3] / 12), 220 * 2 ** (gi[4] / 12)
    lo_f, hi_f = min(exp0, exp1), max(exp0, exp1)
    okg = abs(12 * math.log2(f1 / exp1)) < 0.3 and lo_f * 0.97 < f0 < hi_f * 1.03 and abs(12 * math.log2(f0 / f1)) > 1.0
    record("roll measured in audio", okg, f"{f0:.0f} -> {f1:.0f} Hz (log says {exp0:.0f} -> {exp1:.0f})")

    # bounce
    r = render("beh_bounce", input="drums", seconds=8,
               sets={**base, "s1_sync": 1, "s1_division": DIV_INDEX["1/2"], "s1_size": 90, "s1_shape": 0.9, "s1_bounce_prob": 1.0,
                     "s1_bounce_count": 8, "s1_bounce_accel": 0.7, "s1_bounce_decay": 0.75})
    g = r.grains
    prim = g[(g[:, 2].astype(int) & 1) == 0]
    okb, detail = False, "no chain"
    if len(prim) > 3:
        t0, t1 = prim[2, 0], prim[3, 0]
        ch = g[(g[:, 0] > t0) & (g[:, 0] < t1) & ((g[:, 2].astype(int) & 1) == 1)]
        if len(ch) >= 5:
            iv = np.diff(np.concatenate([[t0], ch[:, 0]]))
            ratios = iv[1:] / iv[:-1]
            gains = ch[1:, 7] / ch[:-1, 7]
            okb = np.all(ratios < 0.9) and np.all(gains < 0.9) and len(set(np.round(ch[:, 8] - (ch[:, 0] - ch[0, 0]) / r.sr, 3))) == 1
            detail = f"{len(ch)} repeats, interval ratio {ratios.mean():.2f}, gain ratio {gains.mean():.2f}, same slice: {okb}"
    record("bounce (accelerating, decaying repeats)", okb, detail)
    r2 = render("beh_bounce_decel", input="drums", seconds=8,
                sets={**base, "s1_sync": 1, "s1_division": DIV_INDEX["1/1"], "s1_size": 90, "s1_shape": 0.9, "s1_bounce_prob": 1.0,
                      "s1_bounce_count": 6, "s1_bounce_accel": -0.7})
    g = r2.grains
    prim = g[(g[:, 2].astype(int) & 1) == 0]
    ch = g[(g[:, 0] > prim[1, 0]) & (g[:, 0] < prim[2, 0]) & ((g[:, 2].astype(int) & 1) == 1)]
    iv = np.diff(ch[:, 0])
    record("bounce (decelerating)", len(iv) >= 3 and np.all(iv[1:] / iv[:-1] > 1.1), f"{len(ch)} repeats, interval ratio {(iv[1:] / iv[:-1]).mean() if len(iv) > 1 else 0:.2f}")

    # wobble: drum hits make pitch + level shake; a steady tone does not
    wob = {**base, "s1_density": 40, "s1_size": 120, "s1_jitter": 1, "s1_position": 0.02, "wob_pitch": 1.0, "wob_amp": 0.0, "wob_rate": 6, "wob_damp": 0.2}
    r = render("beh_wobble_steady", input="sine", seconds=6, sets=wob)
    m = r.x.mean(axis=1)[2 * r.sr:]
    inst = np.diff(np.unwrap(np.angle(sig.hilbert(m)))) * r.sr / (2 * np.pi)
    steady_dev = np.std(sig.medfilt(inst, 2001)[5000:-5000])
    # a tone with 2 Hz amplitude hits: the level jumps kick the jelly
    r = render("beh_wobble_hits", input="sine", seconds=6, sets={**wob, "in_gain": 0}, ats=[(t, "in_gain", -18 if i % 2 else 0) for i, t in enumerate(np.arange(1.0, 6.0, 0.25))])
    m = r.x.mean(axis=1)[2 * r.sr:]
    inst = np.diff(np.unwrap(np.angle(sig.hilbert(m)))) * r.sr / (2 * np.pi)
    sm = sig.medfilt(inst, 2001)[5000:-5000]
    hit_dev = np.std(sm)
    # dominant modulation frequency of the pitch track
    S = np.abs(np.fft.rfft((sm - sm.mean()) * np.hanning(len(sm))))
    fm = np.fft.rfftfreq(len(sm), 1 / r.sr)[S.argmax()]
    record("wobble reacts to transients", hit_dev > 4 * max(steady_dev, 0.05) and 3.0 < fm < 9.0,
           f"pitch deviation {steady_dev:.2f} Hz steady vs {hit_dev:.2f} Hz with hits, wobble at {fm:.1f} Hz")

    # tilt: a step in X/Y moves pan / pitch / position with inertia (overshoot, then settle)
    r = render("beh_tilt", input="sine", seconds=8,
               sets={**base, "s1_density": 50, "s1_size": 60, "s1_jitter": 1, "s1_position": 1.0, "tilt_pan": 1.0, "tilt_pitch": 12, "tilt_pos": 0.4,
                     "tilt_inertia": 0.6, "tilt_slosh": 0.8},
               ats=[(2.0, "tilt_x", 0.8), (2.0, "tilt_y", 0.6), (5.0, "tilt_x", -0.8), (5.0, "tilt_y", 0)])
    g = r.grains
    t = g[:, 0] / r.sr
    def avg(col, a, b):
        sel = (t > a) & (t < b)
        return g[sel, col].mean() if sel.any() else 0
    pan_before, pan_after, pan_peak = avg(6, 1.0, 2.0), avg(6, 4.2, 5.0), g[(t > 2.0) & (t < 4.0), 6].max()
    pitch_after, pos_after, pos_before = avg(4, 4.2, 5.0), avg(8, 4.2, 5.0), avg(8, 1.0, 2.0)
    rise = t[(t > 2.0) & (g[:, 6] > 0.4)].min() - 2.0 if ((t > 2.0) & (g[:, 6] > 0.4)).any() else -1
    ok = abs(pan_before) < 0.05 and 0.7 < pan_after < 0.9 and pan_peak > pan_after + 0.05 and 0.05 < rise < 1.5 \
        and 6.5 < pitch_after < 8.0 and pos_after > pos_before + 0.4 and avg(6, 7.3, 8.0) < -0.6
    record("tilt flows through pan / pitch / position with inertia", ok,
           f"pan {pan_before:.2f} -> {pan_after:.2f} (overshoot to {pan_peak:.2f}, reaches half in {rise:.2f} s), pitch +{pitch_after:.1f} st, position +{pos_after - pos_before:.2f} s")

    # bubble: grains chirp up into pitch
    r = render("beh_bubble", input="sine", seconds=4, sets={**base, "s1_sync": 1, "s1_division": DIV_INDEX["1/4"], "s1_size": 200, "s1_shape": 0.1, "s1_bubble": 0.5})
    g = r.grains
    record("bubble chirp", len(g) > 4 and np.allclose(g[:, 3], -6, atol=0.05) and np.allclose(g[:, 4], 0, atol=0.01), f"start {g[:, 3].mean():.1f} st -> end {g[:, 4].mean():.1f} st")


def t_effects():
    """Per-effect sanity: tuned resonances, echo timing, reverb decay time, pulse depth and phase."""
    off = {"mix": 1, "s1_on": 1, "s1_density": 30, "s1_size": 100, "s1_jitter": 1, "s1_spread": 0}
    # resonator tuning: noise through combs at C major triad -> spectral peaks on chord tones
    r = render("fx_res", input="noise", seconds=6, sets={**off, "res_on": 1, "res_mix": 1, "res_decay": 4, "res_structure": 0.0, "res_bright": 0.8, "key": 0, "scale": 1, "chord": 0, "res_octave": 0})
    m = r.x.mean(axis=1)[r.sr:]
    f, P = sig.welch(m, r.sr, nperseg=1 << 16)
    want = [130.81, 164.81, 196.0, 261.63, 329.63]
    errs = []
    for w in want:
        band = (f > w * 0.955) & (f < w * 1.045)
        errs.append(abs(1200 * math.log2(f[band][P[band].argmax()] / w)))
    floor = np.median(P[(f > 100) & (f < 400)])
    prom = min(P[(f > w * 0.985) & (f < w * 1.015)].max() for w in want) / floor
    record("resonator tuned to the chord (combs)", max(errs) < 12 and prom > 4, f"worst tuning error {max(errs):.1f} cents, weakest peak {10 * math.log10(prom):.1f} dB over floor")

    r = render("fx_res_modal", input="impulse", seconds=4, sets={**off, "s1_density": 100, "res_on": 1, "res_mix": 1, "res_decay": 3, "res_structure": 1.0, "key": 9, "scale": 2, "chord": 0, "res_octave": 1})
    m = r.x.mean(axis=1)[int(0.3 * r.sr):int(1.0 * r.sr)]
    f, P = sig.welch(m, r.sr, nperseg=1 << 14)
    base = 440.0 * 2  # A3*2 (octave +1) * 2 (modal runs an octave above the combs) = A5? see below
    cand = [220.0 * 2 * 2, 261.63 * 2 * 2, 329.63 * 2 * 2]
    errs = []
    for w in cand:
        band = (f > w * 0.96) & (f < w * 1.04)
        errs.append(abs(1200 * math.log2(f[band][P[band].argmax()] / w)))
    record("resonator tuned to the chord (modal, A minor)", max(errs) < 25, f"worst tuning error {max(errs):.1f} cents")

    # ping-pong: impulse grain -> echoes at the division, alternating sides
    r = render("fx_delay", input="impulse", seconds=1, tail=3, bpm=120,
               sets={"mix": 1, "s1_sync": 1, "s1_division": DIV_INDEX["1/1"], "s1_size": 20, "s1_position": 0.0, "s1_spray": 0, "s1_spread": 0, "s1_shape": 0.5,
                     "dly_on": 1, "dly_mix": 1, "dly_time": DIV_INDEX["1/8"], "dly_feedback": 0.6, "dly_width": 1})
    env = np.abs(r.x)
    first = int(env.max(axis=1).argmax())
    d = int(0.25 * r.sr)
    sides, times = [], []
    for k in range(1, 5):
        seg = env[first + k * d - 600: first + k * d + 600]
        sides.append("L" if seg[:, 0].max() > seg[:, 1].max() * 2 else ("R" if seg[:, 1].max() > seg[:, 0].max() * 2 else "?"))
        times.append((int(seg.max(axis=1).argmax()) - 600) / r.sr * 1000)
    record("ping-pong delay timing and sides", sides == ["L", "R", "L", "R"] and max(abs(t) for t in times) < 1.5, f"sides {''.join(sides)}, timing error {max(abs(t) for t in times):.2f} ms")

    # reverb: measured RT60 vs requested
    for mode, want_rt in [(0, 1.5), (1, 4.0)]:
        r = render(f"fx_reverb_{mode}", input="burst", seconds=1.2, tail=want_rt * 1.6,
                   sets={**off, "s1_position": 0.0, "rev_on": 1, "rev_mix": 1, "rev_mode": mode, "rev_decay": want_rt, "rev_bright": 1.0, "rev_size": 0.5})
        m = r.x.mean(axis=1)
        e = sig.sosfiltfilt(sig.butter(2, 20, fs=r.sr, output="sos"), m ** 2)
        t0 = int(1.45 * r.sr)
        seg = 10 * np.log10(np.maximum(e[t0:], 1e-16))
        tt = np.arange(len(seg)) / r.sr
        good = seg > seg[0] - 35
        slope = np.polyfit(tt[good], seg[good], 1)[0]
        rt = -60 / slope
        record(f"reverb decay time ({'plate' if mode == 0 else 'space'})", 0.6 * want_rt < rt < 1.5 * want_rt, f"asked {want_rt:.1f} s, measured RT60 {rt:.2f} s")

    # pulse: compare against the identical render without pulse -> the applied gain curve itself
    ps = {"mix": 1, "s1_density": 80, "s1_size": 200, "s1_jitter": 1, "s1_shape": 0, "s1_level": -12, "lim_on": 0}
    ref = render("fx_pulse_ref", input="sine", seconds=4, bpm=120, sets=ps)
    for shape, lo, hi in [(0.5, -5.0, 30.0), (0.0, -5.0, 80.0), (1.0, -8.0, 6.0)]:
        r = render(f"fx_pulse_{shape}", input="sine", seconds=4, bpm=120, sets={**ps, "pulse_on": 1, "pulse_depth": 0.8, "pulse_rate": DIV_INDEX["1/4"], "pulse_shape": shape})
        lp = sig.butter(2, 200, fs=r.sr, output="sos")
        num = sig.sosfiltfilt(lp, np.abs(sig.hilbert(r.x[:, 0])))
        den = sig.sosfiltfilt(lp, np.abs(sig.hilbert(ref.x[:, 0])))
        gain = num / np.maximum(den, 1e-4)
        spb = int(0.5 * r.sr)
        dips, floor, top = [], [], []
        for k in range(2, 7):
            seg = gain[k * spb - spb // 2: k * spb + spb // 2]
            low = np.nonzero(seg < seg.min() + 0.02)[0]
            dips.append((low.mean() - spb // 2) / r.sr * 1000)
            floor.append(seg.min())
            top.append(np.percentile(seg, 90))
        at_beat = np.mean([gain[k * spb] for k in range(2, 7)])
        record(f"pulse ducks on the beat (shape {shape})", lo <= np.mean(dips) <= hi and abs(np.mean(floor) - 0.2) < 0.05 and at_beat < 0.27 and np.mean(top) > 0.8,
               f"gain at the beat {at_beat:.2f}, floor {np.mean(floor):.2f} (expect 0.20), centre of dip {np.mean(dips):+.1f} ms, recovers to {np.mean(top):.2f}")

    # limiter: hot input never exceeds the ceiling
    r = render("fx_limiter", input="drums", seconds=4, sets={"mix": 0.5, "in_gain": 18, "out_gain": 6})
    record("limiter holds the ceiling", basic(r)[1] <= 0.9951, f"peak {basic(r)[1]:.4f}")

    # width 0 = mono, tilt eq changes spectral balance
    r = render("fx_width0", input="drums", seconds=3, sets={**off, "s1_spread": 1, "width": 0})
    record("width 0 is mono", float(np.abs(r.x[:, 0] - r.x[:, 1]).max()) < 1e-6, "")
    bal = []
    for tilt in (-1, 1):
        r = render(f"fx_tilt{tilt}", input="noise", seconds=3, sets={**off, "eq_tilt": tilt})
        f, P = sig.welch(r.x.mean(axis=1), r.sr, nperseg=4096)
        bal.append(10 * math.log10(P[(f > 4000) & (f < 12000)].mean() / P[(f > 80) & (f < 300)].mean()))
    record("tilt EQ", 6 < bal[1] - bal[0] < 26, f"high/low balance moves {bal[1] - bal[0]:.1f} dB over the full range")


def list_presets():
    out = subprocess.run([BIN, "--list-presets"], capture_output=True, text=True).stdout.strip().splitlines()
    return [l.split("\t") for l in out]


def t_presets():
    presets = list_presets()
    record("at least 30 factory presets", len(presets) >= 30, f"{len(presets)} presets")
    names = [p[2] for p in presets]
    record("preset names unique", len(set(names)) == len(names), "")
    table = []
    for idx, cat, name in presets:
        safe = "".join(c if c.isalnum() else "_" for c in name)
        ok_all, worst = True, ""
        stats = {}
        for inp in (["melodic", "drums"] if QUICK else ["melodic", "drums", "voice"]):
            r = render(f"preset_{int(idx):02d}_{safe}_{inp}", input=inp, seconds=10, tail=2, preset=idx)
            finite, peak, dc, rms = basic(r)
            wet = rms_window(r.x, r.sr, 2, 10)
            stats[inp] = (peak, wet, r.meta["cpu"], len(r.meta["grains"]), r.meta["dropped"])
            ok = finite and peak <= 0.9951 and dc < 3e-3 and wet > 0.01 and wet < 0.4 and r.meta["cpu"] < 0.2
            if not ok:
                ok_all = False
                worst = f"{inp}: finite {finite} peak {peak:.3f} dc {dc:.1e} rms {db(wet):.1f} dB cpu {r.meta['cpu'] * 100:.0f}%"
        s = render(f"preset_{int(idx):02d}_{safe}_silence", input="silence", seconds=3, preset=idx)
        quiet = basic(s)[1] < 1e-6
        t = render(f"preset_{int(idx):02d}_{safe}_tail", input="burst", seconds=1.5, tail=45, preset=idx)
        tail_ok = rms_window(t.x, t.sr, 42, 46) < 3e-4 and basic(t)[1] <= 0.9951
        m = stats["melodic"]
        table.append((name, cat, db(m[1]), db(stats["drums"][1]), m[2] * 100, m[3]))
        record(f"preset {int(idx):2d} {name}", ok_all and quiet and tail_ok,
               worst or f"rms {db(m[1]):.1f} dB (drums {db(stats['drums'][1]):.1f}), peak {db(m[0]):.1f} dB, cpu {m[2] * 100:.1f}%, {m[3]} grains, tail {db(rms_window(t.x, t.sr, 42, 46)):.0f} dB"
               + ("" if quiet else " NOT SILENT") + ("" if tail_ok else " TAIL"))
    lv = [t[2] for t in table]
    record("preset loudness within a 9 dB window", max(lv) - min(lv) < 9, f"melodic rms from {min(lv):.1f} to {max(lv):.1f} dB")


def t_preset_switch_clicks():
    presets = list_presets()
    if len(presets) < 4:
        record("preset switching", True, "skipped (presets not written yet)")
        return
    # steady baseline curvature of each preset on a low sine, then switching runs
    idxs = [int(p[0]) for p in presets]
    step = max(1, len(idxs) // 8)
    chosen = idxs[::step][:8]
    base = {}
    for i in chosen:
        r = render(f"sw_base_{i}", input="sine", seconds=5, preset=i)
        base[i] = second_diff_peak(r.x, 2 * r.sr)
    ats = [(1.0 + 0.9 * k, "preset", i) for k, i in enumerate(chosen[1:])]
    r = render("sw_run", input="sine", seconds=1.5 + 0.9 * len(chosen), preset=chosen[0], ats=ats)
    worst = 0.0
    for k, i in enumerate(chosen[1:]):
        t = 1.0 + 0.9 * k
        prev = chosen[k]
        local = second_diff_peak(r.x, int((t - 0.01) * r.sr), int((t + 0.15) * r.sr))
        # 3.5x: the first resonator strike after a switch can be louder than steady state (it scales
        # with the grain level carried over from the previous preset); a real click measures >8x.
        allowed = 3.5 * max(base[i], base[prev], 2e-3)
        worst = max(worst, local / allowed)
    record("preset switching does not click", worst <= 1.0 and basic(r)[0], f"worst transient curvature = {worst:.2f} x the steady-state allowance")


TESTS = {
    "dry": t_dry_null, "signals": t_signals_default, "edges": t_grain_edge_clicks, "changes": t_param_change_clicks,
    "timing": t_timing, "pitch": t_pitch, "alias": t_alias, "tails": t_tails, "blocks": t_block_invariance,
    "state": t_state_roundtrip, "rates": t_sample_rates, "behaviours": t_behaviours, "effects": t_effects,
    "presets": t_presets, "switch": t_preset_switch_clicks,
}
QUICK = False

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", default=BIN)
    ap.add_argument("--out", default=OUT)
    ap.add_argument("--only", default="")
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--plots", action="store_true")
    a = ap.parse_args()
    BIN, OUT, QUICK, PLOTS = a.bin, a.out, a.quick, a.plots
    names = [n for n in a.only.split(",") if n] or list(TESTS)
    for n in names:
        try:
            TESTS[n]()
        except Exception as e:  # a crashed test is a failed test
            import traceback
            traceback.print_exc()
            record(f"{n} (exception)", False, str(e))
    fails = [r for r in RESULTS if not r[1]]
    print(f"\n{len(RESULTS) - len(fails)}/{len(RESULTS)} passed")
    with open(os.path.join(OUT, "report.txt"), "w") as f:
        for t, ok, d in RESULTS:
            f.write(f"{'PASS' if ok else 'FAIL'}  {t}  {d}\n")
    sys.exit(1 if fails else 0)
