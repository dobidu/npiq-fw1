#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - PUMP's sidebands (plan 05-04, docs/PUMP.md "Aliasing"). Host only (numpy). Reported, not gated.
#
# PUMP multiplies a TRACK by a gain g[n]: a linear, time-varying gain, no nonlinearity. A sine at f0 times g has
# sidebands at f0 +- f for every component f of g. Sampled, a sideband above Nyquist folds back: f0 + f > FS / 2 lands
# at FS - f0 - f, an inharmonic component. So the folded power is g's power above FS / 2 - f0, which this measures
# on g itself (pump_tone writes the gain: input 1.0), with the steps of alias_common: Blackman-Harris window, a
# one-sided amplitude spectrum normalised so a constant 1.0 reads 1.0.
#
# For each fundamental f0 and a sine at A dBFS: the largest folded sideband (dBFS: A + 20 log10(a_g / 2)), the
# folded power relative to all sideband power, and where the largest lands. The hits are 16 a second (the plan's
# worst use); the attacks 0 (0.5 ms, the shortest) and 30 (2 ms, the demo's).
#
#   pump_aliasing.py PUMP_TONE --out REPORT.txt
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import alias_common as ac  # noqa: E402

F0S = (1000.0, 2000.0, 5000.0, 10000.0, 15000.0, 19000.0)
DB = -12.0
CASES = (("attack 0 (0.5 ms), depth 100, hold 0, release 0 (20 ms)", (100, 0, 0, 0)),
         ("attack 0 (0.5 ms), depth 80, hold 15, release 55", (80, 0, 15, 55)),
         ("attack 30 (2 ms), depth 80, hold 15, release 55 (the demo)", (80, 30, 15, 55)))


def gain(tool, blk, hps=16.0, seconds=4.0):
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, "g.f32")
        subprocess.run([tool] + [str(v) for v in blk] + [str(hps), str(seconds), out], check=True)
        return np.fromfile(out, dtype="<f4").astype(np.float64)


def spectrum(g):
    w = ac.bh(len(g))
    s = np.abs(np.fft.rfft(g * w)) / np.sum(w)
    s[1:] *= 2.0                                   # one-sided: a component of amplitude a reads a
    f = np.arange(len(s)) * ac.FS / len(g)
    return f, s


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("tool")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    amp = 10.0 ** (DB / 20.0)
    lines = [f"PUMP sidebands: a {DB:.0f} dBFS sine through PUMP's gain, 16 hits a second, FS {ac.FS:.3f} Hz "
             f"(reported, not gated; docs/PUMP.md \"Aliasing\")", ""]
    for name, blk in CASES:
        g = gain(a.tool, blk)
        f, s = spectrum(g)
        side = s.copy()
        side[f < 8.0] = 0.0                        # the DC bins: g's mean (the carrier's own level)
        tot = np.sum(side ** 2)
        lines.append(f"{name}: mean gain {np.mean(g):.3f}, min {np.min(g):.3f}")
        lines.append(f"  {'f0':>7s} {'fold above':>10s} {'largest folded':>15s} {'lands at':>9s} {'folded / all':>13s}")
        for f0 in F0S:
            edge = ac.FS / 2.0 - f0
            fold = side[f > edge]
            if fold.size == 0 or np.max(fold) == 0.0:
                lines.append(f"  {f0:7.0f} {edge:10.0f} {'none':>15s}")
                continue
            k = int(np.argmax(fold)) + int(np.searchsorted(f, edge, side="right"))
            big = DB + 20.0 * np.log10(fold.max() / 2.0)
            land = ac.FS - f0 - f[k]
            ratio = 10.0 * np.log10(np.sum(fold ** 2) / tot)
            lines.append(f"  {f0:7.0f} {edge:10.0f} {big:12.1f} dBFS {land:9.0f} {ratio:10.1f} dB")
        lines.append("")
    text = "\n".join(lines)
    with open(a.out, "w") as fh:
        fh.write(text + "\n")
    print(text)


if __name__ == "__main__":
    main()
