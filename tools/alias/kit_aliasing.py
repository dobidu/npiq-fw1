#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - aliasing of the KIT's 8 voices by predicted partials (plan 04-09 AC-1; docs/ALIASING.md "KIT").
# Host only (numpy).
#
#   kit_aliasing.py KIT_TONE [--out report.txt]
#
# Why not a 4x render: kit.c fixes its rate (#define FS 44117.647f), and not every rate-bound constant derives from it
# (the clap's burst spacing is 450 samples, the crossfade 32 samples, the noise is white per sample). A guarded
# NPIQ_KIT_FS would not give the same voice at 4x. So, per AC-1, the KIT is measured by its predicted partials:
#
# 1. Model. Each voice's deterministic part is rewritten here from kit.c. That covers the drums' and the hats'
#    phase-modulated sines, the snare's and the click's sines, with the voice's own parabolic sine (npiq_sin_turn),
#    pitch and index envelopes, and frequency clamps. Each is evaluated at L = 32 times Fs in double precision: a
#    continuous-time voice, with nothing folded.
# 2. Check. The model taken at every L-th sample is the voice at Fs. It is compared with the voice's own render
#    (host/kit_tone), the residual in dB. For the hats the replica adds the voice's noise (xorshift32, same seed) and
#    its TPT high-pass, so the check covers the whole voice.
# 3. Alias. The model's energy above Fs / 2 is what the voice folds back. Each component goes to fold(f). The hats'
#    components are then weighted by the high-pass at the frequency where they land.
#
# The noise parts (snare, hats, clap, click) are generated at Fs. They have no image above Nyquist, and the TPT SVF is
# the bilinear transform, which does not alias. They are not sources.
#
# Metrics per hit (first 200 ms, a rectangular window with a 20 ms half-cosine fade at the end):
#   PAR     partial power over alias power in 20 Hz..16 kHz, dB (SAR's analogue; "harmonics" do not apply)
#   PARF    the same over 20 Hz..Nyquist
#   AMAX    the largest alias bin in 20 Hz..16 kHz, dB relative to the largest partial bin
#   A2k     the largest alias bin below 2 kHz, dBFS on the louder channel
#   fa      where AMAX lands, Hz
# The KIT is not gated (AC-1): each voice gets a verdict against the threshold's numbers (PAR >= 60, AMAX <= -70).
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from alias_common import FS, fold  # noqa: E402

L = 32
MS_LEN = 200.0
NAMES = ["kick", "snare", "chat", "ohat", "clap", "ltom", "htom", "click"]
# kit.c inst_def: decay default (ms), pan, ceiling; default colour (snare 60, the rest 40)
DDEF = [450, 200, 45, 450, 250, 350, 300, 5]
PAN = [0, 0, 15, 15, -10, -25, 25, 30]
CEIL = [0.25, 0.15, 0.07, 0.07, 0.11, 0.10, 0.10, 0.05]
F_MAX = 0.45


EXACT = [False]   # diagnosis only: the model with a true sine, to tell the FM sidebands from the parabola's harmonics


def sin_turn(p):
    """npiq_sin_turn: the parabolic sine of core/util/dspmath.h (sign flipped)."""
    if EXACT[0]:
        return -np.sin(2 * np.pi * p)
    x = 2.0 * p - 1.0
    ax = np.abs(x)
    y = 4.0 * x * (1.0 - ax)
    return 0.225 * (y * np.abs(y) - y) + y


def sin_pi(x):
    ax = abs(x)
    y = 4.0 * x * (1.0 - ax)
    return 0.225 * (y * abs(y) - y) + y


def decay60(samples):
    return 2.0 ** (-9.9657843 / max(samples, 1.0))


def params(inst, tune, color, cents):
    """The hit's values, as npiq_kit_hit sets them."""
    ratio = 2.0 ** (max(-2400, min(2400, tune + max(-2400, min(2400, cents)))) / 1200.0)
    ms = FS / 1000.0
    mix = color * 0.01
    q = {"ratio": ratio, "env_k": decay60(DDEF[inst] * ms), "mix": mix}
    if inst in (0, 5, 6):
        kick = inst == 0
        fe = (50.0 if kick else (92.0 if inst == 5 else 148.0)) * ratio / FS
        q["f0"] = min(max(fe, 0.0), F_MAX)
        q["fd"] = min(max(fe * (3.0 if kick else 0.7), 0.0), F_MAX - q["f0"])
        q["penv_k"] = decay60((45.0 if kick else 120.0) * ms)
        q["r"] = 2.0 if kick else 1.5
        q["index"] = mix * (0.5 if kick else 0.3)
        q["env2_k"] = decay60((10.0 if kick else 25.0) * ms)
    elif inst == 1:
        q["f0"] = min(185.0 * ratio / FS, F_MAX)
        q["f2"] = min(330.0 * ratio / FS, F_MAX)
        q["env2_k"] = decay60(DDEF[inst] * ms * 0.5)
        q["index"] = mix
    elif inst in (2, 3):
        q["f0"] = min(5400.0 * ratio / FS, F_MAX)
        q["f2"] = min(5400.0 * 1.4831 * ratio / FS, F_MAX)
        q["index"] = 0.4 + 0.6 * mix
        q["hp_fc"] = 7000.0 * ratio
    elif inst == 7:
        q["f0"] = min(2800.0 * ratio / FS, F_MAX)
        q["index"] = mix * 0.6
    return q


def model(inst, q, n, lmul):
    """The deterministic part at lmul x Fs, n samples at Fs (n * lmul at the model's rate). None: no such part."""
    m = np.arange(n * lmul, dtype=np.float64)
    t = m / lmul                                   # time in samples at Fs
    env = q["env_k"] ** t
    if inst in (0, 5, 6):
        penv = q["penv_k"] ** t
        f = q["f0"] + q["fd"] * penv               # turns a sample at Fs
        ph = np.concatenate(([0.0], np.cumsum(f[:-1]) / lmul)) % 1.0
        ph2 = np.concatenate(([0.0], np.cumsum(f[:-1] * q["r"]) / lmul)) % 1.0
        env2 = q["env2_k"] ** t
        return sin_turn((ph + q["index"] * env2 * sin_turn(ph2)) % 1.0) * env
    if inst == 1:
        if q["index"] >= 1.0:
            return None
        env2 = q["env2_k"] ** t
        tt = 0.5 * (sin_turn((q["f0"] * t) % 1.0) + sin_turn((q["f2"] * t) % 1.0))
        return (1.0 - q["index"]) * tt * env2
    if inst in (2, 3):
        return 0.75 * sin_turn((q["f0"] * t + q["index"] * sin_turn((q["f2"] * t) % 1.0)) % 1.0)  # before HP, env
    if inst == 7:
        return (1.0 - q["index"]) * sin_turn((q["f0"] * t) % 1.0) * env
    return None


def hp_gain(f, fc):
    """|H| of the hats' TPT high-pass (k = 1.4142) at f, with g from the voice's own tan (fast sine ratio)."""
    w = min(max(fc / FS, 0.001), F_MAX)
    g = sin_pi(w) / sin_pi(0.5 - w)
    t = np.tan(np.pi * np.minimum(np.asarray(f) / FS, 0.4999)) / g
    s = 1j * t
    return np.abs(s * s / (s * s + 1.4142 * s + 1.0))


def hat_replica(q, n, inst, seed=1):
    """The hat voice at Fs with its noise and filter, as kit.c runs it (float64): the check of step 2."""
    st = (seed ^ ((0x9E3779B9 * (inst + 1)) & 0xFFFFFFFF)) & 0xFFFFFFFF or 0x6E706971
    w = min(max(q["hp_fc"] / FS, 0.001), F_MAX)
    g = sin_pi(w) / sin_pi(0.5 - w)
    k = 1.4142
    a1 = 1.0 / (1.0 + g * (g + k))
    a2 = g * a1
    a3 = g * a2
    ic1 = ic2 = 0.0
    fmv = model(inst, q, n, 1)
    env = q["env_k"] ** np.arange(n)
    y = np.zeros(n)
    for i in range(n):
        st ^= (st << 13) & 0xFFFFFFFF
        st ^= st >> 17
        st ^= (st << 5) & 0xFFFFFFFF
        nz = (st >> 8) * (2.0 / 16777216.0) - 1.0
        x = fmv[i] + 0.25 * nz
        v3 = x - ic2
        v1 = a1 * ic1 + a2 * v3
        v2 = ic2 + a2 * ic1 + a3 * v3
        ic1 = 2.0 * v1 - ic1
        ic2 = 2.0 * v2 - ic2
        hi = x - k * v1 - v2
        y[i] = max(-1.0, min(1.0, hi * env[i]))
    return y


def analyse(inst, q, n, amp, onset=False):
    xm = model(inst, q, n, L)
    if xm is None:
        return None
    nl = len(xm)
    hats = inst in (2, 3)
    if hats:
        xm = xm * (q["env_k"] ** (np.arange(nl) / L))
    w = np.ones(nl)
    nf = int(0.020 * FS * L)
    w[nl - nf:] = 0.5 * (1 + np.cos(np.pi * np.arange(nf) / nf))
    if not onset:   # a 1 ms half-cosine fade-in: the tone, not the hit's start from silence
        ni = int(0.001 * FS * L)
        w[:ni] = 0.5 * (1 - np.cos(np.pi * np.arange(ni) / ni))
    X = np.fft.rfft(xm * w)
    p = np.abs(X) ** 2
    fr = np.arange(len(p)) * FS * L / nl
    fout = fold(fr)
    gain = hp_gain(fout, q["hp_fc"]) ** 2 if hats else np.ones(len(p))
    p = p * gain
    above = fr > FS / 2
    band = (fout >= 20.0) & (fout <= 16000.0)
    full = fout >= 20.0
    pp = p[~above & band].sum()
    pa = p[above & band].sum()
    ppf = p[~above & full].sum()
    paf = p[above & full].sum()
    # component-level: alias power accumulated on the output bin grid
    nb = len(p)
    idx = np.minimum(np.round(fout / (FS * L / nl)).astype(int), nb - 1)
    agrid = np.bincount(idx[above], weights=p[above], minlength=nb)
    pgrid = np.where(~above, p, 0.0)
    fgrid = np.arange(nb) * FS * L / nl
    bandg = (fgrid >= 20.0) & (fgrid <= 16000.0)
    amax = 10 * np.log10(max(agrid[bandg].max(), 1e-300) / max(pgrid[bandg].max(), 1e-300))
    fa = float(fgrid[bandg][np.argmax(agrid[bandg])])
    low = (fgrid >= 20.0) & (fgrid < 2000.0)
    amp2 = (2.0 / w.sum()) ** 2 * amp ** 2
    a2kfs = 10 * np.log10(max(agrid[low].max() * amp2, 1e-300))
    db = lambda a, b: 10 * np.log10(max(a, 1e-300) / max(b, 1e-300))  # noqa: E731
    return {"par": db(pp, pa), "parf": db(ppf, paf), "amax": amax, "fa": fa, "a2kfs": a2kfs,
            "top": float(fr[p > p.max() * 1e-12].max())}


def render(exe, d, inst, tune, color, cents):
    path = os.path.join(d, "k.f32")
    subprocess.run([exe, path, str(inst), str(tune), str(color), str(cents), str(MS_LEN)], check=True)
    x = np.fromfile(path, dtype=np.float32).astype(np.float64)
    if not np.all(np.isfinite(x)):
        raise ValueError("not finite")
    return x


def check(inst, q, x, amp, pan):
    """Residual of the replica against the voice's render (L + R), dB below the render."""
    gl = 1.0 - pan * 0.01 if pan > 0 else 1.0
    gr = 1.0 + pan * 0.01 if pan < 0 else 1.0
    n = len(x)
    if inst in (2, 3):
        y = hat_replica(q, n, inst)
    else:
        y = model(inst, q, n, 1)
        if y is None:
            return None
        y = np.clip(y, -1.0, 1.0)
    y = y * amp * (gl + gr)
    return 10 * np.log10(max(np.sum((x - y) ** 2), 1e-300) / max(np.sum(x ** 2), 1e-300))


def has_noise(inst, q):
    return inst in (2, 3, 4) or (inst == 1 and q["index"] > 0) or (inst == 7 and q["index"] > 0)


CASES = [("default", 0, None, 0), ("hi c0", 1200, 0, 1200), ("hi c100", 1200, 100, 1200)]


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("tone")
    ap.add_argument("--out")
    a = ap.parse_args(argv)
    lines = ["KIT by predicted partials: the voice's deterministic part at 32 x Fs, its energy above Fs/2 folded "
             "(first 200 ms, velocity 127, level 100)",
             "threshold numbers (not a gate for the KIT): PAR >= 60 dB, AMAX <= -70 dB in 20 Hz..16 kHz",
             "voice  case       tune color cents    PAR dB   PARF dB  AMAX dB    fa Hz   A2k dBFS  check dB  PARon  "
             "PARsin AMAXsin  verdict"]
    worst = {}
    n = int(MS_LEN * 44.117647)
    with tempfile.TemporaryDirectory() as d:
        for inst in range(8):
            for label, tune, color, cents in CASES:
                col = color if color is not None else (60 if inst == 1 else 40)
                q = params(inst, tune, col, cents)
                amp = CEIL[inst]
                x = render(a.tone, d, inst, tune, col, cents)
                if inst == 4:
                    lines.append(f"{NAMES[inst]:6s} {label:9s} {tune:5d} {col:5d} {cents:5d}   noise only: "
                                 "no deterministic part, nothing above Nyquist to fold   n/a")
                    continue
                r = analyse(inst, q, n, amp)
                ro = analyse(inst, q, n, amp, onset=True)
                EXACT[0] = True
                rs = analyse(inst, q, n, amp)
                EXACT[0] = False
                c = check(inst, q, x, amp, PAN[inst])
                cs = f"{c:8.1f}" if c is not None else "     n/a"
                if r is None:
                    lines.append(f"{NAMES[inst]:6s} {label:9s} {tune:5d} {col:5d} {cents:5d}   noise only at this "
                                 f"colour{'':39s}{cs}  n/a")
                    continue
                ok = r["par"] >= 60.0 and r["amax"] <= -70.0
                v = "meets" if ok else "below"
                if not ok:
                    worst[NAMES[inst]] = worst.get(NAMES[inst], []) + [label]
                lines.append(f"{NAMES[inst]:6s} {label:9s} {tune:5d} {col:5d} {cents:5d} {r['par']:9.1f} "
                             f"{r['parf']:9.1f} {r['amax']:8.1f} {r['fa']:8.0f} {r['a2kfs']:10.1f} "
                             f"{cs} {ro['par']:6.1f} {rs['par']:7.1f} {rs['amax']:7.1f}  {v}")
    lines.append("")
    lines.append("PAR, PARF, AMAX, A2k: the hit after a 1 ms fade-in (the tone). PARon: PAR with the hit's start "
                 "from silence included. PARsin, AMAXsin: the model with a true sine instead of the voice's parabola "
                 "(diagnosis: what the FM sidebands alone fold)")
    lines.append("check: the replica at Fs against the voice's render, residual dB (deterministic voices exact up "
                 "to float; snare/click noise at default colour not replicated: their check is the residual of the "
                 "noise share)")
    for k, v in worst.items():
        lines.append(f"below the threshold's numbers: {k}: {', '.join(v)}")
    text = "\n".join(lines)
    print(text)
    if a.out:
        with open(a.out, "w") as f:
            f.write(text + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
