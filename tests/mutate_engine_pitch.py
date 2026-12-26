#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of PITCH DEVIATION per TRACK (plan 04-07, AC-6): the PITCH block, its apply in the engine and
# the pools, the RICOCHET rise and the pitch words. Each mutant is written into its file; then tests/test_pitch_track.c
# and host/render.c are built with gcc. The mutant is caught if the test fails, or if the PITCH golden's render
# (npiq_render --instrument --pitch-demo --fm-patch 4 --cloud-patch 1) differs from tests/golden/pitch_beat.sha256.
# A pattern that no longer applies, or a mutant that does not build, is an error of this script, never a pass. The
# originals are always restored (and touched, so make rebuilds). Run from anywhere: python3 tests/mutate_engine_pitch.py
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
E = os.path.join(ROOT, "core/engine.c")
FM = os.path.join(ROOT, "core/voice/fm.c")
CL = os.path.join(ROOT, "core/voice/cloud.c")
VP = os.path.join(ROOT, "core/voice/vpitch.h")
Q = os.path.join(ROOT, "core/seq/seq.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c", "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/tape/tape.c", "core/util/fixed.c", "core/clock/clock.c",
        "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c", "core/voice/kit.c", "core/voice/fm.c", "core/voice/fm_sine.c",
        "core/voice/fm_patches.c", "core/pitch/tuning.c", "core/pitch/pmod.c", "core/voice/cloud.c",
        "core/voice/cloud_saw.c", "core/voice/cloud_patches.c"]
# (name, text, mutant, file)
M = [
    ("rise dropped", "nf = route_put(r, nf, ev->offset, NPIQ_VEV_ON, n, ev->vel, ev->cents);   /* rise",
     "nf = route_put(r, nf, ev->offset, NPIQ_VEV_ON, n, ev->vel, 0);   /* rise", E),
    ("rise sign", "fm->ref, note, (float)cents));", "fm->ref, note, (float)-cents));", FM),
    ("rise on a live note", "            nf = route_put(r, nf, 0, NPIQ_VEV_ON, n, l->vel, 0);",
     "            nf = route_put(r, nf, 0, NPIQ_VEV_ON, n, l->vel, 100);", E),
    ("FM block from the CLOUD TRACK", "    pc = pitch_take(e, NPIQ_TRACK_FM, &e->pitch_in[0]);",
     "    pc = pitch_take(e, NPIQ_TRACK_CLOUD, &e->pitch_in[0]);", E),
    ("own ignored (pmod)", "    uint32_t own = tp && tp->own;", "    uint32_t own = tp != 0;", VP),
    ("own ignored (FM TUNING)", "    if (tp && tp->own) {\n        fm->table", "    if (tp) {\n        fm->table", FM),
    ("applied every call", "    if (npiq_track_pitch_same(tp, in))\n        return 0;",
     "    if (0)\n        return 0;", E),
    ("block never applied", "    } else if (pc) {\n        npiq_fm_set_pitch(&e->fm, &e->pitch_in[0]);",
     "    } else if (0) {\n        npiq_fm_set_pitch(&e->fm, &e->pitch_in[0]);", E),
    ("patch change drops the block", "    npiq_fm_prepare(&fm->prep, p);\n    pitch_apply(fm);",
     "    npiq_fm_prepare(&fm->prep, p);\n    fm->tp = 0;\n    pitch_apply(fm);", FM),
    ("words stale", "        pools_words(e);\n", "\n", E),
    ("FM word DEVIATION sign", "float dev = npiq_vpitch_now(&v->pm) - 100.0f",
     "float dev = npiq_vpitch_now(&v->pm) + 100.0f", E),
    ("CLOUD DRIFT word not a mean", "            d *= 0.5f;", "            d *= 1.0f;", E),
    ("FM reference ignored", "fm->ref, note, (float)cents));", "0u, note, (float)cents));", FM),
    ("FM table from the patch", "        fm->table = tp->table;", "        fm->table = p->table;", FM),
    ("CLOUD table from the patch", "    cl->table = own ? tp->table : p->table;", "    cl->table = p->table;", CL),
    ("CLOUD spread from the patch", "(float)cl_lim(own ? tp->spread : p->spread, NPIQ_CLOUD_SPREAD_MAX)",
     "(float)cl_lim(p->spread, NPIQ_CLOUD_SPREAD_MAX)", CL),
    ("CLOUD DRIFT depth from the patch", "    cl->prep.depth = (float)cl_lim(c.drift_depth, NPIQ_PMOD_DRIFT_DEPTH_MAX);",
     "    cl->prep.depth = (float)cl_lim(p->pmod.drift_depth, NPIQ_PMOD_DRIFT_DEPTH_MAX);", CL),
    ("no MIDI 127 clamp", "    return c > NPIQ_VPITCH_HI ? NPIQ_VPITCH_HI : c;", "    return c;", VP),
    ("own clamp missing", "    d = &p->trk[track].slot.pitch;\n    d->own = (uint8_t)lim_u(b->own, 0u, 1u, &n);",
     "    d = &p->trk[track].slot.pitch;\n    d->own = b->own;", Q),
    ("own not copied", "    in->own = tp->own;\n", "\n", E),
]


def golden():
    return open(os.path.join(ROOT, "tests/golden/pitch_beat.sha256")).read()[:64]


origs = {f: open(f).read() for f in (E, FM, CL, VP, Q)}
want = golden()
caught = 0
try:
    for name, a, b, f in M:
        orig = origs[f]
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            continue
        open(f, "w").write(orig.replace(a, b, 1))
        cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
        r1 = subprocess.run(cc + ["tests/test_pitch_track.c"] + CORE + ["-lm", "-o", S + "/t"], cwd=ROOT,
                            capture_output=True, text=True)
        r2 = subprocess.run(cc + ["host/render.c", "host/wav.c"] + CORE + ["-lm", "-o", S + "/r"], cwd=ROOT,
                            capture_output=True, text=True)
        open(f, "w").write(orig)
        if r1.returncode or r2.returncode:
            print(f"ERROR {name}: does not build: {(r1.stderr or r2.stderr)[:200]}")
            continue
        t = subprocess.run([S + "/t"], cwd=ROOT, capture_output=True, text=True, timeout=900)
        g = subprocess.run([S + "/r", "--instrument", "--pitch-demo", "--fm-patch", "4", "--cloud-patch", "1",
                            "--seconds", "10", "--out", S + "/p.wav"], cwd=ROOT, capture_output=True, text=True,
                           timeout=300)
        got = hashlib.sha256(open(S + "/p.wav", "rb").read()).hexdigest() if g.returncode == 0 else "none"
        fails = sorted({l.split()[1] for l in t.stdout.splitlines() if l.startswith("FAIL test_")})
        ok = t.returncode != 0 or got != want
        caught += ok
        why = (" ".join(fails) if fails else "") + (" golden" if got != want else "")
        print(f"{'caught' if ok else 'MISSED'}  {name:36s} {why.strip()}")
finally:
    for f, orig in origs.items():
        open(f, "w").write(orig)
        os.utime(f)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
