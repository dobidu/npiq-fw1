#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""AC-04 measured on audio (plan 03-01): the "drag" scenario's click render (host/seq_render).

Reads only the WAV. Left channel = KIT kick, right = snare. The grid is computed here in exact rational
arithmetic: step k of a 1/16 pattern at 120.00 BPM is tick 96k, and tick T falls on the first sample at or after
T x 60 / (120 x 384) seconds, Fs = 24 000 000 / 544. Expected: kick onsets on the grid, snare onsets 20 ms later
(rounded to the nearest sample), both within +-1 sample.

usage: check_onsets.py CLICKS.wav SECONDS
"""
import struct
import sys
from fractions import Fraction

FS = Fraction(24_000_000, 544)
BPM = Fraction(12000, 100)
TPS = 96                    # 1/16 step, ticks
DRAG = Fraction(20, 1000)   # seconds


def read24(path):
    data = open(path, "rb").read()
    assert data[:4] == b"RIFF" and data[8:12] == b"WAVE", "not a WAV"
    pcm = data[44:]
    n = len(pcm) // 6
    left, right = [], []
    for i in range(n):
        l = int.from_bytes(pcm[6 * i:6 * i + 3], "little", signed=True)
        r = int.from_bytes(pcm[6 * i + 3:6 * i + 6], "little", signed=True)
        left.append(l)
        right.append(r)
    return left, right


def onsets(ch, thr=1 << 20):
    return [i for i, v in enumerate(ch) if v > thr]


def grid_sample(step):
    t = Fraction(step * TPS * 60, 1) / (BPM * 384)          # seconds
    x = t * FS
    return -(-x.numerator // x.denominator)                  # ceil


def main():
    path, seconds = sys.argv[1], int(sys.argv[2])
    left, right = read24(path)
    kicks, snares = onsets(left), onsets(right)
    n = len(left)
    want_k = [grid_sample(k) for k in range(0, 10_000, 4) if grid_sample(k) < n]
    want_s = []
    for k in range(0, 10_000):
        if k % 16 in (4, 12):
            x = grid_sample(k) + int((DRAG * FS + Fraction(1, 2)) // 1)
            if x < n:
                want_s.append(x)
    bad = 0
    if len(kicks) != len(want_k) or len(snares) != len(want_s):
        print(f"FAIL onset counts: kick {len(kicks)} (want {len(want_k)}), snare {len(snares)} (want {len(want_s)})")
        return 1
    worst_k = max(abs(a - b) for a, b in zip(kicks, want_k))
    worst_s = max(abs(a - b) for a, b in zip(snares, want_s))
    if worst_k > 1 or worst_s > 1:
        bad = 1
    drag_ms = sum(s - grid_sample(k) for s, k in zip(snares, [k for k in range(10_000) if k % 16 in (4, 12)])) \
        / len(snares) / float(FS) * 1000
    print(f"{'ok  ' if not bad else 'FAIL'} onsets ({seconds} s): {len(kicks)} kicks on the grid (worst {worst_k} "
          f"sample), {len(snares)} snares at +{drag_ms:.3f} ms (worst {worst_s} sample from +20 ms)")
    return bad


if __name__ == "__main__":
    sys.exit(main())
