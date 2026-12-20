#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - the master limiter's aliasing (plan 05-01 AC-4, docs/MIX.md "Limiter aliasing"). Host only (numpy).
# The grid and the threshold were fixed and committed before measuring (docs/MIX.md): sines at 1 / 5 / 10 / 15 kHz,
# +6 and +12 dB over the threshold, an onset frame (the first 8192 frames) and a steady one (from 0.5 s); SAR >= 60
# dB and AMAX <= -70 dB; a kick-like burst reported (power above 2 kHz, limited and not). The measure is
# tools/alias/alias_common.py's (04-09).
#   python3 tools/alias/limiter_aliasing.py build/gcc/limiter_tone [--out FILE]
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import alias_common as ac  # noqa: E402

N = 8192


def tone(exe, args):
    d = tempfile.mkdtemp(prefix="npiq-lim-")
    out = os.path.join(d, "x.f32")
    subprocess.run([exe] + args[:-1] + [out] + args[-1:] if args[-1] == "bypass" else [exe] + args + [out],
                   check=True)
    return np.fromfile(out, dtype="<f4").astype(np.float64)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("exe")
    ap.add_argument("--out")
    a = ap.parse_args(argv)
    lines = [f"limiter aliasing (plan 05-01; threshold SAR >= {ac.SAR_MIN} dB, AMAX <= {ac.AMAX_MAX} dB, "
             "20 Hz..16 kHz; Fs 44117.647 Hz; 8192-point Blackman-Harris)",
             "f0 Hz   over dB  frame    SAR dB  AMAX dB    fa Hz   A2k dB  verdict   | hard clip at thr: SAR dB  AMAX dB"]
    fails = 0
    for f0 in (1000.0, 5000.0, 10000.0, 15000.0):
        for db in (6.0, 12.0):
            x = tone(a.exe, ["sine", "%g" % f0, "%g" % db, "1.5"])
            # what the bus had before 05-01 (and has with the limiter off): the same sine hard-clipped at the
            # threshold (the output stage clips at full scale; at thr here so both peak at the same level)
            c = np.clip(tone(a.exe, ["sine", "%g" % f0, "%g" % db, "1.5", "bypass"]), -0.891250908, 0.891250908)
            for name, start in (("onset", 0), ("steady", int(0.5 * ac.FS))):
                m = ac.measure(x[start:start + N], [f0])
                k = ac.measure(c[start:start + N], [f0])
                v = "pass" if m["sar"] >= ac.SAR_MIN and m["amax"] <= ac.AMAX_MAX else "FAIL"
                fails += v == "FAIL"
                lines.append(f"{f0:6.0f}  {db:7.0f}  {name:6s}  {m['sar']:8.1f} {m['amax']:8.1f} {m['fa']:8.0f} "
                             f"{m['a2k']:8.1f}  {v:7s}   | {k['sar']:20.1f} {k['amax']:8.1f}")
    lines.append("")
    lines.append("kick-like burst (55 Hz, tau 150 ms, +12 dB over the threshold): reported, not gated")
    for label, extra in (("limited", []), ("unlimited", ["bypass"])):
        x = tone(a.exe, ["kick", "12", "1.0"] + extra)
        w = x[:N] * ac.bh(N)
        p = np.abs(np.fft.rfft(w)) ** 2
        fr = np.arange(len(p)) * ac.FS / N
        hi = p[(fr >= 2000.0) & (fr <= 16000.0)].sum()
        lines.append(f"  {label:9s}: power 2..16 kHz relative to the whole burst {10 * np.log10(hi / p.sum()):7.1f} dB")
    lines.append("")
    lines.append(f"{fails} failing case(s) of 16")
    text = "\n".join(lines) + "\n"
    print(text, end="")
    if a.out:
        open(a.out, "w").write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
