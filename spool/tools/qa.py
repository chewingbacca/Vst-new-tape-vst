#!/usr/bin/env python3
"""Spool render tests.

Drives the offline host (sp_render: tempo, transport, MIDI) and measures the results: NaN,
clipping, DC, clicks, note timing, pitch, loop length against the host tempo, the tape
behaviours (wear, fade, wow, flutter, dropouts, hiss, heads, split, varispeed), tails,
block-size invariance, state, sample rates, effects, macros, every factory preset and the
presets' measured character against the sound brief.

    python3 spool/tools/qa.py [--bin PATH] [--out DIR] [--only NAME[,NAME]] [--plots]
"""
import argparse, math, os, subprocess, sys
import numpy as np
import scipy.signal as sig

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "amalgam", "tools"))
import qa as A                      # shared measurement helpers and the render() wrapper
from qa import db, record, basic, hf_peak, rms_window, est_freq, note_hz, cents, onset, centroid, width, env_follow, freq_track, DIV, DIV_BEATS

A.BIN = os.path.join(ROOT, "build", "spool", "sp_render_artefacts", "Release", "sp_render")
A.OUT = os.path.join(ROOT, "out", "sp_qa")
render = A.render

# A plain tape: no wow, wear or fade, one head, a sine printed at a constant level.
CLEAN = {"wow": 0, "flutter": 0, "wear": 0, "fade": 0, "head_detune": 0, "rec_level": 0, "tape_tone": 20000,
         "osca_shape": 0, "flt_cutoff": 20000, "flt_env": 0, "flt_key": 0, "flt_reso": 0, "vel_sens": 0,
         "print_a": 0.002, "print_d": 0.05, "print_s": 1.0, "wob_pitch": 0}
# A short pluck, so every pass of the loop has a clear onset.
PLUCK = dict(CLEAN, print_a=0.001, print_d=0.03, print_s=0.0, osca_shape=2, flt_cutoff=6000)


def peaks(x, sr, ms=4, rel=0.15, dist=0.03):
    e = env_follow(x, sr, ms)
    pk, pr = sig.find_peaks(e, height=e.max() * rel, prominence=e.max() * rel * 0.6, distance=int(dist * sr))
    return pk, pr["peak_heights"]


# ------------------------------------------------------------------ tests
def t_basic():
    r = render("basic_single", seconds=3, tail=1, phrase="single")
    finite, peak, dc, rms = basic(r)
    record("basic: single note", finite and 0.01 < rms and peak < 1.0 and dc < 0.01,
           f"peak {db(peak):.1f} dB rms {db(rms):.1f} dB dc {dc:.5f} latency {r.meta['latency']}")
    r = render("basic_stack", seconds=4, tail=1, phrase="stack", sets={"heads": 4, "split_amount": 1})
    finite, peak, dc, rms = basic(r)
    record("basic: 24 notes x 4 heads", finite and peak <= 1.0 and r.meta["maxVoices"] == 16,
           f"peak {db(peak):.1f} dB rms {db(rms):.1f} dB voices {r.meta['maxVoices']} cpu {100 * r.meta['cpu']:.1f}%")
    r = render("basic_silence", seconds=2, phrase="none", sets={"echo_on": 1, "rev_on": 1, "pulse_on": 1, "splice_on": 1, "hiss": 1, "dropouts": 1})
    record("basic: no notes -> silence", basic(r)[1] < 1e-6, f"peak {db(basic(r)[1]):.0f} dB (hiss only exists on a running tape)")


def t_note_timing():
    times = [0.1003, 0.3337, 0.61, 0.9871, 1.25, 1.50001, 1.9]
    worst, worst_audio = 0, 0
    for sr in (44100, 48000, 96000, 192000):
        for block in ("rand", "32", "2048"):
            r = render(f"timing_{sr}_{block}", seconds=2.2, sr=sr, block=block, sets=dict(CLEAN, release=0.01, wow=1, flutter=1),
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
    record("timing: MIDI notes sample-accurate", worst <= 1, f"worst {worst:.0f} samples over 4 rates x 3 block sizes")
    record("timing: audio onset at the note", worst_audio < 0.3, f"worst {worst_audio:.3f} ms with wow and flutter at maximum")


def t_pitch():
    worst = 0
    for sr in (44100, 48000, 96000):
        notes = [28, 40, 52, 57, 69, 81, 93]
        r = render(f"pitch_{sr}", seconds=len(notes) * 0.6 + 0.2, sr=sr, bpm=120, sets=dict(CLEAN, loop_div=DIV["1/2"]),
                   notes=[(0.1 + i * 0.6, n, 100, 0.5) for i, n in enumerate(notes)])
        for i, n in enumerate(notes):
            a = int((0.1 + i * 0.6 + 0.08) * sr)
            worst = max(worst, abs(cents(est_freq(r.x[a:a + int(0.38 * sr), 0], sr), note_hz(n))))
    record("pitch: 6 octaves, 3 sample rates (first pass)", worst < 0.5, f"worst error {worst:.3f} cents")

    # Later passes: the tape is the only source, and every loop has a splice in it.
    r = render("pitch_loop", seconds=6, bpm=120, sets=dict(CLEAN, loop_div=DIV["1/4"]), notes=[(0.0, 69, 100, 6.0)])
    c = [cents(est_freq(r.x[int(t * 48000):int((t + 0.4) * 48000), 0], 48000), 440) for t in (1.05, 2.55, 4.05, 5.05)]
    record("pitch: holds on later passes", max(abs(v) for v in c) < 3.0, f"cents at passes 3 / 6 / 9 / 11: {[round(v, 2) for v in c]}")

    r = render("pitch_tune", seconds=1.2, sets=dict(CLEAN, master_tune=50, loop_div=DIV["1/1"]), notes=[(0.1, 69, 100, 1.0)])
    c1 = cents(est_freq(r.x[9600:48000, 0], 48000), 440)
    # Bend is tape speed: applied after the print, +12 semitones doubles the speed.
    r = render("pitch_bend", seconds=3, bpm=120, sets=dict(CLEAN, bend_range=12, loop_div=DIV["1/4"]), notes=[(0.0, 57, 100, 3.0)], extra=["--bend", "1.0:1.0"])
    c2 = cents(est_freq(r.x[int(1.6 * 48000):int(2.6 * 48000), 0], 48000), 220)
    r = render("pitch_bend_dn", seconds=3, bpm=120, sets=dict(CLEAN, bend_range=7, loop_div=DIV["1/4"]), notes=[(0.0, 69, 100, 3.0)], extra=["--bend", "0.0:-1.0"])
    c3 = cents(est_freq(r.x[int(0.3 * 48000):int(1.3 * 48000), 0], 48000), 440)
    record("pitch: tune / bend up after print / bend down during print", abs(c1 - 50) < 0.5 and abs(c2 - 1200) < 3 and abs(c3 + 700) < 3,
           f"tune {c1:+.2f} c (50), bend {c2:+.1f} c (1200), bend {c3:+.1f} c (-700)")


def t_loop():
    worst, first = 0, 0
    cases = [(120, "1/4", 48000), (97.3, "1/8", 44100), (140, "1/2", 96000), (174, "1/4T", 48000), (63.5, "1/16", 192000)]
    for bpm, div, sr in cases:
        L = DIV_BEATS[div] * 60 / bpm
        secs = max(3.0, 9 * L)
        r = render(f"loop_{bpm}_{div.replace('/', '-')}", seconds=secs, sr=sr, bpm=bpm, sets=dict(PLUCK, loop_div=DIV[div]), notes=[(0.0, 60, 100, secs)])
        pk, _ = peaks(r.x, sr, dist=L * 0.5)
        gaps = np.diff(pk) / sr
        if len(gaps) < 4:
            record("loop: passes found", False, f"{bpm} {div}: {len(pk)} onsets")
            return
        worst = max(worst, float(np.abs(gaps[1:] - L).max() * 1000))
        drift = abs((pk[-1] - pk[1]) / sr - L * (len(pk) - 2)) * 1000
        worst = max(worst, drift)
        first = max(first, abs(gaps[0] - L) * 1000)
    record("loop: length locked to the host tempo", worst < 0.3, f"worst pass-to-pass error {worst:.3f} ms over {len(cases)} tempo / division / rate cases, no drift")
    record("loop: the splice softens an attack at the loop start only slightly", first < 4.0, f"peak of pass 2 lands {first:.2f} ms later than a perfect repeat (6 ms splice crossfade)")

    r = render("loop_free", seconds=3, sets=dict(PLUCK, loop_sync=0, loop_ms=237), notes=[(0.0, 60, 100, 3.0)])
    pk, _ = peaks(r.x, 48000, dist=0.1)
    gaps = np.diff(pk) / 48
    record("loop: free length in ms", abs(np.median(gaps) - 237) < 0.3, f"median gap {np.median(gaps):.2f} ms (237)")

    # A sustained tone must loop without a level dip or a click at the splice.
    r = render("loop_seam", seconds=4, bpm=120, sets=dict(CLEAN, loop_div=DIV["1/8"]), notes=[(0.0, 45, 100, 4.0)])
    e = np.abs(sig.hilbert(r.x[:, 0]))[48000:3 * 48000]
    hfp = hf_peak(r.x, 48000, 0.5, 3.5)
    dip = float((e < 0.7 * e.max()).mean()) * 250
    record("loop: worst-case splice (phase flips) is a short dip, not a click", dip < 8 and hfp < 10 ** (-50 / 20),
           f"110 Hz sine, 27.5 cycles per loop: below -3 dB for {dip:.1f} ms of each 250 ms pass, {db(hfp):.0f} dB above 6 kHz")
    r = render("loop_seam_fit", seconds=4, bpm=120, sets=dict(CLEAN, loop_div=DIV["1/8"]), notes=[(0.0, 57, 100, 4.0)])
    e = np.abs(sig.hilbert(r.x[:, 0]))[48000:3 * 48000]
    record("loop: a tone that fits the loop is seamless", e.min() > 0.97 * e.max(), f"220 Hz sine, 55 cycles per loop: level ripple {db(e.min() / e.max()):.2f} dB")

    # Slow tempo: a bar no longer fits on the tape, so it is halved and stays in rhythm.
    r = render("loop_long", seconds=7, bpm=60, sets=dict(PLUCK, loop_div=DIV["1/1"]), notes=[(0.0, 60, 100, 7.0)])
    pk, _ = peaks(r.x, 48000, dist=0.5)
    gaps = np.diff(pk) / 48000
    record("loop: too long for the tape -> halved", abs(np.median(gaps) - 2.0) < 0.002, f"4 s bar at 60 bpm plays as {np.median(gaps):.3f} s loops")


def t_tape():
    sr = 48000
    base = dict(CLEAN, osca_shape=2, flt_cutoff=12000, loop_div=DIV["1/4"])
    held = [(0.0, 57, 100, 8.0)]

    def cen(r, t):
        return centroid(r.x[int(t * sr):int((t + 0.45) * sr)], sr)
    r0 = render("tape_fresh", seconds=8, bpm=120, sets=base, notes=held)
    r1 = render("tape_wear", seconds=8, bpm=120, sets=dict(base, wear=0.8), notes=held)
    c0 = [cen(r0, t) for t in (0.02, 3.52, 7.02)]
    c1 = [cen(r1, t) for t in (0.02, 1.52, 3.52, 7.02)]
    stable = abs(c0[2] / c0[0] - 1) < 0.03 and abs(db(rms_window(r0.x, sr, 7, 7.5) / rms_window(r0.x, sr, 0.5, 1.0))) < 0.3
    record("tape: with no wear it never changes", stable, f"centroid {c0[0]:.0f} -> {c0[2]:.0f} Hz over 16 passes")
    record("tape: wear dulls it pass after pass", c1[0] > c1[1] > c1[2] > c1[3] and c1[3] < 0.6 * c1[0], f"centroid {[round(c) for c in c1]} Hz at passes 1 / 4 / 8 / 15")

    r = render("tape_fade", seconds=8, bpm=120, sets=dict(base, fade=0.7), notes=held)
    lv = [rms_window(r.x, sr, t, t + 0.45) for t in (0.52, 1.52, 2.52, 3.52, 5.52)]
    ratios = [db(lv[i + 1] / lv[i]) for i in range(3)]
    record("tape: fade loses the same amount every pass", lv[4] < 0.3 * lv[0] and max(ratios) - min(ratios) < 0.8 and max(ratios) < -1,
           f"{np.mean(ratios) / 2:.2f} dB per pass (steps per two passes: {[round(v, 2) for v in ratios]})")

    # Wow: depth and rate of the pitch wander.
    w0 = render("tape_wow0", seconds=6, bpm=120, sets=dict(CLEAN, loop_div=DIV["1/4"]), notes=[(0.0, 81, 100, 6.0)])
    w1 = render("tape_wow1", seconds=6, bpm=120, sets=dict(CLEAN, loop_div=DIV["1/4"], wow=1.0, wow_rate=1.0, drift=1), notes=[(0.0, 81, 100, 6.0)])
    t0 = 1200 * np.log2(freq_track(w0.x[:, 0], sr, 1.0, 5.8, hop=0.01, win=0.05) / note_hz(81))
    t1 = 1200 * np.log2(freq_track(w1.x[:, 0], sr, 1.0, 5.8, hop=0.01, win=0.05) / note_hz(81))
    spec = np.abs(np.fft.rfft((t1 - t1.mean()) * np.hanning(len(t1))))
    fr = np.fft.rfftfreq(len(t1), 0.01)
    rate = fr[spec.argmax()]
    record("tape: wow depth and rate", np.percentile(np.abs(t0), 95) < 2 and 12 < np.percentile(np.abs(t1 - t1.mean()), 98) < 30 and 0.7 < rate < 1.35,
           f"off: ±{np.percentile(np.abs(t0), 95):.1f} c; full: ±{np.percentile(np.abs(t1 - t1.mean()), 98):.1f} c at {rate:.2f} Hz (about ±21 c at 1 Hz expected)")

    f1 = render("tape_flutter", seconds=4, bpm=120, sets=dict(CLEAN, loop_div=DIV["1/4"], flutter=1.0, drift=1), notes=[(0.0, 93, 100, 4.0)])
    tf = 1200 * np.log2(freq_track(f1.x[:, 0], sr, 1.0, 3.8, hop=0.004, win=0.03) / note_hz(93))
    spec = np.abs(np.fft.rfft((tf - tf.mean()) * np.hanning(len(tf))))
    fr = np.fft.rfftfreq(len(tf), 0.004)
    record("tape: flutter is fast and shallow", 6 < fr[spec[3:].argmax() + 3] < 13 and 2 < np.percentile(np.abs(tf - tf.mean()), 98) < 12,
           f"±{np.percentile(np.abs(tf - tf.mean()), 98):.1f} c at {fr[spec[3:].argmax() + 3]:.1f} Hz")

    # Drift apart: two loops of the same note share one transport (no beating) or have their own (beating).
    two = [(0.0, 69, 100, 8.0), (0.0, 69, 100, 8.0)]
    a = render("tape_drift0", seconds=8, bpm=120, sets=dict(CLEAN, loop_div=DIV["1/4"], wow=1, drift=0), notes=two)
    b = render("tape_drift1", seconds=8, bpm=120, sets=dict(CLEAN, loop_div=DIV["1/4"], wow=1, drift=1), notes=two)
    ea, eb = env_follow(a.x, sr, 20)[sr:7 * sr], env_follow(b.x, sr, 20)[sr:7 * sr]
    record("tape: drift apart gives each loop its own transport", ea.min() > 0.8 * ea.max() and eb.min() < 0.6 * eb.max(),
           f"two unison loops: level ripple {db(ea.min() / ea.max()):.1f} dB shared, {db(eb.min() / eb.max()):.1f} dB independent")

    d = render("tape_dropouts", seconds=10, bpm=120, sets=dict(CLEAN, loop_div=DIV["1/2"], dropouts=1.0), notes=[(0.0, 69, 100, 10.0)])
    e = env_follow(d.x, sr, 5)
    early, late = e[int(0.2 * sr):int(1.0 * sr)], e[int(8 * sr):int(9.8 * sr)]
    record("tape: dropouts scuff the loop", late.min() < 0.6 * late.max() and early.min() > 0.9 * early.max() and basic(d)[0],
           f"first pass ripple {db(early.min() / early.max()):.1f} dB, after 16 passes {db(late.min() / late.max()):.1f} dB")

    h = render("tape_hiss", seconds=3, tail=2, sets=dict(CLEAN, hiss=1.0, release=0.05, print_s=0.0, print_d=0.01), notes=[(0.2, 69, 100, 2.0)])
    while_, after = rms_window(h.x, sr, 1.0, 2.0), rms_window(h.x, sr, 3.0, 4.5)
    record("tape: hiss only while a tape is running", 1e-4 < while_ < 0.05 and after < 1e-6, f"{db(while_):.0f} dB while held, {db(after):.0f} dB after release")

    lo = render("tape_rec_lo", seconds=1.5, sets=dict(CLEAN, rec_level=0, loop_div=DIV["1/1"]), notes=[(0.1, 57, 100, 1.2)])
    hi = render("tape_rec_hi", seconds=1.5, sets=dict(CLEAN, rec_level=1, loop_div=DIV["1/1"]), notes=[(0.1, 57, 100, 1.2)])

    def thd(r):
        seg = r.x[int(0.4 * sr):int(1.2 * sr), 0]
        S = np.abs(np.fft.rfft(seg * np.hanning(len(seg))))
        f = np.fft.rfftfreq(len(seg), 1 / sr)
        fund = S[(f > 200) & (f < 240)].max()
        return S[(f > 640) & (f < 680)].max() / fund
    record("tape: record level saturates", thd(lo) < 0.002 and thd(hi) > 0.05, f"third harmonic {db(thd(lo)):.0f} dB -> {db(thd(hi)):.0f} dB")


def t_heads():
    sr = 48000
    r = render("heads_spacing", seconds=3, bpm=120, sets=dict(PLUCK, loop_div=DIV["1/2"], heads=3, head_offset=0.25, spread=1), notes=[(0.0, 60, 110, 3.0)])
    pk, _ = peaks(r.x[: int(0.95 * sr)], sr, rel=0.2, dist=0.1)
    t = pk / sr * 1000
    record("heads: spaced along the loop", len(pk) == 3 and abs(t[1] - t[0] - 250) < 2 and abs(t[2] - t[0] - 500) < 2,
           f"first-pass onsets at {np.round(t - t[0]).astype(int).tolist()} ms (loop 1000 ms, spacing 25 %)")
    record("heads: panned apart", width(r.x) > 0.3, f"side/mid {width(r.x):.2f}")

    # Split: after the print, the extra heads change speed to other notes of the scale.
    r = render("heads_split", seconds=6, bpm=120, sets=dict(CLEAN, loop_div=DIV["1/4"], heads=3, head_offset=0, split_amount=1, split_time=0.5, key=0, scale=1),
               notes=[(0.0, 60, 100, 6.0)])

    def partials(t0, t1):
        seg = r.x[int(t0 * sr):int(t1 * sr)].mean(axis=1)
        S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 19))
        f = np.fft.rfftfreq(1 << 19, 1 / sr)
        pk, _ = sig.find_peaks(S, height=S.max() * 0.15, distance=400)
        return [69 + 12 * math.log2(f[k] / 440) for k in pk if f[k] > 60]
    before, after = partials(0.05, 0.45), partials(3.0, 5.5)
    major = {0, 2, 4, 5, 7, 9, 11}
    ok = len(before) == 1 and len(after) == 3 and all(abs(s - round(s)) < 0.1 and round(s) % 12 in major for s in after)
    record("heads: split to scale notes after the print", ok, f"during print {[round(s, 2) for s in before]}, after {[round(s, 2) for s in after]} (MIDI notes)")


def t_varispeed():
    sr = 48000
    sets = dict(PLUCK, loop_div=DIV["1/4"], voice_mode=1, glide=0.3)
    r = render("vari_legato", seconds=6, bpm=120, sets=sets, notes=[(0.0, 57, 100, 2.6), (2.5, 69, 100, 3.4)])
    n = r.notes
    pk, _ = peaks(r.x, sr, dist=0.12)
    t = pk / sr
    g1, g2 = np.diff(t[(t > 0.4) & (t < 2.4)]), np.diff(t[t > 3.5])
    record("varispeed: legato note changes tape speed, no new print", len(n) == 2 and n[1, 3] == 1 and abs(np.median(g1) - 0.5) < 0.003 and abs(np.median(g2) - 0.25) < 0.003,
           f"loop period {np.median(g1) * 1000:.0f} ms -> {np.median(g2) * 1000:.0f} ms an octave up (second note logged as a slide)")
    r = render("vari_pitch", seconds=6, bpm=120, sets=dict(CLEAN, loop_div=DIV["1/4"], voice_mode=1, glide=0.4), notes=[(0.0, 57, 100, 2.6), (2.5, 64, 100, 3.4)])
    tr = 12 * np.log2(freq_track(r.x[:, 0], sr, 2.3, 5.8, hop=0.02, win=0.06) / 220)
    record("varispeed: glides to the new pitch", abs(tr[0]) < 0.1 and abs(np.median(tr[-40:]) - 7) < 0.05 and (np.diff(tr[5:40]) > -0.3).all(),
           f"0.00 -> {np.median(tr[-40:]):.2f} st (7), 10-90 % in {(np.argmax(tr > 6.3) - np.argmax(tr > 0.7)) * 0.02:.2f} s")
    r = render("vari_retrig", seconds=3, bpm=120, sets=sets, notes=[(0.0, 57, 100, 0.5), (1.0, 69, 100, 1.5)])
    record("varispeed: detached notes print a new loop", len(r.notes) == 2 and r.notes[1, 3] == 0, f"second note legato flag {int(r.notes[1, 3])}")
    w = render("vari_wobble", seconds=3, bpm=120, sets=dict(CLEAN, loop_div=DIV["1/1"], wob_pitch=1, wob_rate=6, wob_damp=0.2), notes=[(0.1, 69, 127, 2.8)])
    c = 1200 * np.log2(freq_track(w.x[:, 0], sr, 0.12, 1.9, hop=0.005, win=0.03) / 440)
    record("wobble: strike rings the pitch", np.abs(c[:60]).max() > 8 and np.abs(c[-60:]).max() < 0.3 * np.abs(c[:60]).max(), f"early ±{np.abs(c[:60]).max():.0f} c, late ±{np.abs(c[-60:]).max():.1f} c")


def t_clicks():
    low = dict(CLEAN, lim_on=0, loop_div=DIV["1/4"])
    r = render("click_ref", seconds=2, sets=low, notes=[(0.5, 45, 100, 1.0)])
    ref, rel = hf_peak(r.x, r.sr, 0.45, 0.6), hf_peak(r.x, r.sr, 1.45, 1.9)
    record("clicks: note on / off", ref < 10 ** (-50 / 20) and rel < 10 ** (-50 / 20), f"on {db(ref):.0f} dB, release {db(rel):.0f} dB above 6 kHz")
    notes = [(0.2 + i * 0.03, 36 + (i * 5) % 24, 100, 0.02) for i in range(60)]
    r = render("click_steal", seconds=3, sets=dict(low, release=3.0), notes=notes)
    s = hf_peak(r.x, r.sr, 0.15, 2.5)
    record("clicks: voice stealing", s < 10 ** (-50 / 20) and basic(r)[0], f"{db(s):.0f} dB above 6 kHz")
    jumps = [("tape_tone", 20000, 800), ("heads", 1, 4), ("split_amount", 0, 1), ("out_gain", 0, -12), ("macro_age", 0.5, 1), ("macro_wobble", 0.5, 1),
             ("macro_heads", 0.5, 1), ("macro_space", 0.5, 1), ("macro_pulse", 0.5, 1), ("macro_splice", 0.5, 1), ("width", 1, 0), ("eq_tilt", 0, 1),
             ("tilt_x", -1, 1), ("tilt_y", -1, 1), ("wow", 0, 1), ("spread", 0, 1), ("head_detune", 0, 30), ("wear", 0, 1), ("fade", 0, 1), ("voice_mode", 0, 1)]
    worst, worst_name = 0, ""
    for pid, a, b in jumps:
        sets = dict(low)
        sets[pid] = a
        r = render(f"click_jump_{pid}", seconds=2, sets=sets, notes=[(0.1, 45, 100, 1.8)], ats=[(1.0, pid, b)])
        base = max(hf_peak(r.x, r.sr, 0.6, 0.95), hf_peak(r.x, r.sr, 1.3, 1.8), 10 ** (-70 / 20))
        s = hf_peak(r.x, r.sr, 0.98, 1.1) / base
        if s > worst:
            worst, worst_name = s, pid
    record("clicks: parameter jumps", worst < 4.0, f"worst {worst_name}: {worst:.2f}x the steady HF level ({len(jumps)} parameters)")
    worst, worst_name = 0, ""
    for pid in ("echo_on", "rev_on", "pulse_on", "splice_on", "lim_on"):
        r = render(f"click_bypass_{pid}", seconds=3, sets=dict(low), notes=[(0.1, 45, 100, 2.8)], ats=[(1.0, pid, 1), (2.0, pid, 0)])
        base = max(hf_peak(r.x, r.sr, 0.6, 0.95), 10 ** (-70 / 20))
        s = max(hf_peak(r.x, r.sr, 0.99, 1.05), hf_peak(r.x, r.sr, 1.99, 2.05)) / base
        if s > worst:
            worst, worst_name = s, pid
    record("clicks: effect on/off", worst < 4.0, f"worst {worst_name}: {worst:.2f}x the steady HF level")
    sets = dict(low, splice_on=1, splice_prob=1)
    for i in range(16):
        sets[f"splice{i + 1}_type"] = 1 + i % 6
    r = render("click_splice", seconds=4, sets=sets, notes=[(0.0, 45, 100, 4.0)])
    s = hf_peak(r.x, r.sr, 0.3, 3.9)
    record("clicks: splice lane", s < 10 ** (-40 / 20), f"{db(s):.0f} dB above 6 kHz on a 110 Hz sine")


def t_tails():
    r = render("tail_release", seconds=2, tail=3, sets=dict(release=0.5), phrase="chord")
    late = rms_window(r.x, r.sr, 4.0, 5.0)
    record("tails: release reaches silence", late < 1e-6, f"rms 2 s after release {db(late):.0f} dB")
    hot = {"echo_on": 1, "echo_feedback": 0.93, "echo_mix": 1, "rev_on": 1, "rev_decay": 20, "rev_mix": 1, "rev_shimmer": 1, "rec_level": 1, "flt_reso": 1,
           "macro_space": 1, "macro_age": 1, "macro_heads": 1, "macro_wobble": 1, "heads": 4, "splice_on": 1, "splice_prob": 1, "hiss": 1, "dropouts": 1}
    r = render("tail_hot", seconds=6, tail=40, sets=hot, phrase="stack")
    finite, peak, dc, _ = basic(r)
    a, b, c = rms_window(r.x, r.sr, 5, 6), rms_window(r.x, r.sr, 25, 26), rms_window(r.x, r.sr, 45, 46)
    record("tails: everything at maximum decays", finite and peak <= 1.0 and b < a and c < 0.25 * a,
           f"peak {db(peak):.1f} dB; rms {db(a):.0f} -> {db(b):.0f} -> {db(c):.0f} dB at 5 / 25 / 45 s")
    r = render("tail_hold", seconds=30, tail=2, sets=dict(heads=4, split_amount=1, wear=1, rec_level=1, flt_reso=1, release=0.05), phrase="chord")
    record("tails: a held chord stays bounded for 30 s", basic(r)[0] and basic(r)[1] <= 1.0 and rms_window(r.x, r.sr, 31, 32) < 1e-5,
           f"peak {db(basic(r)[1]):.1f} dB, after release {db(rms_window(r.x, r.sr, 31, 32)):.0f} dB")
    r = render("tail_sustain", seconds=4, tail=1, sets=dict(release=0.05), notes=[(0.1, 60, 100, 0.3)], extra=["--cc", "0.05:64:127,2.0:64:0"])
    held, after = rms_window(r.x, r.sr, 1.0, 1.9), rms_window(r.x, r.sr, 2.5, 3.5)
    record("midi: sustain pedal", held > 0.005 and after < 1e-5, f"held {db(held):.0f} dB, after pedal up {db(after):.0f} dB")
    lo = render("vel_lo", seconds=1, sets=dict(CLEAN, vel_sens=1), notes=[(0.1, 60, 30, 0.8)])
    hi = render("vel_hi", seconds=1, sets=dict(CLEAN, vel_sens=1), notes=[(0.1, 60, 127, 0.8)])
    record("midi: velocity sensitivity", db(basic(hi)[3] / basic(lo)[3]) > 6, f"vel 30 vs 127: {db(basic(hi)[3] / basic(lo)[3]):.1f} dB")


def t_block_invariance():
    sets = {"heads": 3, "split_amount": 0.6, "wear": 0.5, "fade": 0.3, "dropouts": 0.6, "hiss": 0.4, "wow": 0.7, "flutter": 0.7, "splice_on": 1,
            "echo_on": 1, "rev_on": 1, "pulse_on": 1, "wob_pitch": 0.5, "lfo_speed": 0.3, "lfo_cutoff": 0.4}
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
    sets = {"heads": 3, "echo_on": 1, "splice_on": 1, "splice3_type": 4, "wear": 0.4, "loop_div": DIV["1/8"]}
    a = render("state_a", seconds=4, sets=sets, phrase="held")
    b = render("state_b", seconds=4, sets=sets, phrase="held", extra=["--state-roundtrip", "2.0"])
    ra, rb = rms_window(a.x, a.sr, 2.5, 4), rms_window(b.x, b.sr, 2.5, 4)
    record("state: save / restore mid-render", abs(db(ra) - db(rb)) < 1.5 and basic(b)[0], f"rms after restore {db(rb):.1f} dB vs {db(ra):.1f} dB")


def t_sample_rates():
    vals = []
    sets = {"heads": 2, "wear": 0.3, "echo_on": 1, "rev_on": 1, "pulse_on": 1, "metal": 0.3, "osca_shape": 2, "wow": 0, "flutter": 0, "head_detune": 0}
    for sr in (44100, 48000, 88200, 96000, 176400, 192000):
        r = render(f"sr_{sr}", seconds=4, sr=sr, block="rand", sets=sets, phrase="held")
        finite, peak, dc, rms = basic(r)
        vals.append((sr, db(rms), centroid(r.x, sr), 100 * r.meta["cpu"], finite and peak <= 1.0))
    rmss, cs = [v[1] for v in vals], [v[2] for v in vals]
    record("sample rates: 44.1-192 kHz consistent", all(v[4] for v in vals) and max(rmss) - min(rmss) < 1.5 and max(cs) / min(cs) < 1.3,
           "; ".join(f"{v[0] / 1000:g}k {v[1]:.1f} dB {v[2]:.0f} Hz cpu {v[3]:.1f}%" for v in vals))


def t_effects():
    sr = 48000
    hit = [(0.5, 60, 110, 0.1)]
    base = dict(PLUCK, release=0.05, loop_div=DIV["1/1"])
    r = render("fx_echo", seconds=5, bpm=120, sets=dict(base, echo_on=1, echo_mix=0.5, echo_time=DIV["1/4"], echo_feedback=0.5), notes=hit)
    pk, _ = peaks(r.x, sr, rel=0.04, dist=0.3)
    gaps = np.diff(pk) / sr
    record("fx: echo repeats on the beat", len(pk) >= 4 and np.abs(gaps[:3] - 0.5).max() < 0.004, f"{len(pk)} repeats, spacing {np.round(gaps[:4] * 1000, 1).tolist()} ms")
    r = render("fx_reverb", seconds=4, tail=4, sets=dict(base, rev_on=1, rev_mix=0.5, rev_decay=3), notes=hit)
    a, c = rms_window(r.x, sr, 1.0, 1.5), rms_window(r.x, sr, 7.0, 8.0)
    record("fx: reverb tail decays", a > 1e-3 and c < 0.05 * a, f"{db(a):.0f} -> {db(c):.0f} dB")
    r = render("fx_pulse", seconds=4, bpm=120, sets=dict(CLEAN, pulse_on=1, pulse_depth=0.8, pulse_rate=DIV["1/4"], loop_div=DIV["1/16"]), notes=[(0.0, 57, 100, 4.0)])
    e = env_follow(r.x, sr, 20)[sr:]
    dips, _ = sig.find_peaks(-e, prominence=e.max() * 0.3, distance=int(0.2 * sr))
    record("fx: pulse ducks on the beat", len(dips) >= 5 and np.abs(np.diff(dips) / sr - 0.5).max() < 0.02, f"{len(dips)} dips, spacing {np.diff(dips).mean() / 48:.0f} ms")
    r = render("fx_limiter", seconds=3, sets=dict(osca_shape=3, out_gain=12, heads=4, flt_cutoff=20000, rec_level=1), phrase="stack")
    record("fx: limiter holds the ceiling", basic(r)[1] <= 1.0, f"peak {db(basic(r)[1]):.2f} dBFS with +12 dB into it")
    lane = {f"splice{i + 1}_type": 0 for i in range(16)}
    lane.update({"splice5_type": 1, "splice13_type": 4})
    notes = [(i * 0.125, 48 + (i * 7) % 17, 100, 0.1) for i in range(32)]
    b2 = dict(PLUCK, loop_div=DIV["1/1"], release=0.02)
    dry = render("fx_splice_off", seconds=4, bpm=120, sets=dict(b2, **lane), notes=notes)
    wet = render("fx_splice_on", seconds=4, bpm=120, sets=dict(b2, splice_on=1, splice_prob=1, splice_div=DIV["1/16"], **lane), notes=notes)
    d = np.abs(wet.x - dry.x).max(axis=1)
    step = int(0.125 * sr)
    changed = [i for i in range(32) if d[i * step + 200:(i + 1) * step - 200].max() > 1e-3]
    record("fx: splice changes only its programmed steps", changed == [4, 12, 20, 28], f"steps changed: {changed}")
    # Macros move what they say they move.
    held = [(0.0, 57, 100, 6.0)]
    saw = dict(osca_shape=2, flt_cutoff=12000, wear=0.3)
    a = render("mac_age_lo", seconds=6, sets=dict(saw, macro_age=0.0), notes=held)
    b = render("mac_age_hi", seconds=6, sets=dict(saw, macro_age=1.0), notes=held)
    record("macro: Age darkens", centroid(b.x[3 * sr:], sr) < 0.5 * centroid(a.x[3 * sr:], sr), f"centroid {centroid(a.x[3 * sr:], sr):.0f} -> {centroid(b.x[3 * sr:], sr):.0f} Hz")
    a = render("mac_wob_lo", seconds=5, sets=dict(CLEAN, wow=0.2, macro_wobble=0.0), notes=[(0.0, 81, 100, 5.0)])
    b = render("mac_wob_hi", seconds=5, sets=dict(CLEAN, wow=0.2, macro_wobble=1.0), notes=[(0.0, 81, 100, 5.0)])
    ca = 1200 * np.log2(freq_track(a.x[:, 0], sr, 1.5, 4.8, win=0.05) / note_hz(81))
    cb = 1200 * np.log2(freq_track(b.x[:, 0], sr, 1.5, 4.8, win=0.05) / note_hz(81))
    record("macro: Wobble moves the transport", np.ptp(cb) > 4 * max(np.ptp(ca), 0.5), f"pitch wander {np.ptp(ca):.1f} c -> {np.ptp(cb):.1f} c peak to peak")
    a = render("mac_heads_lo", seconds=3, sets=dict(osca_shape=2, macro_heads=0.5), notes=[(0.0, 57, 100, 3.0)])
    b = render("mac_heads_hi", seconds=3, sets=dict(osca_shape=2, macro_heads=1.0), notes=[(0.0, 57, 100, 3.0)])
    record("macro: Heads widens", width(b.x[sr:]) > width(a.x[sr:]) + 0.1, f"side/mid {width(a.x[sr:]):.2f} -> {width(b.x[sr:]):.2f}")
    a = render("mac_space_lo", seconds=2, tail=2, sets=dict(base, macro_space=0), notes=hit)
    b = render("mac_space_hi", seconds=2, tail=2, sets=dict(base, macro_space=1), notes=hit)
    record("macro: Space adds tail", rms_window(b.x, sr, 2, 3.5) > 10 * max(rms_window(a.x, sr, 2, 3.5), 1e-7), f"tail {db(rms_window(a.x, sr, 2, 3.5)):.0f} -> {db(rms_window(b.x, sr, 2, 3.5)):.0f} dB")


# ------------------------------------------------------------------ presets
PHRASE = {"Bass": [(0.0, 36, 110, 0.9), (1.0, 36, 100, 0.4), (1.5, 39, 100, 0.4), (2.0, 43, 110, 0.9), (3.0, 34, 110, 0.9)],
          "Lead": [(0.0, 69, 100, 0.55), (0.5, 72, 100, 0.55), (1.0, 76, 110, 1.05), (2.0, 74, 100, 0.55), (2.5, 72, 90, 0.55), (3.0, 69, 110, 0.9)],
          "Pads": [(0.0, n, 90, 3.6) for n in (48, 55, 60, 64, 67)],
          "Textures": [(0.0, n, 90, 3.6) for n in (48, 55, 62, 67)],
          "Loops": [(0.0, n, 100, 3.9) for n in (45, 57, 60, 64)],
          "Splice": [(0.0, n, 100, 3.9) for n in (45, 57, 60, 64)]}
DEFAULT_PHRASE = [(0.0, 60, 100, 0.9), (1.0, 64, 90, 0.9), (2.0, 67, 100, 0.9), (3.0, 72, 110, 0.9)]


def loop_lock(x, sr, bpm):
    """Distance of the strongest rhythmic period of the (smoothed) level envelope from the 1/16
    or 1/8-triplet grid, as a fraction of a step; and how strong that period is (0..1)."""
    hop = 96
    e = env_follow(x, sr, 10)[::hop]
    o = np.maximum(np.diff(e), 0)
    o = o - o.mean()
    ac = np.correlate(o, o, mode="full")[len(o) - 1:]
    fs = sr / hop
    lo, hi = int(0.1 * fs), int(1.3 * fs)
    i = lo + int(ac[lo:hi].argmax())
    best = 1.0
    for step in (60.0 / bpm / 4, 60.0 / bpm / 3):
        k = i / fs / step
        best = min(best, abs(k - round(k)))
    return float(best), float(ac[i] / max(ac[0], 1e-12))


def list_presets():
    out = subprocess.run([A.BIN, "--list-presets"], capture_output=True, text=True).stdout
    return [tuple(l.split("\t")) for l in out.strip().splitlines()]


def t_presets():
    presets = list_presets()
    names = [p[2] for p in presets]
    record("presets: at least 30, unique names", len(presets) >= 30 and len(set(names)) == len(names), f"{len(presets)} factory presets")
    rows, bad = [], []
    for idx, cat, name in presets:
        ph = PHRASE.get(cat, DEFAULT_PHRASE)
        safe = "".join(c if c.isalnum() else "_" for c in name)
        r = render(f"preset_{int(idx):02d}_{safe}", seconds=4, tail=8, bpm=110, block="rand", preset=name, notes=ph)
        finite, peak, dc, _ = basic(r)
        body = r.x[: 4 * r.sr]
        p2 = np.convolve((body ** 2).mean(axis=1), np.ones(int(0.4 * r.sr)) / int(0.4 * r.sr), mode="valid")
        loud = float(np.sqrt(p2.max()))
        tail = rms_window(r.x, r.sr, 11.0, 12.0)
        problems = []
        if not finite: problems.append("non-finite")
        if peak > 1.0: problems.append(f"peak {db(peak):.1f}")
        if dc > 0.01: problems.append(f"dc {dc:.3f}")
        if not (-24 < db(loud) < -9): problems.append(f"level {db(loud):.1f}")
        if tail > loud * 0.5: problems.append("tail does not decay")
        if r.meta["cpu"] > 0.15: problems.append(f"cpu {100 * r.meta['cpu']:.0f}%")
        if problems:
            bad.append(f"{name}: {', '.join(problems)}")
        early, late = centroid(body[: r.sr], r.sr), centroid(body[3 * r.sr:], r.sr)
        rows.append((cat, name, db(loud), db(peak), centroid(body, r.sr), width(body), db(max(tail, 1e-9)), 100 * r.meta["cpu"], r.meta["maxVoices"],
                     loop_lock(body, r.sr, 110.0), late / max(early, 1.0)))
    record("presets: finite, level, DC, tails, CPU", not bad, "all clean" if not bad else "; ".join(bad[:6]))
    with open(os.path.join(A.OUT, "presets.csv"), "w") as f:
        f.write("category,name,loud_db,peak_db,centroid_hz,width,tail_db,cpu_pct,voices,grid_offset,late_over_early\n")
        for row in rows:
            row = row[:9] + (row[9][0], row[10])
            f.write(",".join(str(round(v, 3)) if isinstance(v, float) else str(v) for v in row) + "\n")
    lv = np.array([r[2] for r in rows if r[1] != "Init"])
    record("presets: loudness balance", lv.max() - lv.min() < 7, f"loudest 400 ms {lv.min():.1f}..{lv.max():.1f} dB (spread {lv.max() - lv.min():.1f} dB)")
    return rows


def t_brief(rows):
    """Measured character against the sound brief (amalgam/RESEARCH.md) and Spool's own brief (spool/DESIGN.md)."""
    by = {}
    for r in rows:
        by.setdefault(r[0], []).append(r)
    med = lambda cat, i: float(np.median([r[i] for r in by.get(cat, [])])) if cat in by else float("nan")
    allc = np.array([r[4] for r in rows if r[1] != "Init"])
    record("brief: clean and bright, softer than its siblings", 600 < np.median(allc) < 3500 and allc.max() < 8000,
           f"spectral centroid median {np.median(allc):.0f} Hz, range {allc.min():.0f}..{allc.max():.0f} Hz")
    record("brief: bass is low and centred", med("Bass", 4) < 900 and med("Bass", 5) < 0.35, f"Bass centroid {med('Bass', 4):.0f} Hz, side/mid {med('Bass', 5):.2f}")
    record("brief: pads and textures are wide", min(med("Pads", 5), med("Textures", 5)) > 0.25, f"side/mid Pads {med('Pads', 5):.2f}, Textures {med('Textures', 5):.2f}")
    wmax = max(r[5] for r in rows)
    record("brief: wide but mono-safe", wmax < 0.9, f"largest side/mid ratio {wmax:.2f}")
    loops = by.get("Loops", [])
    rhythmic = [r for r in loops if r[9][1] > 0.25]
    record("brief: loops lock to the host tempo", len(rhythmic) >= 4 and all(r[9][0] < 0.06 for r in rhythmic),
           f"{len(rhythmic)} of {len(loops)} Loops presets have a clear pulse; its period vs the 1/16 and 1/8-triplet grids at 110 bpm, as a fraction of a step: {[round(r[9][0], 3) for r in rhythmic]}")
    # Ageing: hold a chord for 12 s and compare the brightness of seconds 1-3 with seconds 10-12.
    held = [r for r in rows if r[0] in ("Loops", "Pads", "Textures", "Splice")]
    aged = []
    for r in held:
        safe = "".join(c if c.isalnum() else "_" for c in r[1])
        x = render(f"age_{safe}", seconds=12, bpm=110, preset=r[1], notes=[(0.0, n, 100, 12.0) for n in (48, 55, 60, 64)])
        aged.append(centroid(x.x[10 * x.sr:12 * x.sr], x.sr) / centroid(x.x[1 * x.sr:3 * x.sr], x.sr))
    n = sum(1 for a in aged if a < 0.9)
    record("brief: held sounds age", n >= 0.5 * len(held), f"{n} of {len(held)} held presets are at least 10 % duller after 10 s (median {100 * (1 - np.median(aged)):.0f} % duller)")


def t_preset_switch():
    presets = list_presets()
    ats = [(0.5 + i * 0.25, "preset", p[2]) for i, p in enumerate(presets)]
    secs = 1.0 + 0.25 * len(presets)
    r = render("preset_switch", seconds=secs, tail=4, block="rand", phrase="held", ats=ats)
    finite, peak, dc, _ = basic(r)
    d2 = np.abs(np.diff(r.x, n=2, axis=0)).max(axis=1)
    worst, wname = 0, ""
    for i in range(len(presets)):
        t = 0.5 + i * 0.25
        a = d2[int((t - 0.002) * r.sr):int((t + 0.004) * r.sr)].max()
        b = max(d2[int((t + 0.02) * r.sr):int((t + 0.24) * r.sr)].max(), d2[int((t - 0.2) * r.sr):int((t - 0.005) * r.sr)].max(), 2e-3)
        if a / b > worst:
            worst, wname = a / b, f"{presets[i - 1][2] if i else 'Init'} -> {presets[i][2]}"
    record("presets: switching while playing", finite and peak <= 1.0 and worst < 3.5, f"worst ({wname}) switch transient {worst:.2f}x the steady state, peak {db(peak):.1f} dB")


TESTS = {"basic": t_basic, "note_timing": t_note_timing, "pitch": t_pitch, "loop": t_loop, "tape": t_tape, "heads": t_heads, "varispeed": t_varispeed,
         "clicks": t_clicks, "tails": t_tails, "block": t_block_invariance, "state": t_state, "rates": t_sample_rates, "effects": t_effects,
         "presets": None, "switch": t_preset_switch}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", default=A.BIN)
    ap.add_argument("--out", default=A.OUT)
    ap.add_argument("--only", default="")
    ap.add_argument("--plots", action="store_true")
    a = ap.parse_args()
    A.BIN, A.OUT, A.PLOTS = a.bin, a.out, a.plots
    only = [s for s in a.only.split(",") if s]
    for name, fn in TESTS.items():
        if only and name not in only:
            continue
        try:
            if name == "presets":
                t_brief(t_presets())
            else:
                fn()
        except Exception as e:  # a crashed test is a failed test
            record(name, False, f"exception: {e!r}")
    fails = [r for r in A.RESULTS if not r[1]]
    print(f"\n{len(A.RESULTS) - len(fails)} / {len(A.RESULTS)} checks passed")
    os.makedirs(A.OUT, exist_ok=True)
    with open(os.path.join(A.OUT, "results.txt"), "w") as f:
        for t, ok, d in A.RESULTS:
            f.write(f"{'PASS' if ok else 'FAIL'}\t{t}\t{d}\n")
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
