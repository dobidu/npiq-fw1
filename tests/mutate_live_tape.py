#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of the TAPE screen's read side (plan 06-04, mutants deferred by its audit; plan 06-05 AC-4):
# live_tape_scan (the peak table: its buckets, scale, clamp, chunk, restart and emptying) and live_tape_fill (the
# positions clamped into the loop, the gesture fields, the settings compare, the steps clamp) in app/npiq/live.c and
# live.h. Each mutant is written into its file; then tests/test_live.c is built with gcc (the app side, with ui/ and
# core/) and run. The mutant is caught if the test fails. A pattern that no longer applies, or a mutant that does not
# build, is an error of this script, never a pass. The originals are always restored (and touched, so make rebuilds).
# Never run while building: it rewrites app/ files. Run from anywhere: python3 tests/mutate_live_tape.py
#
# Not mutated here: the volatile reads (a single-threaded host test cannot see them; the RT review in
# 06-05-EVIDENCE.md and npiq.dis's load widths cover them).
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
L = os.path.join(ROOT, "app/npiq/live.c")
H = os.path.join(ROOT, "app/npiq/live.h")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c",
        "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c",
        "core/tape/tape.c", "core/util/fixed.c", "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c",
        "core/voice/kit.c", "core/voice/fm.c", "core/voice/fm_sine.c", "core/voice/fm_patches.c",
        "core/pitch/tuning.c", "core/pitch/pmod.c", "core/pitch/mts.c", "core/voice/cloud.c",
        "core/voice/cloud_saw.c", "core/voice/cloud_patches.c"]
UI = ["ui/draw.c", "ui/font.c", "ui/stage.c", "ui/strings.c", "ui/wear.c"]
BOUNDS = "        uint32_t lo = b * len / UI_TAPE_BUCKETS, hi = (b + 1u) * len / UI_TAPE_BUCKETS, i, m = 0;"
RESTART = "    if (len != s->len || firsts != s->firsts || erased != s->erased) {"
EMPTY = """        if (s->len) {                    /* emptied: the table restarts from zero */
            for (k = 0; k < UI_TAPE_BUCKETS; k++)
                u->peak[k] = 0;
            changed = 1;
        }"""
SET0 = """        set = steps != u->steps || (uint32_t)speed != u->speed || rev != u->rev || dub != u->dub || input != u->input;
        u->steps = (uint8_t)steps;
        u->speed = (uint8_t)speed;
        u->rev = (uint8_t)rev;
        u->dub = (uint8_t)dub;
        u->input = (uint8_t)input;"""
SET1 = """        u->steps = (uint8_t)steps;
        u->speed = (uint8_t)speed;
        u->rev = (uint8_t)rev;
        u->dub = (uint8_t)dub;
        u->input = (uint8_t)input;
        set = steps != u->steps || (uint32_t)speed != u->speed || rev != u->rev || dub != u->dub || input != u->input;"""
# (name, text, mutant, file)
M = [
    # live_tape_scan: the buckets
    ("bucket's low bound one late", "        for (i = lo; i < hi; i++) {", "        for (i = lo + 1u; i < hi; i++) {", L),
    ("bucket's high bound one past", "        for (i = lo; i < hi; i++) {", "        for (i = lo; i <= hi; i++) {", L),
    ("bucket bounds off by one", BOUNDS, BOUNDS.replace("hi = (b + 1u) * len", "hi = 1u + (b + 1u) * len"), L),
    ("scale >> 6, not >> 7", "        m >>= 7;", "        m >>= 6;", L),
    ("255 clamp removed", "        if (m > 255u)\n            m = 255u;\n", "", L),
    ("chunk 33, not 32", "#define LIVE_TAPE_SCAN  32u", "#define LIVE_TAPE_SCAN  33u", H),
    # live_tape_scan: restart and emptying
    ("no restart on len", RESTART, RESTART.replace("len != s->len || ", ""), L),
    ("no restart on firsts", RESTART, RESTART.replace("firsts != s->firsts || ", ""), L),
    ("no restart on erase_ack", RESTART, RESTART.replace(" || erased != s->erased", ""), L),
    ("len 0 keeps the table", EMPTY, "        if (s->len)\n            changed = 1;", L),
    # live_tape_fill
    ("clamp_pos removed", "    return len && p < len ? p : 0u;", "    return p;", L),
    ("clamp_pos keeps p == len", "    return len && p < len ? p : 0u;", "    return len && p <= len ? p : 0u;", L),
    ("gesture fields set when gon is 0", "        gon = v32(&t->gon) != 0u;\n        if (gon) {",
     "        gon = v32(&t->gon) != 0u;\n        {", L),
    ("settings compared after the store (06-04's bug)", SET0, SET1, L),
    ("steps not clamped above", "    if (steps > NPIQ_STEPS_MAX)\n        steps = NPIQ_STEPS_MAX;\n", "", L),
    ("steps not clamped below", "    if (steps < 1u)\n        steps = 1u;\n", "", L),
]


def run(binary):
    try:
        t = subprocess.run([binary], cwd=ROOT, capture_output=True, text=True, timeout=900)
        return t.returncode, t.stdout
    except subprocess.TimeoutExpired:
        return 1, "FAIL test_timeout"


files = sorted({m[3] for m in M})
origs = {f: open(f).read() for f in files}
caught = 0
errors = 0
try:
    for name, a, b, f in M:
        orig = origs[f]
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            errors += 1
            continue
        open(f, "w").write(orig.replace(a, b, 1))
        cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
        r = subprocess.run(cc + ["tests/test_live.c", "app/npiq/live.c"] + UI + CORE + ["-lm", "-o", S + "/tl"],
                           cwd=ROOT, capture_output=True, text=True)
        open(f, "w").write(orig)
        if r.returncode:
            print(f"ERROR {name}: does not build: {r.stderr[:200]}")
            errors += 1
            continue
        rc, out = run(S + "/tl")
        fails = sorted({l.split()[1] for l in out.splitlines() if l.startswith("FAIL test_")})
        if rc and not fails:
            fails = [f"rc={rc}"]
        ok = rc != 0
        caught += ok
        print(f"{'caught' if ok else 'MISSED'}  {name:50s} {' '.join(fails)}")
finally:
    for f, orig in origs.items():
        open(f, "w").write(orig)
        os.utime(f)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) and errors == 0 else 1)
