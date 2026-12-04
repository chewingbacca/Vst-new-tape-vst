#!/usr/bin/env python3
"""PB&J audio checks through the real plug-in processor (pbj_render). Run from the repository root after building.
Prints one line per check and exits non-zero if any fails."""
import json, os, subprocess, sys, tempfile
import numpy as np
from scipy.io import wavfile

R = next((p for p in ('build/pbj/pbj_render_artefacts/Release/pbj_render', 'build/pbj/pbj_render_artefacts/pbj_render') if os.path.exists(p)), None)
if R is None: sys.exit('pbj_render not built')
TMP = tempfile.mkdtemp(prefix='pbjqa')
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
    body = x[48000:7 * 48000]; lvl = db(rms(body)); levels.append(lvl); cpu.append(j['cpu'])
    problems = []
    if not np.isfinite(x).all(): problems.append('non-finite')
    if np.abs(x).max() > 0.996: problems.append(f'peak {np.abs(x).max():.3f}')
    if abs(lvl + 17.0) > 2.0: problems.append(f'level {lvl:.1f} dB')
    if abs(body.mean()) > 2e-3: problems.append(f'dc {body.mean():.4f}')
    if db(rms(x[-48000:])) > -80: problems.append(f'tail {db(rms(x[-48000:])):.0f} dB')
    if problems: bad.append(name + ': ' + ', '.join(problems))
check('all presets finite, bounded, balanced, DC-free, tails end', not bad, '; '.join(bad) if bad else f'levels {min(levels):.1f} .. {max(levels):.1f} dB')
check('CPU per preset below 10 % of one core', max(cpu) < 0.10, f'max {100 * max(cpu):.1f} %, mean {100 * np.mean(cpu):.1f} %')

# ---- host sync: every jam trigger lands on the (swung) grid at several tempos
for bpm, swing in ((90, 0.0), (127, 0.0), (174, 0.0), (120, 0.5)):
    x, j = render('--preset', 'Jam Session', '--set', f'jam_swing={swing}', '--bpm', bpm, '--phrase', 'held', '--seconds', 6, want_json=True)
    ev = [e for e in j['notes'] if e[1] in (0, 1)]
    worst = 0.0
    for s, kind, val in ev:
        ppq = s / j['sr'] * bpm / 60.0; D = 0.25
        k = np.floor(ppq / D + 0.5 - (0.25 if swing > 0 else 0.0))
        want = (k + (swing * 0.5 if int(k) & 1 else 0.0)) * D
        worst = max(worst, abs(ppq - want) * 60.0 / bpm * j['sr'])
    check(f'jam on the grid at {bpm} BPM, swing {swing}', len(ev) > 20 and worst <= 1.01, f'{len(ev)} triggers, worst {worst:.2f} samples')

# ---- loop jump: the groove re-locks, nothing explodes
x, j = render('--preset', 'Classic Grape', '--phrase', 'held', '--seconds', 8, '--loop', '2b,6b', want_json=True)
check('transport loop: finite, bounded, still playing', np.isfinite(x).all() and np.abs(x).max() <= 0.996 and rms(x[-96000:]) > 1e-3, f'{len(j["notes"])} triggers')

# ---- block size and sample rate
a = render('--preset', 'After School', '--phrase', 'held', '--seconds', 5, '--block', 64)
b = render('--preset', 'After School', '--phrase', 'held', '--seconds', 5, '--block', 1024)
c = render('--preset', 'After School', '--phrase', 'held', '--seconds', 5, '--block', 'rand')
check('same audio at block 64 / 1024', np.abs(a - b).max() < 1e-3, f'max diff {np.abs(a - b).max():.2e}')
check('same audio at random block sizes', np.abs(a - c).max() < 1e-2, f'max diff {np.abs(a - c).max():.2e}')
ref = None
for sr in (44100, 48000, 96000):
    x = render('--preset', 'Creamy', '--notes', '0.2:57:100:3', '--seconds', 4, '--sr', sr, '--set', 'mix_jelly=0', '--set', 'rev_on=0')
    seg = x[int(1.0 * sr):int(3.0 * sr), 0] * np.hanning(int(3.0 * sr) - int(1.0 * sr))
    sp = np.abs(np.fft.rfft(seg)); f = np.fft.rfftfreq(len(seg), 1 / sr)
    band = (f > 60) & (f < 400); peak = f[band][np.argmax(sp[band])]
    lvl = db(rms(x[sr:3 * sr]))
    ref = lvl if ref is None else ref
    # A in the Mid bass octave: 36 + 9 = MIDI 45 = 110 Hz
    check(f'bass pitch and level at {sr} Hz', abs(peak - 110.0) < 1.5 and abs(lvl - ref) < 1.0, f'{peak:.1f} Hz, {lvl:.1f} dB')

# ---- state: save and restore mid-render changes nothing
a = render('--preset', 'Sticky Knife', '--phrase', 'held', '--seconds', 5)
b = render('--preset', 'Sticky Knife', '--phrase', 'held', '--seconds', 5, '--state-roundtrip', 2.0)
check('state save / restore is transparent', np.abs(a - b).max() < 1e-3, f'max diff {np.abs(a - b).max():.2e}')

# ---- no clicks: preset changes and parameter jumps while a chord is held
x = render('--preset', 'Grape Cloud', '--phrase', 'held', '--seconds', 8, '--at', '2:preset=Preserves', '--at', '4:preset=Extra Smooth', '--at', '6:preset=Set Overnight')
check('preset change while holding: no click', maxstep(x) < 0.25, f'max step {maxstep(x):.3f}')
args = ['--preset', 'Extra Smooth', '--phrase', 'held', '--seconds', 8]
rng = np.random.default_rng(3)
for t in np.arange(0.5, 7.5, 0.25):
    for pid, lo, hi in (('squish', 0, 1), ('carve', 0, 1), ('spread', 0, 1), ('stick', 0, 1), ('toast', 0, 1), ('crust', -1, 1), ('mix_pb', 0, 1), ('mix_jelly', 0, 1),
                        ('j_cutoff', 200, 6000), ('pb_cutoff', 80, 1500), ('bread', 0, 1), ('j_width', 0, 1), ('pb_space', 0, 1), ('rev_mix', 0, 0.6)):
        args += ['--at', f'{t}:{pid}={rng.uniform(lo, hi):.3f}']
x = render(*args)
check('parameter jumps while holding: no click', maxstep(x) < 0.2, f'max step {maxstep(x):.3f}')

# ---- the bread, measured through the plug-in: squish pumps the pad, carve clears its lows
def pump(squish):
    x = render('--preset', 'Raspberry Pump', '--phrase', 'held', '--seconds', 6, '--set', f'squish={squish}', '--set', 'mix_pb=0', '--set', 'mix_jam=1', '--set', 'c_level=0.0001', '--set', 'rev_on=0', '--set', 'bread=1', '--set', 'spread=0', '--set', 'j_wobble=0')
    env = np.sqrt(np.convolve(np.square(x[:, 0]), np.ones(480) / 480, 'same'))[96000:240000]
    return db(np.percentile(env, 95)) - db(np.percentile(env, 5))
p0, p1 = pump(0.0), pump(1.0)
check('squish makes the pad pump', p1 > p0 + 6.0, f'{p0:.1f} dB -> {p1:.1f} dB swing')

print(f'\n{sum(results)}/{len(results)} checks passed')
sys.exit(0 if all(results) else 1)
