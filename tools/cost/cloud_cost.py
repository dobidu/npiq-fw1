#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - static cycle estimate of the CLOUD voice and its pool for one block (plan 04-04, AC-6; docs/BUDGETS.md
# "The CLOUD voice"). A model, not a measurement, like target_cost.py, which it uses; composed as fm_cost.py composes
# the FM voice.
#
#   cloud_cost.py OBJDUMP ELF [--block 256] [--budget core/budget.h] [--core core]
#
# core/voice/cloud.c keeps every loop of the voice in its own out-of-line function, so each part is estimated alone
# and composed here. A part with one loop over its samples costs X(n) = X(0) + n (X(1) - X(0)). A part without a
# loop costs its costliest path. The bounds come from core/voice/cloud.h and core/pitch/pmod.h (read, never retyped):
# NPIQ_CLOUD_VOICES_MAX, NPIQ_CLOUD_OSC_MAX, NPIQ_CLOUD_EV_MAX, NPIQ_CLOUD_XFADE, NPIQ_PMOD_TICK.
#
#   K(q)     an oscillator kernel of kind q (cl_tab_{saw,pulse}_{set,add}): a call + a sample
#   OSC(n)   the n oscillators of a segment: cl_osc_all (its loop n - 1), cl_osc_set once and cl_osc_add n - 1 times,
#            their kernels: a segment's fixed part + a sample's
#   SVF      npiq_cloud_svf_run (filter + amplitude, one loop): a call + a sample
#   ET       cl_env_tick (both envelopes): once a tick boundary
#   DT(n)    cl_drift_tick, its loop over n oscillators: once a tick boundary
#   OS(n)    cl_osc_steps, its loop over n oscillators (the table's choice): once a tick
#            boundary, and once more after a note
#   FT       cl_flt_tick (npiq_pitch_inc, npiq_cloud_svf_set with npiq_tan_pi): once a tick boundary, and after a note
#   PMT, PH  npiq_pmod_hold's tick (hold_tick) and its own code, as in fm_cost.py
#   RUN      cl_voice_run's own code, one loop over the segments
#   XF       a crossfade's extra: cl_seg_fade + cl_z_zero + cl_out_fade (at most NPIQ_CLOUD_XFADE samples, over at most
#            2 segments)
#
# One voice, one block of B samples: T = B / TICK + 1 tick boundaries at most, S = T + 1 segments:
#   VR = RUN(@S) + T (ET + DT + PMT + OS + FT) + S (PH + OSC0 + SVF0) + B (OSC1 + SVF1) + XF
# An event cuts every voice once more: SEG = RUN(@1) + PH + OSC0 + SVF0. The worst case (plan 04-04 AC-6) takes
# every event as a note-on that steals (cl_pick's four searches over V voices, cl_voice_note, a crossfade, the
# steps and the filter again from the note's sample):
#   EVT = cl_apply (with npiq_cloud_all_off inlined: its loop over V) + max(cl_note_on, cl_note_off) + XF + SEG + OS
#         + FT
#   P(V, N, E) = RN(@E) + E EVT + (E + 1) RA(V) + V (VR + E SEG)
# with every voice sounding at N oscillators, the costlier wave of the method (pulse), DRIFT on every oscillator and
# the filter's coefficients every tick. Skipping silent voices lowers the typical cost, never this one.
# Reported against NPIQ_CYC_CLOUD times the uncertainty factor. The 04-04 checkpoint (Carlos, 2026-12-19) took the
# table method (PolyBLEP was measured and removed), V = N = 2 provisional until the M0 calibration, and the worst case
# P(2, 2, 12) at x2 as its waiver (CLOUD_POOL_WAIVER): this fails if the pool's worst case grows past it, as
# render_cost.py does for the FM's.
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

METHODS = {"table": "tab"}
CLOUD_POOL_WAIVER = 948.0   # cycles/frame x2, V = N = 2, 12 events (Carlos 2026-12-19, the 04-04 checkpoint)
WAVES = ["saw", "pulse"]


def constants(core):
    k = {}
    for f in ("voice/cloud.h", "voice/cloud_patch.h", "pitch/pmod.h"):
        for m in re.finditer(r"#define\s+(NPIQ_\w+)\s+(\d+)u?\b", open(os.path.join(core, f)).read()):
            k[m.group(1)] = int(m.group(2))
    for name in ("NPIQ_CLOUD_VOICES_MAX", "NPIQ_CLOUD_OSC_MAX", "NPIQ_CLOUD_EV_MAX", "NPIQ_CLOUD_XFADE",
                 "NPIQ_PMOD_TICK"):
        if name not in k:
            raise tc.CostError(f"{name} not found in {core}")
    return k


def one(funcs, name, bounds, fixed=None):
    return tc.per_block_cost(funcs, name, bounds, {}, fixed)[0]


def path(funcs, name, fixed=None):
    return tc.func_cost(funcs, name, {}, fixed=fixed)


def lin(funcs, name):
    a0, a1 = one(funcs, name, ["@0"]), one(funcs, name, ["@1"])
    return a0, a1 - a0


def parts(funcs, k, block):
    """Everything that does not depend on V, N or the kind."""
    tick, xfade = k["NPIQ_PMOD_TICK"], k["NPIQ_CLOUD_XFADE"]
    c = {"T": block // tick + 1}
    c["S"] = c["T"] + 1
    c["K"] = {}
    for m in METHODS.values():
        for w in WAVES:
            for op in ("set", "add"):
                c["K"][(m, w, op)] = lin(funcs, f"cl_{m}_{w}_{op}")
    kz = {f"cl_{m}_{w}_{op}": 0 for (m, w, op) in c["K"]}
    c["OSET"] = path(funcs, "cl_osc_set", kz)
    c["OADD"] = path(funcs, "cl_osc_add", kz)
    c["SVF"] = lin(funcs, "npiq_cloud_svf_run")
    c["ET"] = path(funcs, "cl_env_tick")
    c["FT"] = path(funcs, "cl_flt_tick")
    c["PMT"] = path(funcs, "hold_tick")
    c["PH"] = path(funcs, "npiq_pmod_hold", {"hold_tick": 0})
    zz0, zz1 = lin(funcs, "cl_z_zero")
    of0, of1 = lin(funcs, "cl_out_fade")
    c["SF"] = path(funcs, "cl_seg_fade", {"cl_z_zero": 0, "npiq_cloud_svf_run": 0, "cl_out_fade": 0})
    c["XF"] = 2 * (c["SF"] + zz0 + of0) + xfade * (zz1 + of1)
    zero = {p: 0 for p in ["cl_env_tick", "cl_tail_run", "npiq_pmod_hold", "cl_seg_fade", "cl_osc_all",
                           "cl_drift_tick", "cl_osc_steps", "cl_flt_tick", "npiq_cloud_svf_run"]}
    c["RUN_S"] = one(funcs, "cl_voice_run", ["@%d" % c["S"]], zero)
    c["RUN_1"] = one(funcs, "cl_voice_run", ["@1"], zero)
    c["NOTE"] = path(funcs, "cl_voice_note")
    return c


def compose(funcs, k, c, block, v, n, kind, events):
    """P(V, N, E) for one kind (method, wave), and the voice's own figures."""
    m, w = kind
    ks, ka = c["K"][(m, w, "set")], c["K"][(m, w, "add")]
    oa = one(funcs, "cl_osc_all", ["%d" % (n - 1)], {"cl_osc_set": 0, "cl_osc_add": 0})
    osc0 = oa + c["OSET"] + (n - 1) * c["OADD"] + ks[0] + (n - 1) * ka[0]
    osc1 = ks[1] + (n - 1) * ka[1]
    dt = one(funcs, "cl_drift_tick", ["%d" % n])
    os_ = one(funcs, "cl_osc_steps", ["%d" % n])
    vr = (c["RUN_S"] + c["T"] * (c["ET"] + dt + c["PMT"] + os_ + c["FT"]) + c["S"] * (c["PH"] + osc0 + c["SVF"][0])
          + block * (osc1 + c["SVF"][1]) + c["XF"])
    seg = c["RUN_1"] + c["PH"] + osc0 + c["SVF"][0]
    nf = {"cl_voice_note": c["NOTE"]}
    pick = one(funcs, "cl_pick", ["%d" % v] * 4)
    hand = {
        "cl_note_on": path(funcs, "cl_note_on", dict(nf, cl_pick=pick)),
        "cl_note_off": one(funcs, "cl_note_off", ["%d" % v]),
    }
    # npiq_cloud_all_off is inlined into cl_apply: its loop over the V voices is cl_apply's own
    app = one(funcs, "cl_apply", ["%d" % v], {h: 0 for h in hand})
    evt = app + max(hand.values()) + c["XF"] + seg + os_ + c["FT"]
    ra = one(funcs, "cl_run_all", ["%d" % v], {"cl_voice_run": 0})
    rn = one(funcs, "npiq_cloud_render", ["@%d" % events], {"cl_apply": 0, "cl_run_all": 0})
    p = rn + events * evt + (events + 1) * ra + v * (vr + events * seg)
    return {"VR": vr, "SEG": seg, "EVT": evt, "P": p, "OSC0": osc0, "OSC1": osc1, "DT": dt, "OS": os_, "HAND": hand,
            "PICK": pick, "APPLY": app, "RA": ra, "RN": rn}


def ramcode(funcs, nm, elf, roots):
    """AC-7: the .text of the functions the CLOUD render reaches (from roots, through calls and tail jumps), split
    into cloud.c's own (cl_*, npiq_cloud_*: new RAM code once 04-05 wires CLOUD in) and the shared ones (pitch core:
    already RAM code for the FM)."""
    sizes = {}
    for line in subprocess.run([nm, "-S", elf], check=True, capture_output=True, text=True).stdout.splitlines():
        f = line.split()
        if len(f) == 4 and f[2] in "tT":
            sizes[f[3]] = int(f[1], 16)
    seen, todo = set(), list(roots)
    while todo:
        fn = todo.pop()
        if fn in seen:
            continue
        seen.add(fn)
        for _, _, t, _ in tc.transfers(fn, funcs[fn]):
            if t != fn and t in funcs:
                todo.append(t)
    own = sorted(f for f in seen if f.startswith(("cl_", "npiq_cloud_")))
    shared = sorted(seen - set(own))
    return sum(sizes[f] for f in own), own, sum(sizes[f] for f in shared), shared


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("objdump")
    ap.add_argument("elf")
    ap.add_argument("--block", type=int, default=256)
    ap.add_argument("--budget", default="core/budget.h")
    ap.add_argument("--core", default="core")
    a = ap.parse_args(argv)
    text = subprocess.run([a.objdump, "-d", "-mcpu=r3", a.elf], check=True, capture_output=True, text=True).stdout
    funcs = tc.parse(text)
    budget = tc.load_budget(a.budget)
    lim, factor = budget["NPIQ_CYC_CLOUD"], budget["NPIQ_COST_UNCERTAINTY"]
    b = a.block
    print("npiq static cycle estimate of the CLOUD voice and pool (model, not a measurement)")
    print(f"elf      {a.elf}  sha256 {tc.sha256(a.elf)}")
    try:
        k = constants(a.core)
        c = parts(funcs, k, b)
        vmax, nmax, emax = k["NPIQ_CLOUD_VOICES_MAX"], k["NPIQ_CLOUD_OSC_MAX"], k["NPIQ_CLOUD_EV_MAX"]
        res = {}
        for mname, m in METHODS.items():
            for w in WAVES:
                for v in range(1, vmax + 1):
                    for n in range(1, nmax + 1):
                        for e in (0, emax):
                            res[(mname, w, v, n, e)] = compose(funcs, k, c, b, v, n, (m, w), e)
    except (tc.CostError, OSError) as err:
        print(f"FAIL {err}")
        return 1
    print(f"constants from {a.core}/: V <= {vmax}, N <= {nmax}, E <= {emax} events a block, crossfade "
          f"{k['NPIQ_CLOUD_XFADE']}, tick {k['NPIQ_PMOD_TICK']}")
    print("\nparts (cycles):")
    for (m, w, op), (k0, k1) in sorted(c["K"].items()):
        print(f"  cl_{m}_{w}_{op:3s}  a call {k0:4d} + {k1:3d} a sample")
    print(f"  SVF   npiq_cloud_svf_run      a call {c['SVF'][0]:4d} + {c['SVF'][1]:3d} a sample")
    print(f"  ET    envelopes' tick                                    {c['ET']:6d}")
    print(f"  FT    filter coefficients (pitch_inc, tan, 1 division)   {c['FT']:6d}")
    print(f"  PMT   pitch modulation's tick (hold_tick)                {c['PMT']:6d}")
    print(f"  PH    npiq_pmod_hold's own code, a segment               {c['PH']:6d}")
    print(f"  RUN   voice_run's own code, {c['S']} segments                 {c['RUN_S']:6d}")
    print(f"  XF    a crossfade's extra                                {c['XF']:6d}")
    print(f"  NOTE  cl_voice_note                                      {c['NOTE']:6d}")
    for n in range(1, nmax + 1):
        r = res[("table", "pulse", vmax, n, emax)]
        print(f"  N={n}: DT {r['DT']:4d}  OS {r['OS']:4d} (a tick)   pick {r['PICK']:4d}  note_on "
              f"{r['HAND']['cl_note_on']:5d}  EVT {r['EVT']:5d} (V = {vmax})")
    print(f"\none voice sounding, one block of {b}, cycles/frame (x{factor} in brackets) against NPIQ_CYC_CLOUD = {lim}:")
    for mname in METHODS:
        for w in WAVES:
            row = []
            for n in range(1, nmax + 1):
                f = res[(mname, w, 1, n, 0)]["VR"] / b
                row.append(f"N={n} {f:6.1f} ({f * factor:6.1f})")
            print(f"  {mname:5s} {w:5s}  " + "  ".join(row))
    for e in (0, emax):
        print(f"\nthe pool, the worst case: V voices sounding at N oscillators, pulse, DRIFT, the filter every tick, "
              f"E = {e} events a block{' (each a steal)' if e else ''}; cycles/frame x{factor}:")
        for mname in METHODS:
            print(f"  {mname}:")
            for v in range(1, vmax + 1):
                row = []
                for n in range(1, nmax + 1):
                    f = res[(mname, "pulse", v, n, e)]["P"] / b * factor
                    mark = "*" if f <= lim else " "
                    row.append(f"N={n} {f:7.1f}{mark}")
                print(f"    V={v}  " + "  ".join(row))
    print(f"\n(* = fits NPIQ_CYC_CLOUD {lim} x{factor})")
    for mname in METHODS:
        for e in (0, emax):
            fit = [(v, n) for v in range(1, vmax + 1) for n in range(1, nmax + 1)
                   if res[(mname, "pulse", v, n, e)]["P"] / b * factor <= lim]
            best = max(fit, key=lambda x: (x[0] * x[1], x[0])) if fit else None
            print(f"{mname:5s} E={e:2d}: (V, N) that fit: {fit if fit else 'none'}"
                  + (f"; most oscillators: V={best[0]} N={best[1]}" if best else ""))
    try:
        nm = os.path.join(os.path.dirname(a.objdump), "nm")
        own, ownl, sh, shl = ramcode(funcs, nm, a.elf, ["npiq_cloud_render", "npiq_cloud_set_patch",
                                                         "npiq_cloud_all_off"])
    except (tc.CostError, OSError, subprocess.CalledProcessError) as err:
        print(f"FAIL RAM code: {err}")
        return 1
    print(f"\nRAM code (plan 04-04 AC-7): the render, set_patch and all_off reach {len(ownl)} of cloud.c's functions, "
          f"{own} B of .text; {len(shl)} shared ones, {sh} B, already RAM code for "
          f"the FM ({', '.join(shl)})")
    pool = res[("table", "pulse", vmax, nmax, emax)]["P"] / b * factor
    print(f"CLOUD pool:  {pool:7.1f} cycles/frame x{factor} (V = {vmax}, N = {nmax}, {emax} events); waiver "
          f"{CLOUD_POOL_WAIVER} (Carlos 2026-12-19); NPIQ_CYC_CLOUD {lim}: over the line, decided at M0")
    if pool > CLOUD_POOL_WAIVER + 0.05:
        print(f"FAIL the CLOUD pool grew past its waiver ({pool:.1f} > {CLOUD_POOL_WAIVER})")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
