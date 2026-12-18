#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - writes core/voice/fm_sine.c, the FM voice's tables (docs/FM.md):
#   npiq_fm_sine  sin(2 pi i / 1024) for i = 0 .. 1024 (the last entry repeats the first, so the voice's linear
#                 interpolation reads t[i + 1] without a wrap). Plan 04-02.
#   npiq_fm_vel   the velocity gain at sensitivity 1, 10^(-(1/7) 40 (127 - v) / 126 / 20) for v = 0 .. 127; a note at
#                 sensitivity s takes its s-th power by multiplies (plan 04-02 Task 4: no npiq_exp2 at a note).
#
#   gen_fm_sine.py > core/voice/fm_sine.c      (tests/test_fm.c checks both tables against libm)
import math

N = 1024
print("/* SPDX-License-Identifier: GPL-3.0-only */")
print("/* npiq FW-1 - the FM voice's sine and velocity tables, written by tools/tables/gen_fm_sine.py (do not")
print(" * edit). */")
print('#include "fm.h"')
print("")
print("const float npiq_fm_sine[NPIQ_FM_SINE_N + 1u] = {")
vals = ["0.0f" if i % (N // 2) == 0 else "%.9gf" % math.sin(2.0 * math.pi * i / N) for i in range(N + 1)]
vals = [v if "." in v or "e" in v else v[:-1] + ".0f" for v in vals]
for k in range(0, N + 1, 8):
    print("    " + ", ".join(vals[k:k + 8]) + ",")
print("};")
print("")
print("const float npiq_fm_vel[128] = {")
vel = ["%.9gf" % (10.0 ** (-(1.0 / 7.0) * 40.0 * (127 - v) / 126.0 / 20.0)) for v in range(128)]
vel = [v if "." in v or "e" in v else v[:-1] + ".0f" for v in vel]
for k in range(0, 128, 8):
    print("    " + ", ".join(vel[k:k + 8]) + ",")
print("};")
