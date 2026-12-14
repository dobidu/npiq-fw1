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


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("tone")
    ap.add_argument("--out")
    ap.add_argument("--bandlimit", action="store_true")
    a = ap.parse_args(argv)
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
