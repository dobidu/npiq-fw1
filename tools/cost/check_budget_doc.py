#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - docs/BUDGETS.md must say what core/budget.h says (plan 02-02, AC-1).
#
#   check_budget_doc.py [--self-test] core/budget.h docs/BUDGETS.md
#
# Every table row in the doc whose first cell is a `NPIQ_...` macro is compared with the macro's value,
# evaluated from budget.h and npiq.h (literals, + - * / and parentheses, C unsigned integer semantics).
# A row whose macro is unknown, or whose number differs, fails. Run with python3 -I.
import ast
import os
import re
import sys
import tempfile

DEFINE = re.compile(r"^\s*#define\s+(NPIQ_[A-Z0-9_]+)\s+(.+?)\s*(?:/\*.*)?$")
ROW = re.compile(r"^\|\s*`(NPIQ_[A-Z0-9_]+)`\s*\|\s*([0-9][0-9  ,]*)\s*\|")


def read_defines(paths):
    raw = {}
    for path in paths:
        text = open(path, encoding="utf-8").read()
        text = re.sub(r"\\\n", " ", text)                       # join continued lines
        for line in text.splitlines():
            m = DEFINE.match(line)
            if m:
                raw[m.group(1)] = m.group(2).strip()
    return raw


def evaluate(name, raw, seen=()):
    if name in seen:
        raise ValueError(f"{name}: recursive definition")
    expr = raw[name]
    expr = re.sub(r"\b(\d+)[uUlL]+\b", r"\1", expr)
    expr = re.sub(r"\b(NPIQ_[A-Z0-9_]+)\b",
                  lambda m: str(evaluate(m.group(1), raw, seen + (name,))), expr)
    tree = ast.parse(expr, mode="eval")
    return _eval(tree.body, name)


def _eval(node, name):
    if isinstance(node, ast.Constant) and isinstance(node.value, int):
        return node.value
    if isinstance(node, ast.BinOp):
        a, b = _eval(node.left, name), _eval(node.right, name)
        if isinstance(node.op, ast.Add):
            return a + b
        if isinstance(node.op, ast.Sub):
            return a - b
        if isinstance(node.op, ast.Mult):
            return a * b
        if isinstance(node.op, ast.Div):
            return a // b
    raise ValueError(f"{name}: unsupported expression")


def check(header, doc, out=sys.stdout):
    npiq_h = os.path.join(os.path.dirname(header), "npiq.h")
    raw = read_defines([npiq_h, header])
    rows, errors = 0, []
    for n, line in enumerate(open(doc, encoding="utf-8"), 1):
        m = ROW.match(line)
        if not m:
            continue
        rows += 1
        name, shown = m.group(1), int(re.sub(r"[  ,]", "", m.group(2)))
        if name not in raw:
            errors.append(f"{doc}:{n}: {name} is not in {header}")
            continue
        value = evaluate(name, raw)
        if value != shown:
            errors.append(f"{doc}:{n}: {name} = {shown} in the doc, {value} in {header}")
    for e in errors:
        print("FAIL " + e, file=out)
    if rows == 0:
        print(f"FAIL {doc}: no `NPIQ_...` rows found", file=out)
        return 1
    if not errors:
        print(f"budget doc ok: {rows} rows match {header}", file=out)
    return 1 if errors else 0


def self_test(header, doc):
    """A changed number and an unknown macro must both fail; the real doc must pass."""
    import io
    good = open(doc, encoding="utf-8").read()
    first = next(l for l in good.splitlines() if ROW.match(l))
    name, num = ROW.match(first).group(1), ROW.match(first).group(2).strip()
    cases = {
        "changed number": good.replace(first, first.replace(num, num + "1", 1), 1),
        "unknown macro": good + "\n| `NPIQ_NOT_A_MACRO` | 1 |\n",
    }
    ok = check(header, doc, io.StringIO()) == 0
    for what, text in cases.items():
        with tempfile.NamedTemporaryFile("w", suffix=".md", delete=False, encoding="utf-8") as f:
            f.write(text)
        caught = check(header, f.name, io.StringIO()) == 1
        os.unlink(f.name)
        print(f"self-test {what}: {'caught' if caught else 'MISSED'}")
        ok = ok and caught
    print("self-test " + ("ok" if ok else "FAILED"))
    return 0 if ok else 1


def main():
    args = sys.argv[1:]
    if args and args[0] == "--self-test":
        return self_test(*args[1:])
    if len(args) != 2:
        print("usage: check_budget_doc.py [--self-test] core/budget.h docs/BUDGETS.md", file=sys.stderr)
        return 2
    return check(*args)


if __name__ == "__main__":
    sys.exit(main())
