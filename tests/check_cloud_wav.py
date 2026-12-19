#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Plan 04-04 AC-8: the CLOUD demo's WAVs (host/cloud_demo), measured. Pure Python (no numpy).

For each segment in expect.json:
  note   one saw, filter open, no DRIFT (the file's probe): the mean frequency from rising zero crossings (linear interpolation)
         is within `tol` cents of `hz`
  sound  the segment is not silent: RMS above -50 dBFS
And every file: no sample at full scale (cloud_demo already refuses to write one; checked again here).
Fs = 24 000 000 / 544.

usage: check_cloud_wav.py DIR
"""
import json
import math
import os
import sys

FS = 24_000_000 / 544
FULL = (1 << 23) - 1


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
    c = []
    for i in range(max(a, 1), min(b, len(x))):
        if x[i - 1] < 0 <= x[i]:
            c.append(i - 1 + (-x[i - 1]) / (x[i] - x[i - 1]))
    return c


def main():
    d = sys.argv[1]
    segs = json.load(open(os.path.join(d, "expect.json")))
    cache, bad, worst, nsound = {}, 0, 0.0, 0
    for s in segs:
        if s["file"] not in cache:
            x = read_left(os.path.join(d, s["file"]))
            peak = max(abs(v) for v in x)
            if peak >= FULL:
                print(f"FAIL {s['file']}: clips")
                bad += 1
            cache[s["file"]] = x
        x = cache[s["file"]]
        a, b = int(s["t0"] * FS), int(s["t1"] * FS)
        if s["kind"] == "note":
            c = crossings(x, a, b)
            if len(c) < 3:
                print(f"FAIL {s['file']} {s['t0']:.2f}s: {len(c)} crossings")
                bad += 1
                continue
            f = (len(c) - 1) / ((c[-1] - c[0]) / FS)
            e = abs(1200.0 * math.log2(f / s["hz"]))
            worst = max(worst, e)
            if e > s["tol"]:
                print(f"FAIL {s['file']} probe: {e:.3f} cents from {s['hz']:.3f} Hz (tol {s['tol']})")
                bad += 1
        else:
            seg = x[a:b]
            rms = math.sqrt(sum(v * v for v in seg) / max(len(seg), 1)) / FULL
            nsound += 1
            if rms < 10 ** (-50 / 20):
                print(f"FAIL {s['file']} {s['t0']:.2f}-{s['t1']:.2f}s: silent (RMS {rms:.2e})")
                bad += 1
    if bad:
        return 1
    print(f"cloud wav ok: {len(cache)} files, probes worst {worst:.3f} cents, {nsound} sound segments")
    return 0


if __name__ == "__main__":
    sys.exit(main())
