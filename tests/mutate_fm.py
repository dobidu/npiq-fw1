#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of core/voice/fm.c against tests/test_fm.c, and of npiq_pmod_hold against tests/test_pitch.c
# (plan 04-02, AC-8 and AC-10). Each mutant is written into its file, the test is built with gcc and run; it must
# fail. The original is always restored (and touched, so make rebuilds). Run from anywhere: python3 tests/mutate_fm.py
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
F = os.path.join(ROOT, 'core/voice/fm.c')
P = os.path.join(ROOT, 'core/pitch/pmod.c')
# (name, text, mutant[, file, test]): the file defaults to fm.c, the test to tests/test_fm.c
M = [
    ("carrier mask alg 4", "0x1u, 0x5u, 0x7u", "0x1u, 0x4u, 0x7u"),
    ("crossfade step", "#define XF_STEP   (1.0f / (float)NPIQ_FM_XFADE)", "#define XF_STEP   (1.0f / 16.0f)"),
    ("held stack shift", "        h[j - 1u] = h[j];", "        h[j] = h[j - 1u];"),
    ("late not counted", "            fm->late++;", "            (void)0;"),
    ("band cap skips a halving", "    BAND_STEP(1u);\n", ""),
    ("sine slope sign", "    return t[0] + f * (t[1] - t[0]);", "    return t[0] + f * (t[1] + t[0]);"),
    ("feedback no mean", "u = m * fm_sin(p + fbc * (f1 + f2));", "u = m * fm_sin(p + fbc * (f1 + f1));"),
    ("velocity off by one", "    vel1 = npiq_fm_vel[vel];", "    vel1 = npiq_fm_vel[vel - 1u];"),
    ("no fresh step after note", "    v->fresh = 1;\n", "    v->fresh = 0;\n"),
    ("carrier overwrites out", "FM_KERNEL(op_src_add, p, y[i] += z,", "FM_KERNEL(op_src_add, p, y[i] = z,"),
    ("vel 0 accepted", "e->vel == 0u || ", ""),
    ("stray not counted on poly", "    fm->stray++;\n}", "    (void)0;\n}"),
    ("oldest-note steal picks first", "                best = i;", "                best = 0;"),
    ("envelope formula off", "o->e0 + (float)(v->pm.j - v->j0) * o->de",
     "o->e0 + (float)(v->pm.j - v->j0 + 1u) * o->de"),
    # plan 04-02 Task 4 (the cost round)
    ("pitch not taken at the tick", "        if (j == 0u || v->fresh) {", "        if (v->fresh) {"),
    ("crossfade not cut at its end", "            k = v->xn;   /* a crossfade ends: the segment too */",
     "            (void)0;"),
    ("dispatch swaps 4/5 and 6/7", "(v->alg & 2u) ? alg_67(v, s, out, k) : alg_45(v, s, out, k)",
     "(v->alg & 2u) ? alg_45(v, s, out, k) : alg_67(v, s, out, k)"),
    ("alg 3 loses 4>1", "    op_mod_add(OP2, b, a, k);", "    op_mod_set(OP2, b, a, k);"),
    ("velocity power bit 2", "    if (s->vs & 2u) g *= vel2;", "    if (s->vs & 2u) g *= vel1;"),
    ("tick decay takes release", "        x = s * o->fd;", "        x = s * o->fr;"),
    ("tick ramp flat", "    o->de = (x - e) * TICK_INV;", "    o->de = 0.0f;"),
    ("held search misses the first", "        if (fm->held[i] == note)\n            break;",
     "        if (fm->held[i] == note && i)\n            break;"),
    ("default band cap off", "    p->bandlimit = 1u;", "    p->bandlimit = 0u;"),
    ("band cap leaves op 2", "    if (!(v->car & 0x2u)) v->op[1].g *= s;", ""),
    ("hold never ticks", "    if (m->j == 0)\n        hold_tick(m);", "    if (m->j == 0 && 0)\n        hold_tick(m);",
     P, 'tests/test_pitch.c'),
    ("hold returns the next boundary", "    inc = m->inc;\n    advance(m, k);",
     "    inc = m->inc_b;\n    advance(m, k);", P, 'tests/test_pitch.c'),
]
origs = {F: open(F).read(), P: open(P).read()}
caught = 0
try:
    for m in M:
        name, a, b = m[:3]
        f, test = (m[3], m[4]) if len(m) > 3 else (F, 'tests/test_fm.c')
        orig = origs[f]
        n = orig.count(a)
        if n < 1:
            print(f"SKIP {name}: pattern not found"); continue
        open(f, 'w').write(orig.replace(a, b, 1))
        r = subprocess.run(['gcc', '-std=c99', '-O2', '-ffp-contract=off', test, 'core/voice/fm.c',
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
        open(f, 'w').write(orig)
finally:
    for f, orig in origs.items():
        open(f, 'w').write(orig)
        os.utime(f)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
