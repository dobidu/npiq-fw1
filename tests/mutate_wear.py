#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of WEAR (plan 05-02, AC-1 .. AC-5): the master block and its setter, the macro's stretches,
# the stage order, each stage's core, the control tick, the ramps, skip and turn-on, entry sanitising, the take at a
# call's start, WEAR's place before the limiter. Each mutant is written into its file; then tests/test_wear.c and
# host/render.c are built with gcc. The mutant is caught if the test fails, or if the WEAR golden's render
# (npiq_render --wear-demo, at the default block and at --block 7) differs from tests/golden/wear_beat.sha256, or if
# the MIX golden's (mix_beat: WEAR off, the old sound) differs. A pattern that no longer applies, or a mutant that
# does not build, is an error of this script, never a pass. The originals are always restored (and touched, so make
# rebuilds). Never run while building: it rewrites core/ files. Run from anywhere: python3 tests/mutate_wear.py
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
W = os.path.join(ROOT, "core/wear/wear.c")
H = os.path.join(ROOT, "core/wear/wear.h")
E = os.path.join(ROOT, "core/engine.c")
Q = os.path.join(ROOT, "core/seq/seq.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c",
        "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/tape/tape.c", "core/util/fixed.c", "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c",
        "core/voice/kit.c", "core/voice/fm.c", "core/voice/fm_sine.c", "core/voice/fm_patches.c",
        "core/pitch/tuning.c", "core/pitch/pmod.c", "core/pitch/mts.c", "core/voice/cloud.c",
        "core/voice/cloud_saw.c", "core/voice/cloud_patches.c"]
SAT = ("            if (on & (1u << NPIQ_WEAR_SAT))\n                wear_sat(w, x, n, fr & (1u << NPIQ_WEAR_SAT));\n")
RATE = ("            if (on & (1u << NPIQ_WEAR_RATE))\n                wear_rate(w, x, n, fr & (1u << NPIQ_WEAR_RATE));\n")
NOISE = ("            if (on & (1u << NPIQ_WEAR_NOISE))\n                wear_noise(w, x, n);\n")
COMP = ("            if (on & (1u << NPIQ_WEAR_COMP))\n                wear_comp(w, x, n);\n")
# rate and bits commute (both act on each sample alone: S&H of the quantised = quantised of the S&H), so their swap
# is an equivalent mutant; the order is tested on pairs that do not commute
# (name, text, mutant, file)
M = [
    ("stage order: rate before saturation", SAT + RATE, RATE + SAT, W),
    ("stage order: compressor before noise", NOISE + COMP, COMP + NOISE, W),
    ("macro stretch wrong (noise from 60)", "{ 0u, 15u, 30u, 45u, 55u, 65u }", "{ 0u, 15u, 30u, 45u, 60u, 65u }", W),
    ("stage at 0 not skipped", "        if (t != 0.0f || old != 0.0f || now != 0.0f)\n            on |= 1u << k;",
     "        on |= 1u << k;", W),
    ("skip while still ramping", "        if (t != 0.0f || old != 0.0f || now != 0.0f)\n",
     "        if (t != 0.0f)\n", W),
    ("ADAA knee fallback removed",
     "    if (du < NPIQ_WEAR_ADAA_EPS && du > -NPIQ_WEAR_ADAA_EPS)\n        return sat_plain(0.5f * (u + u1));",
     "    if (0)\n        return sat_plain(0.5f * (u + u1));", W),
    ("ADAA closed form wrong", "        return (u + u1) * (0.5f - (u * u + u1 * u1) * (1.0f / 27.0f));",
     "        return (u + u1) * (0.5f - (u * u + u1 * u1) * (1.0f / 20.0f));", W),
    ("S&H not holding", "        if (ph >= 1.0f) {                  /* a new sample */",
     "        if (1) {                  /* a new sample */", W),
    ("quantiser truncates (off by a level)", "    return (float)(int32_t)(s >= 0.0f ? s + 0.5f : s - 0.5f) * q;",
     "    return (float)(int32_t)(s >= 0.0f ? s : s - 0.5f) * q;", W),
    ("bits off by one", "        float e = NPIQ_WEAR_BITS_TOP - 1.0f - NPIQ_WEAR_BITS_SPAN",
     "        float e = NPIQ_WEAR_BITS_TOP - NPIQ_WEAR_BITS_SPAN", W),
    ("ring index unmasked", "        a1 = (wr - di0 - 1u) & (NPIQ_WEAR_RING - 1u);", "        a1 = (wr - di0 - 1u) & 255u;", W),
    ("frame count stops while off (tick not aligned)", "        w->frame += m;\n        return;", "        return;", W),
    ("tick at every call", "    while (m > 0u) {\n        uint32_t ph = w->frame",
     "    wear_tick(w);\n    while (m > 0u) {\n        uint32_t ph = w->frame", W),
    ("ramp skipped (a jump)", "    return a + NPIQ_WEAR_RAMP * d;", "    return t + 0.0f * d;", W),
    ("noise reseeded at each edit", "    w->want = want;\n}", "    w->want = want;\n    w->n_rng = NPIQ_WEAR_SEED;\n}", W),
    ("noise seed changed", "    w->n_rng = NPIQ_WEAR_SEED;\n    w->n_crk_at", "    w->n_rng = NPIQ_WEAR_SEED ^ 1u;\n    w->n_crk_at", W),
    ("compressor ratio wrong", "(NPIQ_WEAR_COMP_RATIO * a) / (1.0f + NPIQ_WEAR_COMP_RATIO * a)",
     "(NPIQ_WEAR_COMP_RATIO * a) / (2.0f + NPIQ_WEAR_COMP_RATIO * a)", W),
    ("compressor release wrong", "#define NPIQ_WEAR_COMP_REL 0.00022664098f", "#define NPIQ_WEAR_COMP_REL 0.00045f", H),
    ("wet does not wait for the ring", "        if (w->w_fill < NPIQ_WEAR_RING / NPIQ_WEAR_TICK) {",
     "        if (0) {", W),
    # the ring zeroed and the wet held dry until the ring is full are two guards for one property (no stale audio):
    # either alone keeps it, so the mutant takes both away
    ("turn-on: ring neither zeroed nor waited for",
     "            for (k = 0; k < NPIQ_WEAR_RING; k++)\n                r[k] = 0u;\n            w->w_fill = 0;",
     "            w->w_fill = NPIQ_WEAR_RING;", W),
    ("turn-on: detector not cleared", "            w->c_env = 0.0f;\n            w->c_gain = 1.0f;",
     "            w->c_gain = 1.0f;", W),
    ("turn-on: S&H not from the current input", "        ph = 0.0f;\n        hl = x[0];\n        hr = x[1];",
     "        ph = 0.0f;", W),
    ("entry sanitising removed", "            wear_entry(x, n);\n", "", W),
    ("wear_take never copies", "    if (d != 0u) {\n        for (i = 0; i < WEAR_WORDS; i++)",
     "    if (0) {\n        for (i = 0; i < WEAR_WORDS; i++)", E),
    ("WEAR after the limiter",
     "    npiq_wear_run(&e->wear, mix, m);\n    if (src)\n        NPIQ_FAR(npiq_tape_rec_src)(e->tape, mix, m);\n    else if (e->tape)\n        NPIQ_FAR(npiq_tape_rec)(e->tape, mix, m);\n    if (e->tape && e->tape->ext)           /* the next chunk's frames of the outside block */\n        e->tape->ext += 2u * m;\n    npiq_limit(&e->lim, mix, m);",
     "    npiq_limit(&e->lim, mix, m);\n    if (src)\n        NPIQ_FAR(npiq_tape_rec_src)(e->tape, mix, m);\n    else if (e->tape)\n        NPIQ_FAR(npiq_tape_rec)(e->tape, mix, m);\n    if (e->tape && e->tape->ext)           /* the next chunk's frames of the outside block */\n        e->tape->ext += 2u * m;\n    npiq_wear_run(&e->wear, mix, m);", E),   # (pattern after 07-04)
    ("setter: FOLLOW not kept", "(b->stage[k] == NPIQ_WEAR_FOLLOW ? NPIQ_WEAR_FOLLOW",
     "(b->stage[k] == 0xFEu ? NPIQ_WEAR_FOLLOW", Q),
    ("pattern default: stages held at 0", "        p->master.stage[i] = NPIQ_WEAR_FOLLOW;",
     "        p->master.stage[i] = 0u;", Q),
]


def golden(name):
    return open(os.path.join(ROOT, "tests/golden/" + name)).read()[:64]


def render(args):
    r = subprocess.run([S + "/r"] + args + ["--out", S + "/p.wav"], cwd=ROOT, capture_output=True, text=True,
                       timeout=300)
    return hashlib.sha256(open(S + "/p.wav", "rb").read()).hexdigest() if r.returncode == 0 else "none"


WEAR = ["--instrument", "--wear-demo", "--fm-patch", "4", "--cloud-patch", "1", "--seconds", "10"]
MIX = ["--instrument", "--mix-demo", "--fm-patch", "4", "--cloud-patch", "1", "--seconds", "10"]
files = sorted({m[3] for m in M})
origs = {f: open(f).read() for f in files}
want = (golden("wear_beat.sha256"), golden("wear_beat.sha256"), golden("mix_beat.sha256"))
caught = 0
try:
    for name, a, b, f in M:
        orig = origs[f]
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            continue
        open(f, "w").write(orig.replace(a, b, 1))
        cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
        r1 = subprocess.run(cc + ["tests/test_wear.c"] + CORE + ["-lm", "-o", S + "/t"], cwd=ROOT,
                            capture_output=True, text=True)
        r2 = subprocess.run(cc + ["host/render.c", "host/wav.c"] + CORE + ["-o", S + "/r"], cwd=ROOT,
                            capture_output=True, text=True)
        open(f, "w").write(orig)
        if r1.returncode or r2.returncode:
            print(f"ERROR {name}: does not build: {(r1.stderr or r2.stderr)[:200]}")
            continue
        try:
            t = subprocess.run([S + "/t"], cwd=ROOT, capture_output=True, text=True, timeout=900)
            rc, out = t.returncode, t.stdout
        except subprocess.TimeoutExpired:
            rc, out = 1, "FAIL test_timeout"
        got = (render(WEAR), render(WEAR + ["--block", "7"]), render(MIX))
        fails = sorted({l.split()[1] for l in out.splitlines() if l.startswith("FAIL test_")})
        if rc != 0 and not fails:
            fails = [f"rc={rc}"]
        bad = [n for n, g, w in zip(("wear_beat", "wear_beat@7", "mix_beat"), got, want) if g != w]
        ok = rc != 0 or bool(bad)
        caught += ok
        print(f"{'caught' if ok else 'MISSED'}  {name:46s} {' '.join(fails + bad)}")
finally:
    for f, orig in origs.items():
        open(f, "w").write(orig)
        os.utime(f)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
