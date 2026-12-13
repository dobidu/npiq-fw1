#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - static cycle estimate of npiq_render in instrument mode for one block (plan 03-03, AC-6;
# docs/BUDGETS.md "The render, instrument mode"). A model, not a measurement, like target_cost.py, which it uses.
#
#   render_cost.py OBJDUMP ELF --seq-trips B,.. --clock-trips N --kit-trips B,.. --render-trips B,.. --probe-trips B,..
#                  [--trips FUNC=N ...] [--call-bound FUNC=N ...] [--budget core/budget.h] [--block 256]
#
# The render calls npiq_seq_block once a chunk, npiq_kit_render_add once a slice (the chunk cut at each event's
# offset) and npiq_kit_trigger once an event. Walking the render with its callees inside the event loop would
# count a whole chunk of KIT sound per slice; instead the parts are estimated on their own and composed:
#
#   S  npiq_seq_block for one block (--seq-trips, its own loop bounds, as make cost's sequencer line)
#   K  npiq_kit_render_add for one block, every voice on (--kit-trips, as make cost's KIT line)
#   A  npiq_kit_render_add with no frames: what one call costs before any sound (the same bounds, frame loops 0)
#   O  npiq_out_block for one block's 2 x block samples (its one loop)
#   R  npiq_render with its own loop bounds (--render-trips), npiq_seq_block fixed at S a call,
#      npiq_kit_render_add at A a call and npiq_out_block at O; npiq_kit_trigger walked as it is. Calls made
#      only for the KIT's events are bounded per call site with --call-bound (NPIQ_ENGINE_KIT_EV_MAX)
#
# One block = R + (K - A): every slice pays A, and the frames of all the slices together are at most one chunk,
# which costs K - A beyond its first call. The sum, divided by the block, times the uncertainty factor, must fit
# NPIQ_CYC_SEQ + NPIQ_CYC_KIT + NPIQ_CYC_MIX + NPIQ_CYC_LIMITER (the lines this path stands for now).
#
# The probe (the 02-01 test signal) is estimated on the same function with --probe-trips (its loop over the block,
# the instrument loops 0) against NPIQ_CYC_CEILING, as the old per-frame line was.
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


def zero_frames(kit_trips):
    """The KIT's bounds with every frame loop at 0: the chunk loop (the first) stays."""
    return kit_trips[:1] + ["0"] * (len(kit_trips) - 1)


def compose(funcs, a):
    trips = {}
    for t in a.trips:
        f, n = t.split("=")
        trips[f] = int(n)
    seq_trips = dict(trips, npiq_clock_advance=a.clock_trips)
    kit = bounds(a.kit_trips)
    s, _, _ = tc.per_block_cost(funcs, "npiq_seq_block", bounds(a.seq_trips), seq_trips)
    k, _, _ = tc.per_block_cost(funcs, "npiq_kit_render_add", kit, trips)
    a0, _, _ = tc.per_block_cost(funcs, "npiq_kit_render_add", zero_frames(kit), trips)
    o, _, _ = tc.per_block_cost(funcs, "npiq_out_block", ["%d" % (2 * a.block)], trips)
    fixed = {"npiq_seq_block": s, "npiq_kit_render_add": a0, "npiq_out_block": o}
    cb = {c.split("=")[0]: int(c.split("=")[1]) for c in a.call_bound}
    r, rows, classes = tc.per_block_cost(funcs, "npiq_render", bounds(a.render_trips), trips, fixed, cb)
    return s, k, a0, r, rows, classes


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("objdump")
    ap.add_argument("elf")
    ap.add_argument("--seq-trips", required=True)
    ap.add_argument("--clock-trips", type=int, required=True)
    ap.add_argument("--kit-trips", required=True)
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
    print("npiq static cycle estimate of npiq_render, instrument mode (model, not a measurement)")
    print(f"elf      {a.elf}  sha256 {tc.sha256(a.elf)}")
    try:
        s, k, a0, r, rows, classes = compose(funcs, a)
    except tc.CostError as e:
        print(f"FAIL {e}")
        return 1
    print(f"\nnpiq_render for one block of {a.block} frames (loops bounded: {a.render_trips}):")
    print(f"  {'function / loop':56s} {'insns':>6s} {'own':>6s} {'total':>7s}")
    for depth, name, n, own, tot in rows:
        print(f"  {'  ' * depth + name:56s} {n:6d} {own:6d} {tot if tot is not None else '':>7}")
    print("  by class: " + ", ".join(f"{c} {v}" for c, v in sorted(classes.items(), key=lambda kv: -kv[1])))
    total = r + (k - a0)
    lim = sum(budget[x] for x in LINES)
    per = total / a.block
    print(f"\n  S  npiq_seq_block, one block                 {s:8d}")
    print(f"  K  npiq_kit_render_add, one block            {k:8d}")
    print(f"  A  npiq_kit_render_add, a call, no frames    {a0:8d}")
    print(f"  R  npiq_render, S and A fixed a call         {r:8d}")
    print(f"\nestimate: R + (K - A) = {total} cycles/block = {per:.1f} cycles/frame; "
          f"{' + '.join(LINES)} = {lim}")
    print(f"with the x{factor} uncertainty factor: {per * factor:.1f} cycles/frame = {100.0 * per * factor / lim:.0f} %")
    ok = per * factor <= lim
    print("within the lines (x%d)" % factor if ok else "FAIL over the lines")

    try:
        p, _, _ = tc.per_block_cost(funcs, "npiq_render", bounds(a.probe_trips), {
            t.split("=")[0]: int(t.split("=")[1]) for t in a.trips}, {
            "npiq_seq_block": s, "npiq_kit_render_add": a0, "npiq_kit_trigger": 0, "npiq_out_block": 0})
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
