#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of core/voice/fm.c against tests/test_fm.c (plan 04-02, AC-8). Each mutant is written into the
# file, the test is built with gcc and run; it must fail. The original is always restored (and touched, so make
# rebuilds). Run from anywhere: python3 tests/mutate_fm.py
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
F = os.path.join(ROOT, 'core/voice/fm.c')
M = [
    ("carrier mask alg 4", "0x1u, 0x5u, 0x7u", "0x1u, 0x4u, 0x7u"),
    ("crossfade step", "#define XF_STEP   (1.0f / (float)NPIQ_FM_XFADE)", "#define XF_STEP   (1.0f / 16.0f)"),
    ("held stack shift", "        h[j - 1u] = h[j];", "        h[j] = h[j - 1u];"),
    ("late not counted", "            fm->late++;", "            (void)0;"),
    ("band cap takes hi", "    s = (float)lo * (1.0f / (float)NPIQ_FM_BAND_STEPS);", "    s = (float)hi * (1.0f / (float)NPIQ_FM_BAND_STEPS);"),
    ("sine slope sign", "    return t[0] + f * (t[1] - t[0]);", "    return t[0] + f * (t[1] + t[0]);"),
    ("feedback no mean", "            u = m4 * fm_sin(p4 + fbc * (f1 + f2));", "            u = m4 * fm_sin(p4 + fbc * (f1 + f1));"),
    ("velocity off by one", "npiq_exp2(s->vk * (float)(127u - vel))", "npiq_exp2(s->vk * (float)(126u - vel))"),
    ("no fresh step after note", "    v->fresh = 1;\n", "    v->fresh = 0;\n"),
    ("out overwrites", "        out[i] += y[i];", "        out[i] = y[i];"),
    ("vel 0 accepted", "e->vel == 0u || ", ""),
    ("stray not counted on poly", "    fm->stray++;\n}", "    (void)0;\n}"),
    ("oldest-note steal picks first", "                best = i;", "                best = 0;"),
    ("envelope formula off", "v->op[0].e = v->op[0].e0 + t * v->op[0].de;", "v->op[0].e = v->op[0].e0 + (t + 1.0f) * v->op[0].de;"),
]
orig = open(F).read()
caught = 0
try:
    for name, a, b in M:
        n = orig.count(a)
        if n < 1:
            print(f"SKIP {name}: pattern not found"); continue
        open(F, 'w').write(orig.replace(a, b, 1))
        r = subprocess.run(['gcc', '-std=c99', '-O2', '-ffp-contract=off', 'tests/test_fm.c', 'core/voice/fm.c',
                            'core/voice/fm_sine.c', 'core/pitch/pmod.c', 'core/pitch/tuning.c', '-lm', '-o',
                            S + '/mut'], cwd=ROOT, capture_output=True, text=True)
        if r.returncode:
            print(f"BUILD {name}: {r.stderr[:200]}"); continue
        t = subprocess.run([S + '/mut'], cwd=ROOT, capture_output=True, text=True, timeout=600)
        last = t.stdout.strip().splitlines()[-1] if t.stdout.strip() else ''
        ok = t.returncode != 0
        caught += ok
        fails = sorted({l.split()[1] for l in t.stdout.splitlines() if l.startswith('FAIL test_')})
        print(f"{'caught' if ok else 'MISSED'}  {name:32s} {last}  {' '.join(fails)}")
finally:
    open(F, 'w').write(orig)
    os.utime(F)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
