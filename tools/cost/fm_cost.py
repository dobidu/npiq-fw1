#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - static cycle estimate of the FM voice and its pool for one block (plan 04-02, AC-7; docs/BUDGETS.md
# "The FM voice"). A model, not a measurement, like target_cost.py, which it uses.
#
#   fm_cost.py OBJDUMP ELF --events E [--block 256] [--budget core/budget.h]
#
# core/voice/fm.c keeps every loop of the voice in its own out-of-line function, so each part is estimated alone
# (per_block_cost with its one loop bounded) and composed here. A part with one loop over its samples costs
# X(n) = X(0) + n (X(1) - X(0)): a call, and a sample.
#
#   RUN      npiq_fm_voice_run's own code: one loop, over the tick segments (@S); every call inside fixed at 0
#   PM       npiq_pmod_run_inc, one call: one tick, 32 samples (its tick work runs at a boundary only; counted on
#            every call, an upper bound)
#   ET       env_tick, one call (4 operators); at most one a tick boundary
#   ALG(a)   alg0..alg7: the worst algorithm is the voice's
#   OF       out_fade (the crossfade): at most NPIQ_FM_XFADE samples a note, over at most 2 calls (32 samples can
#            straddle one boundary)
#   OA       out_add (the plain output)
#
# One voice, one block of B samples in S = B / 32 + 1 segments:
#   VR = RUN(@S) + S (PM + ET + ALG(0) + OA(0)) + B (ALG' + OA') + 2 OF(0) + 32 OF'
# Each event cuts every voice's render once more (one more segment, j != 0) and may start one crossfade:
#   SEG = RUN(@1) + PM + ALG(0) + OA(0) + OF(0) + 32 OF'        (the 32 samples are already in B: an upper bound)
#   EVT = apply (handlers fixed at 0) + the costliest handler (poly_on, poly_off, mono_on, mono_off; voices <= 6,
#         held stack <= 8; npiq_fm_voice_note fixed at its own estimate, with the band cap on: the worst case)
#   RA, RN = run_all's own cost a call with V voices, npiq_fm_render's own with E events
# The pool, V voices sounding, E events a block:
#   P(V, E) = RN + E EVT + (E + 1) RA + V (VR + E SEG)
# Reported against NPIQ_CYC_FM times the uncertainty factor. The voice count is a checkpoint decision (plan 04-02,
# Task 4): this script prints the count that fits and fails only when the model cannot be built.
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
ALGS = ["alg%d" % a for a in range(8)]
# npiq_fm_voice_note's loops in address order: the operators' set-up (4), the band cap's binary search (log2 16 = 4)
NOTE_TRIPS = ["4", "4"]
PARTS = ["npiq_pmod_run_inc", "env_tick", "out_fade", "out_add", "tail_run"] + ALGS


def one(funcs, name, bounds, fixed=None):
    return tc.per_block_cost(funcs, name, bounds, {}, fixed)[0]


def lin(funcs, name):
    """(cost of a call with 0 samples, cost a sample) of a function whose one loop is over its samples."""
    a0, a1 = one(funcs, name, ["@0"]), one(funcs, name, ["@1"])
    return a0, a1 - a0


def compose(funcs, block, events, voices):
    segs = block // TICK + 1
    zero = {p: 0 for p in PARTS}
    c = {}
    c["PM"] = one(funcs, "npiq_pmod_run_inc", ["@1", "@32"])
    c["ET"] = one(funcs, "env_tick", ["4"])
    c["ALG"] = {a: lin(funcs, a) for a in ALGS}
    c["OF"] = lin(funcs, "out_fade")
    c["OA"] = lin(funcs, "out_add")
    c["RUN_S"] = one(funcs, "npiq_fm_voice_run", ["@%d" % segs], zero)
    c["RUN_1"] = one(funcs, "npiq_fm_voice_run", ["@1"], zero)
    worst = max(ALGS, key=lambda a: c["ALG"][a][0] * segs + c["ALG"][a][1] * block)
    a0, a1 = c["ALG"][worst]
    oa0, oa1 = c["OA"]
    of0, of1 = c["OF"]
    c["worst"] = worst
    c["VR"] = (c["RUN_S"] + segs * (c["PM"] + c["ET"] + a0 + oa0) + block * (a1 + oa1) + 2 * of0 + XFADE * of1)
    c["SEG"] = c["RUN_1"] + c["PM"] + a0 + oa0 + of0 + XFADE * of1
    # the band cap (patch.bandlimit) is inline in the note (its operator loops unrolled)
    loops = tc.loops_of("npiq_fm_voice_note", funcs["npiq_fm_voice_note"])
    if len(loops) != len(NOTE_TRIPS):
        raise tc.CostError(f"npiq_fm_voice_note has {len(loops)} loops, the model expects {len(NOTE_TRIPS)}")
    note = one(funcs, "npiq_fm_voice_note", NOTE_TRIPS)
    nf = {"npiq_fm_voice_note": note}
    c["NOTE"] = note
    c["HAND"] = {
        "poly_on": one(funcs, "poly_on", ["%d" % VOICES_MAX] * 3, nf),
        "poly_off": one(funcs, "poly_off", ["%d" % VOICES_MAX], nf),
        "mono_on": one(funcs, "mono_on", ["%d" % HELD_MAX] * 3, nf),
        "mono_off": one(funcs, "mono_off", ["%d" % HELD_MAX] * 2, nf),
    }
    c["APPLY"] = one(funcs, "apply", ["%d" % VOICES_MAX], {k: 0 for k in c["HAND"]})
    c["EVT"] = c["APPLY"] + max(c["HAND"].values())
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
    print(f"  PM    pitch modulation, one call (1 tick, 32 samples)    {c['PM']:7d}")
    print(f"  ET    envelope tick, one call (4 operators)               {c['ET']:7d}")
    for k in ALGS:
        a0, a1 = c["ALG"][k]
        mark = "   <- worst" if k == c["worst"] else ""
        print(f"  {k}  a call {a0:4d} + {a1:3d} a sample{mark}")
    print(f"  out_fade  a call {c['OF'][0]:4d} + {c['OF'][1]:3d} a sample;  out_add  a call {c['OA'][0]:4d} + "
          f"{c['OA'][1]:3d} a sample")
    print(f"  RUN   voice_run's own code, {b // TICK + 1} segments                    {c['RUN_S']:7d}")
    print(f"  SEG   one more segment (an event's cut), a voice          {c['SEG']:7d}")
    print(f"  NOTE  npiq_fm_voice_note (band cap included)              {c['NOTE']:7d}")
    for h, v in c["HAND"].items():
        print(f"  {h:9s}                                             {v:7d}")
    print(f"  EVT   one event (apply + the costliest handler)           {c['EVT']:7d}")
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
