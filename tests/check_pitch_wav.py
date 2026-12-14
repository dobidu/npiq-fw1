#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Plan 04-01 AC-9: the pitch demo's WAVs (host/pitch_demo), measured.

For each segment in expect.json the probe's pitch is measured from rising zero crossings with linear
interpolation (one sine at a time, so a period is exact to a small fraction of a sample):
  note   the mean frequency over the segment is within `tol` cents of `hz`
  drift  every period's frequency is within `tol` cents of `hz` (DRIFT depth + 2)
Fs = 24 000 000 / 544.

usage: check_pitch_wav.py DIR
"""
import json
import math
import os
import struct
import sys

FS = 24_000_000 / 544


def read_left(path):
    data = open(path, "rb").read()
    assert data[:4] == b"RIFF" and data[8:12] == b"WAVE", path + ": not a WAV"
    pcm = data[44:]
    out = []
    for i in range(0, len(pcm) - 5, 6):
        v = pcm[i] | pcm[i + 1] << 8 | pcm[i + 2] << 16
        out.append(v - (1 << 24) if v & 0x800000 else v)
    return out


def crossings(x, a, b):
    """rising zero crossings in samples a..b, as fractional sample positions"""
    c = []
    for i in range(max(a, 1), min(b, len(x))):
        if x[i - 1] < 0 <= x[i]:
            c.append(i - 1 + (-x[i - 1]) / (x[i] - x[i - 1]))
    return c


def cents(f, ref):
    return 1200.0 * math.log2(f / ref)


def main():
    d = sys.argv[1]
    segs = json.load(open(os.path.join(d, "expect.json")))
    cache = {}
    bad = 0
    worst = {}
    for s in segs:
        if s["file"] not in cache:
            cache[s["file"]] = read_left(os.path.join(d, s["file"]))
        x = cache[s["file"]]
        c = crossings(x, int(s["t0"] * FS), int(s["t1"] * FS))
        if len(c) < 3:
            print(f"FAIL {s['file']} {s['t0']:.2f}s: {len(c)} crossings")
            bad += 1
            continue
        if s["kind"] == "note":
            f = (len(c) - 1) / ((c[-1] - c[0]) / FS)
            e = abs(cents(f, s["hz"]))
        else:
            e = max(abs(cents(FS / (c[i + 1] - c[i]), s["hz"])) for i in range(len(c) - 1))
        worst[s["kind"]] = max(worst.get(s["kind"], 0.0), e)
        if e > s["tol"]:
            print(f"FAIL {s['file']} {s['t0']:.2f}-{s['t1']:.2f}s: {e:.3f} cents from {s['hz']:.3f} Hz (tol {s['tol']})")
            bad += 1
    if bad:
        return 1
    print("pitch wav ok: " + ", ".join(f"{k} worst {v:.3f} cents" for k, v in sorted(worst.items()))
          + f" ({len(segs)} segments)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
