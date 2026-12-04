#!/usr/bin/env python3
"""WHITEOUT audio checks through the real plug-in processor (wo_render). Run from the repository root after building.
Prints one line per check and exits non-zero if any fails."""
import json, os, subprocess, sys, tempfile
import numpy as np
from scipy.io import wavfile

R = next((p for p in ('build/whiteout/wo_render_artefacts/Release/wo_render', 'build/whiteout/wo_render_artefacts/wo_render') if os.path.exists(p)), None)
if R is None: sys.exit('wo_render not built')
TMP = tempfile.mkdtemp(prefix='woqa')
results = []

def check(name, ok, detail=''):
    results.append(ok); print(('PASS ' if ok else 'FAIL ') + name + (('  ' + detail) if detail else ''))

def render(*args, want_json=False):
    wav = os.path.join(TMP, 'o.wav'); js = os.path.join(TMP, 'o.json')
    subprocess.run([R, wav, *map(str, args), '--json', js], check=True, capture_output=True)
    sr, x = wavfile.read(wav)
    x = x.astype(np.float64)
    return (x, json.load(open(js))) if want_json else x

def db(v): return 20 * np.log10(max(float(v), 1e-12))
def rms(x): return float(np.sqrt(np.mean(np.square(x)))) if len(x) else 0.0
def maxstep(x): return float(np.abs(np.diff(x, axis=0)).max())

presets = [l.split('\t') for l in subprocess.run([R, '--list-presets'], capture_output=True, text=True).stdout.strip().split('\n')]
names = [p[2] for p in presets]
check('at least 30 factory presets, unique names', len(names) >= 30 and len(set(names)) == len(names), f'{len(names)} presets')
check('every category has presets', len({p[1] for p in presets}) >= 5, ', '.join(sorted({p[1] for p in presets})))

# ---- every preset: finite, audible, under the ceiling, balanced, no DC, dies after release
bad, levels, cpu = [], [], []
for idx, cat, name in presets:
    x, j = render('--preset', idx, '--phrase', 'chord', '--seconds', 8, '--tail', 24, want_json=True)
    body = x[48000:7 * 48000]
    # loudness = the loudest 400 ms, so plucks that die away are judged by their hit, not by the silence after it
    m = np.mean(np.square(x[:8 * 48000]), axis=1); win = np.convolve(m, np.ones(19200) / 19200, 'valid')
    lvl = db(np.sqrt(win.max())); levels.append(lvl); cpu.append(j['cpu'])
    problems = []
    if not np.isfinite(x).all(): problems.append('non-finite')
    if np.abs(x).max() > 0.996: problems.append(f'peak {np.abs(x).max():.3f}')
    if abs(lvl + 12.5) > 3.5: problems.append(f'level {lvl:.1f} dB')
    if abs(body.mean()) > 2e-3: problems.append(f'dc {body.mean():.4f}')
    if db(rms(x[-48000:])) > -80: problems.append(f'tail {db(rms(x[-48000:])):.0f} dB')
    if problems: bad.append(name + ': ' + ', '.join(problems))
check('all presets finite, bounded, balanced, DC-free, tails end', not bad, '; '.join(bad) if bad else f'levels {min(levels):.1f} .. {max(levels):.1f} dB')
check('CPU per preset below 10 % of one core', max(cpu) < 0.10, f'max {100 * max(cpu):.1f} %, mean {100 * np.mean(cpu):.1f} %')

# ---- host sync: every arp note lands on the (swung) grid
for bpm, swing in ((90, 0.0), (140, 0.0), (174, 0.0), (120, 0.5)):
    x, j = render('--preset', 'Flurry', '--set', f'arp_swing={swing}', '--set', 'arp_glitch=0', '--bpm', bpm, '--phrase', 'held', '--seconds', 6, want_json=True)
    ev = [e for e in j['notes'] if e[1] == 2]
    worst = 0.0
    for s, kind, val in ev:
        ppq = s / j['sr'] * bpm / 60.0; D = 0.25
        k = np.floor(ppq / D + 0.5 - (0.25 if swing > 0 else 0.0))
        want = (k + (swing * 0.5 if int(k) & 1 else 0.0)) * D
        worst = max(worst, abs(ppq - want) * 60.0 / bpm * j['sr'])
    check(f'arp on the grid at {bpm} BPM, swing {swing}', len(ev) > 20 and worst <= 1.01, f'{len(ev)} notes, worst {worst:.2f} samples')

def notes(*sets):
    a = ['--preset', 'Flurry', '--bpm', 140, '--phrase', 'held', '--seconds', 6]
    for s in sets: a += ['--set', s]
    x, j = render(*a, want_json=True)
    return [e for e in j['notes'] if e[1] == 2]
n0, n1, n2 = notes('arp_glitch=0'), notes('arp_glitch=0', 'a_s1=4', 'a_s5=4', 'a_s9=4', 'a_s13=4'), notes('arp_glitch=1')
check('ratchet steps add notes', len(n1) > len(n0) + 8, f'{len(n0)} -> {len(n1)} notes')
check('glitch changes the line and repeats exactly', [e[2] for e in n2] != [e[2] for e in n0] and n2 == notes('arp_glitch=1'), f'{len(n2)} notes')

# ---- loop jump: the arp re-locks, nothing explodes
x, j = render('--preset', 'Broken Sequencer', '--phrase', 'held', '--seconds', 8, '--loop', '2b,6b', want_json=True)
check('transport loop: finite, bounded, still playing', np.isfinite(x).all() and np.abs(x).max() <= 0.996 and rms(x[-96000:]) > 1e-3, f'{len(j["notes"])} events')

# ---- block size and sample rate
a = render('--preset', 'Stutter Bloom', '--phrase', 'held', '--seconds', 5, '--block', 64)
b = render('--preset', 'Stutter Bloom', '--phrase', 'held', '--seconds', 5, '--block', 1024)
c = render('--preset', 'Stutter Bloom', '--phrase', 'held', '--seconds', 5, '--block', 'rand')
check('same audio at block 64 / 1024', np.abs(a - b).max() < 1e-3, f'max diff {np.abs(a - b).max():.2e}')
check('same audio at random block sizes', np.abs(a - c).max() < 2e-2, f'max diff {np.abs(a - c).max():.2e}')
ref = None
plain = ['--set', 'osc_wave=1', '--set', 'osc_detune=0', '--set', 'drift=0', '--set', 'pump_amt=0', '--set', 'squash=0']
for sr in (44100, 48000, 96000):
    x = render('--preset', 'Clean Chip', '--notes', '0.2:57:100:3', '--seconds', 4, '--sr', sr, *plain)
    seg = x[int(1.0 * sr):int(3.0 * sr), 0] * np.hanning(int(3.0 * sr) - int(1.0 * sr))
    sp = np.abs(np.fft.rfft(seg)); f = np.fft.rfftfreq(len(seg), 1 / sr)
    band = (f > 60) & (f < 800); peak = f[band][np.argmax(sp[band])]
    lvl = db(rms(x[sr:3 * sr]))
    ref = lvl if ref is None else ref
    check(f'synth pitch and level at {sr} Hz', abs(peak - 220.0) < 1.5 and abs(lvl - ref) < 1.0, f'{peak:.1f} Hz, {lvl:.1f} dB')

# ---- state: save and restore mid-render changes nothing
a = render('--preset', 'Jerk Chain', '--phrase', 'held', '--seconds', 5)
b = render('--preset', 'Jerk Chain', '--phrase', 'held', '--seconds', 5, '--state-roundtrip', 2.0)
check('state save / restore is transparent', np.abs(a - b).max() < 1e-3, f'max diff {np.abs(a - b).max():.2e}')

# ---- no clicks: preset changes and parameter jumps while a chord is held
def edges(x, times):
    d = np.abs(np.diff(x, axis=0)).max(axis=1); worst = 0.0
    for t in times:
        i = int(t * 48000)
        at = d[i - 48:i + 144].max(); settled = max(d[i - 7200:i - 480].max(), d[i + 4800:i + 11520].max())
        worst = max(worst, at / max(settled, 1e-3))
    return worst
x = render('--preset', 'Powder', '--phrase', 'held', '--seconds', 8, '--at', '2:preset=Lace Curtain', '--at', '4:preset=Tape In The Snow', '--at', '6:preset=Pixel Choir')
w = edges(x, (2, 4, 6))
check('preset change while holding: no click', w < 2.0, f'steepest edge at a change is {w:.2f}x the settled sound')
args = ['--preset', 'Powder', '--phrase', 'held', '--seconds', 8]
rng = np.random.default_rng(3)
times = np.arange(2.0, 7.5, 0.25)
for t in times:
    for pid, lo, hi in (('blow_drive', 0, 1), ('blow_tone', 0, 1), ('blow_type', 0, 2), ('squash', 0, 1), ('pump_amt', 0, 1), ('flt_cutoff', 200, 8000), ('flt_reso', 0, 0.8),
                        ('rev_mix', 0, 0.8), ('echo_mix', 0, 0.6), ('chorus', 0, 1), ('osc_detune', 0, 1), ('osc_width', 0, 1), ('osc_layer', 0, 1), ('osc_sub', 0, 1), ('gate_depth', 0, 1)):
        args += ['--at', f'{t}:{pid}={rng.uniform(lo, hi):.3f}']
x = render(*args)
w = edges(x, times)
# up to 2x is allowed: while one drive falls and a level rises, the sound in between is briefly steeper than either end
check('parameter jumps while holding: no click', w < 2.0, f'steepest edge at a jump is {w:.2f}x the settled sound')

# ---- the chain, measured through the plug-in
def swing_db(*sets):
    a = ['--preset', 'Clean Saw Stack', '--bpm', 120, '--phrase', 'held', '--seconds', 6]
    for s in sets: a += ['--set', s]
    x = render(*a)
    env = np.sqrt(np.convolve(np.square(x[:, 0]), np.ones(480) / 480, 'same'))[96000:240000]
    return db(np.percentile(env, 95)) - db(np.percentile(env, 5))
p0, p1 = swing_db('pump_amt=0'), swing_db('pump_amt=1')
check('pump makes the sound duck on the beat', p1 > p0 + 6.0, f'{p0:.1f} dB -> {p1:.1f} dB swing')
g1 = swing_db('pump_amt=0', 'gate_on=1')
check('gate lane cuts the sound', g1 > p0 + 12.0, f'{p0:.1f} dB -> {g1:.1f} dB swing')
def tail_drop(pump):
    # a short note, then only reverb: how far does the tail fall across the beat at 2.0 s?
    x = render('--preset', 'Clean Saw Stack', '--bpm', 120, '--notes', '0.1:60:110:0.3', '--seconds', 4, '--set', 'rev_mix=0.6', '--set', 'rev_decay=8', '--set', f'pump_amt={pump}')
    return db(rms(x[int(1.95 * 48000):int(1.995 * 48000)])) - db(rms(x[int(2.004 * 48000):int(2.02 * 48000)]))
t0, t1 = tail_drop(0), tail_drop(1)
check('the reverb tail is pumped too (space comes first)', t1 > t0 + 10.0, f'tail falls {t0:.1f} dB across the beat without pump, {t1:.1f} dB with')
def level(vel, squash):
    x = render('--preset', 'Clean Saw Stack', '--notes', f'0.1:60:{vel}:3', '--seconds', 3.5, '--set', 'vel_sens=1', '--set', f'squash={squash}', '--set', 'lim_on=0', '--set', 'rev_on=0')
    return db(rms(x[48000:144000]))
r0, r1 = level(127, 0) - level(15, 0), level(127, 1) - level(15, 1)
check('squash brings quiet playing up', r1 < r0 - 6.0, f'loud-to-quiet gap {r0:.1f} dB -> {r1:.1f} dB')

print(f'\n{sum(results)}/{len(results)} checks passed')
sys.exit(0 if all(results) else 1)
