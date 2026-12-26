#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of the mix bus and the master limiter (plan 05-01, AC-5): the SIGNAL block and its setter,
# the tables, the take at a call's start, the ramp, the sends, the order on the bus, the limiter. Each mutant is
# written into its file; then tests/test_mix.c and host/render.c are built with gcc. The mutant is caught if the test
# fails, or if the MIX golden's render (npiq_render --mix-demo, at the default block and at --block 7) differs from
# tests/golden/mix_beat.sha256, or if the CLOUD golden's (cloud_beat, the old sound at the defaults) differs. A
# pattern that no longer applies, or a mutant that does not build, is an error of this script, never a pass. The
# originals are always restored (and touched, so make rebuilds). Run from anywhere: python3 tests/mutate_mix.py
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
E = os.path.join(ROOT, "core/engine.c")
X = os.path.join(ROOT, "core/mix/mix.c")
T = os.path.join(ROOT, "core/mix/mix_tables.h")
Q = os.path.join(ROOT, "core/seq/seq.c")
L = os.path.join(ROOT, "core/mix/limiter.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/util/fixed.c",
        "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c", "core/voice/kit.c", "core/voice/fm.c",
        "core/voice/fm_sine.c", "core/voice/fm_patches.c", "core/pitch/tuning.c", "core/pitch/pmod.c",
        "core/pitch/mts.c", "core/voice/cloud.c", "core/voice/cloud_saw.c", "core/voice/cloud_patches.c",
        "core/mix/limiter.c", "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/tape/tape.c"]
KIT_MIX = "    npiq_mix_stereo(&e->mixch[NPIQ_TRACK_KIT], mix, m, e->sends_on, e->send_echo, e->send_rev);\n"
# (name, text, mutant, file)
M = [
    ("pan centre not 1", "{ 1.0f, 1.0f }", "{ 1.0f, 0.99999994f }", T),
    ("off not silent", "    0.0f, 0.000668343913f", "    0.00066f, 0.000668343913f", T),
    ("level table off by one step", "    lev = npiq_mix_level_tab[g2 + 128];",
     "    lev = npiq_mix_level_tab[g2 + 127 < 0 ? 0 : g2 + 127];", X),
    ("sends pre-level", "    g[NPIQ_MIX_ECHO] = lev * ((float)e * SEND_PER_PCT);",
     "    g[NPIQ_MIX_ECHO] = (float)e * SEND_PER_PCT;", X),
    ("KIT send from L only", "            float l = mix[2u * i], r = mix[2u * i + 1u], s = (l + r) * 0.5f;",
     "            float l = mix[2u * i], r = mix[2u * i + 1u], s = l;", X),
    ("ramp skipped (a jump)", "        c->step[k] = (t[k] - c->g[k]) * RAMP_INV;",
     "        c->step[k] = 0.0f;\n        c->g[k] = t[k];", X),
    ("retarget from the old target (a jump)", "        c->step[k] = (t[k] - c->g[k]) * RAMP_INV;",
     "        c->step[k] = (t[k] - c->tgt[k]) * RAMP_INV;", X),
    ("unchanged gains ramp again", "    if (!moved)                            /* heading there already",
     "    if (0)                            /* heading there already", X),
    ("ramp paced by the chunk", "    for (; i < m && c->left != 0u; i++) {  /* the ramp, a sample at a time",
     "    for (; i < m && i < 32u && c->left != 0u; i++) {  /* the ramp, a sample at a time", X),
    ("compare never true", "    if (d != 0u) {\n        for (i = 0; i < SIGNAL_WORDS; i++)",
     "    if (0) {\n        for (i = 0; i < SIGNAL_WORDS; i++)", E),
    ("taken every call", "    if (d != 0u) {\n        for (i = 0; i < SIGNAL_WORDS; i++)",
     "    if (1) {\n        for (i = 0; i < SIGNAL_WORDS; i++)", E),
    ("FM sends flag ignored",
     "    npiq_mix_mono(&e->mixch[NPIQ_TRACK_FM], e->fm_r.out, mix, m, e->sends_on, e->send_echo, e->send_rev);",
     "    npiq_mix_mono(&e->mixch[NPIQ_TRACK_FM], e->fm_r.out, mix, m, 0u, e->send_echo, e->send_rev);", E),
    ("CLOUD on the FM's gains",
     "    npiq_mix_mono(&e->mixch[NPIQ_TRACK_CLOUD], e->cloud_r.out,",
     "    npiq_mix_mono(&e->mixch[NPIQ_TRACK_FM], e->cloud_r.out,", E),
    ("KIT gains after the pools (order)", KIT_MIX + "    pools_chunk(e, mix, m, ne, duck, pm);\n",
     "    pools_chunk(e, mix, m, ne, duck, pm);\n" + KIT_MIX, E),
    ("send buses not cleared", "    if (e->sends_on && !on)\n        sends_clear(e);",
     "    if (0)\n        sends_clear(e);", E),
    ("pan clamp missing", "    d->pan = (int8_t)lim_i(b->pan, NPIQ_SIGNAL_PAN_MIN, NPIQ_SIGNAL_PAN_MAX, &n);",
     "    d->pan = b->pan;", Q),
    ("counter not counted", "        e->signal_applies = e->signal_applies + 1u;", "", E),
]
# the limiter's (plan 05-01 Task 2)
M += [
    ("limiter: no snap to 1", "            if (d < NPIQ_LIM_SNAP)\n                d = 0.0f;", "            if (0)\n                d = 0.0f;", L),
    ("limiter: attack from L only", "        float p = al > ar ? al : ar;", "        float p = al;", L),
    ("limiter: threshold off", "        if (p * g > NPIQ_LIM_THR) {", "        if (p * g > 2.0f * NPIQ_LIM_THR) {", L),
    ("limiter: no clamp after the gain", "        if (yl > NPIQ_LIM_THR)\n            yl = NPIQ_LIM_THR;",
     "        if (0)\n            yl = NPIQ_LIM_THR;", L),
    ("limiter: release too fast", "            d *= NPIQ_LIM_REL;", "            d *= NPIQ_LIM_REL * NPIQ_LIM_REL;", L),
    ("limiter: gain kept on attack", "                d = 1.0f - g;\n", "", L),
    ("limiter after MASTER",
     "    bus_chunk(e, mix, m, ne, loop);\n    /* MASTER and the output stage's clamp, after the limiter (HANDOFF 5.5.5) */\n"
     "    npiq_out_block(mix, lr, 2u * m, gain);",
     "    {\n        uint32_t q;\n        for (q = 0; q < 2u * m; q++)\n            mix[q] *= gain;\n    }\n"
     "    bus_chunk(e, mix, m, ne, loop);\n    npiq_out_block(mix, lr, 2u * m, 1.0f);", E),
    ("limiter skipped", "        NPIQ_FAR(npiq_tape_rec)(e->tape, mix, m);\n    npiq_limit(&e->lim, mix, m);\n",
     "        NPIQ_FAR(npiq_tape_rec)(e->tape, mix, m);\n", E),
]
# the peak hold (plan 05-07 Task 1)
M += [
    ("hold: never armed", "                hold = NPIQ_LIM_HOLD;", "                hold = 0u;", L),
    ("hold: one frame short", "                hold = NPIQ_LIM_HOLD;", "                hold = NPIQ_LIM_HOLD - 1u;", L),
    ("hold: not re-armed", "                hold = NPIQ_LIM_HOLD;", "                hold = hold ? hold : NPIQ_LIM_HOLD;", L),
    ("hold: not carried across calls", "    l->hold = hold;\n", "", L),
    ("hold: releases while held", "            hold--;\n        else if (d > 0.0f)", "            hold--;\n        if (d > 0.0f)", L),
    ("hold: init leaves it", "    l->hold = 0;\n", "    l->hold = 7u;\n", L),
    ("gain floor removed", "                if (d > NPIQ_LIM_DMAX)", "                if (0)", L),
    ("gain floor at 0", "                    d = NPIQ_LIM_DMAX;", "                    d = 1.0f;", L),
]


def golden(name):
    return open(os.path.join(ROOT, "tests/golden/" + name)).read()[:64]


def render(args):
    r = subprocess.run([S + "/r"] + args + ["--out", S + "/p.wav"], cwd=ROOT, capture_output=True, text=True,
                       timeout=300)
    return hashlib.sha256(open(S + "/p.wav", "rb").read()).hexdigest() if r.returncode == 0 else "none"


MIX = ["--instrument", "--mix-demo", "--fm-patch", "4", "--cloud-patch", "1", "--seconds", "10"]
CLOUD = ["--instrument", "--fm-patch", "4", "--cloud-patch", "1", "--seconds", "10"]
files = sorted({m[3] for m in M})
origs = {f: open(f).read() for f in files}
want = (golden("mix_beat.sha256"), golden("mix_beat.sha256"), golden("cloud_beat.sha256"))
caught = 0
try:
    for name, a, b, f in M:
        orig = origs[f]
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            continue
        open(f, "w").write(orig.replace(a, b, 1))
        cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
        r1 = subprocess.run(cc + ["tests/test_mix.c"] + CORE + ["-lm", "-o", S + "/t"], cwd=ROOT,
                            capture_output=True, text=True)
        r2 = subprocess.run(cc + ["host/render.c", "host/wav.c"] + CORE + ["-o", S + "/r"], cwd=ROOT,
                            capture_output=True, text=True)
        open(f, "w").write(orig)
        if r1.returncode or r2.returncode:
            print(f"ERROR {name}: does not build: {(r1.stderr or r2.stderr)[:200]}")
            continue
        t = subprocess.run([S + "/t"], cwd=ROOT, capture_output=True, text=True, timeout=900)
        got = (render(MIX), render(MIX + ["--block", "7"]), render(CLOUD))
        fails = sorted({l.split()[1] for l in t.stdout.splitlines() if l.startswith("FAIL test_")})
        bad = [n for n, g, w in zip(("mix_beat", "mix_beat@7", "cloud_beat"), got, want) if g != w]
        ok = t.returncode != 0 or bool(bad)
        caught += ok
        print(f"{'caught' if ok else 'MISSED'}  {name:40s} {' '.join(fails + bad)}")
finally:
    for f, orig in origs.items():
        open(f, "w").write(orig)
        os.utime(f)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
