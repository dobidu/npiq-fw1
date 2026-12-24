#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - the TAPE's aliasing (plan 06-01, docs/ALIASING.md "Phase 6"). Host only (numpy). Gated per case against
# the 04-04 threshold; a case over it is reported with its cause, never tuned away here.
#
# Through the C as built (host/tape_tone.c, a host build of core/tape):
#   R1 the record decimator: sines at 1 / 5 / 10 kHz, -12 dBFS, measured in the line at Fs/2 (band 20 Hz - 10 kHz)
#   R2 its stopband: sines at 12 / 15 / 19 kHz, -12 dBFS: what is left in the line (dBFS), at Fs/2 - f
#   R3 the int16 clamp: sines at 1 / 5 kHz with the tap at 2x full scale (6 dB into the clamp), in the line
#   P1 the read: the line a sine at 1 / 5 / 10 kHz, -12 dBFS; played at 50 / 100 / 141 / 200 % and reversed; the
#      output at Fs (band 20 Hz - 16 kHz), the harmonic at f |v|
# The steps are alias_common's (8192-point Blackman-Harris, +-6 bins a harmonic).
#
#   tape_aliasing.py TAPE_TONE --out REPORT.txt
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import alias_common as ac  # noqa: E402

FS = ac.FS
N = 8192
DB = -12.0
AMP = 10 ** (DB / 20.0)
SPEEDS = (50, 100, 141, 200, -100)


def tone(tool, args):
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, "t.f32")
        subprocess.run([tool] + [str(v) for v in args] + [out], check=True)
        return np.fromfile(out, dtype="<f4").astype(np.float64)


def level_dbfs(x, fs, f):
    """the largest bin within 6 bins of f (folded into 0..fs/2), dBFS (a full-scale sine = 0)."""
    w = ac.bh(len(x))
    p = np.abs(np.fft.rfft(x * w)) ** 2 * (2.0 / w.sum()) ** 2
    f = abs(((f + fs / 2) % fs) - fs / 2)
    c = int(round(f * len(x) / fs))
    return 10 * np.log10(max(p[max(c - 6, 0):c + 7].max(), 1e-300)), f


def peak_dbfs(x):
    w = ac.bh(len(x))
    p = np.abs(np.fft.rfft(x * w)) ** 2 * (2.0 / w.sum()) ** 2
    return 10 * np.log10(max(p[1:].max(), 1e-300))


def at(fs, fn, *a, **k):
    old = ac.FS
    ac.FS = fs
    try:
        return fn(*a, **k)
    finally:
        ac.FS = old


def row(lines, name, m, fund_dbfs, gain=False):
    ok = m["sar"] >= ac.SAR_MIN and m["amax"] <= ac.AMAX_MAX
    g = f"  gain {fund_dbfs - DB:5.1f} dB" if gain else ""
    lines.append(f"{name:34s} SAR {m['sar']:7.1f} dB  AMAX {m['amax']:7.1f} dB at {m['fa']:7.0f} Hz  "
                 f"A2k {m['a2kfs']:7.1f} dBFS  fund {fund_dbfs:6.1f} dBFS{g}  {'pass' if ok else 'FAIL'}")
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("tool")
    ap.add_argument("--out", required=True)
    o = ap.parse_args()
    lines = [f"threshold: SAR >= {ac.SAR_MIN} dB, AMAX <= {ac.AMAX_MAX} dB; the line at Fs/2 (band 20 Hz..10 kHz), "
             f"the output at Fs (20 Hz..16 kHz)"]
    fails = []
    h = FS / 2
    s0 = int(0.5 * h)
    lines.append("")
    lines.append("R1 the record decimator (the line, Fs/2), -12 dBFS")
    for f in (1000.0, 5000.0, 10000.0):
        x = tone(o.tool, ["rec", f, AMP, 1.5])[s0:s0 + N]
        m = at(h, ac.measure, x, [f], hi=10000.0)
        if not row(lines, f"rec {f / 1000:g} kHz", m, level_dbfs(x, h, f)[0]):
            fails.append(f"R1 {f / 1000:g} kHz")
    lines.append("")
    lines.append("R2 the decimator's stopband (the line, Fs/2): a sine above Fs/4, -12 dBFS; what is left at Fs/2 - f")
    for f in (12000.0, 15000.0, 19000.0):
        x = tone(o.tool, ["rec", f, AMP, 1.5])[s0:s0 + N]
        lv, ff = level_dbfs(x, h, f)
        if not np.any(x):                    # every sample truncated to 0: what is left is under 1 LSB
            lines.append(f"rec {f / 1000:g} kHz: the line holds 0 throughout (what is left is under 1 LSB, "
                         f"{20 * np.log10(1.0 / 16384):.1f} dBFS: more than {DB - 20 * np.log10(1.0 / 16384):.0f} dB "
                         f"under the input)")
            continue
        lines.append(f"rec {f / 1000:g} kHz: at {ff:7.0f} Hz {lv:7.1f} dBFS ({lv - DB:7.1f} dB re the input); "
                     f"the line's peak {peak_dbfs(x):7.1f} dBFS")
    lines.append("")
    lines.append("R3 the int16 clamp (the line, Fs/2): the tap at 2x full scale (+6 dB into the clamp)")
    for f in (1000.0, 5000.0):
        x = tone(o.tool, ["rec", f, 4.0, 1.5])[s0:s0 + N]
        m = at(h, ac.measure, x, [f], hi=10000.0)
        if not row(lines, f"clip {f / 1000:g} kHz", m, level_dbfs(x, h, f)[0]):
            fails.append(f"R3 {f / 1000:g} kHz")
    lines.append("")
    lines.append("P1 the read (the output, Fs): the line a sine at -12 dBFS; the harmonic at f |v|; gain: the "
                 "harmonic re the line (the read's passband, reported, not a gate: forward starts at the integer "
                 "NPIQ_TAPE_HEAD, reverse at the loop's last sample)")
    t0 = int(0.5 * FS)
    for f in (1000.0, 5000.0, 10000.0):
        for v in SPEEDS:
            x = tone(o.tool, ["play", f, v, 1.0])[t0:t0 + N]
            fo = f * abs(v) / 100.0
            name = f"read {f / 1000:g} kHz at {v} %"
            if fo >= h / 2:                  # above the half-rate Nyquist: no harmonic can come out, all is alias
                lv = peak_dbfs(x)
                lines.append(f"{name:34s} f|v| = {fo:7.0f} Hz > Fs/4: no harmonic; the largest component "
                             f"{lv:7.1f} dBFS ({lv - DB:6.1f} dB re the line)  FAIL")
                fails.append(f"P1 {f / 1000:g} kHz at {v} %")
                continue
            m = ac.measure(x, [fo])
            if not row(lines, name, m, level_dbfs(x, FS, fo)[0], gain=True):
                fails.append(f"P1 {f / 1000:g} kHz at {v} %")
    lines.append("")
    lines.append(f"{len(fails)} case(s) over the threshold: {', '.join(fails) if fails else 'none'}")
    open(o.out, "w").write("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
