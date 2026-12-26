#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of the sound per TRACK (plan 04-08, AC-6): the sound blocks in the pattern, their compare and
# apply in the engine, the precedence over a factory request, the pattern-side clamp. Each mutant is written into its
# file; then tests/test_sound_track.c and host/render.c are built with gcc. The mutant is caught if the test fails, or
# if the SOUND golden's render (npiq_render --instrument --sound-demo) differs from tests/golden/sound_beat.sha256, or
# if the factory copies (--own-copy) differ from fm_beat / cloud_beat. A pattern that no longer applies, or a mutant
# that does not build, is an error of this script, never a pass. The originals are always restored (and touched, so
# make rebuilds). Run from anywhere: python3 tests/mutate_engine_sound.py
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
E = os.path.join(ROOT, "core/engine.c")
Q = os.path.join(ROOT, "core/seq/seq.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c", "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/tape/tape.c", "core/util/fixed.c", "core/clock/clock.c",
        "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c", "core/voice/kit.c", "core/voice/fm.c", "core/voice/fm_sine.c",
        "core/voice/fm_patches.c", "core/pitch/tuning.c", "core/pitch/pmod.c", "core/voice/cloud.c",
        "core/voice/cloud_saw.c", "core/voice/cloud_patches.c"]
FM_OWN = "    np = e->fm_sound_in.own ? &e->fm_sound_in.patch : &npiq_fm_factory[e->fm_patch];"
CL_OWN = "    np = e->cloud_sound_in.own ? &e->cloud_sound_in.patch : &npiq_cloud_factory[e->cloud_patch];"
# (name, text, mutant, file)
M = [
    ("FM own ignored", FM_OWN, "    np = &npiq_fm_factory[e->fm_patch];", E),
    ("CLOUD own ignored", CL_OWN, "    np = &npiq_cloud_factory[e->cloud_patch];", E),
    ("compare skipped (never taken)", "    if (d == 0u)\n        return 0;", "    if (1)\n        return 0;", E),
    ("taken every call", "    if (d == 0u)\n        return 0;", "    if (0)\n        return 0;", E),
    ("FM block from the CLOUD's", "(const npiq_word *)&e->pat[e->live & 1u].fm_sound,",
     "(const npiq_word *)&e->pat[e->live & 1u].cloud_sound,", E),
    ("FM pool pointed at the pattern", FM_OWN,
     "    np = e->fm_sound_in.own ? &e->pat[e->live & 1u].fm_sound.patch : &npiq_fm_factory[e->fm_patch];", E),
    ("copy partial (last word)", "    for (i = 0; i < words; i++)\n        in[i] = src[i];",
     "    for (i = 0; i + 1u < words; i++)\n        in[i] = src[i];", E),
    ("compare partial (first half)", "    for (i = 0; i < words; i++)\n        d |= in[i] ^ src[i];",
     "    for (i = 0; i < words / 2u; i++)\n        d |= in[i] ^ src[i];", E),
    ("FM edit of the own patch not applied", "    if (np != e->fm_cur || (sc && e->fm_sound_in.own)) {",
     "    if (np != e->fm_cur) {", E),
    ("CLOUD edit of the own patch not applied", "    if (np != e->cloud_cur || (sc && e->cloud_sound_in.own)) {",
     "    if (np != e->cloud_cur) {", E),
    ("factory request wins over own 1", FM_OWN,
     "    np = (e->fm_sound_in.own && want >= NPIQ_FM_FACTORY) ? &e->fm_sound_in.patch : &npiq_fm_factory[e->fm_patch];", E),
    ("factory request forgotten under own 1", "    if (want < NPIQ_FM_FACTORY)\n        e->fm_patch = want;",
     "    if (want < NPIQ_FM_FACTORY && !e->fm_sound_in.own)\n        e->fm_patch = want;", E),
    ("mode change keeps the routes", "        if (np->mode != e->fm.mode)\n            route_forget(&e->fm_r);",
     "        if (0)\n            route_forget(&e->fm_r);", E),
    ("current patch not remembered", "        npiq_fm_set_patch(&e->fm, np);\n        e->fm_cur = np;",
     "        npiq_fm_set_patch(&e->fm, np);", E),
    ("FM own clamp missing", "    npiq_fm_sound *d = &p->fm_sound;\n    int n = 0;\n    copy_bytes(d, b, (uint32_t)sizeof *d);\n    d->own = (uint8_t)lim_u(b->own, 0u, 1u, &n);",
     "    npiq_fm_sound *d = &p->fm_sound;\n    int n = 0;\n    copy_bytes(d, b, (uint32_t)sizeof *d);", Q),
    ("FM patch clamp missing", "    return n + npiq_fm_patch_clamp(&d->patch);", "    return n;", Q),
    ("CLOUD patch clamp missing", "    return n + npiq_cloud_patch_clamp(&d->patch);", "    return n;", Q),
    ("counter not counted", "    e->sound_applies = e->sound_applies + 1u;", "", E),
]


def golden(name):
    return open(os.path.join(ROOT, "tests/golden/" + name)).read()[:64]


def render(args):
    r = subprocess.run([S + "/r"] + args + ["--out", S + "/p.wav"], cwd=ROOT, capture_output=True, text=True,
                       timeout=300)
    return hashlib.sha256(open(S + "/p.wav", "rb").read()).hexdigest() if r.returncode == 0 else "none"


origs = {f: open(f).read() for f in (E, Q)}
want = (golden("sound_beat.sha256"), golden("fm_beat.sha256"), golden("cloud_beat.sha256"))
caught = 0
try:
    for name, a, b, f in M:
        orig = origs[f]
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            continue
        open(f, "w").write(orig.replace(a, b, 1))
        cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
        r1 = subprocess.run(cc + ["tests/test_sound_track.c"] + CORE + ["-o", S + "/t"], cwd=ROOT,
                            capture_output=True, text=True)
        r2 = subprocess.run(cc + ["host/render.c", "host/wav.c"] + CORE + ["-o", S + "/r"], cwd=ROOT,
                            capture_output=True, text=True)
        open(f, "w").write(orig)
        if r1.returncode or r2.returncode:
            print(f"ERROR {name}: does not build: {(r1.stderr or r2.stderr)[:200]}")
            continue
        t = subprocess.run([S + "/t"], cwd=ROOT, capture_output=True, text=True, timeout=900)
        got = (render(["--instrument", "--sound-demo", "--seconds", "10"]),
               render(["--instrument", "--fm-patch", "4", "--own-copy", "--seconds", "10"]),
               render(["--instrument", "--fm-patch", "4", "--cloud-patch", "1", "--own-copy", "--seconds", "10"]))
        fails = sorted({l.split()[1] for l in t.stdout.splitlines() if l.startswith("FAIL test_")})
        bad = [n for n, g, w in zip(("sound_beat", "fm copy", "cloud copy"), got, want) if g != w]
        ok = t.returncode != 0 or bool(bad)
        caught += ok
        print(f"{'caught' if ok else 'MISSED'}  {name:40s} {' '.join(fails + bad)}")
finally:
    for f, orig in origs.items():
        open(f, "w").write(orig)
        os.utime(f)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
