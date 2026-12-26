#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of the FX (plan 05-03, AC-1 .. AC-5): the block and its setter, the run rule, the echo's loop
# (head, wrap, slew, wow, tone, DC blocker, soft clip, feedback), the synced time, the half-rate converters, the
# reverb's FDN (Hadamard, lengths, gains, damp, stereo), entry sanitising, panic, attach, the take at a call's start,
# the returns' place before WEAR. Each mutant is written into its file; then tests/test_echo.c, tests/test_reverb.c and
# host/render.c are built with gcc. The mutant is caught if a test fails, or if the FX golden's render
# (npiq_render --fx-demo, at the default block and at --block 7) differs from tests/golden/fx_beat.sha256, or if the
# MIX golden's (mix_beat: sends on, the FX block zeroed: the old sound) differs. A pattern that no longer applies, or a
# mutant that does not build, is an error of this script, never a pass. The originals are always restored (and
# touched, so make rebuilds). Never run while building: it rewrites core/ files. Run from anywhere:
# python3 tests/mutate_fx.py
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
F = os.path.join(ROOT, "core/fx/fx.c")
EC = os.path.join(ROOT, "core/fx/echo.c")
EH = os.path.join(ROOT, "core/fx/echo.h")
RV = os.path.join(ROOT, "core/fx/reverb.c")
RH = os.path.join(ROOT, "core/fx/reverb.h")
HB = os.path.join(ROOT, "core/fx/halfrate.h")
E = os.path.join(ROOT, "core/engine.c")
Q = os.path.join(ROOT, "core/seq/seq.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c",
        "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/tape/tape.c", "core/util/fixed.c",
        "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c", "core/voice/kit.c", "core/voice/fm.c",
        "core/voice/fm_sine.c", "core/voice/fm_patches.c", "core/pitch/tuning.c", "core/pitch/pmod.c",
        "core/pitch/mts.c", "core/voice/cloud.c", "core/voice/cloud_saw.c", "core/voice/cloud_patches.c"]
# (name, text, mutant, file)
M = [
    # the block, the run rule
    ("setter: feedback clamp at 150", "lim_u(b->echo_fb, 0u, NPIQ_FX_FB_MAX, &n)", "lim_u(b->echo_fb, 0u, 150u, &n)", Q),
    ("run rule: echo input open with the return at 0",
     "        if (e->ret_tgt > 0.0f || e->ret > 0.0f)\n            open |= 1u;",
     "        if (1)\n            open |= 1u;", F),
    ("run rule: echo skipped while its tail rings", "        if ((open & 1u) || e->quiet < NPIQ_ECHO_LEN)",
     "        if (open & 1u)", F),
    ("run rule: reverb skipped while its tail rings", "        if ((open & 2u) || r->quiet < NPIQ_REV_QUIET)",
     "        if (open & 2u)", F),
    ("frame count stops while off (tick not aligned)", "        f->frame += m;\n        return;", "        return;", F),
    ("ramp skipped (a jump)", "    return NPIQ_FX_RAMP * d * (1.0f / (float)NPIQ_FX_HTICK);",
     "    *v = tgt;\n    return 0.0f * d;", F),
    # the echo's time and head
    ("sync table off by one", "(float)fx_sync_ticks[sync - 1u]", "(float)fx_sync_ticks[sync < NPIQ_FX_SYNC_N ? sync : 0u]",
     F),
    ("synced time: long clamp removed",
     "    } else if (d > ECHO_MAX_H) {\n        d = ECHO_MAX_H;\n        *clamped = 1;\n    }", "    }", F),
    ("converters' delay not subtracted", "&c) - NPIQ_HB_DELAY_H;", "&c);", F),
    ("slew skipped (the head jumps)", "                e->base += gap;", "                e->base = e->tgt;", F),
    ("wow off", "        d_end = e->base + NPIQ_ECHO_WOW_A * fx_sin(e->wow) - NPIQ_ECHO_ADAA_DELAY;",
     "        d_end = e->base - NPIQ_ECHO_ADAA_DELAY;", F),
    ("line wrap off by one", "        wr = wr + 1u == NPIQ_ECHO_LEN ? 0u : wr + 1u;",
     "        wr = wr + 1u == NPIQ_ECHO_LEN - 1u ? 0u : wr + 1u;", EC),
    ("read index wrap off by one", "        i0 = wr >= n0 ? wr - n0 : wr + NPIQ_ECHO_LEN - n0;",
     "        i0 = wr >= n0 ? wr - n0 : wr + NPIQ_ECHO_LEN - n0 - 1u;", EC),
    # the echo's loop
    ("tone off", "        lp += c * (y - lp);                /* tone */", "        lp = y;                /* tone */", EC),
    ("DC blocker removed", "        h = lp - hx + NPIQ_ECHO_DC_R * hy; /* DC blocker */", "        h = lp; /* DC blocker */",
     EC),
    ("soft clip removed from the loop", "        v = in[i] + fx_echo_clip(u, cu);", "        v = in[i] + u * NPIQ_ECHO_CEIL;", EC),
    # the loop clip's ADAA1 (plan 05-07 Task 1)
    ("ADAA: plain curve inside the knee",
     "        return NPIQ_ECHO_CEIL * ((u + u1) * (0.5f - (u * u + u1 * u1) * (1.0f / 27.0f)));",
     "        return NPIQ_ECHO_CEIL * fx_echo_S(u);", EH),
    ("ADAA: history not updated", "        cu = u;\n", "", EC),
    ("ADAA: history not kept across runs", "    e->cu = cu;\n", "", EC),
    # (the midpoint branch is reached only across the knee, where S is flat: S(u) for S(mid) differs by ~1e-7, an
    # equivalent mutant, not listed)
    ("ADAA: midpoint branch unclipped", "        return NPIQ_ECHO_CEIL * fx_echo_S(0.5f * (u + u1));",
     "        return NPIQ_ECHO_CEIL * 0.5f * (u + u1);", EH),
    ("ADAA: eps only at 0", "    if (du < NPIQ_ECHO_ADAA_EPS && du > -NPIQ_ECHO_ADAA_EPS)", "    if (du == 0.0f)", EH),
    ("ADAA: F beyond the knee off", "        return au - 0.5625f;", "        return au - 0.5f;", EH),
    ("ADAA: no half sample given back", " - NPIQ_ECHO_ADAA_DELAY;   /* ADAA1's half sample */", ";", F),
    ("ADAA: reset keeps the history", "    e->lp = e->hx = e->hy = e->cu = 0.0f;", "    e->lp = e->hx = e->hy = 0.0f;", F),
    ("return taken after the loop's filters", "        outl[i] = outr[i] = r * y;", "        outl[i] = outr[i] = r * h;",
     EC),
    # the converters
    ("half-rate phase not aligned to the frame count", "        if ((fr + i) & 1u) {\n            f->dec_e",
     "        if (i & 1u) {\n            f->dec_e", F),
    ("interpolator's odd frame dropped", "            ol = f->up_l.s[NPIQ_HB_ODD];\n            orr = f->up_r.s[NPIQ_HB_ODD];",
     "            ol = 0.0f;\n            orr = 0.0f;", F),
    ("interpolator's branches swapped", "    p->s[NPIQ_HB_ODD] = npiq_hb_b1(p->s, u);\n    return npiq_hb_b0(p->s, u);",
     "    p->s[NPIQ_HB_ODD] = npiq_hb_b0(p->s, u);\n    return npiq_hb_b1(p->s, u);", HB),
    # the reverb
    ("Hadamard sign flipped", "        h1 = 0.5f * (v0 - v1 + v2 - v3);", "        h1 = 0.5f * (v0 - v1 + v2 + v3);", RV),
    ("a line's length changed (not prime)", "#define NPIQ_REV_L2 1361u", "#define NPIQ_REV_L2 1360u", RH),
    ("gain from the wrong length", "{ NPIQ_REV_L0, NPIQ_REV_L1, NPIQ_REV_L2, NPIQ_REV_L3 }",
     "{ NPIQ_REV_L0, NPIQ_REV_L0, NPIQ_REV_L2, NPIQ_REV_L3 }", RV),
    ("damp off", "g3 = r->g[3], dc = r->damp_c;", "g3 = r->g[3], dc = 1.0f;", RV),
    ("L = R", "        outr[i] += rt * 0.5f * (o0 + o1 - o2 - o3);", "        outr[i] += rt * 0.5f * (o0 - o1 + o2 - o3);",
     RV),
    ("reverb rounding removed (truncation)", "    if (s > NPIQ_REV_ROUND)\n        s += 0.5f;\n    else if (s < -NPIQ_REV_ROUND)\n        s -= 0.5f;\n",
     "", RV),
    # entry, panic, attach
    ("sanitising: NaN let in", "    if (!(v == v))\n        return 0.0f;", "    if (0)\n        return 0.0f;", F),
    ("sanitising: no clamp", "    return v > NPIQ_FX_BIG ? NPIQ_FX_BIG : (v < -NPIQ_FX_BIG ? -NPIQ_FX_BIG : v);", "    return v;", F),
    ("clear in one go", "    for (i = 0; i < NPIQ_FX_CLEAR; i++, at++) {", "    for (i = 0; i < 65536u; i++, at++) {", F),
    ("clear skips the echo's line", "        if (at < NPIQ_ECHO_LEN) {\n            if (f->echo.line)",
     "        if (at < NPIQ_ECHO_LEN) {\n            if (0)", F),
    ("panic fade not applied", "            ol *= g;\n            orr *= g;", "", F),
    ("attach leaves the echo's line dirty", "        for (i = 0; i < NPIQ_ECHO_LEN; i++)\n            b[i] = 0;",
     "        for (i = 0; i < 1u; i++)\n            b[i] = 0;", F),
    # the engine
    ("fx_take never copies", "    if (d != 0u) {\n        for (i = 0; i < FX_WORDS; i++)",
     "    if (0) {\n        for (i = 0; i < FX_WORDS; i++)", E),
    ("panic not given to the FX", "    npiq_fx_panic(&e->fx);                 /* the returns fade, then the lines clear (plan 05-03) */\n",
     "", E),
    ("returns after WEAR",
     "    npiq_fx_run(&e->fx, mix, e->send_echo, e->send_rev, m);\n    if (e->scope && e->scope->on)        /* the SIGNAL screen's scope (plan 05-05): XIP, off unless shown */\n        NPIQ_FAR(scope_tap)(e->scope, mix, m, 0u);\n    npiq_wear_run(&e->wear, mix, m);",
     "    npiq_wear_run(&e->wear, mix, m);\n    npiq_fx_run(&e->fx, mix, e->send_echo, e->send_rev, m);", E),
]


def golden(name):
    return open(os.path.join(ROOT, "tests/golden/" + name)).read()[:64]


def render(args):
    r = subprocess.run([S + "/r"] + args + ["--out", S + "/p.wav"], cwd=ROOT, capture_output=True, text=True,
                       timeout=300)
    return hashlib.sha256(open(S + "/p.wav", "rb").read()).hexdigest() if r.returncode == 0 else "none"


def run(binary):
    try:
        t = subprocess.run([binary], cwd=ROOT, capture_output=True, text=True, timeout=900)
        return t.returncode, t.stdout
    except subprocess.TimeoutExpired:
        return 1, "FAIL test_timeout"


FX = ["--instrument", "--fx-demo", "--fm-patch", "4", "--cloud-patch", "1", "--seconds", "10"]
MIX = ["--instrument", "--mix-demo", "--fm-patch", "4", "--cloud-patch", "1", "--seconds", "10"]
files = sorted({m[3] for m in M})
origs = {f: open(f).read() for f in files}
want = (golden("fx_beat.sha256"), golden("fx_beat.sha256"), golden("mix_beat.sha256"))
caught = 0
try:
    for name, a, b, f in M:
        orig = origs[f]
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            continue
        open(f, "w").write(orig.replace(a, b, 1))
        cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
        r1 = subprocess.run(cc + ["tests/test_echo.c"] + CORE + ["-lm", "-o", S + "/te"], cwd=ROOT,
                            capture_output=True, text=True)
        r2 = subprocess.run(cc + ["tests/test_reverb.c"] + CORE + ["-lm", "-o", S + "/tr"], cwd=ROOT,
                            capture_output=True, text=True)
        r3 = subprocess.run(cc + ["host/render.c", "host/wav.c"] + CORE + ["-o", S + "/r"], cwd=ROOT,
                            capture_output=True, text=True)
        open(f, "w").write(orig)
        if r1.returncode or r2.returncode or r3.returncode:
            print(f"ERROR {name}: does not build: {(r1.stderr or r2.stderr or r3.stderr)[:200]}")
            continue
        rc1, out1 = run(S + "/te")
        rc2, out2 = run(S + "/tr")
        got = (render(FX), render(FX + ["--block", "7"]), render(MIX))
        out = out1 + out2
        fails = sorted({l.split()[1] for l in out.splitlines() if l.startswith("FAIL test_")})
        if (rc1 or rc2) and not fails:
            fails = [f"rc={rc1},{rc2}"]
        bad = [n for n, g, w in zip(("fx_beat", "fx_beat@7", "mix_beat"), got, want) if g != w]
        ok = rc1 != 0 or rc2 != 0 or bool(bad)
        caught += ok
        print(f"{'caught' if ok else 'MISSED'}  {name:50s} {' '.join(fails + bad)}")
finally:
    for f, orig in origs.items():
        open(f, "w").write(orig)
        os.utime(f)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
