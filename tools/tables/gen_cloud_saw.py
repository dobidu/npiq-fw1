#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - writes core/voice/cloud_saw.c, the CLOUD voice's band-limited saw tables (plan 04-04, the "mip-map"
# method; docs/CLOUD.md):
#
#   table t (0..8) serves phase steps c in [2^-(t+2), 2^-(t+1)) turns a sample (the last one also every lower step)
#   and holds the saw's first K_t harmonics:  s(p) = -(2/pi) sum_{k=1..K} sin(2 pi k p) / k   (= 2p - 1 unlimited)
#   K_t = floor((1 - 16 000 / Fs) 2^(t+1)): at the top of its range every harmonic k f <= Fs - 16 kHz, so what folds
#   over Nyquist lands above 16 kHz, outside the band the audit measures (plan 04-04 AC-3: 20 Hz..16 kHz).
#   Length L_t: the smallest power of two >= 64 with K^3 / (3 L^4) <= 10^-7.5, capped at 4096. Reading with linear
#   interpolation puts harmonic k's images at (L +- k) f, about k / L^2 in amplitude: their power summed over the
#   table's harmonics is about K^3 / (3 L^4) of the fundamental's, so this keeps them near -75 dB (-72 dB for the
#   capped last table). The audit measures the real figure (make alias-cloud).
#   Each table has L_t + 1 points (the last repeats the first: the voice reads t[i + 1] without a wrap).
#
# All tables sit in one array, npiq_cloud_saw_data, at npiq_cloud_saw_off[t] (no array of pointers: under PIE that
# would be writable data, which core/ may not define).
#
#   gen_cloud_saw.py > core/voice/cloud_saw.c      (tests/test_cloud.c checks a table against libm)
import math

FS = 24_000_000 / 544
T = 9


def ks():
    return [int((1.0 - 16000.0 / FS) * 2 ** (t + 1)) for t in range(T)]


def length(k):
    n = 64
    while n < 4096 and k ** 3 / (3.0 * n ** 4) > 10 ** -7.5:
        n *= 2
    return n


def table(k, n):
    out = []
    for i in range(n + 1):
        p = (i % n) / n
        out.append(-(2.0 / math.pi) * sum(math.sin(2.0 * math.pi * h * p) / h for h in range(1, k + 1)))
    return out


def fmt(v):
    s = "%.9g" % v
    if s in ("0", "-0"):
        return "0.0f"
    if "." not in s and "e" not in s:
        s += ".0"
    return s + "f"


def main():
    K = ks()
    L = [length(k) for k in K]
    off, o = [], 0
    for n in L:
        off.append(o)
        o += n + 1
    print("/* SPDX-License-Identifier: GPL-3.0-only */")
    print("/* npiq FW-1 - the CLOUD voice's band-limited saw tables, written by tools/tables/gen_cloud_saw.py (do not")
    print(" * edit). %d tables, %d floats (%d B of rodata). */" % (T, o, 4 * o))
    print('#include "cloud.h"')
    print("")
    print("const uint16_t npiq_cloud_saw_k[NPIQ_CLOUD_TABLES] = { %s };" % ", ".join(str(k) for k in K))
    print("const uint16_t npiq_cloud_saw_len[NPIQ_CLOUD_TABLES] = { %s };" % ", ".join(str(n) for n in L))
    print("const uint16_t npiq_cloud_saw_off[NPIQ_CLOUD_TABLES] = { %s };" % ", ".join(str(x) for x in off))
    print("")
    print("const float npiq_cloud_saw_data[NPIQ_CLOUD_SAW_FLOATS] = {")
    for t in range(T):
        print("    /* table %d: %d harmonics, %d points + 1 */" % (t, K[t], L[t]))
        vals = [fmt(v) for v in table(K[t], L[t])]
        for i in range(0, len(vals), 8):
            print("    " + ", ".join(vals[i:i + 8]) + ",")
    print("};")


if __name__ == "__main__":
    main()
