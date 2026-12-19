#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of core/voice/cloud.c against tests/test_cloud.c and the cloud_demo golden (plan 04-04, AC-8).
# Each mutant is written into cloud.c; test_cloud and cloud_demo are built with gcc and run; the mutant is caught when
# the test fails or golden.wav no longer matches tests/golden/cloud_demo.sha256. The original is always restored (and
# touched, so make rebuilds). Run from anywhere: python3 tests/mutate_cloud.py
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
F = os.path.join(ROOT, "core/voice/cloud.c")
GOLDEN = open(os.path.join(ROOT, "tests/golden/cloud_demo.sha256")).read()[:64]
SRC = ["core/voice/cloud.c", "core/voice/cloud_saw.c", "core/voice/cloud_patches.c", "core/voice/fm_sine.c",
       "core/pitch/pmod.c", "core/pitch/tuning.c"]
CC = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
M = [
    ("spread sign", "    return -0.5f * s + s * (float)i / (float)(n - 1u);",
     "    return 0.5f * s - s * (float)i / (float)(n - 1u);"),
    ("DRIFT seed shared by the oscillators", "seed ^ (0x9E3779B9u * (i + 1u))", "seed ^ 0x9E3779B9u"),
    ("pulse is saw plus saw", "z = cl_tab_saw(t, lf, p) - cl_tab_saw(t, lf, q), y[i] = z)",
     "z = cl_tab_saw(t, lf, p) + cl_tab_saw(t, lf, q), y[i] = z)"),
    ("filter g off by an octave", "    g = npiq_tan_pi(x);", "    g = npiq_tan_pi(x * 0.5f);"),
    ("filter k doubled", "    f->a1 = 1.0f / (1.0f + g * (g + k));", "    f->a1 = 1.0f / (1.0f + g * (g + 2.0f * k));"),
    ("filter state not floored at the end", "        v->f.ic1 = v->f.ic2 = 0.0f;\n    }\n}", "    }\n}"),
    ("steal takes the loudest released", "            if (e < low) {", "            if (e > low) {"),
    ("crossfade too short", "#define XF_STEP   (1.0f / (float)NPIQ_CLOUD_XFADE)", "#define XF_STEP   (1.0f / 8.0f)"),
    ("late event not counted", "            cl->late++;", "            (void)0;"),
    ("steps only at a note, not at the tick", "        if (j == 0u || v->fresh) {", "        if (v->fresh) {"),
    ("cutoff not clamped at the top", "    if (x > NPIQ_PITCH_INC_MAX)\n        x = NPIQ_PITCH_INC_MAX;\n    g =",
     "    g ="),
    ("table one octave too rich", "t = -((int32_t)((b.u >> 23) & 0xFFu) - 127) - 2;",
     "t = -((int32_t)((b.u >> 23) & 0xFFu) - 127) - 1;"),
    ("velocity power bit 2", "    if (d->vs & 2u) g *= vel1;", "    if (d->vs & 2u) g *= vel1 * 0.0f + 1.0f;"),
    ("phase reset always", "        if (d->phase_reset)\n", "        if (1)\n"),
    ("svf state sign", "        ic2 = 2.0f * v2 - ic2;", "        ic2 = 2.0f * v2 + ic2;"),
    ("attack 0 starts silent", "        cl_env_ramp(o, 1.0f, r);   /* full at the note's own sample */",
     "        cl_env_ramp(o, 0.0f, r);"),
    ("mix gain for 2 oscillators", "{ 1.0f, 0.70710678f }", "{ 1.0f, 0.5f }"),
    ("DRIFT walk not soft-limited", "        o->d = depth * cl_soft1(o->y2);", "        o->d = depth * o->y2 * 2.0f;"),
    ("filter envelope ignored", "NPIQ_CLOUD_FAR(npiq_pitch_inc)(v->fc + v->fe * v->ef.e0)",
     "NPIQ_CLOUD_FAR(npiq_pitch_inc)(v->fc)"),
    ("pulse width ignored", "#define PULSE_Q q = p + w;", "#define PULSE_Q q = p + 0.5f;"),
]
orig = open(F).read()
caught = 0
try:
    for name, a, b in M:
        if orig.count(a) != 1:
            print(f"SKIP {name}: pattern found {orig.count(a)} times")
            continue
        open(F, "w").write(orig.replace(a, b, 1))
        r1 = subprocess.run(CC + ["tests/test_cloud.c"] + SRC + ["-lm", "-o", S + "/t"], cwd=ROOT,
                            capture_output=True, text=True)
        r2 = subprocess.run(CC + ["host/cloud_demo.c", "host/wav.c"] + SRC + ["-lm", "-o", S + "/d"], cwd=ROOT,
                            capture_output=True, text=True)
        if r1.returncode or r2.returncode:
            print(f"BUILD {name}: {(r1.stderr + r2.stderr)[:200]}")
            continue
        t = subprocess.run([S + "/t"], cwd=ROOT, capture_output=True, text=True, timeout=600)
        os.makedirs(S + "/demo", exist_ok=True)
        d = subprocess.run([S + "/d", S + "/demo", "--short"], cwd=ROOT, capture_output=True, text=True, timeout=600)
        gold = d.returncode == 0 and hashlib.sha256(open(S + "/demo/golden.wav", "rb").read()).hexdigest() == GOLDEN
        fails = sorted({l.split()[1] for l in t.stdout.splitlines() if l.startswith("FAIL test_")})
        ok = t.returncode != 0 or not gold
        caught += ok
        print(f"{'caught' if ok else 'MISSED'}  {name:40s} test {'fails' if t.returncode else 'passes'}, golden "
              f"{'same' if gold else 'differs'}  {' '.join(fails)}")
finally:
    open(F, "w").write(orig)
    os.utime(F)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
