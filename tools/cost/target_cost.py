#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - static cycle estimate of core/'s audio path on the pi32v2, from the target disassembly
# (plan 02-02, AC-2; docs/BUDGETS.md "Static estimate").
#
#   target_cost.py OBJDUMP ELF --per-frame FUNC [--trips FUNC=N ...] [--budget core/budget.h] [--objects O...]
#   target_cost.py OBJDUMP ELF --per-block FUNC --block N --loop-trips T1,T2,... --budget-name NPIQ_CYC_X [...]
#
# --per-block (plan 03-01): code that runs once per block of N frames, with loops whose trip counts the caller
# states (a worst case, argued in docs/BUDGETS.md). The loops are FUNC's backward branches, grouped by their
# target (one loop per header) and taken in header address order; --loop-trips gives one bound for each, and a
# different number of loops stops the run. A bound N is per entry: the loop body runs at most N times each time
# the loop is entered. A bound @N is a total: the body runs at most N times in the whole block, however often
# the loop is entered (a flow fact, e.g. "8 KIT instruments + 1 on each other TRACK"). An instruction costs its
# cycles times its multiplier: going out from the innermost loop around it, the per-entry bounds multiply until
# a total bound, which multiplies once and ends the walk. A call costs the callee's whole cost times the
# caller's multiplier. The result, divided by the block, is compared with the named budget line (times the
# uncertainty factor).
#
# ELF: core/'s target objects linked together (make cost), so every call names its target.
# The per-frame cost is the body of FUNC's loop (its one backward branch) plus, for every call in it, the
# callee's whole cost, recursively. A callee's cost is the sum of all its instructions (every branch of
# every if counted: an upper bound on any one path); a callee without loops costs its costliest path (plan 03-03). An indirect call or jump, a call to a symbol not in the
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
# the pi32v2 objdump does not know the FPU's 4-byte instructions (-mfprev1: first halfword 3f e5): it prints the first
# halfword as "<unknown instruction>" (no tab, so INSN skips it) and decodes the second as an instruction of its own,
# which may read as anything, a call through a register included (plan 07-04). That second half is the FPU op's.
FPU_HALF = re.compile(r"^\s*[0-9a-f]+:\s+3f e5\s+<unknown instruction>\s*$")
FPU_OP = "fpu"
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


CLOSE = re.compile(r"^\s*\}\s*(<[A-Za-z_.$][\w.$]*(?:\+0x[0-9A-Fa-f]+)? : [0-9a-f]+ >)\s*$")


# clang's jump tables on the pi32v2 ("tbb [r0]" then ".GJTIS6_0_0_:" and the table's bytes): their labels are local
# to the function, and a goto to "<.GJTIE6_0_0_+0x5C : addr >" is a jump inside it (plan 04-02)
JTAB = re.compile(r"^\.GJT\w*$")
JTREF = re.compile(r"<\.GJT\w*")
TABLE_BRANCH = re.compile(r"^tb[bh]\b")


class Funcs(dict):
    """{function: [(addr, text), ...]}; .cond = {function: addresses inside a conditional block ('if (c) {')}."""

    def __init__(self):
        super().__init__()
        self.cond = {}


def parse(text):
    """{function: [(addr, text), ...]} from objdump -d output (lines without an address are skipped).

    In a conditional block the pi32v2 objdump prints the last instruction's target on the block's closing line
    ("call 1668" then "} <npiq_clock_set_bpm : 50884 >"): that target is joined back to the instruction."""
    funcs, cur, depth, fpu = Funcs(), None, 0, False
    for line in text.splitlines():
        if FPU_HALF.match(line):
            fpu = True              # the next halfword is this FPU instruction's second half
            continue
        m = LABEL.match(line.strip()) if not INSN.match(line) else None
        if m and cur is not None and JTAB.match(m.group(1)):
            continue                # a jump table's label (plan 04-02): the table and the code after it stay in cur
        if m:
            cur = m.group(1)
            funcs[cur] = []
            funcs.cond[cur] = set()
            depth = 0
            continue
        m = INSN.match(line)
        if m and fpu:
            fpu = False
            if cur is not None and len(m.group(2).split()) == 2:
                funcs[cur].append((int(m.group(1), 16), FPU_OP))   # one instruction, as the old decode counted it
                continue
        if m and cur is not None:
            addr = int(m.group(1), 16)
            funcs[cur].append((addr, JTREF.sub("<" + cur, m.group(3))))
            if depth > 0:
                funcs.cond[cur].add(addr)
            if m.group(3).rstrip().endswith("{"):
                depth += 1
            continue
        if line.strip().startswith("}") and cur is not None:
            depth = max(0, depth - 1)
        m = CLOSE.match(line)
        if m and cur is not None and funcs[cur] and not TARGET.search(funcs[cur][-1][1]):
            addr, t = funcs[cur][-1]
            funcs[cur][-1] = (addr, t + " " + JTREF.sub("<" + cur, m.group(1)))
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


def successors(funcs, name):
    """{addr: [next addrs]} of a function's instructions, or None when its flow has a cycle (a real loop). A
    conditional goto or return (an 'if (c) goto', or one inside an 'if (c) {' block) also falls through; a goto
    out of the function (a tail call) ends the path."""
    insns = funcs[name]
    cond = getattr(funcs, "cond", {}).get(name, set())
    addrs = [a for a, _ in insns]
    index = {a: i for i, a in enumerate(addrs)}
    succ = {}
    if any(TABLE_BRANCH.match(t.strip()) for _, t in insns):
        return None                 # a table branch's targets are not followed: cost the whole function instead
    for i, (a, t) in enumerate(insns):
        nxt = [addrs[i + 1]] if i + 1 < len(insns) else []
        tt = t.strip()
        cls, _ = classify(t)
        is_cond = a in cond or tt.startswith("if")
        m = TARGET.search(tt)
        if re.search(r"\bgoto\b", tt) and not tt.startswith("call"):
            local = m and m.group(1) == name and int(m.group(2), 16) in index
            tgt = [int(m.group(2), 16)] if local else []
            succ[a] = tgt + (nxt if is_cond else [])
        elif cls == "return":
            succ[a] = nxt if is_cond else []
        else:
            succ[a] = nxt
    # cycle check (iterative DFS, colours)
    colour, stack = {}, [(addrs[0], 0)] if addrs else []
    while stack:
        a, k = stack.pop()
        if k == 0:
            if colour.get(a) == 1:
                return None
            if colour.get(a) == 2:
                continue
            colour[a] = 1
        if k < len(succ[a]):
            stack.append((a, k + 1))
            b = succ[a][k]
            if colour.get(b) == 1:
                return None
            if colour.get(b) is None:
                stack.append((b, 0))
        else:
            colour[a] = 2
    return succ


def longest_path(funcs, name, callee_cost):
    """Cycles of the costliest path through a loop-free function (callee_cost(addr) adds a call's callee), and the
    addresses on it."""
    succ = successors(funcs, name)
    text = dict(funcs[name])
    best, nxt = {}, {}
    order, seen = [], set()

    def visit(a0):                               # post-order without recursion
        st = [(a0, iter(succ[a0]))]
        seen.add(a0)
        while st:
            a, it = st[-1]
            b = next(it, None)
            if b is None:
                st.pop()
                order.append(a)
            elif b not in seen:
                seen.add(b)
                st.append((b, iter(succ[b])))
    visit(funcs[name][0][0])
    for a in order:                              # post-order: successors first
        t = text[a].strip()
        c = insn_cost(text[a])[1]
        tail = max(((best[b], b) for b in succ[a]), default=(0, None))
        if re.search(r"\bgoto\b", t) and not t.startswith("call") and callee_cost(a):
            # a tail call: taken, the callee and the end of this function; not taken (a conditional one), on
            m = TARGET.search(t)
            fall = [b for b in succ[a] if not (m and int(m.group(2), 16) == b)]
            on = max(((best[b], b) for b in fall), default=(0, None))
            if callee_cost(a) >= on[0]:
                best[a], nxt[a] = c + callee_cost(a), None
            else:
                best[a], nxt[a] = c + on[0], on[1]
            continue
        best[a] = c + callee_cost(a) + tail[0]
        nxt[a] = tail[1]
    path, a = [], funcs[name][0][0]
    while a is not None:
        path.append(a)
        a = nxt[a]
    return best[funcs[name][0][0]], path


def func_cost(funcs, name, trips, stack=(), rows=None, classes=None, mult=1, fixed=None):
    """Whole-function cost (all instructions, plus callees), recursively. fixed: {function: cycles a call}, for a
    callee estimated on its own (its own --per-block run): it is not walked, and its cycles count as 'fixed'."""
    if fixed and name in fixed:
        if rows is not None:
            rows.append((len(stack), name + " (fixed, own estimate)", 0, fixed[name], fixed[name]))
        if classes is not None:
            classes["fixed"] = classes.get("fixed", 0) + fixed[name] * mult
        return fixed[name]
    if name not in funcs:
        raise CostError(f"call to {name}, which is not in the disassembly")
    if name in stack:
        raise CostError(f"recursion: {' -> '.join(stack + (name,))}")
    insns = funcs[name]
    if name not in trips and insns and successors(funcs, name) is not None:
        return path_cost(funcs, name, trips, stack, rows, classes, mult, fixed)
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
            callee += func_cost(funcs, target, trips, stack + (name,), rows, classes, mult * n, fixed)
    total = (own + callee) * (trips.get(name, 1))
    if rows is not None:
        rows.append((len(stack), name, len(insns), own, total))
    return total


def path_cost(funcs, name, trips, stack, rows, classes, mult, fixed):
    """A loop-free function: its costliest path, with the callees called on it (each a whole cost)."""
    calls = {a: target for a, kind, target, ta in transfers(name, funcs[name]) if target != name}
    sub_cost = {}

    def callee(a):
        if a not in calls:
            return 0
        if a not in sub_cost:
            sub_cost[a] = func_cost(funcs, calls[a], trips, stack + (name,), None, None, 1, fixed)
        return sub_cost[a]

    total, path = longest_path(funcs, name, callee)
    text = dict(funcs[name])
    own = 0
    for a in path:
        cls, c = insn_cost(text[a])
        own += c
        if classes is not None:
            classes[cls] = classes.get(cls, 0) + c * mult
        tail_skipped = re.search(r"\bgoto\b", text[a]) and a != path[-1]
        if a in calls and not tail_skipped:       # once more, to fill rows and classes along the path
            func_cost(funcs, calls[a], trips, stack + (name,), rows, classes, mult, fixed)
    if rows is not None:
        rows.append((len(stack), name + " (costliest path)", len(path), own, total))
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


def loops_of(func, insns):
    """[(header, last back-edge address)] of func, one per header, in header order."""
    ends = {}
    for a, ta in backward_branches(func, insns):
        ends[ta] = max(a, ends.get(ta, a))
    return sorted(ends.items())


def per_block_cost(funcs, entry, loop_trips, trips, fixed=None, call_bound=None):
    """Whole cost of entry for one block, with stated loop bounds. Returns (cycles, rows, classes). fixed: as for
    func_cost. call_bound: {function: N}, a flow fact per call site: each call of the function in entry runs at most
    N times a block, whatever loops are around it (e.g. a call made only for the KIT's events)."""
    if entry not in funcs:
        raise CostError(f"{entry} is not in the disassembly")
    insns = funcs[entry]
    loops = loops_of(entry, insns)
    if len(loops) != len(loop_trips):
        raise CostError(f"{entry}: {len(loops)} loops in the disassembly "
                        f"({', '.join(f'{h:#x}..{e:#x}' for h, e in loops)}), {len(loop_trips)} bounds given")

    def bound(n):
        n = str(n)
        return (int(n[1:]), True) if n.startswith("@") else (int(n), False)

    def mult(a):
        around = [((h, e), bound(n)) for (h, e), n in zip(loops, loop_trips) if h <= a <= e]
        around.sort(key=lambda x: x[0][1] - x[0][0])          # innermost first
        m = 1
        for _, (n, total) in around:
            m *= n
            if total:
                break
        return m

    classes, own, callee = {}, 0, 0
    rows = []
    calls = {a: target for a, kind, target, ta in transfers(entry, insns) if target != entry}
    for a, t in insns:
        cls, c = insn_cost(t)
        k = mult(a)
        if a in calls and call_bound and calls[a] in call_bound:
            k = min(k, call_bound[calls[a]])
        classes[cls] = classes.get(cls, 0) + c * k
        own += c * k
        if a in calls:
            sub = []
            callee += func_cost(funcs, calls[a], trips, (entry,), sub, classes, k, fixed) * k
            rows.extend((d, f"{n} (x{k})", ni, o, tot * k if tot is not None else None) for d, n, ni, o, tot in reversed(sub))
    rows.insert(0, (0, f"{entry} (whole, loops bounded)", len(insns), own, own + callee))
    for (h, e), n in zip(loops, loop_trips):
        rows.append((1, f"loop {h:#x}..{e:#x} bound {n}", sum(1 for a, _ in insns if h <= a <= e), mult(h), None))
    return own + callee, rows, classes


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
    return {k: mod.evaluate(k, raw) for k in raw if k.startswith("NPIQ_CYC_") or k == "NPIQ_COST_UNCERTAINTY"}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("objdump")
    ap.add_argument("elf")
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--per-frame")
    mode.add_argument("--per-block")
    ap.add_argument("--block", type=int, default=256)
    ap.add_argument("--loop-trips", default="")
    ap.add_argument("--budget-name", default="NPIQ_CYC_CEILING")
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
    if a.per_block:
        return block_report(a, funcs, trips, budget, factor)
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


def block_report(a, funcs, trips, budget, factor):
    bounds = [x for x in a.loop_trips.split(",") if x]
    if a.budget_name not in budget:
        print(f"FAIL {a.budget_name} is not in {a.budget}")
        return 1
    try:
        total, rows, classes = per_block_cost(funcs, a.per_block, bounds, trips)
    except CostError as e:
        print(f"FAIL {e}")
        return 1
    print(f"\nper block of {a.block} frames, from {a.per_block}:")
    print(f"  {'function / loop':48s} {'insns':>6s} {'own':>6s} {'total':>6s}")
    for depth, name, n, own, tot in rows:
        print(f"  {'  ' * depth + name:48s} {n:6d} {own:6d} {tot if tot is not None else '':>6}")
    print("  by class: " + ", ".join(f"{k} {v}" for k, v in sorted(classes.items(), key=lambda kv: -kv[1])))
    lim = budget[a.budget_name]
    per = total / a.block
    print(f"\nestimate: {total} cycles/block = {per:.1f} cycles/frame; {a.budget_name} = {lim}")
    print(f"with the x{factor} uncertainty factor: {per * factor:.1f} cycles/frame = {100.0 * per * factor / lim:.0f} % of {a.budget_name}")
    if per * factor > lim:
        print(f"FAIL over {a.budget_name}")
        return 1
    print(f"within {a.budget_name} (x{factor})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
