#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - reads a rendered WAV with Python's own `wave` module, independent of host/wav.c, and checks
# its format (plan 02-01, AC-2). Run with `python3 -I`.
#
#   check_wav.py FILE.wav SECONDS
import sys
import wave

RATE = 44118          # NPIQ_FS_NOMINAL
FULL_SCALE = 8388607  # NPIQ_OUT_MAX


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: check_wav.py FILE.wav SECONDS", file=sys.stderr)
        return 2
    path, seconds = sys.argv[1], int(sys.argv[2])
    with wave.open(path, "rb") as w:
        got = (w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes(), w.getcomptype())
        want = (2, 3, RATE, seconds * RATE, "NONE")
        if got != want:
            print(f"FAIL {path}: (channels, width, rate, frames, comp) = {got}, want {want}")
            return 1
        data = w.readframes(w.getnframes())
    if len(data) != seconds * RATE * 6:
        print(f"FAIL {path}: {len(data)} data bytes")
        return 1
    peak = 0
    for i in range(0, len(data), 3):
        v = int.from_bytes(data[i:i + 3], "little", signed=True)
        if v == -FULL_SCALE - 1:
            print(f"FAIL {path}: sample -8388608 at byte {i}: outside +-{FULL_SCALE}")
            return 1
        peak = max(peak, abs(v))
    if peak == 0:
        print(f"FAIL {path}: silent")
        return 1
    print(f"wav ok: {path}: 2 ch, 24-bit, {RATE} Hz, {seconds * RATE} frames, peak {peak}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
