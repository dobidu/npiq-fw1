#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - static cycle estimate of core/'s audio path on the pi32v2, from the target disassembly
# (plan 02-02, AC-2; docs/BUDGETS.md "Static estimate").
#
#   target_cost.py OBJDUMP ELF --per-frame FUNC [--trips FUNC=N ...] [--budget core/budget.h] [--objects O...]
#
# ELF: core/'s target objects linked together (make cost), so every call names its target.
# The per-frame cost is the body of FUNC's loop (its one backward branch) plus, for every call in it, the
# callee's whole cost, recursively. A callee's cost is the sum of all its instructions (every branch of
# every if counted: an upper bound on any one path). An indirect call or jump, a call to a symbol not in the
# disassembly, or a loop in a callee without --trips stops the run: nothing is guessed.
#
# The cycle table is a model, not a measurement: one cycle an instruction, stated penalties, no pipeline,
# no cache, no XIP misses, and paired issue ('#') ignored. Calibrate on the device after M0 (C0_TL_CKCNT).
import argparse
import hashlib
import importlib.util
import os
import re
import subprocess
import sys

LABEL = re.compile(r"^([A-Za-z_.$][\w.$]*):\s*$")
INSN = re.compile(r"^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*\t(.*)$")
TARGET = re.compile(r"<([A-Za-z_.$][\w.$]*)(?:\+0x[0-9A-Fa-f]+)? : ([0-9a-f]+) >")
REGS = re.compile(r"\{([^}]*)\}")

# class -> (cycles, measured?)
COSTS = {
    "alu": (1, False),
    "load": (1, False),
    "store": (1, False),
    "float": (1, False),
    "fdiv": (16, False),
    "mul": (1, False),
    "mul64": (2, False),
    "div": (16, False),
    "branch": (2, False),
    "call": (2, False),
    "return": (2, False),
    "push": (1, False),     # per register
    "pop": (1, False),      # per register
    "other": (1, False),
}


def reg_count(text):
    m = REGS.search(text)
    if not m:
        return 1
    n = 0
    for part in m.group(1).split(","):
        part = part.strip()
        r = re.fullmatch(r"r(\d+)-r(\d+)", part)
        n += abs(int(r.group(1)) - int(r.group(2))) + 1 if r else 1
    return n


def classify(text):
    """(class, count) for one instruction's text."""
    t = text.strip().rstrip("#").strip()
    t = re.sub(r"\s*<[^>]*>\s*$", "", t)
    if re.match(r"^\[--sp\] = \{", t):
        return "push", reg_count(t)
    if re.match(r"^\{[^}]*\} = \[sp\+\+\]", t):
        return ("return" if "pc" in t else "pop"), reg_count(t)
    if t == "rts" or t.startswith("rti"):
        return "return", 1
    if re.match(r"^call\b", t):
        return "call", 1
    if re.search(r"\bgoto\b", t):
        return "branch", 1
    if re.match(r"^iff? \(.*\) \{$", t) or re.match(r"^ifs \(.*\) \{$", t):
        return "branch", 1
    if re.search(r"\(f\)", t) or re.search(r"\b(utof|itof|ftoi|ftou)\b", t):
        return ("fdiv", 1) if " / " in t else ("float", 1)
    if re.match(r"^r\d+_r\d+ [+-]?= r\d+ \* r\d+", t):
        return "mul64", 1
    if " / " in t or " % " in t:
        return "div", 1
    if re.search(r"= r\d+ \* ", t) or re.search(r"\*= ", t):
        return "mul", 1
    if re.search(r"=\s*[a-z]?\[", t) or re.match(r"^\{[^}]*\} = \[", t):
        return "load", 1
    if re.match(r"^[a-z]?\[", t):
        return "store", 1
    if re.match(r"^r\d+ [-+*/&|^<>]*=", t) or re.match(r"^(sp|r\d+) [-+]?=", t):
        return "alu", 1
    return "other", 1


def parse(text):
    """{function: [(addr, text), ...]} from objdump -d output (lines without an address are skipped)."""
    funcs, cur = {}, None
    for line in text.splitlines():
        m = LABEL.match(line.strip()) if not INSN.match(line) else None
        if m:
            cur = m.group(1)
            funcs[cur] = []
            continue
        m = INSN.match(line)
        if m and cur is not None:
            funcs[cur].append((int(m.group(1), 16), m.group(3)))
    return funcs


class CostError(Exception):
    pass


def transfers(func, insns):
    """Yield (addr, kind, target_name, target_addr) for calls and jumps; raise on indirect ones."""
    for addr, text in insns:
        t = text.strip()
        if re.match(r"^call\b", t) or re.search(r"\bgoto\b", t):
            m = TARGET.search(t)
            if not m:
                raise CostError(f"{func} at {addr:#x}: indirect or unresolved transfer: {t!r}")
            kind = "call" if t.startswith("call") else "goto"
            yield addr, kind, m.group(1), int(m.group(2), 16)


def backward_branches(func, insns):
    return [(a, ta) for a, kind, name, ta in transfers(func, insns) if kind == "goto" and name == func and ta <= a]


def insn_cost(text):
    cls, n = classify(text)
    return cls, COSTS[cls][0] * n


def func_cost(funcs, name, trips, stack=(), rows=None, classes=None, mult=1):
    """Whole-function cost (all instructions, plus callees), recursively."""
    if name not in funcs:
        raise CostError(f"call to {name}, which is not in the disassembly")
    if name in stack:
        raise CostError(f"recursion: {' -> '.join(stack + (name,))}")
    insns = funcs[name]
    loops = backward_branches(name, insns)
    if loops and name not in trips:
        raise CostError(f"{name} has a loop (backward branch at {loops[0][0]:#x}); give --trips {name}=N")
    n = trips.get(name, 1)
    own = 0
    for _, t in insns:
        cls, c = insn_cost(t)
        own += c
        if classes is not None:
            classes[cls] = classes.get(cls, 0) + c * n * mult
    callee = 0
    for a, kind, target, ta in transfers(name, insns):
        if target != name:          # a call, or a tail call (goto into another function)
            callee += func_cost(funcs, target, trips, stack + (name,), rows, classes, mult * n)
    total = (own + callee) * (trips.get(name, 1))
    if rows is not None:
        rows.append((len(stack), name, len(insns), own, total))
    return total


def per_frame_cost(funcs, entry, trips):
    """The loop body of entry (its single backward branch) plus its callees. Returns (cycles, rows, classes)."""
    if entry not in funcs:
        raise CostError(f"{entry} is not in the disassembly")
    insns = funcs[entry]
    loops = backward_branches(entry, insns)
    if len(loops) != 1:
        raise CostError(f"{entry}: expected one loop (backward branch), found {len(loops)}: cannot locate the per-frame body")
    end, start = loops[0]
    body = [(a, t) for a, t in insns if start <= a <= end]
    classes, own = {}, 0
    for _, t in body:
        cls, c = insn_cost(t)
        classes[cls] = classes.get(cls, 0) + c
        own += c
    rows = [(0, f"{entry} (loop body {start:#x}..{end:#x})", len(body), own, None)]
    total = own
    for a, kind, target, ta in transfers(entry, body):
        if target != entry:
            sub = []
            total += func_cost(funcs, target, trips, (entry,), sub, classes)
            rows.extend(reversed(sub))
    rows[0] = rows[0][:4] + (total,)
    return total, rows, classes


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def load_budget(path):
    here = os.path.dirname(os.path.abspath(__file__))
    spec = importlib.util.spec_from_file_location("check_budget_doc", os.path.join(here, "check_budget_doc.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    raw = mod.read_defines([os.path.join(os.path.dirname(path), "npiq.h"), path])
    return {k: mod.evaluate(k, raw) for k in ("NPIQ_CYC_CEILING", "NPIQ_COST_UNCERTAINTY")}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("objdump")
    ap.add_argument("elf")
    ap.add_argument("--per-frame", required=True)
    ap.add_argument("--trips", action="append", default=[], metavar="FUNC=N")
    ap.add_argument("--budget", default="core/budget.h")
    ap.add_argument("--objects", nargs="*", default=[])
    a = ap.parse_args(argv)

    trips = {}
    for t in a.trips:
        f, n = t.split("=")
        trips[f] = int(n)
    text = subprocess.run([a.objdump, "-d", "-mcpu=r3", a.elf], check=True, capture_output=True, text=True).stdout
    funcs = parse(text)
    budget = load_budget(a.budget)
    ceiling, factor = budget["NPIQ_CYC_CEILING"], budget["NPIQ_COST_UNCERTAINTY"]

    print("npiq static cycle estimate (model, not a measurement)")
    print(f"objdump  {a.objdump}  sha256 {sha256(a.objdump)}")
    print(f"elf      {a.elf}  sha256 {sha256(a.elf)}")
    for o in a.objects:
        print(f"object   {o}  sha256 {sha256(o)}")
    print("cost table (cycles; 'unmeasured' until calibrated on the device after M0):")
    for cls, (c, measured) in COSTS.items():
        unit = " per register" if cls in ("push", "pop") else ""
        print(f"  {cls:7s} {c:3d}{unit}{'' if measured else '  unmeasured'}")
    try:
        total, rows, classes = per_frame_cost(funcs, a.per_frame, trips)
    except CostError as e:
        print(f"FAIL {e}")
        return 1
    print(f"\nper frame, from {a.per_frame}:")
    print(f"  {'function':48s} {'insns':>6s} {'own':>6s} {'total':>6s}")
    for depth, name, n, own, tot in rows:
        print(f"  {'  ' * depth + name:48s} {n:6d} {own:6d} {tot if tot is not None else '':>6}")
    print("  by class: " + ", ".join(f"{k} {v}" for k, v in sorted(classes.items(), key=lambda kv: -kv[1])))
    pct = 100.0 * total / ceiling
    print(f"\nestimate: {total} cycles/frame = {pct:.1f} % of the {ceiling}-cycle ceiling")
    print(f"with the x{factor} uncertainty factor: {total * factor} cycles/frame = {100.0 * total * factor / ceiling:.1f} %")
    if total * factor > ceiling:
        print("FAIL over the ceiling")
        return 1
    print("within the ceiling (x%d)" % factor)
    return 0


if __name__ == "__main__":
    sys.exit(main())
