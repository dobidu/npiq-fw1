#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of the engine's CLOUD TRACK code and the routing it shares with the FM (plan 04-06, AC-8).
# Each mutant is written into its file; then tests/test_engine_cloud.c and host/render.c are built with gcc. The
# mutant is caught if the test fails, or if the CLOUD golden's render (npiq_render --instrument --fm-patch 4
# --cloud-patch 1) differs from tests/golden/cloud_beat.sha256. A pattern that no longer applies, or a mutant that does
# not build, is an error of this script, never a pass. The original is always restored (and touched, so make
# rebuilds). Run from anywhere: python3 tests/mutate_engine_cloud.py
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
# (name, text, mutant[, file]): the file defaults to core/engine.c
M = [
    ("gate half a step", "    return 2u * (((tps >> 1) * NPIQ_CLOCK_DEN + inc - 1u) / inc);",
     "    return (((tps >> 1) * NPIQ_CLOCK_DEN + inc - 1u) / inc);", Q),
    ("tie: off before the note", "    nf = route_offs_until(r, nf, ev->offset);",
     "    nf = route_offs_until(r, nf, ev->offset + 1u);"),
    ("key-up becomes a note-on", "f->type = (uint8_t)(q->vel == 0u ? NPIQ_VEV_OFF : NPIQ_VEV_ON);",
     "f->type = (uint8_t)NPIQ_VEV_ON;"),
    ("live key-down not owned", "            own_set(r->live_own, n);\n", "\n"),
    ("key-up releases any note", "        } else if (own_get(r->live_own, n)) {", "        } else if (1) {"),
    ("CLOUD chunk reads the FM's steps", "    uint32_t nf = route_chunk(&e->cloud_r, e->ev, m, ne, NPIQ_TRACK_CLOUD);",
     "    uint32_t nf = route_chunk(&e->cloud_r, e->ev, m, ne, NPIQ_TRACK_FM);"),
    ("CLOUD keys go to the FM", "        return route_live(&e->cloud_r, q);", "        return route_live(&e->fm_r, q);"),
    ("CLOUD mixed before the FM", "    fm_chunk(e, mix, m, ne, duck, pm);\n    cloud_chunk(e, mix, m, ne, duck, pm);",
     "    cloud_chunk(e, mix, m, ne, duck, pm);\n    fm_chunk(e, mix, m, ne, duck, pm);"),
    ("event bound 4", "    if (nf >= NPIQ_ENGINE_ROUTE_EV_MAX) {", "    if (nf >= 4u) {"),
    ("stop releases no CLOUD note", "    } else if (stopped) {\n        route_stop(&e->cloud_r);",
     "    } else if (0) {\n        route_stop(&e->cloud_r);"),
    ("unknown CLOUD patch taken", "    if (want < NPIQ_CLOUD_FACTORY)\n        e->cloud_patch = want;",
     "    if (want < 128u)\n        e->cloud_patch = want;"),
    ("CLOUD patch never set", "        NPIQ_CLOUD_FAR(npiq_cloud_set_patch)(&e->cloud, np);\n", "\n"),
    ("panic leaves the CLOUD pool", "        NPIQ_CLOUD_FAR(npiq_cloud_all_off)(&e->cloud);\n        route_forget(&e->cloud_r);",
     "        route_forget(&e->cloud_r);"),
    ("CLOUD not mixed", "    npiq_mix_mono(&e->mixch[NPIQ_TRACK_CLOUD], e->cloud_r.out, mix, m, e->sends_on, e->send_echo, e->send_rev);",
     "    (void)mix;"),
    ("pending table of 2", "    if (r->n_off < NPIQ_ENGINE_FM_PENDING) {", "    if (r->n_off < 2u) {"),
    ("CLOUD live cap one more", "    if (r->nlive >= NPIQ_ENGINE_FM_LIVE_MAX)", "    if (r->nlive > NPIQ_ENGINE_FM_LIVE_MAX)"),
    ("CLOUD seeded apart from the engine", "&e->bank,\n                              seed);",
     "&e->bank,\n                              seed ^ 1u);"),
]


def golden():
    return open(os.path.join(ROOT, "tests/golden/cloud_beat.sha256")).read()[:64]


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
        r1 = subprocess.run(cc + ["tests/test_engine_cloud.c"] + CORE + ["-lm", "-o", S + "/t"], cwd=ROOT,
                            capture_output=True, text=True)
        r2 = subprocess.run(cc + ["host/render.c", "host/wav.c"] + CORE + ["-lm", "-o", S + "/r"], cwd=ROOT,
                            capture_output=True, text=True)
        open(f, "w").write(orig)
        if r1.returncode or r2.returncode:
            print(f"ERROR {name}: does not build: {(r1.stderr or r2.stderr)[:200]}")
            continue
        t = subprocess.run([S + "/t"], cwd=ROOT, capture_output=True, text=True, timeout=900)
        g = subprocess.run([S + "/r", "--instrument", "--fm-patch", "4", "--cloud-patch", "1", "--seconds", "10", "--out", S + "/fm.wav"],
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
