#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - static cycle estimate of the FM voice and its pool for one block (plan 04-02, AC-7 and AC-10;
# docs/BUDGETS.md "The FM voice"). A model, not a measurement, like target_cost.py, which it uses.
#
#   fm_cost.py OBJDUMP ELF --events E [--block 256] [--budget core/budget.h]
#
# core/voice/fm.c keeps every loop of the voice in its own out-of-line function, so each part is estimated alone and
# composed here. A part with one loop over its samples costs X(n) = X(0) + n (X(1) - X(0)): a call, and a sample. A
# part without a loop costs its costliest path (target_cost.py; a switch on a jump table: all of its code).
#
#   K(op)    the operator kernels (op_src_set/add, op_mod_set/add, op_fb_set/add): a call + a sample
#   ARUN     alg_run and the costliest alg_xx's own code (kernels at 0); ALG_KERNELS says which kernels each algorithm
#            calls (copied from fm.c; the script checks the set against the disassembly). The worst algorithm's kernels
#            are the voice's
#   ET       env_tick with its 4 op_tick: once a tick boundary
#   PMT      hold_tick (npiq_pmod_hold's tick: DRIFT, glide, vibrato, one npiq_exp2): once a tick boundary
#   PH       npiq_pmod_hold's own code: once a segment
#   RUN      npiq_fm_voice_run's own code: one loop, over the segments; every call inside fixed at 0
#   XF       a crossfade's extra over the plain path (at most NPIQ_FM_XFADE samples, over at most 2 segments: 32
#            samples can straddle one boundary): seg_fade + y_zero + out_fade
#
# One voice, one block of B samples: T = B / 32 + 1 tick boundaries at most, S = T + 1 segments (one more where a
# crossfade carried in from the last block ends):
#   VR = RUN(@S) + T (ET + PMT) + S (PH + ARUN + ALG(0)) + B ALG' + XF
# Each event cuts every voice's render once more inside a tick (no tick work: ticks are bounded by T alone):
#   SEG = RUN(@1) + PH + ARUN + ALG(0)
# and starts at most one crossfade, on the voice it touches (one more cut where it ends):
#   EVT = apply (handlers at 0) + the costliest handler + XF + SEG
#         (handlers: poly_on, poly_off, mono_on, mono_off; voices <= 6, held stack <= 8; npiq_fm_voice_note at its
#          own estimate, with the band cap: the worst case)
#   RA, RN = run_all's own cost a call with V voices, npiq_fm_render's own with E events
# The pool, V voices sounding, E events a block:
#   P(V, E) = RN + E EVT + (E + 1) RA + V (VR + E SEG)
# Reported against NPIQ_CYC_FM times the uncertainty factor. The voice count is a checkpoint decision (plan 04-02):
# this script prints the count that fits and fails only when the model cannot be built.
import argparse
import importlib.util
import os
import subprocess
import sys

_here = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("target_cost", os.path.join(_here, "target_cost.py"))
tc = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(tc)

VOICES_MAX = 6
HELD_MAX = 8
XFADE = 32
TICK = 32
KERNELS = ["op_src_set", "op_src_add", "op_mod_set", "op_mod_add", "op_fb_set", "op_fb_add"]
# the kernels each algorithm calls (core/voice/fm.c alg_01..alg_67, two algorithms each, reached from alg_run by bit
# tests); checked against the disassembly's calls
ALG_FUNCS = ["alg_01", "alg_23", "alg_45", "alg_67"]
ALG_KERNELS = [
    ["op_fb_set", "op_mod_set", "op_mod_set", "op_mod_add"],
    ["op_fb_set", "op_src_add", "op_mod_set", "op_mod_add"],
    ["op_fb_set", "op_mod_set", "op_src_add", "op_mod_add"],
    ["op_fb_set", "op_src_set", "op_mod_add", "op_mod_add"],
    ["op_fb_set", "op_src_set", "op_mod_add", "op_mod_add"],
    ["op_fb_set", "op_mod_add", "op_mod_add", "op_mod_add"],
    ["op_fb_set", "op_src_add", "op_src_add", "op_mod_add"],
    ["op_src_add", "op_src_add", "op_src_add", "op_fb_add"],
]


def one(funcs, name, bounds, fixed=None):
    """A function with loops, each bounded (target_cost.per_block_cost)."""
    return tc.per_block_cost(funcs, name, bounds, {}, fixed)[0]


def path(funcs, name, fixed=None):
    """A function without loops: its costliest path (or all of it, on a jump table), callees whole."""
    return tc.func_cost(funcs, name, {}, fixed=fixed)


def lin(funcs, name):
    """(cost of a call with 0 samples, cost a sample) of a function whose one loop is over its samples."""
    a0, a1 = one(funcs, name, ["@0"]), one(funcs, name, ["@1"])
    return a0, a1 - a0


def check_alg_calls(funcs):
    """The kernels alg_01..alg_67 call are the kernels ALG_KERNELS names (as a set: the compiler shares tail calls
    between branches, so the counts differ from the source's)."""
    want = {k for ks in ALG_KERNELS for k in ks}
    got = {t for f in ALG_FUNCS for _, kind, t, _ in tc.transfers(f, funcs[f]) if t != f}
    if got != want:
        raise tc.CostError(f"the algorithms call {sorted(got)}, ALG_KERNELS says {sorted(want)}")


def compose(funcs, block, events, voices):
    ticks = block // TICK + 1
    segs = ticks + 1
    c = {}
    check_alg_calls(funcs)
    c["K"] = {k: lin(funcs, k) for k in KERNELS}
    zk = {k: 0 for k in KERNELS}
    c["ARUN"] = path(funcs, "alg_run", zk)
    c["ALG"] = {a: (sum(c["K"][k][0] for k in ks), sum(c["K"][k][1] for k in ks)) for a, ks in enumerate(ALG_KERNELS)}
    worst = max(range(len(ALG_KERNELS)), key=lambda a: c["ALG"][a][0] * segs + c["ALG"][a][1] * block)
    a0, a1 = c["ALG"][worst]
    c["worst"] = worst
    c["ET"] = path(funcs, "env_tick")
    c["PMT"] = path(funcs, "hold_tick")
    c["PH"] = path(funcs, "npiq_pmod_hold", {"hold_tick": 0})
    yz0, yz1 = lin(funcs, "y_zero")
    of0, of1 = lin(funcs, "out_fade")
    c["SF"] = path(funcs, "seg_fade", {"y_zero": 0, "alg_run": 0, "out_fade": 0})
    c["XF"] = 2 * (c["SF"] + yz0 + of0) + XFADE * (yz1 + of1)
    c["YZ"], c["OF"] = (yz0, yz1), (of0, of1)
    zero = {p: 0 for p in ["env_tick", "tail_run", "npiq_pmod_hold", "seg_fade", "alg_run"]}
    c["RUN_S"] = one(funcs, "npiq_fm_voice_run", ["@%d" % segs], zero)
    c["RUN_1"] = one(funcs, "npiq_fm_voice_run", ["@1"], zero)
    seg_call = c["PH"] + c["ARUN"] + a0
    c["VR"] = c["RUN_S"] + ticks * (c["ET"] + c["PMT"]) + segs * seg_call + block * a1 + c["XF"]
    c["SEG"] = c["RUN_1"] + seg_call
    note = path(funcs, "npiq_fm_voice_note")
    c["NOTE"] = note
    nf = {"npiq_fm_voice_note": note}
    hs = one(funcs, "held_shift", ["%d" % HELD_MAX])
    hr = one(funcs, "held_remove", ["%d" % HELD_MAX], {"held_shift": hs})
    hf = dict(nf, held_shift=hs, held_remove=hr)
    c["HAND"] = {
        "poly_on": one(funcs, "poly_on", ["%d" % VOICES_MAX] * 3, nf),
        "poly_off": one(funcs, "poly_off", ["%d" % VOICES_MAX], nf),
        "mono_on": path(funcs, "mono_on", hf),
        "mono_off": path(funcs, "mono_off", hf),
    }
    c["APPLY"] = one(funcs, "apply", ["%d" % VOICES_MAX], {k: 0 for k in c["HAND"]})
    c["EVT"] = c["APPLY"] + max(c["HAND"].values()) + c["XF"] + c["SEG"]
    c["RA"] = one(funcs, "run_all", ["%d" % voices], {"npiq_fm_voice_run": 0})
    c["RN"] = one(funcs, "npiq_fm_render", ["@%d" % events], {"apply": 0, "run_all": 0})
    c["P"] = {e: c["RN"] + e * c["EVT"] + (e + 1) * c["RA"] + voices * (c["VR"] + e * c["SEG"]) for e in (0, events)}
    return c


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("objdump")
    ap.add_argument("elf")
    ap.add_argument("--block", type=int, default=256)
    ap.add_argument("--events", type=int, required=True)
    ap.add_argument("--budget", default="core/budget.h")
    a = ap.parse_args(argv)
    text = subprocess.run([a.objdump, "-d", "-mcpu=r3", a.elf], check=True, capture_output=True, text=True).stdout
    funcs = tc.parse(text)
    budget = tc.load_budget(a.budget)
    lim, factor = budget["NPIQ_CYC_FM"], budget["NPIQ_COST_UNCERTAINTY"]
    b, e = a.block, a.events
    print("npiq static cycle estimate of the FM voice and pool (model, not a measurement)")
    print(f"elf      {a.elf}  sha256 {tc.sha256(a.elf)}")
    try:
        per = {v: compose(funcs, b, e, v) for v in range(1, VOICES_MAX + 1)}
    except tc.CostError as err:
        print(f"FAIL {err}")
        return 1
    c = per[1]
    print("\nparts (cycles):")
    for k in KERNELS:
        print(f"  {k:10s}  a call {c['K'][k][0]:4d} + {c['K'][k][1]:3d} a sample")
    for alg in range(len(ALG_KERNELS)):
        a0, a1 = c["ALG"][alg]
        mark = "   <- worst" if alg == c["worst"] else ""
        print(f"  alg{alg}  kernels: a call {a0:4d} + {a1:3d} a sample{mark}")
    print(f"  ARUN  alg_run + alg_xx own code, a segment               {c['ARUN']:7d}")
    print(f"  ET    envelope tick (4 operators), a tick                 {c['ET']:7d}")
    print(f"  PMT   pitch modulation's tick (npiq_pmod_hold), a tick    {c['PMT']:7d}")
    print(f"  PH    npiq_pmod_hold's own code, a segment                {c['PH']:7d}")
    print(f"  RUN   voice_run's own code, {b // TICK + 2} segments                   {c['RUN_S']:7d}")
    print(f"  XF    a crossfade's extra (seg_fade, y_zero, out_fade)    {c['XF']:7d}")
    print(f"  SEG   one more segment (an event's cut), a voice          {c['SEG']:7d}")
    print(f"  NOTE  npiq_fm_voice_note (band cap included)              {c['NOTE']:7d}")
    for h, v in c["HAND"].items():
        print(f"  {h:9s}                                             {v:7d}")
    print(f"  EVT   one event (apply + the costliest handler + XF + SEG) {c['EVT']:6d}")
    vr = c["VR"]
    print(f"\none voice, one block of {b}: {vr} cycles = {vr / b:.1f} cycles/frame; x{factor}: {vr * factor / b:.1f} "
          f"(NPIQ_CYC_FM = {lim})")
    print(f"\nthe pool, V voices sounding, E = 0 and E = {e} events a block (cycles/frame, x{factor} in brackets):")
    fits = {0: 0, e: 0}
    for v in range(1, VOICES_MAX + 1):
        row = []
        for ev in (0, e):
            f = per[v]["P"][ev] / b
            row.append(f"E={ev:2d}: {f:7.1f} ({f * factor:7.1f})")
            if f * factor <= lim:
                fits[ev] = v
        print(f"  V={v}  " + "   ".join(row))
    print(f"\nvoices that fit {lim} x{factor}: {fits[0]} with no events, {fits[e]} with {e} events a block "
          f"(the checkpoint picks; no budget line moves here)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
