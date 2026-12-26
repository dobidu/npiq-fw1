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
# Plan 06-05 (make alias-phase6, --phase6): the grid, copied word for word from 06-05-PLAN.md AC-1 (committed with the
# 06-05 audit, d9812f5) and committed here before any run:
#   P2: a 5 kHz and a 10 kHz sine at -12 dBFS in the line; TAPE speed 25 / 35 / 50 %; half speed on (k = 0.5).
#       The read therefore runs at 12.5 / 17.5 / 25 %. Measured at Fs: SAR and the largest alias under 2 kHz,
#       as P1.
#       Also run at -35 %, reverse and half stacked, since 06-03 allows the stack.
#       The measurement starts >= 8 192 samples after the word is taken, past the 20 ms glide and the 32-sample
#       level ramp, and a frame away from the seam.
#   J1: a 1 kHz sine loop. 64 slice jumps and 64 repeat-1/16 window wraps at random phases (fixed seed).
#       Measured: the peak of the 2nd difference around each jump against 06-01's restart bound (0.01112), and
#       the jump's spectrum (the crossfade's sidebands) against the threshold.
#       J1 is gated on the 2nd-difference bound only: every jump <= 0.01112, the same bound and method as
#       test_glitch_return.
#       The sideband spectrum is reported, not gated. A jump is not stationary, so SAR does not apply to it; the
#       AC-2 table says so.
#       Also run 16 slice jumps while the TAPE overdubs (DUB 50 %), including slice_near landings under the write
#       head; same gate.
#   And the threshold for P2 is alias_common's (SAR >= 60 dB, the largest alias <= -70 dBFS; above note 96 reported).
#   And no case is tuned to pass: a case over the threshold is reported with its cause and a costed remedy.
# What AC-1 leaves open, fixed here before the run (06-05-EVIDENCE lists them as deviations):
#   - P2 "-35 %, reverse and half stacked": the TAPE at -35 % (reversed) and the word with reverse and half: the
#     glitch head reads at (-0.35) x (-0.5) = +17.5 %.
#   - P2's start: 0.5 s after the word (22 059 samples), as P1; the 8192-sample frame from there.
#   - J1's line: a sine at -12 dBFS (0.25, as P1 and P2), 1 935 periods in a loop of 16 steps at 124 BPM (42 692
#     half-rate samples: 999.8 Hz, so the seam is continuous and its weight is set to 0); the TAPE at 100 %, forward.
#   - J1's jumps: slices at velocity 127 (no gain ramp), 2 000..6 000 frames apart; the repeat window is 1/16 at
#     124 BPM (2 668 half-rate samples, the UI's own), held over 8 presses at random times until 64 wraps; the
#     entries, releases and loop starts are jumps too and are gated with them. A wrap's phase step against the sine
#     is fixed by the window (2 668 mod the period); the presses' times are what is random.
#   - J1 under DUB: armed, dub 50 %, input 50 %, the bus being the TAPE's own playback; 8 of the 16 slices land
#     with their start behind the write head inside NPIQ_TAPE_UNDER (slice_near), 8 at random.
#   - J1's spectrum: each jump's 2048-sample frame (centred) through measure() against the 1 kHz line; the largest
#     non-harmonic component re the sine, beside a frame with no jump.
#
#   tape_aliasing.py TAPE_TONE --out REPORT.txt [--phase6]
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


BOUND = 0.6 / (2 * 32) + 1.5 * 0.3 * (2 * np.pi * 437.0 / FS) ** 2   # 06-01's restart bound (test_tape.c)
J_LEN, J_PER, J_SEED = 42692, 1935, 605
XF2 = 2 * 32                              # a crossfade, in frames


def d2(x):
    """|second difference|, aligned so d2(x)[i] is the one ending at x[i] (0 at i < 2)."""
    d = np.zeros(len(x))
    d[2:] = np.abs(x[2:] - 2 * x[1:-1] + x[:-2])
    return d


def phase6(tool, lines, fails):
    h = FS / 2
    t0 = int(0.5 * FS)
    lines.append("P2 half speed under a slow TAPE (the output, Fs): the line a sine at -12 dBFS; the word "
                 "(half, intensity 127: k = 0.5) taken by npiq_tape_begin; the frame 0.5 s after it; the harmonic at "
                 "f |v x k|")
    for f in (5000.0, 10000.0):
        for v, rev in ((25, 0), (35, 0), (50, 0), (-35, 1)):
            x = tone(tool, ["glitch", f, v, rev, 1.0])[t0:t0 + N]
            vk = abs(v) / 100.0 * 0.5
            fo = f * vk
            name = f"half {f / 1000:g} kHz at {v} %{' rev' if rev else ''} ({vk * 100:g} %)"
            m = ac.measure(x, [fo])
            if not row(lines, name, m, level_dbfs(x, FS, fo)[0], gain=True):
                fails.append(f"P2 {f / 1000:g} kHz at {v} %{' rev' if rev else ''}")
    lines.append("")
    f0 = J_PER * h / J_LEN
    lines.append(f"J1 jumps on a {f0:.1f} Hz sine loop at -12 dBFS, 100 % (seed {J_SEED}): the peak 2nd difference "
                 f"from 64 frames before each jump to 64 after its crossfade, against 06-01's restart bound "
                 f"{BOUND:.5f} (gated); each jump's 2048-sample frame: the largest non-harmonic component re the "
                 f"sine (reported, not gated: a jump is not stationary, SAR does not apply)")
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, "j.f32")
        r = subprocess.run([tool, "jump", str(J_SEED), out], check=True, capture_output=True, text=True)
        x = np.fromfile(out, dtype="<f4").astype(np.float64)
        idx = [(k, int(v)) for k, v in (ln.split() for ln in open(out + ".idx"))]
    lines.append(r.stdout.strip())
    dd = d2(x)
    near = np.zeros(len(x), bool)
    for _, j in idx:
        near[max(j - 2048, 0):j + 2048 + XF2] = True
    steady = dd[4096:][~near[4096:]].max()
    calm = next(s for s in range(4096, len(x) - 2048, 512) if not near[s:s + 2048].any())
    ms = at(FS, ac.measure, x[calm:calm + 2048], [f0])
    lines.append(f"no jump: 2nd difference {steady:.5f} (the sine's own: {0.25 * (2 * np.pi * f0 / FS) ** 2:.5f}); "
                 f"a 2048-sample frame's largest non-harmonic {ms['amax']:7.1f} dB at {ms['fa']:6.0f} Hz")
    kinds = ["slice", "wrap", "enter", "release", "loop", "dub", "near"]
    over_all = 0
    for k in kinds:
        js = [j for kk, j in idx if kk == k]
        if not js:
            continue
        pk = np.array([dd[max(j - 64, 2):j + XF2 + 64].max() for j in js])
        am = []
        for j in js:
            c = j + XF2 // 2
            fr = x[c - 1024:c + 1024]
            if len(fr) == 2048:
                am.append(at(FS, ac.measure, fr, [f0])["amax"])
        over = int((pk > BOUND).sum())
        over_all += over
        lines.append(f"{k:8s} {len(js):3d} jumps: 2nd difference worst {pk.max():.5f}, median {np.median(pk):.5f}, "
                     f"{over} over {BOUND:.5f}  {'pass' if over == 0 else 'FAIL'};  sidebands worst "
                     f"{max(am):6.1f} dB, median {np.median(am):6.1f} dB re the sine")
        if over:
            fails.append(f"J1 {k} ({over} of {len(js)})")
    gated = [j for k, j in idx if k in kinds]
    lines.append(f"J1: {len(gated)} jumps, {over_all} over the bound")
    lines.append("R4 (plan 06-06, gated): the record's punch-in and punch-out mid-loop, read back. The write fades "
                 "over 32 half-rate samples (pw 0 -> 1 at the arm, 1 -> 0 over the disarm's tail) and the decimator "
                 "runs while the TAPE plays; 06-05 measured 0.0576 in, 0.0016 out with no fade")
    punch_over = []
    for k in ("arm", "punchin", "punchout"):
        js = [j for kk, j in idx if kk == k]
        if js:
            pk = np.array([dd[max(j - 64, 2):j + 64].max() for j in js])
            over = int((pk > BOUND).sum())
            gate = k != "arm"              # the arm's own frame is the live bus, not a read of the line
            lines.append(f"{k:8s} {len(js):3d} times: 2nd difference worst {pk.max():.5f}, median {np.median(pk):.5f}"
                         f", {over} over {BOUND:.5f}  {('pass' if over == 0 else 'FAIL') if gate else '(reported)'}")
            if gate and over:
                fails.append(f"R4 {k} ({over} of {len(js)})")
                punch_over.append(k)
    lines.append(f"the whole run's worst 2nd difference {dd[4096:].max():.5f}")
    return punch_over


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("tool")
    ap.add_argument("--out", required=True)
    ap.add_argument("--phase6", action="store_true", help="plan 06-05: P2 and J1 only")
    o = ap.parse_args()
    if o.phase6:
        lines = [f"threshold: P2 SAR >= {ac.SAR_MIN} dB, AMAX <= {ac.AMAX_MAX} dB (the output at Fs, 20 Hz..16 kHz); "
                 f"J1 every jump's 2nd difference <= {BOUND:.5f}", ""]
        fails = []
        punch_over = phase6(o.tool, lines, fails)
        lines.append("")
        lines.append(f"{len(fails)} case(s) over the threshold: {', '.join(fails) if fails else 'none'}")
        lines.append("gate (plan 06-06): R4 punch-in and punch-out under the restart bound: "
                     f"{'FAIL ' + ', '.join(punch_over) if punch_over else 'pass'} (P2 stays reported: accepted, 06-05 1a)")
        open(o.out, "w").write("\n".join(lines) + "\n")
        print("\n".join(lines))
        if punch_over:
            sys.exit(1)
        return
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
