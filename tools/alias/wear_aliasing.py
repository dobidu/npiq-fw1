#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - WEAR's aliasing (plan 05-02 Task 2, docs/WEAR.md "Aliasing"). Host only (numpy). The grid and the
# threshold were fixed and committed before measuring (docs/WEAR.md):
#   - saturation alone at 50 and 100 %, sines at 1 / 5 / 10 / 15 kHz at -12 and 0 dBFS, ADAA1 and the plain curve
#     side by side; gated: SAR >= 60 dB and AMAX <= -70 dB (04-04), 20 Hz .. 16 kHz;
#   - rate and bits alone at 50 and 100 %, 1 and 5 kHz at -12 dBFS: reported, not gated (their images are the effect);
#   - the compressor alone at 100 %: a 55 Hz burst and a 1 kHz sine, both +12 dB over its threshold (-12 dBFS): power
#     above 2 kHz reported (its gain is the only thing that can add any);
#   - the whole macro at 33 / 66 / 100 %, 1 kHz at -12 dBFS: reported.
# The measure is tools/alias/alias_common.py's (04-09): 8192-point Blackman-Harris, harmonics +-6 bins.
#   python3 tools/alias/wear_aliasing.py build/gcc/wear_tone [--out FILE]
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import alias_common as ac  # noqa: E402

N = 8192
START = int(0.25 * ac.FS)


def tone(exe, args, plain=False):
    d = tempfile.mkdtemp(prefix="npiq-wear-")
    out = os.path.join(d, "x.f32")
    subprocess.run([exe] + args + [out] + (["plain"] if plain else []), check=True)
    return np.fromfile(out, dtype="<f4").astype(np.float64)


def row(m):
    return f"{m['sar']:8.1f} {m['amax']:8.1f} {m['fa']:8.0f} {m['a2kfs']:9.1f}"


def above_2k(x):
    w = x[:N] * ac.bh(N)
    p = np.abs(np.fft.rfft(w)) ** 2
    fr = np.arange(len(p)) * ac.FS / N
    return 10 * np.log10(max(p[(fr >= 2000.0) & (fr <= 16000.0)].sum(), 1e-300) / p.sum())


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("exe")
    ap.add_argument("--out")
    a = ap.parse_args(argv)
    L = [f"WEAR aliasing (plan 05-02; gated cases: SAR >= {ac.SAR_MIN} dB, AMAX <= {ac.AMAX_MAX} dB, 20 Hz..16 kHz; "
         "Fs 44117.647 Hz; 8192-point Blackman-Harris; A2k in dBFS)", "",
         "saturation alone (gated: ADAA1, the stage as built; the plain curve beside it for the comparison)",
         "pct  f0 Hz  in dBFS  |  ADAA1: SAR dB  AMAX dB    fa Hz  A2k dBFS verdict |  plain: SAR dB  AMAX dB    fa Hz  "
         "A2k dBFS verdict"]
    fails = fplain = 0
    for pct in (50, 100):
        for f0 in (1000.0, 5000.0, 10000.0, 15000.0):
            for db in (-12.0, 0.0):
                args = ["sat", str(pct), "sine", "%g" % f0, "%g" % db, "0.5"]
                m = ac.measure(tone(a.exe, args)[START:START + N], [f0])
                p = ac.measure(tone(a.exe, args, plain=True)[START:START + N], [f0])
                v = "pass" if m["sar"] >= ac.SAR_MIN and m["amax"] <= ac.AMAX_MAX else "FAIL"
                vp = "pass" if p["sar"] >= ac.SAR_MIN and p["amax"] <= ac.AMAX_MAX else "FAIL"
                fails += v == "FAIL"
                fplain += vp == "FAIL"
                L.append(f"{pct:3d}  {f0:5.0f}  {db:7.0f}  |        {row(m)} {v:7s} |        {row(p)} {vp:7s}")
    L += ["", f"saturation: {fails} of 16 ADAA1 cases fail; the plain curve fails {fplain} of 16", "",
          "rate and bits alone (reported, not gated: the images are the effect, HANDOFF 5.4)",
          "stage pct  f0 Hz   SAR dB  AMAX dB    fa Hz  A2k dBFS"]
    for st in ("rate", "bits"):
        for pct in (50, 100):
            for f0 in (1000.0, 5000.0):
                m = ac.measure(tone(a.exe, [st, str(pct), "sine", "%g" % f0, "-12", "0.5"])[START:START + N], [f0])
                L.append(f"{st:5s} {pct:3d}  {f0:5.0f} {row(m)}")
    L += ["", "compressor alone at 100 % (+12 dB over its -24 dBFS threshold): power 2..16 kHz relative to the whole",
          "signal         compressed   dry"]
    for name, args, dry in (("55 Hz burst", ["comp", "100", "kick", "-12", "1.0"], ["comp", "0", "kick", "-12", "1.0"]),
                            ("1 kHz sine ", ["comp", "100", "sine", "1000", "-12", "1.0"],
                             ["comp", "0", "sine", "1000", "-12", "1.0"])):
        c = tone(a.exe, args)
        d = tone(a.exe, dry)
        off = 0 if "kick" in args else START
        L.append(f"{name}    {above_2k(c[off:]):9.1f} {above_2k(d[off:]):9.1f}")
    L += ["", "the whole macro (every stage following it), 1 kHz at -12 dBFS: reported",
          "macro   SAR dB  AMAX dB    fa Hz  A2k dBFS"]
    for pct in (33, 66, 100):
        m = ac.measure(tone(a.exe, ["macro", str(pct), "sine", "1000", "-12", "0.5"])[START:START + N], [1000.0])
        L.append(f"{pct:5d} {row(m)}")
    text = "\n".join(L) + "\n"
    print(text, end="")
    if a.out:
        open(a.out, "w").write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
