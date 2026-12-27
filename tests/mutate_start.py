#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of plan 07-04's core code (Task 1): the start at a tick (npiq_seq_restart_at: the ceiling, the
# position, the loop, the clock's tick, the steps done), the engine's start (the tick taken and used once, the split,
# the carry, the start itself), the outside block's life (carried across the split, advanced a chunk at a time,
# cleared at the render's end), the TAPE's source (the monitor, the record input, the scale, the crossfade and its
# landing, the stride, the missing-block count, the engine's condition). Each mutant is written into its file; then
# tests/test_start.c and host/render.c are built with gcc. The mutant is caught if the test fails, or if the TAPE
# golden's render (npiq_render --tape-demo, at the default block and at --block 7) or the KIT golden's differs. A
# pattern that no longer applies, or a mutant that does not build, is an error of this script, never a pass. The
# originals are always restored (and touched, so make rebuilds). Never run while building: it rewrites core/ files.
# Run from anywhere: python3 tests/mutate_start.py (MUT_ONLY="a,b" runs only the mutants whose names contain a or b).
#
# Not a mutant, with the reason (equivalent): the source's take placed after npiq_tape_begin's "no line" return. The
# engine never runs with a TAPE state attached and no line (npiq_engine_tape_attach leaves e->tape NULL then).
# Not a mutant, with the reason (equivalent): the crossfade's landing (a = tgt on the last frame) dropped. a starts on
# a multiple of 1/64 at every switch (0, 1, or a ramp cut after whole frames), so the step (tgt - a) / 64 and every
# a + k x step are exact in float: the 64th frame lands on tgt anyway. Kept as a guard.
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
T = os.path.join(ROOT, "core/tape/tape.c")
H = os.path.join(ROOT, "core/tape/tape.h")
E = os.path.join(ROOT, "core/engine.c")
Q = os.path.join(ROOT, "core/seq/seq.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c",
        "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/util/fixed.c",
        "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c", "core/voice/kit.c", "core/voice/fm.c",
        "core/voice/fm_sine.c", "core/voice/fm_patches.c", "core/pitch/tuning.c", "core/pitch/pmod.c",
        "core/pitch/mts.c", "core/voice/cloud.c", "core/voice/cloud_saw.c", "core/voice/cloud_patches.c",
        "core/tape/tape.c"]
# (name, text, mutant, file)
M = [
    ("start tick kept while playing", "        e->start_tick = 0;                 /* a start at a tick while playing", "        (void)0;                 /* a start at a tick while playing", E),
    ("tick: floor, not ceiling", "tick / tps + (tick % tps != 0u)", "tick / tps", Q),
    ("tick: position 0", "r->pos = (uint8_t)(k % len);", "r->pos = 0;", Q),
    ("tick: loop 0", "r->loop = k / len;", "r->loop = 0;", Q),
    ("tick: clock not moved", "    s->clock.tick = tick;", "    (void)0;", Q),
    ("tick: steps done 0", "r->steps_done = k;", "r->steps_done = 0;", Q),
    ("tick: grid from 0", "r->next_grid = k * tps;", "r->next_grid = 0;", Q),
    ("engine: the tick ignored", "if (e->start_tick)                 /* a start at a tick", "if (0)                 /* a start at a tick", E),
    ("engine: the tick kept", "            npiq_seq_restart(&e->seq);\n        e->start_tick = 0;", "            npiq_seq_restart(&e->seq);\n", E),
    ("engine: no start at f", "    e->start_tick = tick;\n    e->play_req = 1u;", "    e->start_tick = tick;", E),
    ("engine: start one frame late", "    NPIQ_FAR(npiq_render)(e, lr, f, master_q12);   /* stopped", "    NPIQ_FAR(npiq_render)(e, lr, f + (f + 1u < n), master_q12);   /* stopped", E),
    ("engine: carry claims a start", "        NPIQ_FAR(npiq_render)(e, lr, n, master_q12);   /* (XIP here, the render RAM code on the FM-1) */\n        return 0;", "        NPIQ_FAR(npiq_render)(e, lr, n, master_q12);\n        return 1u;", E),
    ("engine: carry renders nothing", "        NPIQ_FAR(npiq_render)(e, lr, n, master_q12);   /* (XIP here, the render RAM code on the FM-1) */\n        return 0;", "        return 0;", E),
    ("ext: not carried across the split", "e->tape->ext = x + 2u * f;", "e->tape->ext = x;", E),
    ("ext: not cleared at the end", "        if (e->tape)\n            e->tape->ext = 0;              /* the outside block lives one render (plan 07-04) */\n        return;\n    }", "        return;\n    }", E),
    ("ext: not advanced a chunk", "        e->tape->ext += 2u * m;", "        (void)m;", E),
    ("ext: n 0 keeps it", "            if (e->tape)\n                e->tape->ext = 0;          /* the outside block lives one render (plan 07-04) */\n            return;", "            return;", E),
    ("src: engine skips a ramp's start", "uint32_t src = e->tape && (e->tape->src_a != 0.0f || e->tape->src_left)", "uint32_t src = e->tape && e->tape->src_a != 0.0f", E),
    ("src: monitor silent", "o[i] = (play_on ? o[i] : 0.0f) + v;", "o[i] = (play_on ? o[i] : 0.0f);", T),
    ("src: monitor drops the play", "o[i] = (play_on ? o[i] : 0.0f) + v;", "o[i] = v;", T),
    ("src: monitor on the crossfade", "    if (e->tape && e->tape->ext)           /* the input added",
     "    if (src)           /* the input added", E),
    ("src: records the bus", "o[i] = (1.0f - w) * ((mix[2u * i] + mix[2u * i + 1u]) * 0.5f) + w * v;", "o[i] = (mix[2u * i] + mix[2u * i + 1u]) * 0.5f;", T),
    ("src: bus kept in", "o[i] = (1.0f - w) * ((mix[2u * i] + mix[2u * i + 1u]) * 0.5f) + w * v;", "o[i] = ((mix[2u * i] + mix[2u * i + 1u]) * 0.5f) + w * v;", T),
    ("src: left channel only", "float v = x ? (float)(x[2u * i] + x[2u * i + 1u]) * NPIQ_TAPE_EXT_SCALE : 0.0f;\n        o[i] = (1.0f", "float v = x ? (float)(x[2u * i] + x[2u * i]) * NPIQ_TAPE_EXT_SCALE : 0.0f;\n        o[i] = (1.0f", T),
    ("src: scale 2^-23", "#define NPIQ_TAPE_EXT_SCALE (1.0f / 16777216.0f)", "#define NPIQ_TAPE_EXT_SCALE (1.0f / 8388608.0f)", H),
    ("src: crossfade of 4", "#define NPIQ_TAPE_SRC_XF_INV (1.0f / 64.0f)", "#define NPIQ_TAPE_SRC_XF_INV (1.0f / 4.0f)", H),
    ("src: no crossfade", "        t->src_left = NPIQ_TAPE_SRC_XF;", "        t->src_left = 1u;", T),
    ("src: missing block not counted", "if ((t->src_a != 0.0f || t->src_left) && !t->ext)", "if ((t->src_a != 0.0f || t->src_left) && 0)", T),
    ("src: switch not counted", "        t->src_switches = t->src_switches + 1u;", "", T),
    ("src: rec stride 2", "    tape_rec_body(t, o, m, 1u);", "    tape_rec_body(t, o, m, 2u);", T),
    ("src: rec_src commits nothing", "        float w = src_next(&t->src_a, t->src_tgt, t->src_step, &t->src_left);", "        float w = t->src_a;", T),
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


TA = ["--instrument", "--tape-demo", "--seconds", "10"]
KIT = ["--instrument", "--seconds", "10"]
ONLY = [w for w in os.environ.get("MUT_ONLY", "").split(",") if w]
if ONLY:
    M = [m for m in M if any(w in m[0] for w in ONLY)]
files = sorted({m[3] for m in M})
origs = {f: open(f).read() for f in files}
want = (golden("tape_beat.sha256"), golden("tape_beat.sha256"), golden("kit_beat.sha256"))
caught = 0
try:
    for name, a, b, f in M:
        orig = origs[f]
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            continue
        open(f, "w").write(orig.replace(a, b, 1))
        cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
        r1 = subprocess.run(cc + ["tests/test_start.c"] + CORE + ["-lm", "-o", S + "/tt"], cwd=ROOT,
                            capture_output=True, text=True)
        r3 = subprocess.run(cc + ["host/render.c", "host/wav.c"] + CORE + ["-o", S + "/r"], cwd=ROOT,
                            capture_output=True, text=True)
        open(f, "w").write(orig)
        if r1.returncode or r3.returncode:
            print(f"ERROR {name}: does not build: {(r1.stderr or r3.stderr)[:200]}")
            continue
        rc1, out = run(S + "/tt")
        got = (render(TA), render(TA + ["--block", "7"]), render(KIT))
        fails = sorted({l.split()[1] for l in out.splitlines() if l.startswith("FAIL test_")})
        if rc1 and not fails:
            fails = [f"rc={rc1}"]
        bad = [n for n, g, w in zip(("tape_beat", "tape_beat@7", "kit_beat"), got, want) if g != w]
        ok = rc1 != 0 or bool(bad)
        caught += ok
        print(f"{'caught' if ok else 'MISSED'}  {name:50s} {' '.join(fails + bad)}", flush=True)
finally:
    for f, orig in origs.items():
        open(f, "w").write(orig)
        os.utime(f)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
