#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - aliasing of the FM voice (plan 04-02, Task 2; docs/FM.md "Aliasing"). Host analysis only (numpy).
#
#   fm_aliasing.py FM_TONE [--bandlimit] [--out report.txt]
#
# Renders steady tones with host/fm_tone (the voice itself, no model), then for each: Blackman-Harris window over 65 536
# samples; every bin within 6 bins of a harmonic k f0 (k >= 1, below Nyquist) is harmonic, the rest of 20 Hz..20 kHz
# is not. FM with integer ratios puts all its unfolded energy on harmonics of f0, so what is not harmonic is alias
# (plus the window's floor, ~ -160 dB here).
#   SAR   harmonic power / non-harmonic power in 20 Hz..20 kHz, dB
#   A2k   the largest non-harmonic bin below 2 kHz, dB relative to the largest harmonic
#   N60   non-harmonic bins above -60 dB (relative) in 20 Hz..20 kHz
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import alias_common as ac  # noqa: E402

FS = 24e6 / 544
N = 65536


def f0_of(note):
    return 440.0 * 2.0 ** ((note - 69) / 12.0)


def bh(n):
    a = [0.35875, 0.48829, 0.14128, 0.01168]
    t = 2 * np.pi * np.arange(n) / n
    return a[0] - a[1] * np.cos(t) + a[2] * np.cos(2 * t) - a[3] * np.cos(3 * t)


def measure(x, note):
    x = x[:N] * bh(N)
    p = np.abs(np.fft.rfft(x)) ** 2
    fr = np.arange(len(p)) * FS / N
    band = (fr >= 20.0) & (fr <= 20000.0)
    f0 = f0_of(note)
    harm = np.zeros(len(p), bool)
    k = 1
    while k * f0 < FS / 2:
        c = int(round(k * f0 * N / FS))
        harm[max(c - 6, 0):c + 7] = True
        k += 1
    ph = p[band & harm].sum()
    pn = p[band & ~harm].sum()
    ref = p[harm].max()
    sar = 10 * np.log10(ph / max(pn, 1e-30))
    low = band & ~harm & (fr < 2000.0)
    a2k = 10 * np.log10(max(p[low].max(), 1e-30) / ref) if low.any() else -300.0
    n60 = int(((p > ref * 1e-6) & band & ~harm).sum())
    return sar, a2k, n60


CASES = []
for alg in (0, 7):
    for fb in (0, 4, 7):
        for note in (36, 60, 84, 96):
            CASES.append(("fb", alg, fb, note, 0, 99))
for ratio in (1, 7, 14):
    for note in (36, 60, 84, 96):
        CASES.append(("ratio", 0, 0, note, ratio, 99))


def run(exe, d, alg, fb, note, cap, *extra):
    path = os.path.join(d, "t.f32")
    subprocess.run([exe, path, str(alg), str(fb), str(note), "0", "99", str(cap)] + list(extra), check=True)
    x = np.fromfile(path, dtype=np.float32).astype(np.float64)
    return x


def lattice(base, step, kmax=4000):
    """|base + k step| for every k: a carrier at `base` modulated by a sine at `step` (its FM sidebands)."""
    k = np.arange(-kmax, kmax + 1)
    return np.abs(base + k * step)


# The factory patches' partials (core/voice/fm_patches.c), predicted from their ratios and graphs:
#   bass  ops 1 and 2 at x0.5 (algorithm 1 stack, 3 and 4 silent): harmonics of f0 / 2
#   bell  algorithm 5, 2 > 1 and 4 > 3: carrier 1 with modulator 3 x 1.50 = x4.5, carrier 2 with modulator
#         7 x 1.23 = x8.61 (ratio = coarse x (1 + fine %), fm.c; the patch's comment says x3.5 / x7.23)
#   lead  ratios 1, 1, 2, 1 with feedback: harmonics of f0
#   keys  algorithm 6, 4 > 1, 2, 3: carriers x1, x2 and x1 detuned +4 cents, modulator x1
FACTORY_PARTIALS = {
    1: lambda f0: lattice(0.0, f0 / 2),
    2: lambda f0: np.concatenate((lattice(f0, 4.5 * f0), lattice(2 * f0, 8.61 * f0))),
    3: lambda f0: lattice(0.0, f0),
    4: lambda f0: np.concatenate((lattice(0.0, f0), lattice(f0 * 2 ** (4 / 1200), f0))),
}


def audit(exe):
    """Plan 04-09 AC-1: every algorithm x fb 0 / 7 x cap off / on x notes 24 / 48 / 72 / 96 (every operator at ratio
    1, level 99), then the clamped extremes. Measured as the 04-04 threshold reads: 20 Hz..16 kHz, AMAX relative to
    the fundamental (alias_common.measure)."""
    lines = [f"threshold: SAR >= {ac.SAR_MIN} dB, AMAX <= {ac.AMAX_MAX} dB (20 Hz..16 kHz), notes <= {ac.NOTE_MAX}",
             "grid: every operator at ratio 1, level 99 (the full-index stack); alg 1..8 = fm_tone ALG 0..7",
             "alg fb cap note   SAR dB  AMAX dB   fa Hz   A2k dB  A2k dBFS  verdict"]
    fails = {}
    nonfinite = 0
    with tempfile.TemporaryDirectory() as d:
        for cap in (0, 1):
            for alg in range(8):
                for fb in (0, 7):
                    for note in (24, 48, 72, 96):
                        x = run(exe, d, alg, fb, note, cap)
                        if not np.all(np.isfinite(x)):
                            nonfinite += 1
                            lines.append(f"{alg + 1:3d} {fb:2d} {cap:3d} {note:4d}  not finite")
                            continue
                        m = ac.measure(x[:N], [ac.f0_of(note)])
                        v = ac.verdict(m, note)
                        if v == "FAIL":
                            fails.setdefault(cap, []).append((alg + 1, fb, note))
                        lines.append(f"{alg + 1:3d} {fb:2d} {cap:3d} {note:4d} {m['sar']:8.1f} {m['amax']:8.1f} "
                                     f"{m['fa']:7.0f} {m['a2k']:8.1f} {m['a2kfs']:9.1f}  {v}")
        for cap in (0, 1):
            f = fails.get(cap, [])
            lines.append(f"summary cap {'on ' if cap else 'off'}: {len(f)} of 64 cases fail"
                         + (": " + ", ".join(f"alg {a} fb {b} note {n}" for a, b, n in f) if f and cap else ""))
        lines.append("")
        lines.append("factory patches (their own cap, DRIFT and vibrato depths 0 for a steady tone), measured against "
                     "each patch's own partials (FACTORY_PARTIALS); AMAX relative to the strongest partial; 3 s rendered, "
                     "the last 65 536 samples measured (the modulators' decays over); partials +-16 bins (+-10.8 Hz): "
                     "a decaying partial is wider than the window's main lobe (the bell: -29 dB 7 bins out)")
        lines.append("patch  note   SAR dB  AMAX dB   fa Hz   A2k dB  verdict")
        for pat, name in ((1, "bass"), (2, "bell"), (3, "lead"), (4, "keys")):
            for note in (24, 48, 72, 96):
                x = run(exe, d, 0, 0, note, 0, f"patch={pat}", "dur=3")
                m = ac.measure(x[-N:], [], partials=FACTORY_PARTIALS[pat](ac.f0_of(note)), half=16)
                lines.append(f"{name:5s} {note:5d} {m['sar']:8.1f} {m['amax']:8.1f} {m['fa']:7.0f} {m['a2k']:8.1f}  "
                             f"{ac.verdict(m, note)}")
        lines.append("")
        lines += extremes(exe, d)
    lines.append(f"not finite: {nonfinite}")
    return lines


def extremes(exe, d):
    """The clamped extremes (04-07 deferred): note 127 steady, then note 120 + rise 1200 + DRIFT 100 + vibrato 100."""
    lines = ["extremes: note 127, steady (the threshold is reported above note 96, not gated); AMAXF = to Nyquist",
             "alg fb cap note   SAR dB  AMAX dB  AMAXF dB   fa Hz  verdict"]
    for alg in (0, 7):
        for fb in (0, 7):
            for cap in (0, 1):
                x = run(exe, d, alg, fb, 127, cap)
                m = ac.measure(x[:N], [ac.f0_of(127)])
                lines.append(f"{alg + 1:3d} {fb:2d} {cap:3d}  127 {m['sar']:8.1f} {m['amax']:8.1f} {m['amaxf']:9.1f} "
                             f"{m['fa']:7.0f}  {ac.verdict(m, 127)}")
    lines.append("")
    lines.append("extremes: note 120, rise +1200 cents (held at MIDI 127), DRIFT 100 cents (0.05 Hz), vibrato 100 "
                 "cents (0.1 Hz), 6 s; frames of 8192 at hop 4096, the pitch from the voice's own per-tick steps")
    lines.append("alg fb cap  top MIDI  low MIDI  max step  <=0.45  finite  frames(span<=5c)  worst SAR  worst AMAX"
                 "  top-frame SAR  top-frame AMAX")
    for alg in (0, 7):
        for fb in (0, 7):
            for cap in (0, 1):
                logp = os.path.join(d, "steps.f32")
                x = run(exe, d, alg, fb, 120, cap, "cents=1200", "drift=100", "vib=100", "dur=6", f"log={logp}")
                st = np.fromfile(logp, dtype=np.float32).astype(np.float64).reshape(-1, 4)
                fin = bool(np.all(np.isfinite(x)) and np.all(np.isfinite(st)))
                f0 = st[:, 0]
                live = f0[f0 > 0]
                top = 69 + 12 * np.log2(live.max() * ac.FS / 440.0)
                low = 69 + 12 * np.log2(live.min() * ac.FS / 440.0)
                res = []
                for s0, fr, f0s, spans, span in ac.frames_by_pitch(x, st[:, :1]):
                    if span <= 5.0:
                        res.append((f0s[0], ac.measure(fr, f0s, spans=spans)))
                ws = min(r[1]["sar"] for r in res)
                wa = max(r[1]["amax"] for r in res)
                tf = max(res, key=lambda r: r[0])[1]
                lines.append(f"{alg + 1:3d} {fb:2d} {cap:3d} {top:9.2f} {low:9.2f} {st.max():9.4f}  "
                             f"{'yes' if st[:, 0].max() <= 0.45 else 'NO':6s}  {'yes' if fin else 'NO':6s}  "
                             f"{len(res):16d} {ws:10.1f} {wa:10.1f} {tf['sar']:14.1f} {tf['amax']:15.1f}")
    lines.append("max step: the largest phase step of any operator, turns a sample (operators at ratio 1 here: the "
                 "note's own step, which core/ clamps at NPIQ_PITCH_INC_MAX = 0.45)")
    return lines


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("tone")
    ap.add_argument("--out")
    ap.add_argument("--bandlimit", action="store_true")
    ap.add_argument("--audit", action="store_true", help="plan 04-09: the phase 4 grid and the clamped extremes")
    a = ap.parse_args(argv)
    if a.audit:
        text = "\n".join(audit(a.tone))
        print(text)
        if a.out:
            with open(a.out, "w") as f:
                f.write(text + "\n")
        return 0
    lines = ["case        alg fb note ratio   SAR dB   A2k dB  N60"]
    with tempfile.TemporaryDirectory() as d:
        for kind, alg, fb, note, ratio, level in CASES:
            path = os.path.join(d, "t.f32")
            subprocess.run([a.tone, path, str(alg), str(fb), str(note), str(ratio), str(level),
                            "1" if a.bandlimit else "0"], check=True)
            x = np.fromfile(path, dtype=np.float32).astype(np.float64)
            if not np.all(np.isfinite(x)):
                print(f"FAIL {kind} alg {alg} fb {fb} note {note}: not finite")
                return 1
            sar, a2k, n60 = measure(x, note)
            lines.append(f"{kind:10s} {alg:4d} {fb:2d} {note:4d} {ratio:5d} {sar:8.1f} {a2k:8.1f} {n60:4d}")
    text = "\n".join(lines)
    print(text)
    if a.out:
        with open(a.out, "w") as f:
            f.write(text + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
