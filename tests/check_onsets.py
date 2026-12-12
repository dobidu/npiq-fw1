#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""AC-04 measured on audio (plan 03-01): the "drag" scenario's click render (host/seq_render).

Reads only the WAV. Left channel = KIT kick, right = snare. The grid is computed here in exact rational
arithmetic: step k of a 1/16 pattern at 120.00 BPM is tick 96k, and tick T falls on the first sample at or after
T x 60 / (120 x 384) seconds, Fs = 24 000 000 / 544. Expected: kick onsets on the grid, snare onsets 20 ms later
(rounded to the nearest sample), both within +-1 sample.

With --rico, the "rico" scenario instead (AC-06, plan 03-02): a RICOCHET kick (normal) on step 0 and snare
(inverted, DRAG +10 ms) on step 8 of every 16-step bar. The bounce times come from the exact geometric series of
the quantized values the sequencer uses (first gap I1 in Q7 samples, r = r_q8 / 256), computed here in Fractions;
each onset within +-1 sample, each gap ratio within +-1 sample of r (or 1/r), and the amplitudes non-increasing.

usage: check_onsets.py CLICKS.wav SECONDS [--rico]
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


# the "rico" scenario (host/seq_scenarios.h)
RICO = {
    "kick":  dict(step=0, grav=10, bounce=70, count=8, decay=20, inverted=False, drag=Fraction(0)),
    "snare": dict(step=8, grav=25, bounce=60, count=6, decay=15, inverted=True, drag=Fraction(10, 1000)),
}
MIN_GAP = 88                 # samples (2 ms)


def ball_offsets(grav, bounce, count, inverted):
    """bounce times after the hit, in samples (exact Fractions), from the quantized I1 and r"""
    i1_q7 = (2 * 192_000_000 + 17 * grav) // (34 * grav)        # round(2 Fs x 128 / grav)
    r = Fraction((256 * bounce + 50) // 100, 256)
    gaps = []
    g = Fraction(i1_q7, 128)
    while len(gaps) < count and g >= MIN_GAP:
        gaps.append(g)
        g *= r
    if inverted:
        gaps.reverse()
    out, acc = [], Fraction(0)
    for g in gaps:
        acc += g
        out.append(acc)
    return out, r


def amplitudes(ch, idx):
    return [ch[i] for i in idx]


def check_rico(left, right, seconds):
    n = len(left)
    bad = 0
    report = []
    for name, ch in (("kick", left), ("snare", right)):
        p = RICO[name]
        got = onsets(ch)
        offs, r = ball_offsets(p["grav"], p["bounce"], p["count"], p["inverted"])
        want = []
        for bar in range(0, 10_000):
            hit = grid_sample(bar * 16 + p["step"]) + int((p["drag"] * FS + Fraction(1, 2)) // 1)
            if hit >= n:
                break
            want.append(hit)
            want += [hit + int(o + Fraction(1, 2)) for o in offs if hit + int(o + Fraction(1, 2)) < n]
        if len(got) != len(want):
            print(f"FAIL rico {name}: {len(got)} onsets, want {len(want)}")
            return 1
        worst = max(abs(a - b) for a, b in zip(got, want))
        # the gaps: each measured gap within +-1 sample of the exact geometric gap I1 x r^k (reversed when inverted),
        # and the exact gaps themselves in ratio r (or 1/r)
        per = len(offs) + 1
        exact = [offs[0]] + [offs[i] - offs[i - 1] for i in range(1, len(offs))]
        q = (1 / r) if p["inverted"] else r
        assert all(exact[i] == q * exact[i - 1] for i in range(1, len(exact))), "oracle not geometric"
        worst_ratio = 0
        for b0 in range(0, len(got) - per + 1, per):
            ball = got[b0:b0 + per]
            gaps = [ball[i + 1] - ball[i] for i in range(per - 1)]
            for g, e in zip(gaps, exact):
                worst_ratio = max(worst_ratio, abs(g - float(e)))
            amp = amplitudes(ch, ball)
            if any(amp[i + 1] > amp[i] for i in range(len(amp) - 1)) or amp[-1] >= amp[0]:
                print(f"FAIL rico {name}: amplitudes not decaying {amp}")
                bad = 1
        if worst > 1 or worst_ratio > 1.0 + 1e-9:
            bad = 1
        report.append(f"{name} {len(got) // per} balls x {per} ({'inverted' if p['inverted'] else 'normal'}, "
                      f"r {float(r):.4f}): worst {worst} sample, gaps worst {worst_ratio:.3f} sample from I1 x r^k")
    print(f"{'ok  ' if not bad else 'FAIL'} rico onsets ({seconds} s): " + "; ".join(report))
    return bad


def main():
    path, seconds = sys.argv[1], int(sys.argv[2])
    if len(sys.argv) > 3 and sys.argv[3] == "--rico":
        left, right = read24(path)
        return check_rico(left, right, seconds)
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
