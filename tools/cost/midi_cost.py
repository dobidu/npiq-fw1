#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - the static cost of app/npiq/midi.c midi_take (plan 07-03, RT-02): what MIDI out adds to the audio
# context after each render call (app_render), at a block of 256 frames (one chunk), built for the target and read
# from its disassembly with target_cost's model (every branch counted, the costliest path). Reported against
# NPIQ_CYC_RESERVE with the core's tap (render_cost.py midi_part); not a gate (no line of its own: docs/BUDGETS.md).
#
# The bounds, per call (MIDI_TAP_CAP entries at most):
#   - pool events: NPIQ_FM_EV_MAX a TRACK a chunk (FM, CLOUD), each a pool_on (the costliest: its scan of the MIDI_ASSOC
#     notes held, every removal counted too) or a pool_off;
#   - the rest of the entries (KIT, TAPE, pulses): short_on (or two puts for Start and a pulse);
#   - before each entry and at the end: shorts_until's test; FIFO pops at most MIDI_SFIFO (there at the start) +
#     MIDI_TAP_CAP (pushed in this call);
#   - offs: every note owed at the start (2 x MIDI_ASSOC + 16) plus one an entry; offs_all twice (all-off, stop).
import argparse
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import target_cost as tc  # noqa: E402


def main():
    a = argparse.ArgumentParser()
    a.add_argument("objdump")
    a.add_argument("elf")
    a.add_argument("--block", type=int, default=256)
    a.add_argument("--cap", type=int, default=24)       # MIDI_TAP_CAP
    a.add_argument("--assoc", type=int, default=16)     # MIDI_ASSOC
    a.add_argument("--sfifo", type=int, default=16)     # MIDI_SFIFO
    a.add_argument("--pool-ev", type=int, default=12)   # NPIQ_FM_EV_MAX, a TRACK a chunk
    a.add_argument("--budget", default="core/budget.h")   # NPIQ_CYC_RESERVE from it (never a second literal)
    a.add_argument("--factor", type=int, default=2)
    o = a.parse_args()
    o.reserve = tc.load_budget(o.budget)["NPIQ_CYC_RESERVE"]
    d = subprocess.run([o.objdump, "-d", "-mcpu=r3", o.elf], capture_output=True, text=True, check=True).stdout
    f = tc.parse(d)
    zero = dict(put=0, put_off=0, short_pop=0, shorts_until=0, offs_all=0, pool_on=0, pool_off=0, short_on=0)

    def but(name):
        return {k: v for k, v in zero.items() if k != name}

    def one(name, bounds):
        return tc.per_block_cost(f, name, bounds, {}, but(name))[0]

    def path(name):
        return tc.func_cost(f, name, {}, fixed=but(name))

    try:
        c = {
            "take": one("midi_take", ["%d" % o.cap]),
            "pool_on": one("pool_on", ["@%d" % o.assoc, "@%d" % o.assoc]),
            "pool_off": one("pool_off", ["%d" % o.assoc]),
            "short_on": path("short_on"),
            "short_pop": path("short_pop"),
            "shorts_until": one("shorts_until", ["@0"]),
            "offs_all": one("offs_all", ["@%d" % o.assoc, "@%d" % o.assoc]),
            "put": path("put"),
            "put_off": path("put_off"),
        }
        c["pop_iter"] = one("shorts_until", ["@1"]) - c["shorts_until"]
    except tc.CostError as e:
        print(f"FAIL midi_take: {e}")
        return 1
    pool = min(2 * o.pool_ev, o.cap)
    rest = o.cap - pool
    pops = o.sfifo + o.cap
    offs = 2 * o.assoc + 16 + o.cap
    total = (c["take"] + pool * max(c["pool_on"], c["pool_off"]) + rest * max(c["short_on"], 2 * c["put"])
             + (o.cap + 1) * c["shorts_until"] + pops * (c["pop_iter"] + c["short_pop"]) + 2 * c["offs_all"]
             + offs * c["put_off"] + (o.cap + 1) * c["put"])
    per = total / o.block * o.factor
    print("MIDI out, app/npiq/midi.c midi_take, one call of %d frames: parts %s" %
          (o.block, ", ".join(f"{k} {v}" for k, v in c.items())))
    print(f"  {pool} pool events, {rest} others, {pops} FIFO pops, {offs} offs: {total} cycles a call, "
          f"{per:.1f} cycles/frame x{o.factor} (reported against NPIQ_CYC_RESERVE {o.reserve}, with the core's tap)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
