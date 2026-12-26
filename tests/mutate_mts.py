#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of the MTS parser and the engine's tuning bank (plan 04-09, AC-5).
#
# Each mutant is written into its file, then tests/test_mts.c is built with gcc and run. A mutant is caught if the
# test fails. Two outcomes are errors of this script, never a pass:
#   - a pattern that no longer applies;
#   - a mutant that does not build.
# The originals are always restored (and touched, so make rebuilds).
#
# One mutant is left out: the acknowledgement written before the copy. It is a reordering that only an interrupt
# between the two stores can show, so no single-threaded host test sees it. It is covered by the barriers and the
# RT review (04-09-EVIDENCE.md).
#
# Run from anywhere: python3 tests/mutate_mts.py
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
T = os.path.join(ROOT, "core/pitch/mts.c")
E = os.path.join(ROOT, "core/engine.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c", "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/tape/tape.c", "core/util/fixed.c", "core/clock/clock.c",
        "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c", "core/voice/kit.c", "core/voice/fm.c", "core/voice/fm_sine.c",
        "core/voice/fm_patches.c", "core/pitch/tuning.c", "core/pitch/pmod.c", "core/pitch/mts.c",
        "core/voice/cloud.c", "core/voice/cloud_saw.c", "core/voice/cloud_patches.c"]
# (name, text, mutant, file)
M = [
    ("checksum skipped", "        if ((x & 0x7Fu) != p[n - 1u]) {", "        if (0) {", T),
    ("C not subtracted", "        int32_t v = a[c] - a[0];", "        int32_t v = a[c];", T),
    ("scale/octave to user2", "        r->table = NPIQ_TUNING_FACTORY;", "        r->table = NPIQ_TUNING_FACTORY + 1u;", T),
    ("single note: program off by one", "        prog = p[at];\n        r->table = prog < NPIQ_TUNING_USER ? NPIQ_TUNING_FACTORY + prog : 0u;",
     "        prog = p[at];\n        r->table = prog < NPIQ_TUNING_USER ? NPIQ_TUNING_FACTORY + prog + 1u : 0u;", T),
    ("fraction scale (/2048)", "    return rshift_round(num * 625, 10u);", "    return rshift_round(num * 625, 11u);", T),
    ("rounding toward zero", "    return a >= 0 ? (a + h) >> k : -((-a + h) >> k);",
     "    return a >= 0 ? a >> k : -((-a) >> k);", T),
    ("2-byte centre off by one", "    return rshift_round((v - 8192) * 625, 9u);",
     "    return rshift_round((v - 8191) * 625, 9u);", T),
    ("bulk program 8-15 accepted", "        if (prog >= NPIQ_TUNING_USER) {", "        if (prog >= 16u) {", T),
    ("byte check skipped", "        if (p[i] & 0x80u) {", "        if (0) {", T),
    ("no change applied", "        if (is_nochange(e + 1)) {", "        if (0) {", T),
    ("long single-note frame accepted", "        if (n != at + 2u + 4u * ll) {", "        if (n < at + 2u + 4u * ll) {", T),
    ("bulk class from octave C3", "        const uint8_t *w = d + 3u * (60u + c);", "        const uint8_t *w = d + 3u * (48u + c);", T),
    ("banked bank ignored", "(r->kind == NPIQ_MTS_NOTE_BANKED && p[4] != 0u)", "(0)", T),
    ("bank never taken", "    if (q == e->bank_ack)\n        return;", "    if (1)\n        return;", E),
    ("bank taken every call", "    if (q == e->bank_ack)\n        return;", "    if (0)\n        return;", E),
    ("bank copy partial", "    for (i = 0; i < BANK_WORDS; i++)\n        dst[i] = src[i];\n    e->bank_takes",
     "    for (i = 0; i + 1u < BANK_WORDS; i++)\n        dst[i] = src[i];\n    e->bank_takes", E),
    ("publish while pending", "    if (q != e->bank_ack)\n        return -1;", "    if (0)\n        return -1;", E),
    ("FM pool on no bank", "&npiq_fm_factory[NPIQ_FM_P_OFF], &e->bank, seed);", "&npiq_fm_factory[NPIQ_FM_P_OFF], 0, seed);", E),
    ("CLOUD pool on no bank", "&npiq_cloud_factory[NPIQ_CLOUD_P_OFF], &e->bank,\n", "&npiq_cloud_factory[NPIQ_CLOUD_P_OFF], 0,\n", E),
    ("never acknowledged", "    e->bank_ack = q;\n}", "    (void)q;\n}", E),
]

origs = {f: open(f).read() for f in (T, E)}
caught = 0
try:
    for name, a, b, f in M:
        orig = origs[f]
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            continue
        open(f, "w").write(orig.replace(a, b, 1))
        r = subprocess.run(["gcc", "-std=c99", "-O2", "-ffp-contract=off", "tests/test_mts.c"] + CORE +
                           ["-lm", "-o", S + "/t"], cwd=ROOT, capture_output=True, text=True)
        open(f, "w").write(orig)
        if r.returncode:
            print(f"ERROR {name}: does not build: {r.stderr[:200]}")
            continue
        t = subprocess.run([S + "/t"], cwd=ROOT, capture_output=True, text=True, timeout=600)
        fails = sorted({l.split()[1] for l in t.stdout.splitlines() if l.startswith("FAIL test_")})
        ok = t.returncode != 0
        caught += ok
        print(f"{'caught' if ok else 'MISSED'}  {name:36s} {' '.join(fails)}")
finally:
    for f, orig in origs.items():
        open(f, "w").write(orig)
        os.utime(f)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
