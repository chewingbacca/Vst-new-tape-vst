#!/usr/bin/env python3
"""Builds the "Mercury Series" preset bank for Xfer Serum 2.

Every preset starts from a genuine Serum 2 init patch (tools/template/Default.SerumPreset) and
changes only parameters whose names, ranges and wire types were seen in real Serum-saved files.
The .SerumPreset container is: "XferJson\\0", uint64 length, JSON metadata, uint32 size of the
CBOR, uint32 2, then a zstd frame holding one CBOR map (the synth state).

    pip install cbor2 zstandard
    python3 serum2/tools/make_bank.py            # writes serum2/Mercury Series/<Category>/*.SerumPreset
"""
import copy, hashlib, json, math, os, shutil, struct, sys
import cbor2, zstandard

HERE = os.path.dirname(os.path.abspath(__file__))
TEMPLATE = os.path.join(HERE, "template", "Default.SerumPreset")
OUT = os.path.join(os.path.dirname(HERE), "Mercury Series")
AUTHOR = "Meniscus Audio"
MAGIC = b"XferJson\x00"


def read(path):
    b = open(path, "rb").read()
    assert b[:9] == MAGIC
    jl, = struct.unpack_from("<Q", b, 9)
    meta = json.loads(b[17:17 + jl])
    off = 17 + jl
    clen, enc = struct.unpack_from("<II", b, off)
    assert enc == 2
    return meta, cbor2.loads(zstandard.ZstdDecompressor().decompress(b[off + 8:], max_output_size=clen + 64))


def write(path, meta, data):
    c = cbor2.dumps(data)
    z = zstandard.ZstdCompressor(level=3).compress(c)
    meta = dict(meta, hash=hashlib.md5(z).hexdigest())
    m = json.dumps(meta, separators=(",", ":")).encode()
    with open(path, "wb") as f:
        f.write(MAGIC + struct.pack("<Q", len(m)) + m + struct.pack("<II", len(c), 2) + z)


# Factory wavetables: (path relative to Serum's Tables folder, frames). Only tables whose exact
# path and size were seen in real presets.
WT = {
    "default": ("S2 Tables/Default Shapes.wav", 18432),
    "basic": ("Analog/Basic Shapes.wav", 14336),
    "mini": ("Analog/Basic Mini.wav", 8192),
    "juno": ("Analog/PWM Juno.wav", 229376),
    "acid": ("Analog/Acid.wav", 81920),
    "oscar": ("S2 Tables/Analog/DM - OSCAR.wav", 8192),
    "warmsub": ("S2 Tables/Analog/Warm Sub.wav", 4096),
    "opl": ("S2 Tables/Digital/Basic OPL.wav", 16384),
    "harm": ("S2 Tables/Digital/Harmonic Series Smooth.wav", 49152),
    "dying": ("S2 Tables/Digital/Dying Sine.wav", 524288),
    "fmpiano": ("S2 Tables/Digital/FM Piano.wav", 4096),
}
# Approximate positions of the classic shapes in "Basic Shapes" (table position runs 0..256).
SINE, TRI, SAW, SQR, PULSE = 0.0, 43.0, 85.0, 128.0, 171.0

FX_TYPE = {"FXDistortion": 0, "FXChorus": 3, "FXDelay": 4, "FXReverb": 6}
SRC = {"wheel": 1, "env1": 2, "env2": 3, "env3": 4, "lfo1": 6, "lfo2": 7, "lfo3": 8, "vel": 16, "key": 17, "at": 18,
       "m1": 25, "m2": 26, "m3": 27, "m4": 28}
# destination -> (module type, module index, parameter name, parameter id)
def dest(name):
    kind, _, what = name.partition(".")
    osc = {"a": 0, "b": 1, "c": 2, "sub": 4}
    if kind in osc and what in ("vol", "pan", "oct", "pitch", "fine"):
        pid = {"vol": ("kParamVolume", 1), "pan": ("kParamPan", 2), "oct": ("kParamOctave", 3), "pitch": ("kParamPitch", 4), "fine": ("kParamFine", 5)}[what]
        return ("Oscillator", osc[kind], pid[0], pid[1])
    if kind in ("a", "b", "c") and what in ("pos", "warp"):
        return ("WTOsc", osc[kind], "kParamTablePos" if what == "pos" else "kParamWarp", 6 if what == "pos" else 0)
    if kind == "flt":
        pid = {"cut": ("kParamFreq", 3), "res": ("kParamReso", 4), "drive": ("kParamDrive", 5)}[what]
        return ("VoiceFilter", 0, pid[0], pid[1])
    if kind == "amp":
        pid = {"attack": ("kParamAttack", 0), "decay": ("kParamDecay", 2), "release": ("kParamRelease", 4)}[what]
        return ("Env", 0, pid[0], pid[1])
    raise KeyError(name)


def cutoff(hz):
    """Hz -> Serum's normalised cutoff. The curve is assumed logarithmic from 9 Hz to 19 kHz
    (one known calibration point: 0.5 is about 425 Hz)."""
    return max(0.0, min(1.0, math.log(hz / 9.0) / math.log(19000.0 / 9.0)))


def osc(table="basic", pos=SAW, vol=0.75, oct=0, semi=0, fine=0, uni=1, det=0.2, pan=0, warp=None, warp_amt=0.0, phase_rand=None):
    return dict(table=table, pos=pos, vol=vol, oct=oct, semi=semi, fine=fine, uni=uni, det=det, pan=pan, warp=warp, warp_amt=warp_amt, phase_rand=phase_rand)


class Preset:
    def __init__(self, name, category, desc, tags):
        self.name, self.category, self.desc, self.tags = name, category, desc, tags
        self.oscs = {}
        self.sub = None
        self.hum = None
        self.flt = None
        self.amp = (0.002, 0.0, 0.5, 1.0, 0.2)       # attack, hold, decay, sustain, release
        self.env2 = None
        self.lfos = {}
        self.mods = []
        self.fx = []
        self.glob = {}
        self.macros = []

    # ---- sound sources
    def A(self, **k): self.oscs[0] = osc(**k); return self
    def B(self, **k): self.oscs[1] = osc(**k); return self
    def C(self, **k): self.oscs[2] = osc(**k); return self
    def Sub(self, vol=0.6, oct=-1, shape="kTriangle", direct=False): self.sub = (vol, oct, shape, direct); return self
    def Hum(self, vol=0.15, color=0.5): self.hum = (vol, color); return self      # the noise oscillator's default sample is a mains hum
    # ---- shaping
    def F(self, hz, res=10.0, type="MgL24", drive=0.0, key=False): self.flt = (type, hz, res, drive, key); return self
    def Amp(self, a, d, s, r, hold=0.0): self.amp = (a, hold, d, s, r); return self
    def Env2(self, a, d, s, r, to="flt.cut", amt=30.0): self.env2 = (a, d, s, r); return self.mod("env2", to, amt)
    def lfo(self, n, hz=None, mode="Free", rise=0.0, smooth=0.0):
        """hz=None keeps Serum's own default rate, which is tempo-synced."""
        self.lfos[n - 1] = (hz, mode, rise, smooth); return self
    def mod(self, src, to, amt, bipolar=False): self.mods.append((src, to, float(amt), bipolar)); return self
    def macro(self, label, to, amt, value=0.0):
        n = len(self.macros) + 1
        self.macros.append((label, value))
        return self.mod(f"m{n}", to, amt)
    # ---- effects (order = order in the rack)
    def dist(self, drive=30.0, wet=100.0, mode="kTube"): self.fx.append(("FXDistortion", {"kParamMode": mode, "kParamDrive": drive, "kParamWet": wet})); return self
    def chorus(self, wet=35.0, rate=0.4, depth=12.0): self.fx.append(("FXChorus", {"kParamBeatSync": 0.0, "kParamRate": rate, "kParamDepth": depth, "kParamWet": wet})); return self
    def delay(self, wet=25.0, fb=40.0): self.fx.append(("FXDelay", {"kParamFeedback": fb, "kParamWet": wet})); return self      # time stays at Serum's tempo-synced default
    def reverb(self, wet=25.0, size=45.0, type="kPlate"): self.fx.append(("FXReverb", {"kParamType": type, "kParamSize": size, "kParamWet": wet})); return self
    # ---- voice
    def mono(self, glide=0.0, legato=True):
        self.glob.update({"kParamMonoToggle": 1.0})
        if glide > 0: self.glob["kParamPortamentoTime"] = glide
        if legato: self.glob["kParamLegato"] = 1.0
        return self
    def poly(self, n=16): self.glob["kParamPolyCount"] = float(n); return self
    def bend(self, st): self.glob.update({"kParamBendRangeUp": float(st), "kParamBendRangeDn": -float(st)}); return self
    def level(self, v): self.glob["kParamMasterVolume"] = v; return self


def set_params(node, params):
    """Only non-default values are written; a module left alone keeps the string "default"."""
    cur = node.get("plainParams")
    if not isinstance(cur, dict):
        cur = {}
    for k, v in params.items():
        cur[k] = v if isinstance(v, str) else float(v)
    node["plainParams"] = cur


def build(p, template):
    d = copy.deepcopy(template)
    use_filter = p.flt is not None
    for i in range(3):
        o = p.oscs.get(i)
        node = d[f"Oscillator{i}"]
        if o is None:
            if i == 0:
                set_params(node, {"kParamEnable": 0.0})
            continue
        prm = {"kParamEnable": 1.0}
        if o["vol"] != 0.75: prm["kParamVolume"] = o["vol"]
        if o["oct"]: prm["kParamOctave"] = o["oct"]
        if o["semi"]: prm["kParamPitch"] = o["semi"]
        if o["fine"]: prm["kParamFine"] = o["fine"]
        if o["pan"]: prm["kParamPan"] = o["pan"]
        if o["uni"] > 1: prm.update({"kParamUnison": o["uni"], "kParamDetune": o["det"]})
        if i == 0 and len(prm) == 1:
            prm = {}                                   # oscillator A is on in the init patch
        if prm: set_params(node, prm)
        wt = node[f"WTOsc{i}"]
        path, frames = WT[o["table"]]
        wt["relativePathToWT"], wt["numFrames"] = path, frames
        wprm = {}
        if o["pos"]: wprm["kParamTablePos"] = o["pos"]
        if o["warp"]: wprm.update({"kParamWarpMenu": o["warp"], "kParamWarp": o["warp_amt"]})
        if o["phase_rand"] is not None: wprm["kParamRandomPhase"] = o["phase_rand"]
        if wprm: set_params(wt, wprm)
        if use_filter:
            set_params(d[f"RoutingSlot{i}"], {"kParamRoutingDest": "kRoutingDestFilter"})
    if p.sub:
        vol, octv, shape, direct = p.sub
        prm = {"kParamEnable": 1.0, "kParamVolume": vol}
        if octv: prm["kParamOctave"] = octv
        set_params(d["Oscillator4"], prm)
        if shape != "kSaw": set_params(d["Oscillator4"]["SubOsc4"], {"kParamShape": shape})
        if use_filter or direct:
            set_params(d["RoutingSlot4"], {"kParamRoutingDest": "kRoutingDestDirect" if direct else "kRoutingDestFilter"})
    if p.hum:
        set_params(d["Oscillator3"], {"kParamEnable": 1.0, "kParamVolume": p.hum[0]})
        if p.hum[1] != 0.5: set_params(d["Oscillator3"]["NoiseOsc3"], {"kParamColor": p.hum[1]})
        if use_filter: set_params(d["RoutingSlot3"], {"kParamRoutingDest": "kRoutingDestFilter"})
    if use_filter:
        ftype, hz, res, drive, key = p.flt
        prm = {"kParamEnable": 1.0, "kParamType": ftype, "kParamFreq": cutoff(hz), "kParamReso": res}
        if drive: prm["kParamDrive"] = drive
        if key: prm["kParamKeyTrack"] = 1.0
        set_params(d["VoiceFilter0"], prm)
    a, h, dec, s, r = p.amp
    prm = {"kParamAttack": a, "kParamDecay": dec, "kParamSustain": s, "kParamRelease": r}
    if h: prm["kParamHold"] = h
    set_params(d["Env0"], prm)
    if p.env2:
        a, dec, s, r = p.env2
        set_params(d["Env1"], {"kParamAttack": a, "kParamDecay": dec, "kParamSustain": s, "kParamRelease": r})
    for n, (hz, mode, rise, smooth) in p.lfos.items():
        prm = {}
        if hz is not None: prm.update({"kParamBeatSync": 0.0, "kParamRate": max(0.02, hz)})
        if mode != "Free": prm["kParamMode"] = mode
        if rise: prm["kParamRise"] = rise
        if smooth: prm["kParamSmooth"] = smooth
        if prm: set_params(d[f"LFO{n}"], prm)
    for i, (label, value) in enumerate(p.macros):
        d[f"Macro{i}"]["name"] = label
        if value: set_params(d[f"Macro{i}"], {"kParamValue": value})
    assert len(p.mods) <= 32
    for i, (src, to, amt, bipolar) in enumerate(p.mods):
        mtype, mid, pname, pid = dest(to)
        slot = d[f"ModSlot{i}"]
        slot.update({"destModuleID": mid, "destModuleParamID": pid, "destModuleParamName": pname, "destModuleTypeString": mtype, "source": [SRC[src], 0]})
        prm = {"kParamAmount": amt}
        if bipolar: prm["kParamBipolar"] = 1.0
        slot["plainParams"] = prm
    if p.fx:
        d["FXRack0"]["FX"] = [{name: {"plainParams": {k: (v if isinstance(v, str) else float(v)) for k, v in prm.items()}}, "kUIParamMixOrGain": 0.0, "type": FX_TYPE[name]}
                             for name, prm in p.fx]
    if p.glob:
        set_params(d["Global0"], p.glob)
    for k, v in (("presetName", p.name), ("presetAuthor", AUTHOR), ("presetDescription", p.desc), ("tags", p.tags)):
        d[k] = v
    return d


def check_wire_types(node, path="", inside=False):
    """Serum expects every number inside plainParams to be a float (a bool or int there can crash it)."""
    if isinstance(node, dict):
        for k, v in node.items():
            check_wire_types(v, f"{path}/{k}", inside or k == "plainParams")
    elif isinstance(node, list):
        for i, v in enumerate(node):
            check_wire_types(v, f"{path}[{i}]", inside)
    elif inside and not isinstance(node, (float, str)):
        raise TypeError(f"{path}: {type(node).__name__} inside plainParams")


def main():
    sys.path.insert(0, HERE)
    from bank import PRESETS
    meta0, template = read(TEMPLATE)
    names = [p.name for p in PRESETS]
    assert len(set(names)) == len(names), "duplicate preset names"
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    count = {}
    for p in PRESETS:
        data = build(p, template)
        check_wire_types(data)
        meta = dict(meta0, presetName=p.name, presetAuthor=AUTHOR, presetDescription=p.desc, tags=p.tags)
        folder = os.path.join(OUT, p.category)
        os.makedirs(folder, exist_ok=True)
        path = os.path.join(folder, p.name + ".SerumPreset")
        write(path, meta, data)
        m2, d2 = read(path)                      # read back: container, hash and payload intact
        assert d2 == data and m2["hash"] == hashlib.md5(open(path, "rb").read()[17 + struct.unpack_from("<Q", open(path, "rb").read(), 9)[0] + 8:]).hexdigest()
        count[p.category] = count.get(p.category, 0) + 1
    print(len(PRESETS), "presets:", ", ".join(f"{k} {v}" for k, v in count.items()))


if __name__ == "__main__":
    main()
