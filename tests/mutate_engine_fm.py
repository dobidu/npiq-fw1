#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of the engine's FM TRACK code (plan 04-03, AC-7). Each mutant is written into its file; then
# tests/test_engine_fm.c and host/render.c are built with gcc. The mutant is caught if the test fails, or if the FM
# golden's render (npiq_render --instrument --fm-patch 4) differs from tests/golden/fm_beat.sha256. The original is
# always restored (and touched, so make rebuilds). Run from anywhere: python3 tests/mutate_engine_fm.py
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
E = os.path.join(ROOT, "core/engine.c")
H = os.path.join(ROOT, "core/engine.h")
Q = os.path.join(ROOT, "core/seq/seq.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c", "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/tape/tape.c", "core/util/fixed.c", "core/clock/clock.c",
        "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c", "core/voice/kit.c", "core/voice/fm.c", "core/voice/fm_sine.c",
        "core/voice/fm_patches.c", "core/pitch/tuning.c", "core/pitch/pmod.c", "core/voice/cloud.c",
        "core/voice/cloud_saw.c", "core/voice/cloud_patches.c"]
# (name, text, mutant[, file]): the file defaults to core/engine.c. Plan 04-06 moved the FM's routing into code shared
# with the CLOUD (route_*): the patterns were re-pointed to it, the same 18 mutants, each still caught here.
M = [
    ("gate half a step", "    return 2u * (((tps >> 1) * NPIQ_CLOCK_DEN + inc - 1u) / inc);",
     "    return (((tps >> 1) * NPIQ_CLOCK_DEN + inc - 1u) / inc);", Q),
    ("gate rounds down", "    return 2u * (((tps >> 1) * NPIQ_CLOCK_DEN + inc - 1u) / inc);",
     "    return 2u * (((tps >> 1) * NPIQ_CLOCK_DEN) / inc);", Q),
    ("tie: off before the note", "    nf = route_offs_until(r, nf, ev->offset);",
     "    nf = route_offs_until(r, nf, ev->offset + 1u);"),
    ("key-up becomes a note-on", "f->type = (uint8_t)(q->vel == 0u ? NPIQ_VEV_OFF : NPIQ_VEV_ON);",
     "f->type = (uint8_t)NPIQ_VEV_ON;"),
    ("unknown patch taken", "    if (want < NPIQ_FM_FACTORY)\n        e->fm_patch = want;",
     "    if (want < 128u)\n        e->fm_patch = want;"),
    ("mode change keeps owners", "        if (np->mode != e->fm.mode)\n            route_forget(&e->fm_r);",
     "    (void)0;"),
    ("event bound 4", "    if (nf >= NPIQ_ENGINE_ROUTE_EV_MAX) {", "    if (nf >= 4u) {"),
    ("track filter: every pitched TRACK", "        if (evs[k].track == t)",
     "        if (evs[k].track != NPIQ_TRACK_KIT)"),
    ("live key-down not owned", "            own_set(r->live_own, n);\n", "\n"),
    ("key-up releases any note", "        } else if (own_get(r->live_own, n)) {", "        } else if (1) {"),
    ("stop releases nothing", "    r->off_left[0] = r->off_left[1] = r->off_left[2] = r->off_left[3] = 0;", "    (void)r;"),
    ("panic leaves the pool", "        npiq_fm_all_off(&e->fm);\n        route_forget(&e->fm_r);", "        route_forget(&e->fm_r);"),
    ("pending table of 2", "    if (r->n_off < NPIQ_ENGINE_FM_PENDING) {", "    if (r->n_off < 2u) {"),
    ("gates count down short", "        r->off_left[i] -= m;", "        r->off_left[i] -= m - 1u;"),
    ("retrigger keeps the old gate", "    i = off_find(r, n);                    /* a retrigger",
     "    i = NPIQ_ENGINE_FM_PENDING;            /* a retrigger"),
    ("live cap one more", "    if (r->nlive >= NPIQ_ENGINE_FM_LIVE_MAX)", "    if (r->nlive > NPIQ_ENGINE_FM_LIVE_MAX)"),
    ("FM not mixed", "    npiq_mix_mono(&e->mixch[NPIQ_TRACK_FM], e->fm_r.out, mix, m, e->sends_on, e->send_echo, e->send_rev);",
     "    (void)mix;"),
    ("live retrigger takes the note", "    if (own_get(r->live_own, n))           /* a live note held there",
     "    if (0)                                 /* a live note held there"),
]


def golden():
    return open(os.path.join(ROOT, "tests/golden/fm_beat.sha256")).read()[:64]


origs = {f: open(f).read() for f in (E, H, Q)}
want = golden()
caught = 0
try:
    for m in M:
        name, a, b = m[:3]
        f = m[3] if len(m) > 3 else E
        orig = origs[f]
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            continue
        open(f, "w").write(orig.replace(a, b, 1))
        cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
        r1 = subprocess.run(cc + ["tests/test_engine_fm.c"] + CORE + ["-lm", "-o", S + "/t"], cwd=ROOT,
                            capture_output=True, text=True)
        r2 = subprocess.run(cc + ["host/render.c", "host/wav.c"] + CORE + ["-lm", "-o", S + "/r"], cwd=ROOT,
                            capture_output=True, text=True)
        open(f, "w").write(orig)
        if r1.returncode or r2.returncode:
            print(f"ERROR {name}: does not build: {(r1.stderr or r2.stderr)[:200]}")
            continue
        t = subprocess.run([S + "/t"], cwd=ROOT, capture_output=True, text=True, timeout=900)
        g = subprocess.run([S + "/r", "--instrument", "--fm-patch", "4", "--seconds", "10", "--out", S + "/fm.wav"],
                           cwd=ROOT, capture_output=True, text=True, timeout=300)
        got = hashlib.sha256(open(S + "/fm.wav", "rb").read()).hexdigest() if g.returncode == 0 else "none"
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
