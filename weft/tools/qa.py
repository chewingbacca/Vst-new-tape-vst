#!/usr/bin/env python3
"""WEFT audio checks through the real plug-in processor (wf_render). Run from the repository root after building.
Prints one line per check and exits non-zero if any fails."""
import json, os, subprocess, sys, tempfile
import numpy as np
from scipy.io import wavfile

R = next((p for p in ('build/weft/wf_render_artefacts/Release/wf_render', 'build/weft/wf_render_artefacts/wf_render') if os.path.exists(p)), None)
if R is None: sys.exit('wf_render not built')
TMP = tempfile.mkdtemp(prefix='wfqa')
results = []

def check(name, ok, detail=''):
    results.append(bool(ok)); print(('PASS ' if ok else 'FAIL ') + name + (('  ' + detail) if detail else ''))

def render(*args, want_json=False):
    wav = os.path.join(TMP, 'o.wav'); js = os.path.join(TMP, 'o.json')
    subprocess.run([R, wav, *map(str, args), '--json', js], check=True, capture_output=True)
    sr, x = wavfile.read(wav)
    x = x.astype(np.float64)
    return (x, json.load(open(js))) if want_json else x

def db(v): return 20 * np.log10(max(float(v), 1e-12))
def rms(x): return float(np.sqrt(np.mean(np.square(x)))) if len(x) else 0.0
def maxstep(x): return float(np.abs(np.diff(x, axis=0)).max())
def sets(**kw): return [a for k, v in kw.items() for a in ('--set', f'{k}={v}')]
STILL = sets(streams=1, spread=0, jitter=0, detune=0, motion_amt=0, drift=0, couple=0, react=0, rev_on=0, glide=0, width=0, attack=0.005, release=0.02)

presets = [l.split('\t') for l in subprocess.run([R, '--list-presets'], capture_output=True, text=True).stdout.strip().split('\n')]
names = [p[2] for p in presets]
check('at least 30 factory presets, unique names', len(names) >= 30 and len(set(names)) == len(names), f'{len(names)} presets')
check('every category has presets', len({p[1] for p in presets}) >= 5, ', '.join(sorted({p[1] for p in presets})))

# ---- every preset on the built-in sample: finite, audible, under the ceiling, balanced, no DC, wide, dies after Hold is released
bad, levels, cpu, sides = [], [], [], []
for idx, cat, name in presets:
    x, j = render('--preset', idx, '--seconds', 20, '--tail', 40, want_json=True)
    body = x[4 * 48000:20 * 48000]
    m = np.mean(np.square(body), axis=1); c = np.cumsum(m); W = 2 * 48000
    lvl = 10 * np.log10(((c[W:] - c[:-W]) / W).max() + 1e-12); levels.append(lvl); cpu.append(j['cpu'])
    side = rms((body[:, 0] - body[:, 1]) / 2) / (rms(body.mean(axis=1)) + 1e-12); sides.append(side)
    problems = []
    if not np.isfinite(x).all(): problems.append('non-finite')
    if np.abs(x).max() > 0.996: problems.append(f'peak {np.abs(x).max():.3f}')
    if abs(lvl + 16.5) > 3.0: problems.append(f'level {lvl:.1f} dB')
    if abs(body.mean()) > 2e-3: problems.append(f'dc {body.mean():.4f}')
    if side < 0.2: problems.append(f'narrow {side:.2f}')
    if len(j['grains']) < 20: problems.append(f"only {len(j['grains'])} grains")
    if db(rms(x[-48000:])) > -80: problems.append(f'tail {db(rms(x[-48000:])):.0f} dB')
    if problems: bad.append(name + ': ' + ', '.join(problems))
check('all presets finite, bounded, balanced, DC-free, wide, tails end', not bad, '; '.join(bad) if bad else f'levels {min(levels):.1f} .. {max(levels):.1f} dB, side/mid {min(sides):.2f} .. {max(sides):.2f}')
check('CPU per preset below 10 % of one core', max(cpu) < 0.10, f'max {100 * max(cpu):.1f} %, mean {100 * np.mean(cpu):.1f} %')

# ---- silence until Hold or a key; keys transpose; release ends it
x = render('--phrase', 'none', '--seconds', 3)
check('silent with Hold off and no keys', np.abs(x).max() == 0.0, f'peak {np.abs(x).max():.2e}')
x, j = render('--phrase', 'single', '--seconds', 4, '--tail', 20, want_json=True)
ratios = np.array([g[3] for g in j['grains']])
check('a key plays the sample, transposed from C3', len(ratios) > 10 and rms(x[48000:3 * 48000]) > 0.01 and np.abs(np.abs(ratios) / 2 ** (-3 / 12) - 1).max() < 0.02, f'{len(ratios)} grains, mean speed {np.abs(ratios).mean():.3f} (A2 = 0.841)')
check('key release fades to silence', db(rms(x[-48000:])) < -90, f'{db(rms(x[-48000:])):.0f} dB')

# ---- the point of the thing: streams read different places
x, j = render('--preset', 'Plain Weave', '--seconds', 16, want_json=True)
g = np.array(j['grains']); per = [g[g[:, 1] == s][:, 2] for s in range(4)]
means = [float(np.mean(p)) for p in per]; span = [float(np.ptp(p)) for p in per]
check('streams read different places and travel', min(len(p) for p in per) > 20 and np.ptp(means) > 0.1 and min(span) > 0.1, 'mean positions ' + ' '.join(f'{m:.2f}' for m in means) + ', travel ' + ' '.join(f'{s:.2f}' for s in span))
a = np.interp(np.arange(0, 16 * 48000, 4800), g[g[:, 1] == 0][:, 0], g[g[:, 1] == 0][:, 2]); b = np.interp(np.arange(0, 16 * 48000, 4800), g[g[:, 1] == 1][:, 0], g[g[:, 1] == 1][:, 2])
cross = int(np.sum(np.diff(np.sign(a - b)) != 0))
check('streams cross over each other (weave)', cross >= 2, f'{cross} crossings in 16 s')

# ---- host sync
for bpm in (90, 120, 174):
    x, j = render(*STILL, *sets(burst_on=1, burst_sync=1, burst_div=7, burst_len=0.4, burst_stagger=0, density=30), '--bpm', bpm, '--seconds', 8, want_json=True)
    g = np.array(j['grains']); ppq = g[:, 0] / 48000 * bpm / 60; ph = (ppq / 0.5) % 1.0
    firsts = [ph[(np.floor(ppq / 0.5) == k)].min() * 0.5 * 60 / bpm * 48000 for k in range(1, int(ppq.max() / 0.5))]
    check(f'bursts start on the 1/8 grid at {bpm} BPM and stay inside their window', len(firsts) > 10 and max(firsts) <= 32 and ph.max() < 0.4 + 0.01, f'{len(firsts)} bursts, latest start {max(firsts):.1f} samples, latest grain at {ph.max():.3f} of the step')
for bpm in (100, 140):
    x, j = render(*STILL, *sets(motion_amt=1, motion_mode=0, motion_sync=1, motion_rate=4, density=40, position=0.5), '--bpm', bpm, '--seconds', 12, want_json=True)
    g = np.array(j['grains']); bar = 4 * 60 / bpm * 48000
    t = np.arange(bar, 3 * bar, 2400); p0 = np.interp(t, g[:, 0], g[:, 2]); p1 = np.interp(t + bar, g[:, 0], g[:, 2])
    check(f'motion repeats every bar at {bpm} BPM', np.abs(p0 - p1).max() < 0.01 and np.ptp(p0) > 0.4, f'repeat error {np.abs(p0 - p1).max():.4f}, travel {np.ptp(p0):.2f}')
x, j = render('--preset', 'Flock', '--bpm', 120, '--seconds', 12, '--loop', '0,8', want_json=True)
jumps = j['jumps']; w = 96; worst = max(maxstep(x[s - w:s + w]) for s in jumps); typical = np.percentile(np.abs(np.diff(x, axis=0)), 99.9)
check('host loop jump: no click, finite', len(jumps) >= 2 and np.isfinite(x).all() and worst < 6 * typical + 0.02, f'{len(jumps)} jumps, step {worst:.4f} vs usual {typical:.4f}')

# ---- block size and sample rate
a = render('--preset', 'Moth Holes', '--seconds', 6, '--block', 64); b = render('--preset', 'Moth Holes', '--seconds', 6, '--block', 1024); c = render('--preset', 'Moth Holes', '--seconds', 6, '--block', 'rand')
check('same audio at 64 / 1024 / random block sizes', np.abs(a - b).max() < 1e-4 and np.abs(a - c).max() < 1e-4, f'max difference {max(np.abs(a - b).max(), np.abs(a - c).max()):.2e}')
lv = {}
for sr in (44100, 48000, 96000):
    x, j = render('--preset', 'Lake Fog', '--seconds', 10, '--sr', sr, want_json=True)
    lv[sr] = (db(rms(x[2 * sr:])), float(np.median(np.abs([g[3] for g in j['grains']]))) * sr / 48000)
check('same level and pitch at 44.1 / 48 / 96 kHz', max(v[0] for v in lv.values()) - min(v[0] for v in lv.values()) < 1.5 and max(abs(v[1] - 1) for v in lv.values()) < 0.02, ', '.join(f'{k}: {v[0]:.1f} dB, speed x{v[1]:.3f}' for k, v in lv.items()))

# ---- a file from disk: loaded, read at the right place and pitch, survives save / restore
sr = 44100; t = np.arange(8 * sr); k = t // sr; stair = (0.5 * np.sin(2 * np.pi * 200 * (k + 1) * t / sr)).astype(np.float32)
wavfile.write(os.path.join(TMP, 'stair.wav'), sr, stair)
def hz(x, sr=48000): m = x[:, 0]; return float(np.sum((m[:-1] <= 0) & (m[1:] > 0))) / (len(m) / sr)
ok = True; got = []
for pos, want in ((0.06, 200), (0.44, 800), (0.94, 1600)):
    x = render('--sample', os.path.join(TMP, 'stair.wav'), *STILL, *sets(position=pos, size=100, density=20), '--seconds', 3)
    f = hz(x[48000:3 * 48000]); got.append(f'{f:.0f}'); ok = ok and abs(f - want) < 0.04 * want
check('loads a 44.1 kHz WAV and plays the right place at the right pitch', ok, 'Hz at 6 % / 44 % / 94 %: ' + ' '.join(got) + ' (200 800 1600)')
a = render('--sample', os.path.join(TMP, 'stair.wav'), '--preset', 'Braid', '--seconds', 6); b = render('--sample', os.path.join(TMP, 'stair.wav'), '--preset', 'Braid', '--seconds', 6, '--state-roundtrip', 3)
check('save / restore mid-song (with a loaded file) changes nothing', np.abs(a - b).max() < 1e-6, f'max difference {np.abs(a - b).max():.2e}')
mono = (stair[:sr * 2] * 0.5).astype(np.float32); wavfile.write(os.path.join(TMP, 'short.wav'), 22050, (mono * 32767).astype(np.int16))
x = render('--sample', os.path.join(TMP, 'short.wav'), '--preset', 'Nine Looms', '--seconds', 6)
check('16-bit mono 22 kHz file works', np.isfinite(x).all() and rms(x[48000:]) > 0.01, f'{db(rms(x[48000:])):.1f} dB')

# ---- changes while playing
x = render('--preset', 'Lake Fog', '--seconds', 12, '--at', '4:position=0.9', '--at', '6:spread=0.0', '--at', '8:out_gain=-12', '--at', '9:out_gain=0', '--at', '10:pitch=12')
typical = np.percentile(np.abs(np.diff(x, axis=0)), 99.9); worst = max(maxstep(x[int(t * 48000) - 64:int(t * 48000) + 480]) for t in (4, 6, 8, 9, 10))
check('parameter jumps do not click', worst < 4 * typical + 0.01, f'step {worst:.4f} vs usual {typical:.4f}')
x, j = render('--preset', 'Plain Weave', '--set', 'glide=4', '--set', 'motion_amt=0', '--set', 'drift=0', '--set', 'spread=0', '--set', 'jitter=0', '--set', 'couple=0', '--seconds', 12, '--at', '4:position=0.85', want_json=True)
g = np.array(j['grains']); at = lambda t: float(np.interp(t * 48000, g[:, 0], g[:, 2]))
check('Glide travels to a new setting instead of jumping', 0.36 < at(4.5) < 0.6 and at(5.5) > at(4.5) and abs(at(11.5) - 0.85) < 0.02, f'position {at(3.9):.2f} -> {at(4.5):.2f} -> {at(5.5):.2f} -> {at(11.5):.2f}')
args = []
for i, n in enumerate(names): args += ['--at', f'{1 + i * 0.5}:preset={n}']
x = render('--seconds', 2 + len(names) * 0.5, *args)
typical = np.percentile(np.abs(np.diff(x, axis=0)), 99.9); worst = max(maxstep(x[int((1 + i * 0.5) * 48000) - 64:int((1 + i * 0.5) * 48000) + 960]) for i in range(len(names)))
check('stepping through every preset while holding: finite, bounded, no bang', np.isfinite(x).all() and np.abs(x).max() <= 0.996 and worst < 0.5, f'peak {np.abs(x).max():.3f}, largest step at a change {worst:.3f} (usual {typical:.3f})')
a = render('--preset', 'Braid', '--seconds', 4, '--tail', 6)
b = render('--preset', 'Sprinkler', '--seconds', 4, '--tail', 6)
check('presets do not switch Hold: releasing Hold still ends the sound', db(rms(a[-48000:])) < -60 and db(rms(b[-48000:])) < -60, f'{db(rms(a[-48000:])):.0f} / {db(rms(b[-48000:])):.0f} dB')
x = render('--preset', 'Hand Claps Of Dust', '--set', 'out_gain=12', '--seconds', 8); y = render('--preset', 'Hand Claps Of Dust', '--set', 'out_gain=12', '--set', 'lim_on=0', '--seconds', 8)
check('limiter holds the ceiling', np.abs(x).max() <= 0.996 and np.abs(y).max() > 1.0, f'{np.abs(x).max():.3f} with, {np.abs(y).max():.2f} without')

print(f'{sum(results)} of {len(results)} checks passed')
sys.exit(0 if all(results) else 1)
