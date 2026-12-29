#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - plan 08-01 (audit S3): the measuring readout's lines, as the simulator prints them ("perf log": "LG <line>"),
# checked against their documented form (docs/APP.md "Measuring build"): 40 ASCII characters at most each, the keys in
# order, every value a number (stack: -1 allowed). tools/device/npiq_perf.py parses the same form.
# Usage: python3 -I tests/check_perf_log.py LOG
import re
import sys

FORM = [
    r"npiq perf 1 build [0-9a-f]{1,8}",
    r"state (user|w1|w2|w3|w4|demo|midi) khz \d+",
    r"render n \d+ mean \d+ max \d+",
    r"bins0 \d+ \d+ \d+ \d+",
    r"bins4 \d+ \d+ \d+ \d+",
    r"nested \d+ odd \d+ sat [01]",
    r"audio cpu \d+ xruns \d+",
    r"ui bands \d+ over \d+ pass \d+",
    r"stack main -?\d+ irq -?\d+",
    r"midi sent \d+ late \d+",
    r"np taken \d+ refused \d+",
]


def main():
    lines = [l[3:].rstrip("\n") for l in open(sys.argv[1]) if l.startswith("LG ")]
    bad = 0
    if len(lines) % len(FORM) or not lines:
        print(f"FAIL {len(lines)} lines, not a whole number of readouts ({len(FORM)} lines each)")
        return 1
    for i, l in enumerate(lines):
        f = FORM[i % len(FORM)]
        if len(l) > 40 or not l.isascii() or not re.fullmatch(f, l):
            print(f"FAIL line {i + 1}: {l!r} (form {f}, {len(l)} chars)")
            bad += 1
    for k in range(0, len(lines), len(FORM)):
        b = [int(x) for x in lines[k + 3].split()[1:] + lines[k + 4].split()[1:]]
        n = int(lines[k + 2].split()[2])
        if n and not 990 <= sum(b) <= 1000:
            print(f"FAIL readout {k // len(FORM) + 1}: the bins' per mille sum {sum(b)}")
            bad += 1
    if bad:
        return 1
    print(f"perf readout ok: {len(lines) // len(FORM)} readouts, {len(lines)} lines")
    return 0


if __name__ == "__main__":
    sys.exit(main())
