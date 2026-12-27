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
import re
import subprocess
import sys

_here = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("target_cost", os.path.join(_here, "target_cost.py"))
tc = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(tc)
_spec = importlib.util.spec_from_file_location("fm_cost", os.path.join(_here, "fm_cost.py"))
fmc = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(fmc)
_spec = importlib.util.spec_from_file_location("cloud_cost", os.path.join(_here, "cloud_cost.py"))
clc = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(clc)
_spec = importlib.util.spec_from_file_location("check_budget_doc", os.path.join(_here, "check_budget_doc.py"))
cbd = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(cbd)

# The FM pool at V = 2, 12 events a block, x2: 846.8 cycles/frame against NPIQ_CYC_FM 230. Carlos, 2026-12-18 (04-02
# Task 5): the line stays at 230 until the M0 x2 calibration, V = 2 provisional, the risk recorded. The check fails
# if the pool grows past this figure. 846.8 -> 848.6 at the 04-07 checkpoint (Carlos, 2026-12-19): the RICOCHET
# rise's cents and the MIDI 0..127 clamp in each note-on.
FM_POOL_WAIVER = 848.6
# The engine's FM code (fm_chunk + fm_begin + fm_live), x2, cycles/frame: the figure measured when it went in (04-03 Task 2),
# accepted at the 04-03 checkpoint (Carlos, 2026-12-18). The check fails if it grows past it.
# the sound blocks' words (plan 04-08): sizeof(npiq_fm_sound) / 4 and sizeof(npiq_cloud_sound) / 4, asserted in
# core/seq/pattern.h (76 and 52 bytes)
FM_SOUND_WORDS = 19
CLOUD_SOUND_WORDS = 13
# 142.3 -> 143.5 at the 04-08 checkpoint (Carlos, 2026-12-19): the sound block's per-call compare (sound_take)
FM_GLUE_MAX = 143.5
# The engine's CLOUD code (cloud_chunk + cloud_begin + route_live + the pools_* dispatch), x2, cycles/frame: the
# figure measured when it went in (plan 04-06 Task 1), accepted at the 04-06 checkpoint (Carlos, 2026-12-19). The
# check fails if it grows past it. 84.0 -> 87.9 at the 04-07 checkpoint (Carlos, 2026-12-19): the PITCH block's
# compare and apply and the voices' pitch words. 87.9 -> 89.5 at the 04-08 checkpoint (Carlos, 2026-12-19): the sound
# block's per-call compare (sound_take).
CLOUD_GLUE_MAX = 89.5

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
    # the FM and CLOUD TRACKS: composed on their own (route_part)
    fixed.update(pools_chunk=0, pools_begin=0, pools_live=0, pools_words=0)
    # the mix bus (plan 05-01): composed on its own against NPIQ_CYC_MIX (mix_part)
    fixed.update(signal_take=0, bus_chunk=0)
    # WEAR (plan 05-02): composed on its own against NPIQ_CYC_WEAR (wear_part)
    fixed.update(wear_take=0)
    # the FX (plan 05-03): composed on their own against NPIQ_CYC_ECHO and NPIQ_CYC_REVERB (fx_part)
    fixed.update(fx_take=0)
    # PUMP (plan 05-04): composed on its own against NPIQ_CYC_PUMP (pump_part)
    fixed.update(pump_take=0, npiq_pump_panic=0, npiq_pump_word=0)
    # the TAPE (plan 06-01): composed on its own against NPIQ_CYC_TAPE (tape_part)
    fixed.update(npiq_tape_begin=0)
    # the MIDI tap (plan 07-03): its own part (midi_part), reported against the reserve
    fixed.update(midi_tap_chunk=0)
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
             "NPIQ_ENGINE_EV_MAX", "NPIQ_FM_EV_MAX", "NPIQ_FM_OPS", "NPIQ_FM_BAND_STEPS",
             "NPIQ_ENGINE_CLOUD_VOICES", "NPIQ_ENGINE_CLOUD_PENDING", "NPIQ_ENGINE_CLOUD_SEQ_MAX",
             "NPIQ_ENGINE_CLOUD_LIVE_MAX", "NPIQ_CLOUD_OSC_MAX", "NPIQ_MIX_RAMP", "NPIQ_MIX_TRACKS",
             "NPIQ_ENGINE_CHUNK", "NPIQ_SCOPE_DECIM"]
    return {n: cbd.evaluate(n, raw) for n in names}


def route_common(funcs, k, block, pre, render):
    """The shared routing (core/engine.c, plan 04-06) for one TRACK: its parts, with the TRACK's own bounds (pre =
    "FM" or "CLOUD": NPIQ_ENGINE_<pre>_PENDING, _SEQ_MAX, _LIVE_MAX) and its chunk function (render fixed at 0)."""
    pend, seq, live = (k["NPIQ_ENGINE_%s_%s" % (pre, x)] for x in ("PENDING", "SEQ_MAX", "LIVE_MAX"))
    c = {}
    c["OF"] = fmc.one(funcs, "off_find", ["%d" % pend])
    c["OD"] = fmc.one(funcs, "off_drop", ["%d" % (pend - 1)])
    c["OU"] = fmc.one(funcs, "route_offs_until", ["%d" % (pend + 1), "@%d" % (pend * (pend + 1))],
                      {"off_drop": c["OD"]})
    helpers = {"route_offs_until": c["OU"], "off_find": c["OF"], "off_drop": c["OD"]}
    c["SN"] = fmc.path(funcs, "route_seq_note", helpers)
    c["RC"] = tc.per_block_cost(
        funcs, "route_chunk", ["%d" % live, "%d" % k["NPIQ_ENGINE_EV_MAX"], "%d" % pend], {},
        dict(helpers, route_seq_note=c["SN"]), {"route_seq_note": seq})[0]
    chunk = "fm_chunk" if pre == "FM" else "cloud_chunk"
    # the pool's sound onto the bus (npiq_mix_mono, plan 05-01) is the mix's: counted in mix_part
    c["CH"] = fmc.path(funcs, chunk, {"route_chunk": c["RC"], "npiq_mix_mono": 0, render: 0, "npiq_pump_duck": 0})
    c["LIVE"] = (live + 1) * fmc.path(funcs, "route_live")
    return c


def mix_part(funcs, k, block):
    """The mix bus (plan 05-01, docs/MIX.md "Cost"), one block, at its worst: a changed block on every TRACK and
    the send buses cleared in the same call (signal_take: the compares and copies unrolled, no loop of its own;
    npiq_mix_set x TRACKS; sends_clear, its own function, one loop of NPIQ_ENGINE_CHUNK); the KIT's stereo pass and each pool's mono pass with a ramp
    of NPIQ_MIX_RAMP samples and every send on for the whole block (the ramp loop counted whole, the sends loop for
    the block, the no-sends loop 0: exclusive with it and cheaper)."""
    ramp, chunk, tracks = k["NPIQ_MIX_RAMP"], k["NPIQ_ENGINE_CHUNK"], k["NPIQ_MIX_TRACKS"]
    c = {}
    c["SET"] = fmc.one(funcs, "npiq_mix_set", [])
    c["SENDS"] = fmc.one(funcs, "npiq_mix_sends", [])
    c["CLEAR"] = fmc.one(funcs, "sends_clear", ["%d" % chunk])
    c["TAKE"] = fmc.path(funcs, "signal_take",
                         {"npiq_mix_set": c["SET"], "npiq_mix_sends": c["SENDS"], "sends_clear": c["CLEAR"]})
    c["ST"] = fmc.one(funcs, "npiq_mix_stereo", ["@%d" % ramp, "%d" % block, "0"])
    c["MO"] = fmc.one(funcs, "npiq_mix_mono", ["@%d" % ramp, "%d" % block, "0"])
    # bus_chunk's own code (the calls to the KIT's pass, the pools and the limiter, each counted on its own line)
    c["BUS"] = fmc.path(funcs, "bus_chunk", {"npiq_mix_stereo": 0, "pools_chunk": 0, "npiq_limit": 0,
                                             "npiq_wear_run": 0, "npiq_fx_run": 0, "npiq_pump_begin": 0,
                                             "npiq_pump_duck": 0, "npiq_pump_end": 0, "pump_live0": 0,
                                             "scope_tap": 0,    # (the scope tap: its own line, plan 05-05)
                                             # the TAPE (plan 06-01): its own line (tape_part); npiq_mix_skip is
                                             # exclusive with TRACK 4's npiq_mix_mono, counted in MO, and cheaper
                                             "npiq_tape_play": 0, "npiq_tape_rec": 0, "npiq_mix_skip": 0,
                                             # the TAPE's source usb (plan 07-04): in tape_part too
                                             "npiq_tape_monitor": 0, "npiq_tape_rec_src": 0,
                                             "npiq_mix_mono": 0})   # (TRACK 4's mono pass: in MO)
    c["MIX"] = c["TAKE"] + c["BUS"] + c["ST"] + (tracks - 1) * c["MO"]
    c["tracks"] = tracks
    # the master limiter at its worst: every frame over the threshold (its one loop: the block's frames; the attack's
    # division taken every frame)
    c["LIM"] = fmc.one(funcs, "npiq_limit", ["%d" % block])
    return c


WEAR_STAGES = (("SAT", "wear_sat", 1), ("RATE", "wear_rate", 1), ("BITS", "wear_bits", 2), ("WOW", "wear_wow", 1),
               ("NOISE", "wear_noise", 1), ("COMP", "wear_comp", 1))


def wear_part(funcs, block, tick=32):
    """WEAR (plan 05-02, docs/WEAR.md "Cost"), one block, at its worst: every stage on at 100 %, its ramps running,
    a crackle every tick, a changed master block taken at the call's start. A block not aligned to the tick is cut into
    block / tick + 1 runs, each with a tick: each stage's function is called once a run (its per-call cost that many
    times) over the block's frames (or samples: the entry and the bits loop over both channels); the tick with every
    stage's control on every run, and the wow's ring zeroed once (a turn-on: 128 words; the targets change only at a
    call's start, so a stage turns on at most once a block). One line per stage, so the
    checkpoint can choose cuts with numbers (audit S1)."""
    runs = block // tick + 1
    c = {}
    stage_fns = {fn: 0 for _, fn, _ in WEAR_STAGES}
    stage_fns.update(wear_entry=0, wear_tick=0)
    c["RUN"] = fmc.one(funcs, "npiq_wear_run", ["%d" % runs], fixed=stage_fns)
    # npiq_wear_set: one loop over the 6 stages, which clang lays out as 5 overlapping loops; each bounded as a
    # whole 6 ("@6": no instruction counted more than 6 times)
    set_loops = len(tc.loops_of("npiq_wear_set", funcs["npiq_wear_set"]))
    c["TAKE"] = fmc.path(funcs, "wear_take", {"npiq_wear_set": fmc.one(funcs, "npiq_wear_set", ["@6"] * set_loops)})
    # wear_tick: the ring's zeroing (the shortest loop: a store and a step, 128 words) and the stages' loop (6)
    loops = tc.loops_of("wear_tick", funcs["wear_tick"])
    if len(loops) != 2:
        raise tc.CostError(f"wear_tick: {len(loops)} loops, the model expects 2 (the ring's zeroing, the stages)")
    short = min(range(2), key=lambda i: loops[i][1] - loops[i][0])
    # the targets change only at a call's start, so a stage turns on at most once a call: the ring is zeroed at most
    # once a block, the rest of the tick runs every run
    c["TICK1"] = fmc.one(funcs, "wear_tick", ["0" if i == short else "6" for i in range(2)])
    c["ZERO"] = fmc.one(funcs, "wear_tick", ["128" if i == short else "6" for i in range(2)]) - c["TICK1"]
    c["TICK"] = runs * c["TICK1"] + c["ZERO"]
    a0, a1 = fmc.lin(funcs, "wear_entry")
    c["ENTRY"] = runs * a0 + 2 * block * a1
    for key, fn, per in WEAR_STAGES:
        a0, a1 = fmc.lin(funcs, fn)
        c[key] = runs * a0 + per * block * a1
    c["WEAR"] = c["RUN"] + c["TAKE"] + c["TICK"] + c["ENTRY"] + sum(c[k] for k, _, _ in WEAR_STAGES)
    c["runs"] = runs
    return c


def fx_part(funcs, block, tick=32):
    """The FX (plan 05-03, docs/FX.md "Cost"), one block, at its worst: both effects running with their inputs open
    (echo: feedback 120 %, the time gliding, the wow on; reverb: decay 8 s, damp on), a changed FX block taken at the
    call's start (the reverb's gains recomputed once), the lines' clearing counted once a block (a clearing tick runs
    nothing else, so it is cheaper than a running one; counted on top all the same). A block not aligned to the tick
    is cut into block / tick + 1 runs, each with a tick; the half-rate samples are block / 2 + 1 at most.
    npiq_reverb_run's disassembly has one loop (the samples) and ten back-branches from the clamps' out-of-line blocks,
    each taken at most once a sample (bounded 1 inside the loop)."""
    runs = block // tick + 1
    half = block // 2 + 1
    c = {}
    c["TAKE"] = fmc.path(funcs, "fx_take")
    c["RUN"] = fmc.one(funcs, "npiq_fx_run", ["%d" % runs], fixed={"fx_frames": 0, "fx_tick": 0})
    c["TICK"] = runs * fmc.path(funcs, "fx_tick", {"npiq_reverb_decay": 0, "fx_clear": 0})
    c["DECAY"] = fmc.path(funcs, "npiq_reverb_decay")
    c["CLEAR"] = fmc.one(funcs, "fx_clear", ["32"])
    c["FRAMES"] = runs * fmc.one(funcs, "fx_frames", ["0"], fixed={"fx_down": 0, "fx_up": 0, "npiq_echo_run": 0,
                                                                     "npiq_reverb_run": 0})
    a0, a1 = fmc.lin(funcs, "fx_down")
    c["DOWN"] = runs * a0 + block * a1
    a0, a1 = fmc.lin(funcs, "fx_up")
    c["UP"] = runs * a0 + block * a1
    a0, a1 = fmc.lin(funcs, "npiq_echo_run")
    c["ECHO"] = runs * a0 + half * a1
    nl = len(tc.loops_of("npiq_reverb_run", funcs["npiq_reverb_run"]))
    r0 = fmc.one(funcs, "npiq_reverb_run", ["0"] + ["1"] * (nl - 1))
    r1 = fmc.one(funcs, "npiq_reverb_run", ["1"] + ["1"] * (nl - 1))
    c["REVERB"] = runs * r0 + half * (r1 - r0)
    shared = c["TAKE"] + c["RUN"] + c["TICK"] + c["CLEAR"] + c["FRAMES"] + c["DOWN"] + c["UP"]
    # the shared parts split evenly: each effect has its own decimator and the interpolators carry both returns
    c["E"] = c["ECHO"] + shared / 2.0
    c["R"] = c["REVERB"] + c["DECAY"] + shared / 2.0
    c["FX"] = c["E"] + c["R"]
    c["runs"] = runs
    return c


def trigger_cost(funcs, name):
    """The cost of the straight run of instructions around a function's one float division, between the branch before
    it and the next branch (or branch target): a block taken only on some loop trips."""
    insns = funcs[name]
    divs = [i for i, (_, t) in enumerate(insns) if tc.classify(t)[0] == "fdiv"]
    if len(divs) != 1:
        raise tc.CostError(f"{name}: {len(divs)} float divisions, the model expects 1 (the attack's step)")
    targets = set()
    for _, t in insns:
        m = re.search(r"goto -?\d+ <[^:>]*: ([0-9a-f]+) >", t)
        if m:
            targets.add(int(m.group(1), 16))
    lo = divs[0]
    while lo > 0 and "goto" not in insns[lo - 1][1] and insns[lo][0] not in targets:
        lo -= 1
    hi = divs[0]
    while hi + 1 < len(insns) and "goto" not in insns[hi + 1][1] and insns[hi + 1][0] not in targets:
        hi += 1
    return sum(tc.insn_cost(t)[1] for _, t in insns[lo:hi + 1])


def pump_part(funcs, k, block):
    """PUMP (plan 05-04, docs/PUMP.md "Cost"), one block, at its worst: a changed PUMP block and changed amounts taken
    at the call's start (npiq_pump_set, npiq_pump_targets, a manual hit), NPIQ_ENGINE_EV_MAX key events in the chunk,
    the FM and CLOUD live lists scanned (NPIQ_ENGINE_FM_LIVE_MAX + NPIQ_ENGINE_CLOUD_LIVE_MAX entries),
    NPIQ_MIX_TRACKS - 1 TRACKS ducked (the key's own TRACK never is: the FM or CLOUD key ducks the KIT, stereo, the
    other pool and, since plan 06-01, the TAPE; the walk's longest path is the stereo one, counted for each) with the ramps running, walk's loop at
    its longest path every sample but its key-event block (trigger_cost) only on the event samples, the UI word and a
    panic's fall counted on top.
    npiq_pump_begin's disassembly has three loops in header order: the mask's 8 words (its back-branch encloses the
    rest of the function's body, so it is bounded whole, @8), the events (@NPIQ_ENGINE_EV_MAX) and the TRACKS' unrolled
    test (a forward jump laid out as a back-branch: @1)."""
    ev, chunk = k["NPIQ_ENGINE_EV_MAX"], k["NPIQ_ENGINE_CHUNK"]
    live = k["NPIQ_ENGINE_FM_LIVE_MAX"] + k["NPIQ_ENGINE_CLOUD_LIVE_MAX"]
    if block > chunk:
        raise tc.CostError(f"pump_part models one chunk a block ({block} > NPIQ_ENGINE_CHUNK {chunk})")
    c = {}
    c["TAKE"] = fmc.path(funcs, "pump_take")
    nl = len(tc.loops_of("npiq_pump_begin", funcs["npiq_pump_begin"]))
    if nl != 3:
        raise tc.CostError(f"npiq_pump_begin: {nl} loops, the model expects 3 (mask, events, TRACKS)")
    c["BEGIN"] = fmc.one(funcs, "npiq_pump_begin", ["@8", "@%d" % ev, "@1"])
    c["LIVE0"] = fmc.one(funcs, "pump_live0", ["%d" % live])
    # walk's loop at its longest path has the key event's attack step (a division) every sample; at most
    # min(NPIQ_ENGINE_EV_MAX, block) samples carry one, so that block is counted that many times and the rest of the
    # loop every sample (the block: the straight run around walk's one float division, between two branches)
    a0, a1 = fmc.lin(funcs, "walk")
    c["TRIG"] = trigger_cost(funcs, "walk")
    trig = min(ev, block)
    ducked = k["NPIQ_MIX_TRACKS"] - 1      # every TRACK but the key's own (3 since the TAPE, plan 06-01)
    c["WALK"] = ducked * (a0 + block * (a1 - c["TRIG"]) + trig * c["TRIG"])
    c["DUCK"] = ducked * fmc.path(funcs, "npiq_pump_duck", {"walk": 0}) + fmc.path(funcs, "npiq_pump_end", {"walk": 0})
    c["ducked"] = ducked
    c["WORD"] = fmc.path(funcs, "npiq_pump_word")
    c["PANIC"] = fmc.path(funcs, "npiq_pump_panic")
    c["trig"] = trig
    c["PUMP"] = c["TAKE"] + c["BEGIN"] + c["LIVE0"] + c["WALK"] + c["DUCK"] + c["WORD"] + c["PANIC"]
    return c


def iter_path(funcs, name, head, end, longest=True):
    """Cycles of the costliest (longest=True) or cheapest path through one iteration of the loop [head, end] of a
    function: from the header, a backward branch or a jump out of the range ends the path (the next iteration, or
    the loop's exit). A call costs 0 here: the caller counts its callees on their own."""
    ins = [(a, t) for a, t in funcs[name] if head <= a <= end]
    addrs = [a for a, _ in ins]
    idx = {a: i for i, a in enumerate(addrs)}
    cond = getattr(funcs, "cond", {}).get(name, set())
    best = {}
    for i in range(len(ins) - 1, -1, -1):
        a, t = ins[i]
        tt = t.strip()
        c = tc.insn_cost(t)[1]
        nxt = [addrs[i + 1]] if i + 1 < len(ins) else []
        is_cond = a in cond or tt.startswith("if")
        m = tc.TARGET.search(tt)
        if re.search(r"\bgoto\b", tt) and not tt.startswith("call"):
            tg = int(m.group(2), 16) if m and m.group(1) == name else None
            s = ([tg] if tg is not None and tg > a and tg in idx else []) + (nxt if is_cond else [])
        elif tc.classify(t)[0] == "return":
            s = nxt if is_cond else []
        else:
            s = nxt
        pick = max if longest else min
        best[a] = c + pick((best[b] for b in s), default=0)
    return best[head]


# plan 06-02: tape_slice at most 5 a chunk (06-02-AUDIT A2: a slice only with no crossfade running, so one every
# NPIQ_TAPE_XF half-rate samples: 4 in a chunk's 128, plus the loop start's sample)
TAPE_EVENTS = (("tape_loop_start", 1), ("tape_first_end", 1), ("tape_erase_now", 2), ("tape_slice", 5),
               ("tape_glitch", 1))
# plan 06-03: the gesture step, out of line, at every half-rate sample while a gesture sounds (the worst case)
TAPE_STEP = "tape_glitch_step"


def tape_scan_loop(funcs, name, a, b, loops):
    """1 if the loop [a, b] of name is a TRACK 4 event scan (plan 06-02: tape_due, inlined twice, and the quiet
    return's skip count): no loop nested in it, a byte load (the event's TRACK) compared with NPIQ_TRACK_TAPE (3)."""
    if any((x, y) != (a, b) and a <= x and y <= b for x, y in loops):
        return False
    body = [t for x, t in funcs[name] if a <= x <= b]
    return any(re.search(r"[!=]= 3\)", t) for t in body) and any("b[" in t for t in body)


def tape_part(funcs, k, block):
    """The TAPE (plan 06-01, docs/TAPE.md "Cost"), one block, at its worst: armed, overdubbing, playing at 200 %, a
    block of settings and requests taken (npiq_tape_begin's costliest path). Each function's frame loop alternates a
    half-rate sample (even frame) and an odd frame: per block, block / 2 iterations at the loop's costliest path
    (the play: two heads read and crossfaded, the zone and the window, both heads moved, the interpolator; the
    record: the decimator, the ramps, the overdub's read-modify-write and the clamp) and block / 2 at its cheapest
    (the odd frame's store), plus the code around the loop whole (its bounds 0). The events of a block at most are
    out of line (NPIQ_NOINLINE) and counted once each (the erase: both its call sites): TAPE_EVENTS. The quiet
    settle's clearing loop (6 stores) is counted once. Plan 06-02: the TRACK 4 event scans (the quiet return's skip
    count; tape_due at each half-rate sample and at the chunk's end) share one cursor over the chunk's events, so
    they run at most NPIQ_ENGINE_EV_MAX iterations a chunk in all: SCAN, that many at the costliest scan's
    iteration (each path through one iteration is already in the frame loop's). The loops that only hold a scan
    (the landing's skip and held paths, joined by the compiler) run once a sample: counted in the frame loop's path.
    Plan 06-03: a gesture word taken once a call (tape_glitch, with the release it may call, in TAPE_EVENTS) and the
    gesture's step (TAPE_STEP: the flow head moved, the window's wrap) at every half-rate sample: GSTEP."""
    chunk = k["NPIQ_ENGINE_CHUNK"]
    if block > chunk:
        raise tc.CostError(f"tape_part models one chunk a block ({block} > NPIQ_ENGINE_CHUNK {chunk})")
    c = {}
    c["BEGIN"] = fmc.path(funcs, "npiq_tape_begin")
    even, odd = (block + 1) // 2, block // 2
    for key, nm in (("PLAY", "npiq_tape_play"), ("REC", "npiq_tape_rec"), ("MONO", "tape_rec_mono")):
        loops = tc.loops_of(nm, funcs[nm])
        if not loops:
            raise tc.CostError(f"{nm}: no frame loop")
        h, e = min(x[0] for x in loops), max(x[1] for x in loops)
        zero = {f: 0 for f, _ in TAPE_EVENTS}
        zero[TAPE_STEP] = 0
        out = fmc.one(funcs, nm, ["0"] * len(loops), zero)
        hi, lo = iter_path(funcs, nm, h, e), iter_path(funcs, nm, h, e, longest=False)
        small = [x for x in loops if x[0] > h and x[1] - x[0] < (e - h) // 4]
        scans = [x for x in small if tape_scan_loop(funcs, nm, x[0], x[1], loops)]
        holds = [x for x in small if x not in scans and any(x[0] <= a and b <= x[1] for a, b in scans)]
        inner = [x for x in small if x not in scans and x not in holds]   # the quiet settle's clearing
        if nm == "npiq_tape_play" and (len(scans) != 3 or len(inner) != 1):
            raise tc.CostError(f"{nm}: {len(scans)} event scans and {len(inner)} other inner loops, the model "
                               "expects 3 (tape_due twice, the quiet skip count) and 1 (the quiet settle's clearing)")
        clr = sum(6 * iter_path(funcs, nm, a, b) for a, b in inner)
        c[key + "_SCAN"] = k["NPIQ_ENGINE_EV_MAX"] * max((iter_path(funcs, nm, a, b) for a, b in scans), default=0)
        c[key] = out + even * hi + odd * lo + clr + c[key + "_SCAN"]
        c[key + "_IT"] = (hi, lo)
    c["EVENTS"] = sum(n * fmc.path(funcs, f) for f, n in TAPE_EVENTS)
    c["GSTEP"] = even * fmc.path(funcs, TAPE_STEP)
    # plan 07-04, the source usb (docs/TAPE.md "Source"): the monitor (its one loop, the block's frames) on top of the
    # play, and the record's mono input (its loop, the block's frames) before the same body as the bus record
    # (tape_rec_mono, modelled as npiq_tape_rec above). The worst block takes the costlier of the two records
    for nm in ("npiq_tape_monitor", "npiq_tape_rec_src"):
        if len(tc.loops_of(nm, funcs[nm])) != 1:
            raise tc.CostError(f"{nm}: the model expects one loop (the block's frames)")
    c["MON"] = fmc.one(funcs, "npiq_tape_monitor", ["@%d" % block])
    c["SRC"] = fmc.one(funcs, "npiq_tape_rec_src", ["@%d" % block], {"tape_rec_mono": 0}) + c["MONO"]
    c["TAPE"] = c["BEGIN"] + c["PLAY"] + max(c["REC"], c["SRC"] + c["MON"]) + c["EVENTS"] + c["GSTEP"]
    return c


def scope_part(funcs, k, block):
    """The SIGNAL screen's scope tap (plan 05-05, docs/CORE.md "Scope"; D2, plan 05-07), one block: attached and on,
    two calls of scope_tap. The clean call (before WEAR) writes every frame of the chunk into the scratch; the worn
    call (after the limiter) compares every frame with its clean value, keeps the group's largest residual and writes
    one entry a group of NPIQ_SCOPE_DECIM. scope_tap has two loops, one a call, each over the chunk's frames: each
    call counted with its own loop at the block and the other at 0 (the sum does not depend on their order)."""
    chunk, decim = k["NPIQ_ENGINE_CHUNK"], k["NPIQ_SCOPE_DECIM"]
    if block > chunk:
        raise tc.CostError(f"scope_part models one chunk a block ({block} > NPIQ_ENGINE_CHUNK {chunk})")
    nl = len(tc.loops_of("scope_tap", funcs["scope_tap"]))
    if nl != 2:
        raise tc.CostError(f"scope_tap: {nl} loops, the model expects 2 (the clean frames, the worn frames)")
    n = (block + decim - 1) // decim
    c = {"n": n, "TAP0": fmc.one(funcs, "scope_tap", ["@%d" % block, "@0"]),
         "TAP1": fmc.one(funcs, "scope_tap", ["@0", "@%d" % block])}
    c["SCOPE"] = c["TAP0"] + c["TAP1"]
    return c


def midi_part(funcs, k, block):
    """The MIDI tap (plan 07-03, docs/CORE.md "MIDI tap"), one block of one chunk, at the engine's own event bounds:
    every KIT / TAPE event (NPIQ_ENGINE_EV_MAX), every FM and CLOUD event (NPIQ_FM_EV_MAX each) and one clock pulse
    (300 BPM: 367 frames a pulse, so at most one in a chunk of 256), each on a frame of its own (the outer loop runs
    once a distinct frame). midi_tap_chunk's two loops: the frames (outer) and the KIT / TAPE events (inner, all of them
    in the block); tap_pool: called only at a frame with one of its pool's events, at most once an event; the
    pulse's npiq_clock_samples_since at the start and after the pulse (the costliest path)."""
    chunk, ne, nf = k["NPIQ_ENGINE_CHUNK"], k["NPIQ_ENGINE_EV_MAX"], k["NPIQ_FM_EV_MAX"]
    if block > chunk:
        raise tc.CostError(f"midi_part models one chunk a block ({block} > NPIQ_ENGINE_CHUNK {chunk})")
    if len(tc.loops_of("midi_tap_chunk", funcs["midi_tap_chunk"])) != 2 or \
            len(tc.loops_of("tap_pool", funcs["tap_pool"])) != 1:
        raise tc.CostError("midi_tap_chunk / tap_pool: the model expects 2 loops and 1")
    frames = ne + 2 * nf + 1
    pool1 = fmc.one(funcs, "tap_pool", ["@1"])  # a call with one event (it is called only when there is one)
    since = fmc.path(funcs, "npiq_clock_samples_since")
    c = {"frames": frames}
    c["CHUNK"] = fmc.one(funcs, "midi_tap_chunk", ["@%d" % frames, "@%d" % ne],
                         {"tap_pool": 0, "npiq_clock_samples_since": 0}) + 2 * since   # (the first pulse's, the next's)
    c["POOL"] = 2 * nf * pool1                 # at most one call an event
    c["MIDI"] = c["CHUNK"] + c["POOL"]
    return c


def fm_part(funcs, k, block):
    v, ops = k["NPIQ_ENGINE_FM_VOICES"], k["NPIQ_FM_OPS"]
    steps = k["NPIQ_FM_BAND_STEPS"] + 1
    edges = ops * (ops - 1) // 2
    c = route_common(funcs, k, block, "FM", "npiq_fm_render")
    # npiq_fm_prepare: the operators, then the band table's steps, each with the graph (3 copies of its two loops
    # in the disassembly, each counted whole: operators x steps, edges x steps)
    c["PREP"] = fmc.one(funcs, "npiq_fm_prepare", ["%d" % ops, "%d" % steps] +
                        ["@%d" % (ops * steps), "@%d" % (edges * steps)] * 3)
    pm = fmc.path(funcs, "npiq_pmod_set")
    kill = fmc.path(funcs, "npiq_fm_voice_kill")
    c["OFF"] = fmc.one(funcs, "npiq_fm_all_off", ["%d" % v], {"npiq_fm_voice_kill": kill})
    # plan 04-07: the PITCH block's apply (V voices' npiq_pmod_set), inside a patch change or on its own; the per-call
    # compare (pitch_take) is on every path
    c["PA"] = fmc.one(funcs, "pitch_apply", ["%d" % v], {"npiq_pmod_set": pm})
    c["SET"] = fmc.one(funcs, "npiq_fm_set_patch", ["%d" % v],
                       {"npiq_fm_prepare": c["PREP"], "npiq_pmod_set": pm, "npiq_fm_all_off": c["OFF"],
                        "npiq_fm_voice_kill": kill, "pitch_apply": c["PA"]})
    c["TAKE"] = fmc.path(funcs, "pitch_take")
    # plan 04-08: the sound block's compare and copy (sound_take, its two loops over the block's words: 76 / 4,
    # sizeof asserted in core/seq/pattern.h), on every path, the copy counted taken
    c["STAKE"] = fmc.one(funcs, "sound_take", ["%d" % FM_SOUND_WORDS, "%d" % FM_SOUND_WORDS])
    c["BEGIN"] = fmc.path(funcs, "fm_begin", {"npiq_fm_set_patch": c["SET"], "npiq_fm_all_off": c["OFF"],
                                              "npiq_fm_set_pitch": fmc.path(funcs, "npiq_fm_set_pitch",
                                                                            {"pitch_apply": c["PA"]}),
                                              "pitch_take": c["TAKE"], "sound_take": c["STAKE"]})
    c["WORDS"] = fmc.path(funcs, "fm_words")   # its loop over the V voices is unrolled by the compiler
    c["P"] = fmc.compose(funcs, block, k["NPIQ_FM_EV_MAX"], v)["P"][k["NPIQ_FM_EV_MAX"]]
    return c


def cloud_part(funcs, k, block, core):
    """The CLOUD TRACK (plan 04-06): the shared routing with the CLOUD's bounds, its begin path (a patch change:
    npiq_cloud_set_patch with npiq_cloud_prepare, or a panic's npiq_cloud_all_off) and its pool at the engine's own
    voice count and event bound (live + sequencer + pending, read from core/engine.h)."""
    v = k["NPIQ_ENGINE_CLOUD_VOICES"]
    ev = k["NPIQ_ENGINE_CLOUD_LIVE_MAX"] + k["NPIQ_ENGINE_CLOUD_SEQ_MAX"] + k["NPIQ_ENGINE_CLOUD_PENDING"]
    c = route_common(funcs, k, block, "CLOUD", "npiq_cloud_render")
    # npiq_cloud_prepare: its loop over NPIQ_CLOUD_OSC_MAX (2) is unrolled by the compiler: its costliest path
    c["PREP"] = fmc.path(funcs, "npiq_cloud_prepare")
    pm = fmc.path(funcs, "npiq_pmod_set")
    c["OFF"] = fmc.one(funcs, "npiq_cloud_all_off", ["%d" % v])
    # plan 04-07: the PITCH block's apply (the spread re-prepared, V voices' npiq_pmod_set), inside a patch change or
    # on its own, the per-call compare on every path, and the words at a call's end
    c["PA"] = fmc.one(funcs, "cl_pitch_apply", ["%d" % v], {"npiq_pmod_set": pm})
    c["SET"] = fmc.path(funcs, "npiq_cloud_set_patch",   # its voice loop moved into cl_pitch_apply (plan 04-07)
                        {"npiq_cloud_prepare": c["PREP"], "npiq_pmod_set": pm, "cl_pitch_apply": c["PA"]})
    c["BEGIN"] = fmc.path(funcs, "cloud_begin", {"npiq_cloud_set_patch": c["SET"], "npiq_cloud_all_off": c["OFF"],
                                                 "npiq_cloud_set_pitch": fmc.path(funcs, "npiq_cloud_set_pitch",
                                                                                  {"cl_pitch_apply": c["PA"]}),
                                                 "pitch_take": fmc.path(funcs, "pitch_take"),
                                                 "sound_take": fmc.one(funcs, "sound_take",
                                                                       ["%d" % CLOUD_SOUND_WORDS,
                                                                        "%d" % CLOUD_SOUND_WORDS])})
    c["WORDS"] = fmc.one(funcs, "cloud_words", ["%d" % v, "@%d" % (2 * v)])
    # the two calls that put both pools behind one call of the render each: their own code is the CLOUD's
    c["POOLS"] = (fmc.path(funcs, "pools_chunk", {"fm_chunk": 0, "cloud_chunk": 0}) +
                  fmc.path(funcs, "pools_begin", {"fm_begin": 0, "cloud_begin": 0}) +
                  (k["NPIQ_ENGINE_CLOUD_LIVE_MAX"] + 1) * fmc.path(funcs, "pools_live", {"route_live": 0}) +
                  fmc.path(funcs, "pools_words", {"fm_words": 0, "cloud_words": 0}))
    ck = clc.constants(core)
    parts = clc.parts(funcs, ck, block)
    c["P"] = clc.compose(funcs, ck, parts, block, v, ck["NPIQ_CLOUD_OSC_MAX"], ("tab", "pulse"), ev)["P"]
    c["V"], c["E"] = v, ev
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
    ap.add_argument("--wear-options", help="tools/alias/wear_options_kernels.c compiled for the target (plan 05-07)")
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
    render_per = per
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
    print(f"  OU    route_offs_until, a call                        {f['OU']:8d}")
    print(f"  SN    route_seq_note, a call                          {f['SN']:8d}")
    print(f"  RC    route_chunk, a chunk (live {k['NPIQ_ENGINE_FM_LIVE_MAX']}, steps and bounces "
          f"{k['NPIQ_ENGINE_FM_SEQ_MAX']}, gates {k['NPIQ_ENGINE_FM_PENDING']}) {f['RC']:8d}")
    print(f"  CH    fm_chunk (RC; the pool's render and its mix 0)  {f['CH']:8d}")
    print(f"  PREP  npiq_fm_prepare                                 {f['PREP']:8d}")
    print(f"  SET   npiq_fm_set_patch (PREP, {v} voices)               {f['SET']:8d}")
    print(f"  PA    pitch_apply (the PITCH block, {v} voices)            {f['PA']:8d}")
    print(f"  TAKE  pitch_take (the per-call compare and copy)       {f['TAKE']:8d}")
    print(f"  STAKE sound_take (the sound block's compare and copy)  {f['STAKE']:8d}")
    print(f"  BEGIN fm_begin, costliest path (patch + PITCH apply)  {f['BEGIN']:8d}")
    print(f"  WORDS fm_words (the voices' pitch words, a call)      {f['WORDS']:8d}")
    print(f"  LIVE  route_live x {k['NPIQ_ENGINE_FM_LIVE_MAX'] + 1}                                    {f['LIVE']:8d}")
    print(f"  P     the pool (tools/cost/fm_cost.py)                {f['P']:8d}")
    pool = f["P"] / a.block * factor
    glue = (f["CH"] + f["BEGIN"] + f["LIVE"] + f["WORDS"]) / a.block * factor
    print(f"pool:            {pool:7.1f} cycles/frame x{factor}; waiver {FM_POOL_WAIVER} (Carlos 2026-12-18)")
    print(f"engine FM code:  {glue:7.1f} cycles/frame x{factor} (CH + BEGIN + LIVE + WORDS); "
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

    try:
        g = cloud_part(funcs, k, a.block, a.core)
    except (tc.CostError, fmc.tc.CostError, clc.tc.CostError, KeyError, ValueError, OSError) as e:
        print(f"FAIL CLOUD part: {e}")
        return 1
    lim_c = budget["NPIQ_CYC_CLOUD"]
    print(f"\nthe CLOUD TRACK, one block of {a.block} (V = N = {g['V']}, {g['E']} events = live "
          f"{k['NPIQ_ENGINE_CLOUD_LIVE_MAX']} + steps and bounces {k['NPIQ_ENGINE_CLOUD_SEQ_MAX']} + gates "
          f"{k['NPIQ_ENGINE_CLOUD_PENDING']}; constants from {a.core}/; the routing is the FM's code, plan 04-06):")
    print(f"  RC    route_chunk, a chunk                            {g['RC']:8d}")
    print(f"  CH    cloud_chunk (RC; the pool's render and mix 0)   {g['CH']:8d}")
    print(f"  PREP  npiq_cloud_prepare                              {g['PREP']:8d}")
    print(f"  SET   npiq_cloud_set_patch (PREP, {g['V']} voices)            {g['SET']:8d}")
    print(f"  PA    cl_pitch_apply (the PITCH block, {g['V']} voices)       {g['PA']:8d}")
    print(f"  BEGIN cloud_begin, costliest path (patch + PITCH)     {g['BEGIN']:8d}")
    print(f"  WORDS cloud_words (the voices' pitch words, a call)   {g['WORDS']:8d}")
    print(f"  LIVE  route_live x {k['NPIQ_ENGINE_CLOUD_LIVE_MAX'] + 1}                                 {g['LIVE']:8d}")
    print(f"  POOLS pools_chunk + pools_begin + pools_live x {k['NPIQ_ENGINE_CLOUD_LIVE_MAX'] + 1} + pools_words, own code {g['POOLS']:8d}")
    print(f"  P     the pool (tools/cost/cloud_cost.py)             {g['P']:8d}")
    cpool = g["P"] / a.block * factor
    cglue = (g["CH"] + g["BEGIN"] + g["LIVE"] + g["POOLS"] + g["WORDS"]) / a.block * factor
    print(f"pool:            {cpool:7.1f} cycles/frame x{factor}; waiver {clc.CLOUD_POOL_WAIVER} (Carlos 2026-12-19)")
    print(f"engine CLOUD code: {cglue:5.1f} cycles/frame x{factor} (CH + BEGIN + LIVE + POOLS + WORDS); "
          f"of which a patch change {g['BEGIN'] / a.block * factor:.1f}; "
          f"recorded {CLOUD_GLUE_MAX if CLOUD_GLUE_MAX is not None else 'none yet'}")
    print(f"CLOUD TRACK:     {cpool + cglue:7.1f} cycles/frame x{factor} = {100.0 * (cpool + cglue) / lim_c:.0f} % of "
          f"NPIQ_CYC_CLOUD ({lim_c}): over line, decided at M0 (Carlos 2026-12-19)")
    if cpool > clc.CLOUD_POOL_WAIVER + 0.05:
        print(f"FAIL the CLOUD pool grew past its waiver ({cpool:.1f} > {clc.CLOUD_POOL_WAIVER})")
        ok = False
    if CLOUD_GLUE_MAX is None:
        print("FAIL CLOUD_GLUE_MAX is not recorded")
        ok = False
    elif cglue > CLOUD_GLUE_MAX + 0.05:
        print(f"FAIL the engine's CLOUD code grew past its recorded figure ({cglue:.1f} > {CLOUD_GLUE_MAX})")
        ok = False

    # The mix bus (plan 05-01): on its own line, printed, not a gate until Carlos decides at the 05-01 checkpoint
    try:
        x = mix_part(funcs, k, a.block)
    except (tc.CostError, fmc.tc.CostError, KeyError, ValueError) as e:
        print(f"FAIL MIX part: {e}")
        return 1
    lim_m = budget["NPIQ_CYC_MIX"]
    mix = x["MIX"] / a.block * factor
    print(f"\nthe mix bus, one block of {a.block} (worst: every block changed, the send buses cleared, a "
          f"{k['NPIQ_MIX_RAMP']}-sample ramp and every send on; docs/MIX.md):")
    print(f"  SET   npiq_mix_set (a block's gains, a ramp started)   {x['SET']:8d}")
    print(f"  SENDS npiq_mix_sends                                  {x['SENDS']:8d}")
    print(f"  TAKE  signal_take (compare, copy, SET x {x['tracks']}, SENDS x {x['tracks']}, clear) {x['TAKE']:8d}")
    print(f"  ST    npiq_mix_stereo, the KIT (ramp + sends)          {x['ST']:8d}")
    print(f"  MO    npiq_mix_mono, a pool (ramp + sends) x {x['tracks'] - 1}        {x['MO']:8d}")
    print(f"  BUS   bus_chunk's own code (the calls)                    {x['BUS']:8d}")
    print(f"MIX:             {mix:7.1f} cycles/frame x{factor} = {100.0 * mix / lim_m:.0f} % of NPIQ_CYC_MIX ({lim_m})"
          f"{': over (shown at the 05-01 checkpoint)' if mix > lim_m else ''}")
    lim_l = budget["NPIQ_CYC_LIMITER"]
    limc = x["LIM"] / a.block * factor
    print(f"  LIM   npiq_limit + 5 ms hold, every frame over thr  {x['LIM']:8d}")
    print(f"LIMITER:         {limc:7.1f} cycles/frame x{factor} = {100.0 * limc / lim_l:.0f} % of NPIQ_CYC_LIMITER "
          f"({lim_l}){': over (shown at the 05-01 checkpoint)' if limc > lim_l else ''}")
    mix += limc

    # WEAR (plan 05-02): on its own line, printed, not a gate (decided at the 05-02 checkpoint)
    try:
        w = wear_part(funcs, a.block)
    except (tc.CostError, fmc.tc.CostError, KeyError, ValueError) as e:
        print(f"FAIL WEAR part: {e}")
        return 1
    lim_w = budget["NPIQ_CYC_WEAR"]
    wear = w["WEAR"] / a.block * factor
    print(f"\nWEAR, one block of {a.block} (worst: every stage at 100 %, ramps running, a crackle every tick, a block "
          f"taken, {w['runs']} runs each with a tick, the ring zeroed once; docs/WEAR.md \"Cost\"), cycles a block and "
          f"cycles/frame x{factor}:")
    rows_w = [("TAKE", "wear_take (compare, copy, npiq_wear_set)"), ("RUN", "npiq_wear_run's own code"),
              ("TICK", f"wear_tick x {w['runs']} (control, exp2, log2) + ring zeroed once"),
              ("ENTRY", "wear_entry (NaN / Inf / huge)"), ("SAT", "saturation (ADAA1)"), ("RATE", "rate (S&H)"),
              ("BITS", "bits"), ("WOW", "wow/flutter (ring, interpolated read)"), ("NOISE", "noise/crackle"),
              ("COMP", "compressor")]
    for key, label in rows_w:
        print(f"  {key:6s}{label:48s} {w[key]:8d} {w[key] / a.block * factor:8.1f}")
    print(f"WEAR:            {wear:7.1f} cycles/frame x{factor} = {100.0 * wear / lim_w:.0f} % of NPIQ_CYC_WEAR ({lim_w})"
          f"{': over (shown at the 05-02 checkpoint)' if wear > lim_w else ''}")

    # the FX (plan 05-03): on their own lines, printed, not a gate (the 05-03 checkpoint decides)
    try:
        q = fx_part(funcs, a.block)
    except (tc.CostError, fmc.tc.CostError, KeyError, ValueError) as e:
        print(f"FAIL FX part: {e}")
        return 1
    lim_e, lim_r = budget["NPIQ_CYC_ECHO"], budget["NPIQ_CYC_REVERB"]
    echo = q["E"] / a.block * factor
    rev = q["R"] / a.block * factor
    print(f"\nthe FX, one block of {a.block} (worst: both running, inputs open, echo 120 % gliding with wow, reverb 8 s "
          f"damped, a block taken, {q['runs']} runs each with a tick, the clearing once; docs/FX.md \"Cost\"), cycles a "
          f"block and cycles/frame x{factor}:")
    rows_q = [("TAKE", "fx_take (compare, copy, npiq_fx_set)"), ("RUN", "npiq_fx_run's own code"),
              ("TICK", f"fx_tick x {q['runs']} (control, sin, glide, ramps, flushes)"),
              ("DECAY", "npiq_reverb_decay (4 exp2, once)"), ("CLEAR", "fx_clear (32 samples, once)"),
              ("FRAMES", "fx_frames' own code"), ("DOWN", "fx_down: two decimators"),
              ("UP", "fx_up: two interpolators"), ("ECHO", "npiq_echo_run (the loop, ADAA1 clip: 05-07)"),
              ("REVERB", "npiq_reverb_run (diffusers, FDN)")]
    for key, label in rows_q:
        print(f"  {key:7s}{label:47s} {q[key]:8d} {q[key] / a.block * factor:8.1f}")
    print(f"ECHO:            {echo:7.1f} cycles/frame x{factor} = {100.0 * echo / lim_e:.0f} % of NPIQ_CYC_ECHO ({lim_e})"
          f"{': over (shown at the 05-03 checkpoint)' if echo > lim_e else ''}")
    print(f"REVERB:          {rev:7.1f} cycles/frame x{factor} = {100.0 * rev / lim_r:.0f} % of NPIQ_CYC_REVERB ({lim_r})"
          f"{': over (shown at the 05-03 checkpoint)' if rev > lim_r else ''}")
    fx = echo + rev

    # PUMP (plan 05-04): on its own line, printed, not a gate (the 05-04 checkpoint decides)
    try:
        u = pump_part(funcs, k, a.block)
    except (tc.CostError, fmc.tc.CostError, KeyError, ValueError) as e:
        print(f"FAIL PUMP part: {e}")
        return 1
    lim_p = budget["NPIQ_CYC_PUMP"]
    pump = u["PUMP"] / a.block * factor
    print(f"\nPUMP, one block of {a.block} (worst: a block and amounts taken, a manual hit, "
          f"{k['NPIQ_ENGINE_EV_MAX']} key events, the live lists scanned, {u['ducked']} TRACKS ducked (never the key's own), ramps running "
          f"every sample, the UI word and a panic; docs/PUMP.md \"Cost\"), cycles a block and cycles/frame x{factor}:")
    rows_u = [("TAKE", "pump_take (compare, copy, npiq_pump_set, targets, hit)"),
              ("BEGIN", "npiq_pump_begin (mask, events, TRACKS)"), ("LIVE0", "pump_live0 (the live lists)"),
              ("WALK", f"walk x {u['ducked']} (envelope, ramps, gain; {u['trig']} attacks of {u['TRIG']})"), ("DUCK", f"npiq_pump_duck x {u['ducked']} + npiq_pump_end"),
              ("WORD", "npiq_pump_word (the UI's byte)"), ("PANIC", "npiq_pump_panic")]
    for key, label in rows_u:
        print(f"  {key:6s}{label:52s} {u[key]:8d} {u[key] / a.block * factor:8.1f}")
    print(f"PUMP:            {pump:7.1f} cycles/frame x{factor} = {100.0 * pump / lim_p:.0f} % of NPIQ_CYC_PUMP ({lim_p})"
          f"{': over (shown at the 05-04 checkpoint)' if pump > lim_p else ''}")
    # the TAPE (plan 06-01): on its own line, printed, not a gate (the 06-01 checkpoint)
    try:
        tp = tape_part(funcs, k, a.block)
    except (tc.CostError, fmc.tc.CostError, KeyError, ValueError) as e:
        print(f"FAIL TAPE part: {e}")
        return 1
    lim_t = budget["NPIQ_CYC_TAPE"]
    tape = tp["TAPE"] / a.block * factor
    print(f"\nTAPE, one block of {a.block} (worst: armed, overdubbing at 200 %, crossfading, a block of settings "
          f"taken; each loop's costliest iteration every half-rate sample: play {tp['PLAY_IT'][0]}, record "
          f"{tp['REC_IT'][0]} cycles; docs/TAPE.md \"Cost\"), cycles a block and cycles/frame x{factor}:")
    for key, label in (("BEGIN", "npiq_tape_begin (settings, requests, panic)"),
                       ("PLAY", "npiq_tape_play (loop clock, heads, zone, window, interpolator)"),
                       ("PLAY_SCAN", "  of which TRACK 4's event scans (EV_MAX in all, 06-02)"),
                       ("REC", "npiq_tape_rec (decimator, ramps, overdub, clamp)"),
                       ("MON", "npiq_tape_monitor (usb: the input on TRACK 4, 07-04)"),
                       ("SRC", "npiq_tape_rec_src (usb: the mono input, then the record's body)"),
                       ("EVENTS", "loop start, first pass end, erase x 2, slices x 5, a gesture word"),
                       ("GSTEP", "the gesture's step every half-rate sample (flow head, wrap, 06-03)")):
        print(f"  {key:7s}{label:62s} {tp[key]:8d} {tp[key] / a.block * factor:8.1f}")
    print(f"TAPE:            {tape:7.1f} cycles/frame x{factor} = {100.0 * tape / lim_t:.0f} % of NPIQ_CYC_TAPE ({lim_t})"
          f"{': over (shown at the 06-01 checkpoint)' if tape > lim_t else ''}")
    # the scope tap (plan 05-05): printed, not a gate, no line of its own (it runs only while SIGNAL page 1 is shown)
    try:
        sc = scope_part(funcs, k, a.block)
    except (tc.CostError, fmc.tc.CostError, KeyError, ValueError) as e:
        print(f"FAIL SCOPE part: {e}")
        return 1
    scope = sc["SCOPE"] / a.block * factor
    print(f"\nSCOPE, one block of {a.block} (attached and on: scope_tap x 2, the clean frames and the groups' "
          f"peaks (D2, {sc['n']} entries), one loop a call: {sc['TAP0']} + {sc['TAP1']} cycles; docs/CORE.md \"Scope\"): {sc['SCOPE']} cycles a "
          f"block, {scope:.1f} cycles/frame x{factor} (reported, not a gate: only while SIGNAL page 1 is shown)")
    # the MIDI tap (plan 07-03): printed, against the reserve (no line of its own; docs/BUDGETS.md)
    try:
        mp = midi_part(funcs, engine_constants(a.core), a.block)
    except (tc.CostError, fmc.tc.CostError, KeyError, ValueError) as e:
        print(f"FAIL MIDI part: {e}")
        return 1
    midi = mp["MIDI"] / a.block * factor
    print(f"\nMIDI tap, one block of {a.block} (attached: every event bound full, {mp['frames']} distinct frames, "
          f"docs/CORE.md \"MIDI tap\"): {mp['CHUNK']} + {mp['POOL']} = {mp['MIDI']} cycles a block, "
          f"{midi:.1f} cycles/frame x{factor} (reported against NPIQ_CYC_RESERVE {budget['NPIQ_CYC_RESERVE']})")
    # the WEAR saturation options of plan 05-07 (tools/alias/wear_options_kernels.c): estimates, not built
    if a.wear_options:
        wo = tc.parse(subprocess.run([a.objdump, "-d", "-mcpu=r3", a.wear_options], check=True, capture_output=True,
                                     text=True).stdout)
        runs = a.block // 32 + 1
        print("WEAR saturation options (plan 05-07, docs/ALIASING.md \"Phase 5\"; estimate, not built; "
              "every branch counted), cycles/frame x%d:" % factor)
        for nm, label in (("opt_c", "(c) as built, the kernels' calibration copy"), ("opt_a", "(a) ADAA2"),
                          ("opt_ad", "(a) ADAA2, the dry delayed 1 sample"), ("opt_b", "(b) 2 Fs through the half-band")):
            nl = len(tc.loops_of(nm, wo[nm]))
            z0 = fmc.one(wo, nm, ["@0"] * nl)
            z1 = fmc.one(wo, nm, ["@1"] * nl) - z0
            print(f"  {label:58s} {(runs * z0 + a.block * z1) / a.block * factor:8.1f}")
    inst = render_per * factor + mix
    lim_i = sum(budget[y] for y in LINES)
    print(f"instrument path x{factor}: KIT + SEQ {render_per * factor:.1f} + MIX + LIMITER {mix:.1f} = {inst:.1f} cycles/frame "
          f"against {' + '.join(LINES)} = {lim_i}{': over (shown at the 05-01 checkpoint)' if inst > lim_i else ''}")

    # The whole instrument render (plan 04-06 AC-6): every part at x2 against what the ceiling leaves after the
    # platform. Printed, never failing: the FM and CLOUD parts are over their lines by Carlos's waivers, decided at
    # the M0 calibration; this line keeps their sum in sight.
    kit_seq = render_per * factor
    whole = kit_seq + pool + glue + cpool + cglue + mix + wear + fx + pump + scope + tape
    room = budget["NPIQ_CYC_CEILING"] - budget["NPIQ_CYC_PLATFORM"]
    print(f"\nwhole instrument render x{factor}: KIT + SEQ {kit_seq:.1f} + FM {pool + glue:.1f} + CLOUD "
          f"{cpool + cglue:.1f} + MIX + LIMITER {mix:.1f} + WEAR {wear:.1f} + FX {fx:.1f} + PUMP {pump:.1f} + SCOPE {scope:.1f} + TAPE {tape:.1f} = {whole:.1f} cycles/frame against NPIQ_CYC_CEILING - "
          f"NPIQ_CYC_PLATFORM = {room} ({100.0 * whole / room:.0f} %){': over' if whole > room else ''} "
          f"(reported, not a gate: M0 decides)")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
