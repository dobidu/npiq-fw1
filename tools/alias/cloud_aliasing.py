#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - aliasing of the CLOUD voice's oscillators, the mip-mapped tables (plan 04-04 AC-3; docs/CLOUD.md
# "Aliasing"). Host analysis only (numpy).
#
#   cloud_aliasing.py CLOUD_TONE [--out report.txt]
#
# Renders steady tones with host/cloud_tone (the voice itself: oscillator, filter, envelope; no model), then for each:
# Blackman-Harris window over 65 536 samples; every bin within 6 bins of a harmonic k f0 (k >= 1, below Nyquist) is
# harmonic, the rest of 20 Hz..16 kHz is not. A saw or pulse has all its unfolded energy on harmonics of f0, so what is
# not harmonic is alias (plus the window's floor, about -90 dB under each harmonic; an alias within 4 Hz of a harmonic is
# not seen).
#   SAR   harmonic power / non-harmonic power in 20 Hz..16 kHz, dB
#   AMAX  the largest non-harmonic bin in 20 Hz..16 kHz, dB relative to the fundamental
#   A2k   the largest non-harmonic bin below 2 kHz, dB relative to the fundamental
# The threshold was fixed before measuring (plan 04-04 AC-3): SAR >= 60 dB and AMAX <= -70 dB, notes up to 96, filter
# open, one oscillator. It moves only with Carlos at the checkpoint.
#
# Also: pulse widths 10 % and 90 %; the filter's resonance peak (cutoff on note 120 = 8.4 kHz, reso 99); the table
# method's switches (a step 2 cents under and over each table's top: SAR both sides and the level jump); and a glide
# across switches (the largest change of a 2 048-sample RMS between hops of 256 samples).
# PolyBLEP was measured with this script too and removed at the 04-04 checkpoint (04-04-EVIDENCE.md). Exits 1 if the
# threshold fails.
import argparse
import os
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import alias_common as ac  # noqa: E402

FS = 24e6 / 544
N = 65536
SAR_MIN, AMAX_MAX = 60.0, -70.0


def bh(n):
    a = [0.35875, 0.48829, 0.14128, 0.01168]
    t = 2 * np.pi * np.arange(n) / n
    return a[0] - a[1] * np.cos(t) + a[2] * np.cos(2 * t) - a[3] * np.cos(3 * t)


def measure(x, f0):
    x = x[:N] * bh(N)
    p = np.abs(np.fft.rfft(x)) ** 2
    fr = np.arange(len(p)) * FS / N
    band = (fr >= 20.0) & (fr <= 16000.0)
    harm = np.zeros(len(p), bool)
    k = 1
    while k * f0 < FS / 2:
        c = int(round(k * f0 * N / FS))
        harm[max(c - 6, 0):c + 7] = True
        k += 1
    c0 = int(round(f0 * N / FS))
    fund = p[max(c0 - 6, 0):c0 + 7].max()
    ph = p[band & harm].sum()
    pn = p[band & ~harm].sum()
    sar = 10 * np.log10(ph / max(pn, 1e-30))
    nh = band & ~harm
    amax = 10 * np.log10(max(p[nh].max(), 1e-30) / fund) if nh.any() else -300.0
    low = nh & (fr < 2000.0)
    a2k = 10 * np.log10(max(p[low].max(), 1e-30) / fund) if low.any() else -300.0
    return sar, amax, a2k


def tone(exe, d, method, wave, width, note, tune, cutoff=127, reso=0, glide=None):
    path = os.path.join(d, "t.f32")
    args = [exe, path, str(wave), str(width), str(note), str(tune), str(cutoff), str(reso)]
    if glide:
        args += [str(glide[0]), str(glide[1])]
    subprocess.run(args, check=True)
    x = np.fromfile(path, dtype=np.float32).astype(np.float64)
    if not np.all(np.isfinite(x)):
        raise ValueError(f"not finite: {args}")
    return x


def f0_of(note, tune):
    return 440.0 * 2.0 ** ((note - 69) / 12.0 + tune / 1200.0)


METHOD = ["table"]
MS = (0,)
WAVE = ["saw", "pulse"]


def run(exe, d, wave, note, tune=0, cutoff=127, reso=0, *extra):
    path = os.path.join(d, "t.f32")
    subprocess.run([exe, path, str(wave), "50", str(note), str(tune), str(cutoff), str(reso)] + list(extra),
                   check=True)
    return np.fromfile(path, dtype=np.float32).astype(np.float64)


# the filter settings of the grid: (label, cutoff, reso, fenv); 8 / 12 / 16 kHz as the nearest cutoff notes, 16 kHz
# through the filter envelope at full sustain (the cutoff knob stops at 127 = 12.5 kHz)
FILTERS = [("open", 127, 0, 0), ("r99  7.9k", 119, 99, 0), ("r99 11.8k", 126, 99, 0), ("r99 15.8k", 127, 99, 4)]


# the factory patches' oscillators, spread (cents) and tune (cents), from core/voice/cloud_patches.c
FACTORY = {1: (2, 18, 0), 2: (2, 8, 0), 3: (2, 40, -1200), 4: (2, 12, 0)}


def factory_f0s(pat, note):
    """The oscillators' fundamentals of a factory patch at a note: spread in equal steps, plus the patch tune."""
    osc, spread, tune = FACTORY[pat]
    f0 = ac.f0_of(note, tune)
    if osc == 1:
        return [f0]
    return [f0 * 2 ** ((-spread / 2 + spread * i / (osc - 1)) / 1200) for i in range(osc)]


def audit(exe):
    """Plan 04-09 AC-1: saw / pulse 50 % x 1 and 2 oscillators (spread 20 cents) x filter open and reso 99 at
    8 / 12 / 16 kHz x notes 24 / 48 / 72 / 96, then the clamped extremes."""
    lines = [f"threshold: SAR >= {ac.SAR_MIN} dB, AMAX <= {ac.AMAX_MAX} dB (20 Hz..16 kHz), notes <= {ac.NOTE_MAX}",
             "wave  osc filter     note   SAR dB  AMAX dB   fa Hz   A2k dB  A2k dBFS  verdict"]
    fails, nonfinite = [], 0
    with tempfile.TemporaryDirectory() as d:
        for w in (0, 1):
            for osc in (1, 2):
                for label, cut, reso, fenv in FILTERS:
                    for note in (24, 48, 72, 96):
                        x = run(exe, d, w, note, 0, cut, reso, f"osc={osc}", "spread=20", f"fenv={fenv}")
                        if not np.all(np.isfinite(x)):
                            nonfinite += 1
                            continue
                        f0 = ac.f0_of(note)
                        f0s = [f0] if osc == 1 else [f0 * 2 ** (-10 / 1200), f0 * 2 ** (10 / 1200)]
                        m = ac.measure(x[:N], f0s)
                        v = ac.verdict(m, note)
                        if v == "FAIL":
                            fails.append((WAVE[w], osc, label, note))
                        lines.append(f"{WAVE[w]:5s} {osc:3d} {label:9s} {note:5d} {m['sar']:8.1f} {m['amax']:8.1f} "
                                     f"{m['fa']:7.0f} {m['a2k']:8.1f} {m['a2kfs']:9.1f}  {v}")
        lines.append(f"summary: {len(fails)} of 64 cases fail" +
                     (": " + "; ".join(f"{a} {b} osc {c} {n}" for a, b, c, n in fails) if fails else ""))
        lines.append("")
        lines.append("factory patches (DRIFT and vibrato depths 0 for a steady tone; their own spread, filter, "
                     "oscillators); 8 s rendered, the last 65 536 samples measured (envelopes settled)")
        lines.append("patch  note   SAR dB  AMAX dB   fa Hz   A2k dB  verdict")
        for pat, name in ((1, "warm"), (2, "glass"), (3, "dark"), (4, "breath")):
            for note in (24, 48, 72, 96):
                x = run(exe, d, 0, note, 0, 127, 0, f"patch={pat}", "dur=8")
                m = ac.measure(x[-N:], factory_f0s(pat, note))
                lines.append(f"{name:6s} {note:4d} {m['sar']:8.1f} {m['amax']:8.1f} {m['fa']:7.0f} {m['a2k']:8.1f}  "
                             f"{ac.verdict(m, note)}")
        lines.append("")
        lines.append("extremes: note 127 steady (tune moves the oscillators past the note's clamp; their step is "
                     "clamped at 0.45); reported, not gated; AMAXF = to Nyquist")
        lines.append("wave  tune filter     note   SAR dB  AMAX dB  AMAXF dB   fa Hz  verdict")
        for w in (0, 1):
            for tune, (label, cut, reso, fenv) in ((0, FILTERS[0]), (200, FILTERS[0]), (1200, FILTERS[0]),
                                                   (0, FILTERS[3])):
                x = run(exe, d, w, 127, tune, cut, reso, f"fenv={fenv}")
                f0 = min(ac.f0_of(127, tune), 0.45 * ac.FS)
                m = ac.measure(x[:N], [f0])
                lines.append(f"{WAVE[w]:5s} {tune:4d} {label:9s} {127:5d} {m['sar']:8.1f} {m['amax']:8.1f} "
                             f"{m['amaxf']:9.1f} {m['fa']:7.0f}  {ac.verdict(m, 127)}")
        lines.append("")
        lines.append("extremes: note 120, rise +1200 cents (held at MIDI 127), DRIFT 100 cents (0.05 Hz, each "
                     "oscillator), vibrato 100 cents (0.1 Hz), 6 s, filter open; frames of 8192 at hop 4096, the "
                     "pitch from each oscillator's own per-tick step")
        lines.append("wave  osc  top MIDI  low MIDI  max step  <=0.45  finite  frames(span<=5c)  worst SAR  worst AMAX")
        for w in (0, 1):
            for osc in (1, 2):
                logp = os.path.join(d, "steps.f32")
                x = run(exe, d, w, 120, 0, 127, 0, f"osc={osc}", "spread=20", "cents=1200", "drift=100", "vib=100",
                        "dur=6", f"log={logp}")
                st = np.fromfile(logp, dtype=np.float32).astype(np.float64).reshape(-1, 2)[:, :osc]
                fin = bool(np.all(np.isfinite(x)) and np.all(np.isfinite(st)))
                live = st[st > 0]
                top = 69 + 12 * np.log2(live.max() * ac.FS / 440.0)
                low = 69 + 12 * np.log2(live.min() * ac.FS / 440.0)
                res = [ac.measure(fr, f0s, spans=spans) for _, fr, f0s, spans, span in ac.frames_by_pitch(x, st)
                       if span <= 5.0]
                ws = min(r["sar"] for r in res) if res else float("nan")
                wa = max(r["amax"] for r in res) if res else float("nan")
                lines.append(f"{WAVE[w]:5s} {osc:3d} {top:9.2f} {low:9.2f} {st.max():9.4f}  "
                             f"{'yes' if st.max() <= 0.45 else 'NO':6s}  {'yes' if fin else 'NO':6s}  {len(res):16d} "
                             f"{ws:10.1f} {wa:10.1f}")
        lines.append(f"not finite: {nonfinite}")
    return lines


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("tone")
    ap.add_argument("--out")
    ap.add_argument("--audit", action="store_true", help="plan 04-09: the phase 4 grid and the clamped extremes")
    a = ap.parse_args(argv)
    if a.audit:
        text = "\n".join(audit(a.tone))
        print(text)
        if a.out:
            with open(a.out, "w") as f:
                f.write(text + "\n")
        return 0
    lines = []
    worst = {}
    with tempfile.TemporaryDirectory() as d:
        lines.append(f"threshold: SAR >= {SAR_MIN} dB, AMAX <= {AMAX_MAX} dB (20 Hz..16 kHz), notes <= 96, filter open")
        lines.append("method wave  width note     f0 Hz   SAR dB  AMAX dB   A2k dB  verdict")
        for m in MS:
            for w in (0, 1):
                fails = 0
                for note in range(24, 97, 6):
                    x = tone(a.tone, d, m, w, 50, note, 0)
                    sar, amax, a2k = measure(x, f0_of(note, 0))
                    ok = sar >= SAR_MIN and amax <= AMAX_MAX
                    fails += not ok
                    key = (m, w)
                    worst[key] = min(worst.get(key, (999, 0))[0], sar), max(worst.get(key, (0, -999))[1], amax)
                    lines.append(f"{METHOD[m]:6s} {WAVE[w]:5s} {50:5d} {note:4d} {f0_of(note, 0):9.1f} {sar:8.1f} "
                                 f"{amax:8.1f} {a2k:8.1f}  {'pass' if ok else 'FAIL'}")
                worst[(m, w)] = worst[(m, w)] + (fails,)
        lines.append("")
        lines.append("pulse widths (the threshold applies to 50 %; these are reported)")
        for m in MS:
            for width in (10, 90):
                for note in (60, 84, 96):
                    sar, amax, a2k = measure(tone(a.tone, d, m, 1, width, note, 0), f0_of(note, 0))
                    lines.append(f"{METHOD[m]:6s} pulse {width:5d} {note:4d} {f0_of(note, 0):9.1f} {sar:8.1f} "
                                 f"{amax:8.1f} {a2k:8.1f}")
        lines.append("")
        lines.append("resonance peak: cutoff note 120 (8.4 kHz), reso 99 (Q 20)")
        for m in MS:
            for w in (0, 1):
                for note in (72, 84, 96):
                    sar, amax, a2k = measure(tone(a.tone, d, m, w, 50, note, 0, 120, 99), f0_of(note, 0))
                    lines.append(f"{METHOD[m]:6s} {WAVE[w]:5s} {50:5d} {note:4d} {f0_of(note, 0):9.1f} {sar:8.1f} "
                                 f"{amax:8.1f} {a2k:8.1f}")
        lines.append("")
        lines.append("table switches (table method, saw): a step 2 cents under and over each table's top 2^-(t+1)")
        lines.append("  t  top Hz   SAR under  SAR over  AMAX under  AMAX over  level jump dB")
        jumps = []
        for t in range(1, 9):
            ftop = FS * 2.0 ** -(t + 1)
            cents = 1200.0 * np.log2(ftop / 440.0)
            note = int(round(69 + cents / 100.0))
            res = []
            for side in (-2, 2):
                tune = int(round(cents - 100.0 * (note - 69))) + side
                f0 = f0_of(note, tune)
                x = tone(a.tone, d, 0, 0, 50, note, tune)
                sar, amax, _ = measure(x, f0)
                rms = np.sqrt(np.mean(x[:N] ** 2))
                res.append((sar, amax, rms))
            jump = 20 * np.log10(res[1][2] / res[0][2])
            jumps.append(jump)
            lines.append(f"  {t}  {ftop:7.1f}  {res[0][0]:9.1f} {res[1][0]:9.1f} {res[0][1]:10.1f} {res[1][1]:10.1f} "
                         f"{jump:13.2f}")
        lines.append("")
        lines.append("glide across switches: note 60 -> 108 over 2 s (5 table switches), saw; largest change of a "
                     "2048-sample RMS between hops of 256, dB")
        for m in MS:
            x = tone(a.tone, d, m, 0, 50, 60, 0, 127, 0, (108, 2000))
            r = np.array([np.sqrt(np.mean(x[i:i + 2048] ** 2)) for i in range(0, len(x) - 2048, 256)])
            dj = np.abs(np.diff(20 * np.log10(r)))
            lines.append(f"  {METHOD[m]:6s} {dj.max():6.2f} dB")
        lines.append("")
        for (m, w), (sar, amax, fails) in sorted(worst.items()):
            lines.append(f"summary {METHOD[m]:6s} {WAVE[w]:5s}: worst SAR {sar:.1f} dB, worst AMAX {amax:.1f} dB, "
                         f"{fails} of 13 notes fail the threshold")
        passes = {m: all(worst[(m, w)][2] == 0 for w in (0, 1)) for m in MS}
        ok_all = all(passes.values())
        lines.append(f"threshold (saw and pulse 50 %, notes 24..96): {'pass' if ok_all else 'FAIL'}")
    text = "\n".join(lines)
    print(text)
    if a.out:
        with open(a.out, "w") as f:
            f.write(text + "\n")
    return 0 if ok_all else 1


if __name__ == "__main__":
    sys.exit(main())
