#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - the FX's aliasing (plan 05-03 Task 3, docs/FX.md "Aliasing"). Host only (numpy). The grid and the
# threshold were fixed and committed before measuring (docs/FX.md):
#   - the half-rate round trip alone (decimate + interpolate), sines at 1 / 5 / 8 / 10 / 12 / 15 kHz at -12 dBFS.
#     Gated: the largest component that is not a harmonic of the sine, 20 Hz .. 10 kHz, at least 60 dB below the
#     input sine (A10 <= -60 dB re the input); and for the sines below 10 kHz, SAR >= 60 dB over 20 Hz .. 10 kHz.
#     The sine's own loss through the round trip is reported (the band above Fs/4 is lost by design);
#   - the echo alone at feedback 50 / 100 / 120 %, a 1 kHz and a 5 kHz sine at -12 and 0 dBFS into its send all along,
#     measured after 2 s: SAR and AMAX reported (20 Hz .. 16 kHz); the loop's soft clip is how it self-oscillates, so
#     the verdict goes to the checkpoint;
#   - the reverb alone on the same sines: reported.
# The measure is tools/alias/alias_common.py's (04-09): 8192-point Blackman-Harris, harmonics +-6 bins.
#   python3 tools/alias/fx_aliasing.py build/gcc/fx_tone [--out FILE]
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import alias_common as ac  # noqa: E402

N = 8192
A10_MAX = -60.0


def tone(exe, args):
    d = tempfile.mkdtemp(prefix="npiq-fx-")
    out = os.path.join(d, "x.f32")
    subprocess.run([exe] + args + [out], check=True)
    return np.fromfile(out, dtype="<f4").astype(np.float64)


def level_db(x, f0):
    """The sine's level at f0 in dBFS (Blackman-Harris, the peak bin within +-6)."""
    w = ac.bh(len(x))
    p = np.abs(np.fft.rfft(x * w)) ** 2 * (2.0 / w.sum()) ** 2
    c = int(round(f0 * len(x) / ac.FS))
    return 10 * np.log10(max(p[max(c - 6, 0):c + 7].max(), 1e-300))


def a10(x, f0, ref_db):
    """The largest non-harmonic bin in 20 Hz .. 10 kHz, dB re the input sine (ref_db dBFS)."""
    w = ac.bh(len(x))
    p = np.abs(np.fft.rfft(x * w)) ** 2 * (2.0 / w.sum()) ** 2
    fr = np.arange(len(p)) * ac.FS / len(x)
    harm = np.zeros(len(p), bool)
    k = 1
    while k * f0 < ac.FS / 2:
        c = int(round(k * f0 * len(x) / ac.FS))
        harm[max(c - 6, 0):c + 7] = True
        k += 1
    nh = (fr >= 20.0) & (fr <= 10000.0) & ~harm
    i = np.argmax(p * nh)
    return 10 * np.log10(max(p[i], 1e-300)) - ref_db, float(fr[i])


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("exe")
    ap.add_argument("--out")
    a = ap.parse_args(argv)
    L = [f"FX aliasing (plan 05-03; Fs 44117.647 Hz, the FX at Fs/2; 8192-point Blackman-Harris)", "",
         f"the half-rate round trip alone, sines at -12 dBFS (gated: A10 <= {A10_MAX:.0f} dB re the input, "
         f"20 Hz..10 kHz; below 10 kHz also SAR >= {ac.SAR_MIN:.0f} dB over 20 Hz..10 kHz)",
         " f0 Hz  loss dB   SAR dB   A10 dB   at Hz  verdict"]
    fails = 0
    for f0 in (1000.0, 5000.0, 8000.0, 10000.0, 12000.0, 15000.0):
        x = tone(a.exe, ["rt", "%g" % f0, "-12", "0.5"])[:N]
        loss = level_db(x, f0) + 12.0
        al, fa = a10(x, f0, -12.0)
        if f0 < 10000.0:
            sar = ac.measure(x, [f0], lo=20.0, hi=10000.0)["sar"]
            ok = sar >= ac.SAR_MIN and al <= A10_MAX
            s = f"{sar:8.1f}"
        else:
            ok = al <= A10_MAX
            s = "       -"
        fails += not ok
        L.append(f"{f0:6.0f} {loss:8.2f} {s} {al:8.1f} {fa:7.0f}  {'pass' if ok else 'FAIL'}")
    L += ["", f"round trip: {fails} of 6 fail", "",
          "the echo alone (100 ms, tone open, return 100 %), a sine into its send all along, after 2 s (reported; the "
          "verdict goes to the checkpoint)",
          "  (diagnostic added after the first run, not part of the grid: the same frame with each harmonic's band "
          "widened to +-5 %, the wow accumulated over the repeats; what is left outside is alias)",
          " fb %  f0 Hz  in dBFS   SAR dB  AMAX dB    fa Hz  A2k dBFS |  +-5 %: SAR dB  AMAX dB    fa Hz  A2k dBFS"]
    for fb in (50, 100, 120):
        for f0 in (1000.0, 5000.0):
            for db in (-12.0, 0.0):
                x = tone(a.exe, ["echo", str(fb), "%g" % f0, "%g" % db, "0.5"])[:N]
                m = ac.measure(x, [f0])
                w = ac.measure(x, [f0], spans=[(0.95 * f0, 1.05 * f0)])
                L.append(f"{fb:5d}  {f0:5.0f}  {db:7.0f} {m['sar']:8.1f} {m['amax']:8.1f} {m['fa']:8.0f} "
                         f"{m['a2kfs']:9.1f} |        {w['sar']:8.1f} {w['amax']:8.1f} {w['fa']:8.0f} {w['a2kfs']:9.1f}")
    L += ["", "the reverb alone (decay 50, damp 0, return 100 %), a sine into its send all along, after 1 s (reported)",
          " f0 Hz  in dBFS   SAR dB  AMAX dB    fa Hz  A2k dBFS"]
    for f0 in (1000.0, 5000.0):
        for db in (-12.0, 0.0):
            x = tone(a.exe, ["reverb", "%g" % f0, "%g" % db, "0.5"])[:N]
            m = ac.measure(x, [f0])
            L.append(f"{f0:6.0f}  {db:7.0f} {m['sar']:8.1f} {m['amax']:8.1f} {m['fa']:8.0f} {m['a2kfs']:9.1f}")
    text = "\n".join(L) + "\n"
    print(text, end="")
    if a.out:
        open(a.out, "w").write(text)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
