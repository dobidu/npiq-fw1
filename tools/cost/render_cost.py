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
#
# The FM TRACK (plan 04-03; docs/BUDGETS.md "FM in the render"). The engine's FM code is out of line, one loop a
# function (core/engine.c), so in R its calls (fm_begin, fm_live, fm_chunk) are fixed at 0, and the FM part
# is composed on its own from the engine's constants (core/engine.h, core/voice/fm.h: read here, never retyped):
#
#   OF, OD   off_find (PENDING), off_drop (PENDING - 1), a call
#   OU       fm_offs_until a call: PENDING + 1 rounds, PENDING scans each; off_drop fixed
#   SN       fm_seq_note's costliest path (OU, OF, OD fixed)
#   CH       fm_chunk for one chunk: live notes (LIVE_MAX), the event scan (NPIQ_ENGINE_EV_MAX, SN at most SEQ_MAX
#            times), gates counting down (PENDING), the mix (block); npiq_fm_render fixed at 0
#   PREP     npiq_fm_prepare (the band cap's table: 4 operators, 17 steps, the graph's edges)
#   BEGIN    fm_begin's costliest path: npiq_fm_set_patch (PREP, V voices) or a panic's npiq_fm_all_off
#   LIVE     fm_live (a key's FM note into the chunk's list), LIVE_MAX + 1 calls a block (the last one full)
#   P        the pool, V = NPIQ_ENGINE_FM_VOICES sounding, E = NPIQ_FM_EV_MAX events (tools/cost/fm_cost.py)
#
# FM = P + CH + BEGIN + LIVE. The pool is checked against FM_POOL_WAIVER (below); the engine's FM code against
# FM_GLUE_MAX. NPIQ_CYC_FM is over in both (the line is decided at the M0 calibration).
import argparse
import importlib.util
import os
import subprocess
import sys

_here = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("target_cost", os.path.join(_here, "target_cost.py"))
tc = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(tc)
_spec = importlib.util.spec_from_file_location("fm_cost", os.path.join(_here, "fm_cost.py"))
fmc = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(fmc)
_spec = importlib.util.spec_from_file_location("check_budget_doc", os.path.join(_here, "check_budget_doc.py"))
cbd = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(cbd)

# The FM pool at V = 2, 12 events a block, x2: 846.8 cycles/frame against NPIQ_CYC_FM 230. Carlos, 2026-12-18 (04-02
# Task 5): the line stays at 230 until the M0 x2 calibration, V = 2 provisional, the risk recorded. The check fails
# if the pool grows past this figure.
FM_POOL_WAIVER = 846.8
# The engine's FM code (fm_chunk + fm_begin + fm_live), x2, cycles/frame: the figure measured when it went in (04-03 Task 2),
# taken to the 04-03 checkpoint (provisional until Carlos decides there). The check fails if it grows past it.
FM_GLUE_MAX = 145.6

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
    fixed.update(fm_chunk=0, fm_begin=0, fm_live=0)   # the FM TRACK: composed on its own (fm_part)
    r, rows, classes = tc.per_block_cost(funcs, "npiq_render", bounds(a.render_trips), trips, fixed, cb)
    frames = sum((k_of[f] - a_of[f]) * n for f, n in kinds.items())
    return dict(S=s, O=o, K=k_of, A=a_of, KIT=kit, R=r, frames=frames, fixed=fixed, voices=voices,
                kinds=kinds), rows, classes


def engine_constants(core):
    """The engine's FM constants, from its headers (never a second literal)."""
    paths = []
    for d, _, fs in os.walk(core):
        paths += [os.path.join(d, f) for f in sorted(fs) if f.endswith(".h")]
    raw = cbd.read_defines(sorted(paths))
    names = ["NPIQ_ENGINE_FM_VOICES", "NPIQ_ENGINE_FM_PENDING", "NPIQ_ENGINE_FM_SEQ_MAX", "NPIQ_ENGINE_FM_LIVE_MAX",
             "NPIQ_ENGINE_EV_MAX", "NPIQ_FM_EV_MAX", "NPIQ_FM_OPS", "NPIQ_FM_BAND_STEPS"]
    return {n: cbd.evaluate(n, raw) for n in names}


def fm_part(funcs, k, block):
    v, pend, ops = k["NPIQ_ENGINE_FM_VOICES"], k["NPIQ_ENGINE_FM_PENDING"], k["NPIQ_FM_OPS"]
    steps = k["NPIQ_FM_BAND_STEPS"] + 1
    edges = ops * (ops - 1) // 2
    c = {}
    c["OF"] = fmc.one(funcs, "off_find", ["%d" % pend])
    c["OD"] = fmc.one(funcs, "off_drop", ["%d" % (pend - 1)])
    c["OU"] = fmc.one(funcs, "fm_offs_until", ["%d" % (pend + 1), "@%d" % (pend * (pend + 1))], {"off_drop": c["OD"]})
    helpers = {"fm_offs_until": c["OU"], "off_find": c["OF"], "off_drop": c["OD"]}
    c["SN"] = fmc.path(funcs, "fm_seq_note", helpers)
    c["CH"] = tc.per_block_cost(
        funcs, "fm_chunk",
        ["%d" % k["NPIQ_ENGINE_FM_LIVE_MAX"], "%d" % k["NPIQ_ENGINE_EV_MAX"], "%d" % pend, "%d" % block], {},
        dict(helpers, fm_seq_note=c["SN"], npiq_fm_render=0), {"fm_seq_note": k["NPIQ_ENGINE_FM_SEQ_MAX"]})[0]
    # npiq_fm_prepare: the operators, then the band table's steps, each with the graph (3 copies of its two loops
    # in the disassembly, each counted whole: operators x steps, edges x steps)
    c["PREP"] = fmc.one(funcs, "npiq_fm_prepare", ["%d" % ops, "%d" % steps] +
                        ["@%d" % (ops * steps), "@%d" % (edges * steps)] * 3)
    pm = fmc.path(funcs, "npiq_pmod_set")
    kill = fmc.path(funcs, "npiq_fm_voice_kill")
    c["OFF"] = fmc.one(funcs, "npiq_fm_all_off", ["%d" % v], {"npiq_fm_voice_kill": kill})
    c["SET"] = fmc.one(funcs, "npiq_fm_set_patch", ["%d" % v, "%d" % v],
                       {"npiq_fm_prepare": c["PREP"], "npiq_pmod_set": pm, "npiq_fm_all_off": c["OFF"],
                        "npiq_fm_voice_kill": kill})
    c["BEGIN"] = fmc.path(funcs, "fm_begin", {"npiq_fm_set_patch": c["SET"], "npiq_fm_all_off": c["OFF"]})
    c["LIVE"] = (k["NPIQ_ENGINE_FM_LIVE_MAX"] + 1) * fmc.path(funcs, "fm_live")
    c["P"] = fmc.compose(funcs, block, k["NPIQ_FM_EV_MAX"], v)["P"][k["NPIQ_FM_EV_MAX"]]
    return c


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
    ap.add_argument("--core", default="core", help="where the engine's headers are (the FM constants)")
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

    try:
        k = engine_constants(a.core)
        f = fm_part(funcs, k, a.block)
    except (tc.CostError, KeyError, ValueError) as e:
        print(f"FAIL FM part: {e}")
        return 1
    lim = budget["NPIQ_CYC_FM"]
    v, ev = k["NPIQ_ENGINE_FM_VOICES"], k["NPIQ_FM_EV_MAX"]
    print(f"\nthe FM TRACK, one block of {a.block} (V = {v}, {ev} events; constants from {a.core}/):")
    print(f"  OF    off_find, a call                                {f['OF']:8d}")
    print(f"  OD    off_drop, a call                                {f['OD']:8d}")
    print(f"  OU    fm_offs_until, a call                           {f['OU']:8d}")
    print(f"  SN    fm_seq_note, a call                             {f['SN']:8d}")
    print(f"  CH    fm_chunk, a chunk (live {k['NPIQ_ENGINE_FM_LIVE_MAX']}, steps and bounces "
          f"{k['NPIQ_ENGINE_FM_SEQ_MAX']}, gates {k['NPIQ_ENGINE_FM_PENDING']}) {f['CH']:8d}")
    print(f"  PREP  npiq_fm_prepare                                 {f['PREP']:8d}")
    print(f"  SET   npiq_fm_set_patch (PREP, {v} voices)               {f['SET']:8d}")
    print(f"  BEGIN fm_begin, costliest path (a patch change)       {f['BEGIN']:8d}")
    print(f"  LIVE  fm_live x {k['NPIQ_ENGINE_FM_LIVE_MAX'] + 1}                                    {f['LIVE']:8d}")
    print(f"  P     the pool (tools/cost/fm_cost.py)                {f['P']:8d}")
    pool = f["P"] / a.block * factor
    glue = (f["CH"] + f["BEGIN"] + f["LIVE"]) / a.block * factor
    print(f"pool:            {pool:7.1f} cycles/frame x{factor}; waiver {FM_POOL_WAIVER} (Carlos 2026-12-18)")
    print(f"engine FM code:  {glue:7.1f} cycles/frame x{factor} (CH + BEGIN + LIVE); "
          f"of which a patch change {f['BEGIN'] / a.block * factor:.1f}; "
          f"recorded {FM_GLUE_MAX if FM_GLUE_MAX is not None else 'none yet'}")
    print(f"FM TRACK:        {pool + glue:7.1f} cycles/frame x{factor} = {100.0 * (pool + glue) / lim:.0f} % of "
          f"NPIQ_CYC_FM ({lim}): over line, decided at M0 (Carlos 2026-12-18)")
    if pool > FM_POOL_WAIVER + 0.05:
        print(f"FAIL the FM pool grew past its waiver ({pool:.1f} > {FM_POOL_WAIVER})")
        ok = False
    if FM_GLUE_MAX is None:
        print("FAIL FM_GLUE_MAX is not recorded")
        ok = False
    elif glue > FM_GLUE_MAX + 0.05:
        print(f"FAIL the engine's FM code grew past its recorded figure ({glue:.1f} > {FM_GLUE_MAX})")
        ok = False
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
