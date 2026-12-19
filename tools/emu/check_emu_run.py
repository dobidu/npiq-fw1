#!/usr/bin/env python3
"""check_emu_run.py: what an fm1-emu run of npiq shows and sounds like (plan 04-05).

    check_emu_run.py RUNDIR REF_PNG HOST_WAV --pre-ms MS --play-ms MS [--seconds 10]

RUNDIR is what tools/emu/fm1emu.sh run wrote: frames/NNNNNN.ppm (one every 16 ms of firmware
time, the 240 x 240 LCD) and frames/audio.raw (44 118 Hz stereo s16le from boot).

Prints, and never more than prints: boot (first non-blank frame), the frame at --pre-ms (before
PLAY) against REF_PNG (ui_render's STAGE), the playing frame's live content, the audio over
--seconds after --play-ms (RMS, peak) and its normalised cross-correlation with HOST_WAV at the
best lag within +-1 s.

A hint, never a gate on anything but make emu-smoke. The thresholds are AC-4's of plan 04-05,
fixed there before the first npiq run:
  blank  = fewer than 2 colours, or under 1 % of pixels off the most common colour
  silent = RMS under -60 dBFS over the --seconds after PLAY
  no boot = no non-blank frame in the run
Exit: 0 pass, 1 no boot / blank / silent, 2 a file missing or unreadable.
"""
import argparse
import glob
import os
import struct
import sys
import zlib

import numpy as np

FRAME_MS = 16
EMU_RATE = 44118          # fm1-live --record: 44 118 Hz stereo s16le
BLANK_MIN_COLOURS = 2
BLANK_MIN_FRACTION = 0.01
SILENT_DBFS = -60.0


def fail(msg, code=2):
    print(f"check_emu_run: {msg}", file=sys.stderr)
    sys.exit(code)


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    # P6\n W H\n MAX\n then the pixels
    fields, pos = [], 0
    while len(fields) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b"#":
            pos = data.index(b"\n", pos) + 1
            continue
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        fields.append(data[pos:end])
        pos = end
    pos += 1
    if fields[0] != b"P6" or int(fields[3]) != 255:
        fail(f"{path}: not an 8-bit P6 PPM")
    w, h = int(fields[1]), int(fields[2])
    return np.frombuffer(data[pos:pos + w * h * 3], np.uint8).reshape(h, w, 3)


def read_png(path):
    """8-bit RGB or RGBA PNG, no interlace: enough for ui_render's output (no PIL needed)."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        fail(f"{path}: not a PNG")
    pos, idat, hdr = 8, b"", None
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if kind == b"IHDR":
            hdr = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            idat += body
        pos += 12 + n
    w, h, depth, ctype, _, _, interlace = hdr
    if depth != 8 or ctype not in (2, 6) or interlace:
        fail(f"{path}: only 8-bit RGB/RGBA non-interlaced PNGs are read")
    bpp = 3 if ctype == 2 else 4
    raw = zlib.decompress(idat)
    stride = w * bpp
    out = np.zeros((h, stride), np.uint8)
    prev = np.zeros(stride, np.int32)
    for y in range(h):
        ft = raw[y * (stride + 1)]
        line = np.frombuffer(raw, np.uint8, stride, y * (stride + 1) + 1).astype(np.int32)
        cur = np.zeros(stride, np.int32)
        for x in range(stride):
            a = cur[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if ft == 0:
                p = 0
            elif ft == 1:
                p = a
            elif ft == 2:
                p = b
            elif ft == 3:
                p = (a + b) >> 1
            else:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                p = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
            cur[x] = (line[x] + p) & 255
        out[y] = cur
        prev = cur
    return out.reshape(h, w, bpp)[:, :, :3]


def read_wav(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        fail(f"{path}: not a WAV")
    pos, fmt, pcm = 12, None, None
    while pos + 8 <= len(data):
        kind, n = struct.unpack("<4sI", data[pos:pos + 8])
        if kind == b"fmt ":
            fmt = struct.unpack("<HHIIHH", data[pos + 8:pos + 24])
        elif kind == b"data":
            pcm = data[pos + 8:pos + 8 + n]
        pos += 8 + n + (n & 1)
    tag, ch, rate, _, _, bits = fmt
    if tag == 1 and bits == 16:
        x = np.frombuffer(pcm, "<i2").astype(np.float64) / 32768.0
    elif tag == 1 and bits == 24:
        b = np.frombuffer(pcm, np.uint8).reshape(-1, 3).astype(np.int32)
        v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        v = np.where(v & 0x800000, v - 0x1000000, v)
        x = v.astype(np.float64) / 8388608.0
    elif tag == 3 and bits == 32:
        x = np.frombuffer(pcm, "<f4").astype(np.float64)
    else:
        fail(f"{path}: WAV format {tag}/{bits} bits not read")
    return x.reshape(-1, ch), rate


def blank(img):
    flat = img.reshape(-1, 3)
    cols, counts = np.unique(flat, axis=0, return_counts=True)
    off = 1.0 - counts.max() / len(flat)
    return len(cols) < BLANK_MIN_COLOURS or off < BLANK_MIN_FRACTION, len(cols), off


def dbfs(x):
    r = float(np.sqrt(np.mean(x * x))) if len(x) else 0.0
    return 20 * np.log10(r) if r > 0 else -float("inf")


def best_corr(a, b, rate, max_lag_s=1.0):
    """Normalised cross-correlation of mono a against b at the best lag within +-max_lag_s."""
    n = min(len(a), len(b))
    a, b = a[:n] - a[:n].mean(), b[:n] - b[:n].mean()
    size = 1 << int(np.ceil(np.log2(2 * n)))
    c = np.fft.irfft(np.fft.rfft(a, size) * np.conj(np.fft.rfft(b, size)), size)
    lim = int(max_lag_s * rate)
    lags = np.concatenate([np.arange(0, lim + 1), np.arange(-lim, 0)])
    vals = np.concatenate([c[:lim + 1], c[-lim:]])
    i = int(np.argmax(vals))
    norm = np.sqrt(np.sum(a * a) * np.sum(b * b))
    return (vals[i] / norm if norm > 0 else 0.0), int(lags[i])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("rundir")
    ap.add_argument("ref_png")
    ap.add_argument("host_wav")
    ap.add_argument("--pre-ms", type=int, required=True)
    ap.add_argument("--play-ms", type=int, required=True)
    ap.add_argument("--seconds", type=float, default=10.0)
    o = ap.parse_args()

    frames = sorted(glob.glob(os.path.join(o.rundir, "frames", "*.ppm")))
    raw = os.path.join(o.rundir, "frames", "audio.raw")
    for p in (o.ref_png, o.host_wav, raw):
        if not os.path.isfile(p):
            fail(f"missing {p}")
    if not frames:
        fail(f"no frames in {o.rundir}/frames")
    bad = []

    # boot: the first non-blank frame
    boot_ms = None
    for i, f in enumerate(frames):
        if not blank(read_ppm(f))[0]:
            boot_ms = i * FRAME_MS
            break
    print(f"boot: {'first non-blank frame at %d ms' % boot_ms if boot_ms is not None else 'NO non-blank frame'}")
    if boot_ms is None:
        bad.append("no boot")

    # screen before PLAY against ui_render's STAGE
    pre = read_ppm(frames[min(o.pre_ms // FRAME_MS, len(frames) - 1)])
    ref = read_png(o.ref_png)
    if pre.shape != ref.shape:
        print(f"screen: size mismatch: emulator {pre.shape[1]}x{pre.shape[0]}, reference {ref.shape[1]}x{ref.shape[0]}")
    else:
        d = np.any(pre != ref, axis=2)
        n = int(d.sum())
        if n:
            ys, xs = np.nonzero(d)
            box = f"x {xs.min()}-{xs.max()}, y {ys.min()}-{ys.max()}"
            # byte order: does swapping the RGB565 bytes explain the difference?
            print(f"screen at {o.pre_ms} ms vs {os.path.basename(o.ref_png)}: {n} of {d.size} pixels differ ({box})")
        else:
            print(f"screen at {o.pre_ms} ms vs {os.path.basename(o.ref_png)}: identical (0 of {d.size} pixels differ)")
    is_blank, ncol, off = blank(pre)
    if is_blank:
        bad.append("blank screen before PLAY")

    # playing: the frame at the end of the window, live content against the pre-PLAY frame
    end_ms = o.play_ms + int(o.seconds * 1000) - 500
    live = read_ppm(frames[min(end_ms // FRAME_MS, len(frames) - 1)])
    lb, lcol, loff = blank(live)
    changed = int(np.any(live != pre, axis=2).sum()) if live.shape == pre.shape else -1
    print(f"screen at {end_ms} ms (playing): {lcol} colours, {changed} pixels changed since {o.pre_ms} ms")
    if lb:
        bad.append("blank screen while playing")

    # audio after PLAY
    a = np.fromfile(raw, "<i2").astype(np.float64) / 32768.0
    a = a[: len(a) // 2 * 2].reshape(-1, 2)
    s0 = int(o.play_ms * EMU_RATE / 1000)
    win = a[s0:s0 + int(o.seconds * EMU_RATE)]
    mono = win.mean(axis=1)
    level = dbfs(mono)
    peak = float(np.abs(win).max()) if len(win) else 0.0
    print(f"audio: {EMU_RATE} Hz stereo s16le (fm1-live --record), {len(a) / EMU_RATE:.2f} s recorded; "
          f"after PLAY ({o.play_ms} ms, {len(win) / EMU_RATE:.2f} s): RMS {level:.1f} dBFS, peak {peak:.4f}")
    if not level > SILENT_DBFS:
        bad.append("silent after PLAY")

    h, hrate = read_wav(o.host_wav)
    hm = h.mean(axis=1)
    note = ""
    if hrate != EMU_RATE:
        t = np.arange(int(len(hm) * EMU_RATE / hrate)) / EMU_RATE
        hm = np.interp(t, np.arange(len(hm)) / hrate, hm)
        note = f" (host resampled {hrate} -> {EMU_RATE} Hz for this only)"
    r, lag = best_corr(mono, hm, EMU_RATE)
    print(f"audio vs {os.path.basename(o.host_wav)} ({hrate} Hz, RMS {dbfs(h.mean(axis=1)):.1f} dBFS): "
          f"correlation {r:.4f} at lag {lag} samples ({1000 * lag / EMU_RATE:.1f} ms){note}")

    if bad:
        print("emu-smoke: FAIL: " + ", ".join(bad))
        return 1
    print("emu-smoke: pass (a hint, not an acceptance criterion)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
