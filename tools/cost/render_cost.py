#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - static cycle estimate of npiq_render in instrument mode for one block, and of the KIT's line (plan
# 03-03, AC-6; docs/BUDGETS.md "The render"). A model, not a measurement, like target_cost.py, which it uses.
#
#   render_cost.py OBJDUMP ELF --seq-trips B,.. --clock-trips N --kind-trips B,B,B --kit-voices FUNC=N,..
#                  --render-trips B,.. --probe-trips B,.. [--trips FUNC=N ...] [--call-bound FUNC=N ...]
#                  [--budget core/budget.h] [--block 256]
#
# The engine renders the KIT one voice at a time, each voice cut only at its own hits (and the open hat at the
# closed hat's chokes). Each voice is one out-of-line function (npiq_kit_kick, ...); the parts are estimated on their
# own and composed:
#
#   S        npiq_seq_block for one block (--seq-trips: its own loop bounds)
#   K(voice) a voice's function for one block (--kind-trips: its crossfade and its rest; the engine never passes it
#            more than one chunk)
#   A(voice) the same with no frames: what one call costs before any sound
#   O        npiq_out_block for one block's 2 x block samples
#   KIT      sum over the voices (--kit-voices: each voice's function, and how many voices use it) of K: the KIT's
#            line (the engine calls each voice's function directly: no dispatch)
#   R        npiq_render with its own loop bounds (--render-trips), S, O and each A fixed a call; the calls made for
#            the KIT's events bounded per call site (--call-bound)
#
# One block = R + sum over the voices of (K - A): every call pays A, the frames of a voice's calls add up to one
# block. It must fit NPIQ_CYC_SEQ + NPIQ_CYC_KIT + NPIQ_CYC_MIX + NPIQ_CYC_LIMITER times the uncertainty factor; the
# KIT line alone NPIQ_CYC_KIT. The probe (the 02-01 test signal) is estimated on the same function with
# --probe-trips against NPIQ_CYC_CEILING.
import argparse
import importlib.util
import os
import subprocess
import sys

_here = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("target_cost", os.path.join(_here, "target_cost.py"))
tc = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(tc)

LINES = ("NPIQ_CYC_SEQ", "NPIQ_CYC_KIT", "NPIQ_CYC_MIX", "NPIQ_CYC_LIMITER")


def bounds(text):
    return [x for x in text.split(",") if x]


def compose(funcs, a):
    trips = {}
    for t in a.trips:
        f, n = t.split("=")
        trips[f] = int(n)
    kinds = {}
    for kv in a.kit_voices.split(","):
        f, n = kv.split("=")
        kinds[f] = int(n)
    kt = bounds(a.kind_trips)
    seq_trips = dict(trips, npiq_clock_advance=a.clock_trips)
    s, _, _ = tc.per_block_cost(funcs, "npiq_seq_block", bounds(a.seq_trips), seq_trips)
    o, _, _ = tc.per_block_cost(funcs, "npiq_out_block", ["%d" % (2 * a.block)], trips)
    k_of, a_of = {}, {}
    for f in kinds:
        k_of[f], _, _ = tc.per_block_cost(funcs, f, kt, trips)
        a_of[f], _, _ = tc.per_block_cost(funcs, f, ["0"] * len(kt), trips)
    voices = sum(kinds.values())
    kit = sum(k_of[f] * n for f, n in kinds.items())
    fixed = dict({"npiq_seq_block": s, "npiq_out_block": o}, **a_of)
    cb = {c.split("=")[0]: int(c.split("=")[1]) for c in a.call_bound}
    r, rows, classes = tc.per_block_cost(funcs, "npiq_render", bounds(a.render_trips), trips, fixed, cb)
    frames = sum((k_of[f] - a_of[f]) * n for f, n in kinds.items())
    return dict(S=s, O=o, K=k_of, A=a_of, KIT=kit, R=r, frames=frames, fixed=fixed, voices=voices,
                kinds=kinds), rows, classes


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("objdump")
    ap.add_argument("elf")
    ap.add_argument("--seq-trips", required=True)
    ap.add_argument("--clock-trips", type=int, required=True)
    ap.add_argument("--kind-trips", required=True)
    ap.add_argument("--kit-voices", required=True)
    ap.add_argument("--render-trips", required=True)
    ap.add_argument("--probe-trips", required=True)
    ap.add_argument("--trips", action="append", default=[], metavar="FUNC=N")
    ap.add_argument("--call-bound", action="append", default=[], metavar="FUNC=N",
                    help="each call site of FUNC in npiq_render runs at most N times a block")
    ap.add_argument("--budget", default="core/budget.h")
    ap.add_argument("--block", type=int, default=256)
    a = ap.parse_args(argv)

    text = subprocess.run([a.objdump, "-d", "-mcpu=r3", a.elf], check=True, capture_output=True, text=True).stdout
    funcs = tc.parse(text)
    budget = tc.load_budget(a.budget)
    factor = budget["NPIQ_COST_UNCERTAINTY"]
    print("npiq static cycle estimate of the KIT and of npiq_render, instrument mode (model, not a measurement)")
    print(f"elf      {a.elf}  sha256 {tc.sha256(a.elf)}")
    try:
        c, rows, classes = compose(funcs, a)
    except tc.CostError as e:
        print(f"FAIL {e}")
        return 1
    ok = True

    print(f"\nthe KIT's voices (loops bounded: {a.kind_trips}; with no frames: 0):")
    print(f"  {'kind':12s} {'voices':>6s} {'K a block':>10s} {'A a call':>9s}")
    for f, n in c["kinds"].items():
        print(f"  {f:12s} {n:6d} {c['K'][f]:10d} {c['A'][f]:9d}")
    per = c["KIT"] / a.block
    lim = budget["NPIQ_CYC_KIT"]
    print(f"KIT: {c['KIT']} cycles/block = {per:.1f} cycles/frame; x{factor} = {per * factor:.1f} = "
          f"{100.0 * per * factor / lim:.0f} % of NPIQ_CYC_KIT ({lim})")
    if per * factor > lim:
        print("FAIL KIT over NPIQ_CYC_KIT")
        ok = False

    print(f"\nnpiq_render for one block of {a.block} frames (loops bounded: {a.render_trips}):")
    print(f"  {'function / loop':56s} {'insns':>6s} {'own':>6s} {'total':>7s}")
    for depth, name, n, own, tot in rows:
        print(f"  {'  ' * depth + name:56s} {n:6d} {own:6d} {tot if tot is not None else '':>7}")
    print("  by class: " + ", ".join(f"{k} {v}" for k, v in sorted(classes.items(), key=lambda kv: -kv[1])))
    total = c["R"] + c["frames"]
    lim = sum(budget[x] for x in LINES)
    per = total / a.block
    print(f"\n  S  npiq_seq_block, one block                  {c['S']:8d}")
    print(f"  O  npiq_out_block, one block                  {c['O']:8d}")
    print(f"  R  npiq_render, S, O and each A fixed         {c['R']:8d}")
    print(f"  sum of (K - A) over the {c['voices']} voices          {c['frames']:8d}")
    print(f"\nestimate: R + sum (K - A) = {total} cycles/block = {per:.1f} cycles/frame; "
          f"{' + '.join(LINES)} = {lim}")
    print(f"with the x{factor} uncertainty factor: {per * factor:.1f} cycles/frame = {100.0 * per * factor / lim:.0f} %")
    if per * factor <= lim:
        print("within the lines (x%d)" % factor)
    else:
        print("FAIL over the lines")
        ok = False

    try:
        p, _, _ = tc.per_block_cost(funcs, "npiq_render", bounds(a.probe_trips), {
            t.split("=")[0]: int(t.split("=")[1]) for t in a.trips}, dict(
            c["fixed"], npiq_kit_hit=0, npiq_kit_choke=0))
    except tc.CostError as e:
        print(f"FAIL probe: {e}")
        return 1
    ceiling = budget["NPIQ_CYC_CEILING"]
    pp = p / a.block
    print(f"\nprobe mode (loops bounded: {a.probe_trips}, the instrument's code counted once): {p} cycles/block = "
          f"{pp:.1f} cycles/frame; x{factor} = {100.0 * pp * factor / ceiling:.1f} % of the {ceiling}-cycle ceiling")
    if pp * factor > ceiling:
        print("FAIL probe over the ceiling")
        ok = False
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
