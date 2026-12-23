#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - the phase 5 close's listening set (plan 05-07 Task 3, make demo-close). Host only (numpy, wave).
#   - the limiter (5 ms hold) and the echo (ADAA1) before / after: peak and RMS every 2 s of the renders make
#     demo-close made from the commit before 05-07 and from this tree, and the largest difference;
#   - WEAR saturation at 100 %: the C stage (c) on a 5 kHz sine (wear_tone), and the three options' models
#     (tools/alias/wear_options.py) on the same sine and on the beat (the mix demo's first 10 s, no limiter): every
#     file whose name holds "model" is a Python model, not the firmware.
#
#   - the echo's loss a repeat (fb 50 and 90 %, 1 / 5 / 10 kHz), before / after ADAA1: a 20 ms burst into the echo
#     (fx_tone burst), each repeat's level at f from a sliding 20 ms Hann window.
#
#   close_demo.py DIR WEAR_TONE FX_TONE_BEFORE FX_TONE_AFTER
import os
import subprocess
import sys
import tempfile
import wave

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import wear_options as wo  # noqa: E402

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "emu"))
import check_emu_run as ce  # noqa: E402

RATE = 44118


def read(path):
    with wave.open(path) as w:
        if w.getsampwidth() != 3 or w.getnchannels() != 2:
            raise SystemExit(f"{path}: 24-bit stereo expected")
        b = np.frombuffer(w.readframes(w.getnframes()), np.uint8).reshape(-1, 3).astype(np.int32)
    v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
    v = np.where(v & 0x800000, v - 0x1000000, v)
    return (v.astype(np.float64) / 8388608.0).reshape(-1, 2)


def write(path, x):
    """float stereo (n, 2) or mono (n,) -> 24-bit stereo WAV, clipped to full scale"""
    x = np.asarray(x, dtype=np.float64)
    if x.ndim == 1:
        x = np.stack([x, x], axis=1)
    v = np.clip(np.round(x * 8388607.0), -8388607, 8388607).astype(np.int32).reshape(-1)
    b = np.stack([v & 255, (v >> 8) & 255, (v >> 16) & 255], axis=1).astype(np.uint8)
    with wave.open(path, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(3)
        w.setframerate(RATE)
        w.writeframes(b.tobytes())


def db(v):
    return 20.0 * np.log10(max(v, 1e-12))


def windows(name, before, after, L):
    """peak and RMS every 2 s, before and after, and the largest |after - before|"""
    n = min(len(before), len(after))
    step = 2 * RATE
    L.append(f"{name}: peak / RMS dBFS every 2 s, before -> after; largest |after - before| "
             f"{db(np.abs(after[:n] - before[:n]).max()):.1f} dBFS")
    L.append("   s     before peak   RMS  |  after peak   RMS")
    for k in range(0, n - step + 1, step):
        b, a = before[k:k + step], after[k:k + step]
        L.append(f"  {k // RATE:2d}-{(k + step) // RATE:2d}  {db(np.abs(b).max()):9.2f} {db(np.sqrt(np.mean(b ** 2))):6.2f}  |"
                 f" {db(np.abs(a).max()):9.2f} {db(np.sqrt(np.mean(a ** 2))):6.2f}")
    L.append("")


def repeats(exe, fb, f0, count=4):
    """the levels (dB) of the first `count` repeats of a 20 ms burst at f0, -24 dBFS, through the echo at fb %"""
    d = tempfile.mkdtemp(prefix="npiq-close-")
    path = os.path.join(d, "x.f32")
    subprocess.run([exe, "burst", str(fb), "%g" % f0, "-24", "1.0", path], check=True)
    y = np.fromfile(path, "<f4").astype(np.float64)
    n = int(0.020 * wo.ac.FS)
    w = np.hanning(n)
    e = np.exp(-2j * np.pi * f0 * np.arange(n) / wo.ac.FS)
    hop = int(0.001 * wo.ac.FS)
    lv = np.array([2.0 * abs(np.sum(y[k:k + n] * w * e)) / w.sum() for k in range(0, len(y) - n, hop)])
    out, k = [], int(0.050 * wo.ac.FS) // hop        # past the dry burst's own window (the output is the wet only)
    while len(out) < count and k < len(lv) - 1:
        if lv[k] >= lv[k - 1] and lv[k] > lv[k + 1] and lv[k] > 1e-7:
            out.append(db(lv[k]))
            k += int(0.060 * wo.ac.FS) // hop          # the next repeat is 98 ms later
        else:
            k += 1
    return out


def off_zero(path, scale=3, zero=80, reach=36, cols=192):
    """the residual columns (bands 1-2, the 192 right-most columns) with a TRACK-coloured pixel off the ZERO-LINE"""
    im = ce.read_png(path)[::scale, ::scale]
    w = im.shape[1]
    n = 0
    for x in range(w - cols, w):
        for y in range(zero - reach, zero + reach + 1):
            p = im[y, x]
            if y != zero and p.max() > 40 and not (p[0] == p[1] == p[2]):
                n += 1
                break
    return n


def options(x):
    """the three options' models at saturation 100 %, settled coefficients, on a mono float signal"""
    g, p, d = wo.coeffs(1.0)
    return {"c": wo.stage_c(x, g, p, d), "a": wo.stage_a(x.astype(np.float32), np.float32(g), np.float32(p),
                                                          np.float32(d), np.float32).astype(np.float64),
            "b": wo.stage_b(x, g, p, d)}


def main(argv):
    out, exe, fx_b, fx_a = argv[1], argv[2], argv[3], argv[4]
    L = ["phase 5 close (plan 05-07): build/demo-close/", ""]
    windows("limiter on the mix tour (0-10 s defaults, 10-20 s levelled, 20-30 s pushed into the limiter)",
            read(os.path.join(out, "mix_before.wav")), read(os.path.join(out, "mix_after.wav")), L)
    windows("echo on the FX tour (8-24 s feedback 40 -> 120 %: 110 % near 20 s)",
            read(os.path.join(out, "fx_before.wav")), read(os.path.join(out, "fx_after.wav")), L)

    # the echo's loss a repeat
    L += ["echo, the loss a repeat (dB a pass: the mean step over the first 4 repeats of a 20 ms burst at -24 dBFS, "
          "tone open); 'ADAA1 alone' = 20 log10 cos(pi f / (Fs/2)), the averaging's response at the loop's rate",
          "  fb %   f0 Hz   before   after   change   ADAA1 alone"]
    for fb in (50, 90):
        for f0 in (1000.0, 5000.0, 10000.0):
            rb, ra = repeats(fx_b, fb, f0), repeats(fx_a, fb, f0)
            sb = (rb[-1] - rb[0]) / (len(rb) - 1)
            sa = (ra[-1] - ra[0]) / (len(ra) - 1)
            th = 20.0 * np.log10(np.cos(np.pi * f0 / (wo.ac.FS / 2.0)))
            L.append(f"  {fb:4d} {f0:7.0f}  {sb:7.2f} {sa:7.2f}  {sa - sb:7.2f}  {th:9.2f}")
    L.append("")

    # WEAR saturation 100 %: the C on a 5 kHz sine, the models on the same sine and on the beat
    secs = 4.0
    for lv in (-12, 0):
        d = tempfile.mkdtemp(prefix="npiq-close-")
        f = os.path.join(d, "x.f32")
        subprocess.run([exe, "sat", "100", "sine", "5000", str(lv), str(secs), f], check=True)
        write(os.path.join(out, f"wear_sat100_5k_{-lv}db_c_firmware.wav"), np.fromfile(f, "<f4").astype(np.float64))
        x = wo.sine(5000.0, float(lv), int(wo.ac.FS), int(secs * wo.ac.FS)).astype(np.float64)
        for k, y in options(x).items():
            write(os.path.join(out, f"wear_sat100_5k_{-lv}db_{k}_model.wav"), y)
    beat = read(os.path.join(out, "mix_after_nolim.wav"))[: 10 * RATE]
    per = [options(beat[:, ch]) for ch in (0, 1)]
    for k in ("c", "a", "b"):
        write(os.path.join(out, f"wear_sat100_beat_{k}_model.wav"), np.stack([per[0][k], per[1][k]], axis=1))
    L += ["WEAR saturation 100 %: wear_sat100_5k_{12,0}db_c_firmware.wav is the C stage (wear_tone); every *_model.wav "
          "is tools/alias/wear_options.py's model ((c) as built, (a) ADAA2 float32, (b) 2 Fs half-band), on the same "
          "5 kHz sine and on the mix demo's first 10 s (no limiter). Listen for the folded tones under the 5 kHz sine "
          "and for the darker highs of (a).", ""]
    nb = off_zero(os.path.join(out, "signal_wear40_before.png"))
    na = off_zero(os.path.join(out, "signal_wear40_after.png"))
    sig = (f"SIGNAL page 1 at WEAR 40 (the pump demo, a fixed render): residual columns at least 1 px off the ZERO-LINE, "
           f"before (point sample) {nb} of 192 ({100.0 * nb / 192:.1f} %), after (D2, the group's peak) {na} of 192 "
           f"({100.0 * na / 192:.1f} %)\n")
    with open(os.path.join(out, "signal.txt"), "w") as fh:
        fh.write(sig)
    L.append(sig)
    text = "\n".join(L) + "\n"
    with open(os.path.join(out, "close.txt"), "w") as fh:
        fh.write(text)
    sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
