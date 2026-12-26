#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of the SCENES (plan 07-01): core/seq/scene.c (take, the rounded lerp, the mutes' switch at
# 50 %, the clamps, what apply leaves alone), the mute in the mix's gains, the PITCH DEVIATION's cents (the setter,
# the compare, the note's event, the pmod's shift of a sounding note). Each mutant is written into its file; then
# tests/test_scene.c, test_mix.c, test_pitch_track.c, test_pitch.c and host/render.c are built with gcc. The mutant is caught if a
# test fails, or if the SCENE golden's render (npiq_render --scene-beat, at the default block and at --block 7)
# differs from tests/golden/scene_beat.sha256. A pattern that no longer applies, or a mutant that does not build, is
# an error of this script, never a pass. The originals are always restored (and touched, so make rebuilds). Run from
# anywhere: python3 tests/mutate_scene.py
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
SC = os.path.join(ROOT, "core/seq/scene.c")
X = os.path.join(ROOT, "core/mix/mix.c")
Q = os.path.join(ROOT, "core/seq/seq.c")
E = os.path.join(ROOT, "core/engine.c")
P = os.path.join(ROOT, "core/pitch/pmod.c")
V = os.path.join(ROOT, "core/voice/vpitch.h")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/util/fixed.c",
        "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/voice/kit.c", "core/voice/fm.c",
        "core/voice/fm_sine.c", "core/voice/fm_patches.c", "core/pitch/tuning.c", "core/pitch/pmod.c",
        "core/pitch/mts.c", "core/voice/cloud.c", "core/voice/cloud_saw.c", "core/voice/cloud_patches.c",
        "core/mix/limiter.c", "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c",
        "core/pump/pump.c", "core/tape/tape.c", "core/seq/scene.c", "core/seq/sanitize.c"]
TESTS = ["tests/test_scene.c", "tests/test_mix.c", "tests/test_pitch_track.c", "tests/test_pitch.c"]
# (name, text, mutant, file)
M = [
    # scene.c
    ("lerp truncates", "    int32_t q = d >= 0 ? (d + 50) / 100 : -((-d + 50) / 100);",
     "    int32_t q = d / 100;", SC),
    ("lerp rounds half down", "    int32_t q = d >= 0 ? (d + 50) / 100 : -((-d + 50) / 100);",
     "    int32_t q = d >= 0 ? (d + 49) / 100 : -((-d + 49) / 100);", SC),
    ("lerp anchored at b", "    return a + q;", "    return b - q;", SC),
    ("mutes switch at 51", "    return m >= NPIQ_SCENE_MUTE_AT;", "    return m > NPIQ_SCENE_MUTE_AT;", SC),
    ("mutes switch at 49", "    return m >= NPIQ_SCENE_MUTE_AT;", "    return m + 1u >= NPIQ_SCENE_MUTE_AT;", SC),
    ("mutes from A always", "    mutes = npiq_scene_near_b(m) ? y.mutes : x.mutes;", "    mutes = x.mutes;", SC),
    ("morph not clamped", "    if (m > NPIQ_SCENE_MORPH_MAX)\n        m = NPIQ_SCENE_MORPH_MAX;", "", SC),
    ("cents on every TRACK", "        if (scene_pitched(t))\n            p->trk[t].slot.pitch.cents",
     "        if (1)\n            p->trk[t].slot.pitch.cents", SC),
    ("cents never applied", "        if (scene_pitched(t))\n            p->trk[t].slot.pitch.cents",
     "        if (0)\n            p->trk[t].slot.pitch.cents", SC),
    ("jitter not lerped", "        p->trk[t].jitter = (uint8_t)scene_lerp(x.jitter[t], y.jitter[t], m);",
     "        p->trk[t].jitter = x.jitter[t];", SC),
    ("KIT drag not applied", "        p->kit_drag10[i] = (int16_t)scene_lerp(x.kit_drag10[i], y.kit_drag10[i], m);", "", SC),
    ("KIT jitter from TRACK", "        p->kit_jitter[i] = (uint8_t)scene_lerp(x.kit_jitter[i], y.kit_jitter[i], m);",
     "        p->kit_jitter[i] = (uint8_t)scene_lerp(x.jitter[0], y.jitter[0], m);", SC),
    ("WEAR not applied", "    p->master.wear = (uint8_t)scene_lerp(x.wear, y.wear, m);", "", SC),
    ("jitter clamp missing (apply)", "        c->jitter[t] = (uint8_t)scene_clamp(s->jitter[t], 0, SCENE_JITTER_MAX);",
     "        c->jitter[t] = s->jitter[t];", SC),
    ("cents clamp missing (apply)",
     "        c->cents[t] = (int8_t)(scene_pitched(t) ? scene_clamp(s->cents[t], -NPIQ_PITCH_CENTS_MAX, NPIQ_PITCH_CENTS_MAX) : 0);",
     "        c->cents[t] = s->cents[t];", SC),
    ("WEAR clamp missing (apply)", "    c->wear = (uint8_t)scene_clamp(s->wear, 0, (int32_t)NPIQ_WEAR_MAX);",
     "    c->wear = s->wear;", SC),
    # (c->mutes's mask is not mutated: apply reads bits 0..3 only, so dropping it is an equivalent mutant)
    ("mute bit of the next TRACK", "        p->signal[t].mute = (uint8_t)((mutes >> t) & 1u);",
     "        p->signal[t].mute = (uint8_t)((mutes >> ((t + 1u) & 3u)) & 1u);", SC),
    ("take: mutes not read", "        mutes |= (p->signal[t].mute != 0u) << t;", "", SC),
    ("take: version not set", "    s->version = (uint8_t)NPIQ_SCENE_VERSION;\n    s->pad = 0;\n}",
     "    s->pad = 0;\n}", SC),
    ("take: WEAR not read", "    s->wear = (uint8_t)scene_clamp(p->master.wear, 0, (int32_t)NPIQ_WEAR_MAX);",
     "    s->wear = 0;", SC),
    # the mute in the mix
    ("mute ignored", "    if (b->mute)                         /* plan 07-01",
     "    if (0)                         /* plan 07-01", X),
    ("mute leaves a little", "        g2 = NPIQ_SIGNAL_GAIN2_OFF;\n    p = p",
     "        g2 = NPIQ_SIGNAL_GAIN2_OFF + 1;\n    p = p", X),
    ("mute setter not clamped", "    d->mute = (uint8_t)lim_u(b->mute, 0u, 1u, &n);", "    d->mute = b->mute;", Q),
    # the cents
    ("cents setter on KIT", "    if (track != 1u && track != 2u)   /* FM, CLOUD only",
     "    if (track != 1u && track != 2u && track != 0u)   /* FM, CLOUD only", Q),
    ("cents setter not clamped",
     "    p->trk[track].slot.pitch.cents = (int8_t)lim_i(cents, -NPIQ_PITCH_CENTS_MAX, NPIQ_PITCH_CENTS_MAX, &n);",
     "    p->trk[track].slot.pitch.cents = (int8_t)cents;", Q),
    ("cents block clamp missing", "    d->cents = (int8_t)lim_i(b->cents, -NPIQ_PITCH_CENTS_MAX, NPIQ_PITCH_CENTS_MAX, &n);",
     "    d->cents = b->cents;", Q),
    ("compare ignores cents", "           a->cents == b->cents;", "           1;", Q),
    ("take does not copy cents", "    in->cents = tp->cents;", "    in->cents = 0;", E),
    ("note's event without cents", "        f->cents = (int16_t)(cents + route_cents(r));",
     "        f->cents = (int16_t)cents;", E),
    ("note's cents not clamped",
     "    return c < -NPIQ_PITCH_CENTS_MAX ? -NPIQ_PITCH_CENTS_MAX : (c > NPIQ_PITCH_CENTS_MAX ? NPIQ_PITCH_CENTS_MAX : c);",
     "    return c;", E),
    ("cfg drops cents", "    c.off = tp ? tp->cents : patch->off;", "    c.off = patch->off;", V),
    ("pmod clamp of off missing", "    CLAMP(off, -NPIQ_PMOD_OFF_MAX, NPIQ_PMOD_OFF_MAX);", "", P),
    ("sounding note not moved", "            m->base += d;\n", "", P),
    ("glide target not moved", "            m->target += d;\n", "", P),
    ("offset not kept", "            m->off = o;\n", "", P),
]


def golden(name):
    return open(os.path.join(ROOT, "tests/golden/" + name)).read()[:64]


def render(args):
    r = subprocess.run([S + "/r"] + args + ["--out", S + "/p.wav"], cwd=ROOT, capture_output=True, text=True,
                       timeout=300)
    return hashlib.sha256(open(S + "/p.wav", "rb").read()).hexdigest() if r.returncode == 0 else "none"


SCENE = ["--instrument", "--scene-beat", "--fm-patch", "4", "--cloud-patch", "1", "--seconds", "16"]
files = sorted({m[3] for m in M})
origs = {f: open(f).read() for f in files}
want = (golden("scene_beat.sha256"), golden("scene_beat.sha256"))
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
        rs = [subprocess.run(cc + [t] + CORE + ["-lm", "-o", f"{S}/t{k}"], cwd=ROOT, capture_output=True, text=True)
              for k, t in enumerate(TESTS)]
        rs.append(subprocess.run(cc + ["host/render.c", "host/wav.c"] + CORE + ["-lm", "-o", S + "/r"], cwd=ROOT,
                                 capture_output=True, text=True))
        open(f, "w").write(orig)
        bad_build = [r for r in rs if r.returncode]
        if bad_build:
            print(f"ERROR {name}: does not build: {bad_build[0].stderr[:200]}")
            errors += 1
            continue
        fails = []
        for k, t in enumerate(TESTS):
            r = subprocess.run([f"{S}/t{k}"], cwd=ROOT, capture_output=True, text=True, timeout=900)
            if r.returncode:
                fails.append(os.path.basename(t))
        got = (render(SCENE), render(SCENE + ["--block", "7"]))
        bad = [n for n, g, w in zip(("scene_beat", "scene_beat@7"), got, want) if g != w]
        ok = bool(fails) or bool(bad)
        caught += ok
        print(f"{'caught' if ok else 'MISSED'}  {name:36s} {' '.join(fails + bad)}")
finally:
    for f, orig in origs.items():
        open(f, "w").write(orig)
        os.utime(f)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) and errors == 0 else 1)
