#!/usr/bin/env python3
"""RIPSAW audio checks through the real plug-in processor (rs_render). Run from the repository root after building.
Prints one line per check and exits non-zero if any fails."""
import json, os, subprocess, sys, tempfile
import numpy as np
from scipy.io import wavfile

R = next((p for p in ('build/ripsaw/rs_render_artefacts/Release/rs_render', 'build/ripsaw/rs_render_artefacts/rs_render') if os.path.exists(p)), None)
if R is None: sys.exit('rs_render not built')
TMP = tempfile.mkdtemp(prefix='rsqa')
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
    if abs(lvl + 14.0) > 2.5: problems.append(f'level {lvl:.1f} dB')
    if abs(body.mean()) > 2e-3: problems.append(f'dc {body.mean():.4f}')
    if db(rms(x[-48000:])) > -80: problems.append(f'tail {db(rms(x[-48000:])):.0f} dB')
    if problems: bad.append(name + ': ' + ', '.join(problems))
check('all presets finite, bounded, balanced, DC-free, tails end', not bad, '; '.join(bad) if bad else f'levels {min(levels):.1f} .. {max(levels):.1f} dB')
check('CPU per preset below 10 % of one core', max(cpu) < 0.10, f'max {100 * max(cpu):.1f} %, mean {100 * np.mean(cpu):.1f} %')

# ---- host sync: every drum hit lands on the (swung) grid, including at breakcore tempos
for bpm, swing in ((90, 0.0), (140, 0.0), (174, 0.0), (190, 0.0), (160, 0.5)):
    x, j = render('--preset', 'Tar Pit', '--set', f'brk_swing={swing}', '--bpm', bpm, '--phrase', 'held', '--seconds', 6, want_json=True)
    ev = [e for e in j['notes'] if e[1] == 0]
    worst = 0.0
    for s, kind, val in ev:
        ppq = s / j['sr'] * bpm / 60.0; D = 0.25
        k = np.floor(ppq / D + 0.5 - (0.25 if swing > 0 else 0.0))
        want = (k + (swing * 0.5 if int(k) & 1 else 0.0)) * D
        worst = max(worst, abs(ppq - want) * 60.0 / bpm * j['sr'])
    check(f'break on the grid at {bpm} BPM, swing {swing}', len(ev) > 20 and worst <= 1.01, f'{len(ev)} hits, worst {worst:.2f} samples')

# ---- rolls: a chopped step plays more hits than the same step without the chop
def hits(chop):
    x, j = render('--preset', 'Tar Pit', '--bpm', 170, '--phrase', 'held', '--seconds', 6, '--set', f'x_s13={chop}', want_json=True)
    return len([e for e in j['notes'] if e[1] == 0])
h0, h4 = hits(0), hits(4)
check('a buzz roll adds hits', h4 > h0 + 8, f'{h0} -> {h4} hits')

# ---- loop jump: the break re-locks, nothing explodes
x, j = render('--preset', 'Meat Grinder', '--phrase', 'held', '--seconds', 8, '--loop', '2b,6b', want_json=True)
check('transport loop: finite, bounded, still playing', np.isfinite(x).all() and np.abs(x).max() <= 0.996 and rms(x[-96000:]) > 1e-3, f'{len(j["notes"])} events')

# ---- block size and sample rate
a = render('--preset', 'Red Mist', '--phrase', 'held', '--seconds', 5, '--block', 64)
b = render('--preset', 'Red Mist', '--phrase', 'held', '--seconds', 5, '--block', 1024)
c = render('--preset', 'Red Mist', '--phrase', 'held', '--seconds', 5, '--block', 'rand')
check('same audio at block 64 / 1024', np.abs(a - b).max() < 1e-3, f'max diff {np.abs(a - b).max():.2e}')
check('same audio at random block sizes', np.abs(a - c).max() < 1e-2, f'max diff {np.abs(a - c).max():.2e}')
ref = None
plain = ['--set', 'brk_run=2', '--set', 'osc_wave=2', '--set', 'osc_octave=2', '--set', 'osc_detune=0', '--set', 'osc_sync=0', '--set', 'osc_sub=0', '--set', 'gore_drive=0', '--set', 'rev_on=0', '--set', 'flt_cutoff=16000']
for sr in (44100, 48000, 96000):
    x = render('--preset', 'Blank Slate', '--notes', '0.2:57:100:3', '--seconds', 4, '--sr', sr, *plain)
    seg = x[int(1.0 * sr):int(3.0 * sr), 0] * np.hanning(int(3.0 * sr) - int(1.0 * sr))
    sp = np.abs(np.fft.rfft(seg)); f = np.fft.rfftfreq(len(seg), 1 / sr)
    band = (f > 60) & (f < 800); peak = f[band][np.argmax(sp[band])]
    lvl = db(rms(x[sr:3 * sr]))
    ref = lvl if ref is None else ref
    check(f'synth pitch and level at {sr} Hz', abs(peak - 220.0) < 1.5 and abs(lvl - ref) < 1.0, f'{peak:.1f} Hz, {lvl:.1f} dB')

# ---- state: save and restore mid-render changes nothing
a = render('--preset', 'Bone Saw', '--phrase', 'held', '--seconds', 5)
b = render('--preset', 'Bone Saw', '--phrase', 'held', '--seconds', 5, '--state-roundtrip', 2.0)
check('state save / restore is transparent', np.abs(a - b).max() < 1e-3, f'max diff {np.abs(a - b).max():.2e}')

# ---- no clicks: preset changes and parameter jumps while a chord is held (drumless presets, so any step is a click)
x = render('--preset', 'Stained Glass', '--phrase', 'held', '--seconds', 8, '--at', '2:preset=Empty Nave', '--at', '4:preset=Last Rites', '--at', '6:preset=Pipe Organ Zero')
check('preset change while holding: no click', maxstep(x) < 0.25, f'max step {maxstep(x):.3f}')
# A driven saw has edges of its own as steep as any click, so compare the 3 ms after each jump with the settled sound around it.
args = ['--preset', 'Empty Nave', '--phrase', 'held', '--seconds', 8]
rng = np.random.default_rng(3)
times = np.arange(2.0, 7.5, 0.25)   # after the slow attack has finished
for t in times:
    for pid, lo, hi in (('synth_level', 0, 1), ('rage', 0, 1), ('gore_drive', 0, 1), ('gore_tone', 0, 1), ('gore_cab', 0, 1), ('flt_cutoff', 200, 8000), ('flt_reso', 0, 0.8),
                        ('loud', 0, 1), ('rev_mix', 0, 0.6), ('wub_amt', 0, 1), ('osc_detune', 0, 1), ('osc_sub', 0, 1), ('gore_type', 0, 3)):
        args += ['--at', f'{t}:{pid}={rng.uniform(lo, hi):.3f}']
x = render(*args)
d = np.abs(np.diff(x, axis=0)).max(axis=1)
worst = 0.0
for t in times:
    i = int(t * 48000)
    at = d[i - 48:i + 144].max(); settled = max(d[i - 7200:i - 480].max(), d[i + 4800:i + 11520].max())
    worst = max(worst, at / max(settled, 1e-3))
# up to 2x is allowed: while one drive falls and a level rises, the sound in between is briefly steeper than either end
check('parameter jumps while holding: no click', worst < 2.0, f'steepest edge at a jump is {worst:.2f}x the settled sound')

# ---- pump: the kick ducks the synth
def pump(amount):
    x = render('--preset', 'Kill Floor', '--phrase', 'held', '--seconds', 6, '--set', f'pump={amount}', '--set', 'brk_level=0.0001', '--set', 'rev_on=0', '--set', 'amp_sustain=1')
    env = np.sqrt(np.convolve(np.square(x[:, 0]), np.ones(480) / 480, 'same'))[96000:240000]
    return db(np.percentile(env, 95)) - db(np.percentile(env, 5))
p0, p1 = pump(0.0), pump(1.0)
check('pump makes the synth duck under the kick', p1 > p0 + 6.0, f'{p0:.1f} dB -> {p1:.1f} dB swing')

# ---- glitch and rage do something and stay bounded
a = render('--preset', 'Static Halo', '--phrase', 'held', '--seconds', 5, '--set', 'gl_on=0')
b = render('--preset', 'Static Halo', '--phrase', 'held', '--seconds', 5)
check('glitch lane changes the audio, bounded', np.abs(a - b).max() > 0.05 and np.abs(b).max() <= 0.996, f'max diff {np.abs(a - b).max():.2f}')
def crest(rage):
    x = render('--preset', 'Iron Maw', '--phrase', 'held', '--seconds', 5, '--set', f'rage={rage}', '--set', 'lim_on=0')[48000:]
    return db(np.abs(x).max()) - db(rms(x)), db(rms(x))
(c0, l0), (c1, l1) = crest(0.0), crest(1.0)
check('rage squashes and gets louder', c1 < c0 - 1.0 and l1 > l0 + 1.0, f'crest {c0:.1f} -> {c1:.1f} dB, level {l0:.1f} -> {l1:.1f} dB')

print(f'\n{sum(results)}/{len(results)} checks passed')
sys.exit(0 if all(results) else 1)
