#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of plan 08-01 (the measuring build): the NP SysEx's refusals, the render's timing counters (the
# reset, the max, the bins' edges, the odd calls, the sum's saturation), the measuring states (W levels, D, M, a load
# ending them; SAVE refused meanwhile: audit S4), W4's TAPE, and AC-16's band counter. Each mutant is written into
# app/npiq/app.c, the simulator is built (make app-host) and the scripts run in order until one fails: the mutant is
# caught. A pattern that no longer applies, or a mutant that does not build, is an error of this script, never a pass.
# The original is always restored (and touched). Nothing else may build while it runs. Run from anywhere:
# python3 -I tests/mutate_perf.py (MUT_ONLY="a,b": only the mutants whose names contain a or b).
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APP = "app/npiq/app.c"
OUT = "build/mutate_perf"
# (name, text, mutant)
M = [
    ("W level 0 taken", "p[3] == 'W' && p[4] >= 1u && p[4] <= 4u", "p[3] == 'W' && p[4] <= 4u"),
    ("W level 5 taken", "p[3] == 'W' && p[4] >= 1u && p[4] <= 4u", "p[3] == 'W' && p[4] >= 1u"),
    ("W without its level taken", "n == 5u && p[3] == 'W'", "p[3] == 'W'"),
    ("a refused frame not counted", "        perf_np_refused++;\n        return 1;", "        return 1;"),
    ("SAVE in a measuring state", "    if (perf_state != PERF_USER) {       /* plan 08-01 (audit S4)",
     "    if (0) {       /* plan 08-01 (audit S4)"),
    ("the reset not honoured", "    if (perf_reset_req != perf_reset_done) {", "    if (0) {"),
    ("the max not kept", "            if (t > perf.max)\n                perf.max = t;", "            (void)t;"),
    ("a bin edge off by one", "b = (t * 843u) >> 20;", "b = (t * 844u) >> 20;"),
    ("the last bin not over", "perf.bins[b < PERF_BINS - 1u ? b : PERF_BINS - 1u]++;", "perf.bins[b < PERF_BINS ? b - (b == 7u) : 6u]++;"),
    ("an odd call timed", "    if (n != APP_BLOCK)\n        perf.odd++;", "    if (0)\n        perf.odd++;"),
    ("the sum never saturates", "            perf.sat = 1;", "            (void)0;"),
    ("a load keeps the state", "        perf_state = PERF_USER;          /* plan 08-01: a load ends a measuring state */",
     "        (void)0;"),
    ("D keeps the state", "        perf_state = PERF_USER;          /* D ends a measuring state", "        (void)0;          /* D ends a measuring state"),
    ("W4 leaves the TAPE disarmed", "        if (!tape.rec_req)\n            npiq_engine_tape_arm(&eng, 1);",
     "        if (!tape.rec_req)\n            (void)0;"),
    ("W4 leaves WEAR", "        m.wear = NPIQ_WEAR_MAX;", "        (void)m;"),
    ("a level below lost", "        if (t < level)\n            perf_track_worst(w, t);", "        if (t + 1u == level)\n            perf_track_worst(w, t);"),
    ("M's JITTER live", "        w->trk[t].live = 0;", "        w->trk[t].live = 1;"),
    ("AC-16 counts two bands as over", "    if (drawn > 2)\n        perf_bands_over++;", "    if (drawn > 1)\n        perf_bands_over++;"),
]
ONLY = [w for w in os.environ.get("MUT_ONLY", "").split(",") if w]
if ONLY:
    M = [m for m in M if any(w in m[0] for w in ONLY)]
SCRIPTS = ["app/npiq/tests/perf.txt", "app/npiq/tests/save.txt"]


def run(cmd, timeout=900):
    try:
        r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=timeout)
        return r.returncode, r.stdout + r.stderr
    except subprocess.TimeoutExpired:
        return 1, "timeout"


def fails(out):
    return next((l for l in out.splitlines() if "FAIL" in l), "rc")


def checks():
    """the first check that fails: (name, detail); None if all pass; ("BUILD", ...) if the mutant does not build"""
    rc, out = run(["make", "--no-print-directory", "app-host"])
    if rc:
        return ("BUILD", out[-300:])
    for s in SCRIPTS:
        rc, out = run(["app/npiq/build/host/npiq_host", s, OUT])
        if rc:
            return (os.path.basename(s), fails(out))
    rc, out = run(["app/npiq/build/host/npiq_host", "app/npiq/tests/perf_log.txt", OUT])
    log = os.path.join(ROOT, OUT, "perf_log.log")
    open(log, "w").write(out)
    rc2, out2 = run([sys.executable, "-I", "tests/check_perf_log.py", log])
    if rc or rc2:
        return ("perf_log", fails(out + out2))
    return None


os.makedirs(os.path.join(ROOT, OUT), exist_ok=True)
orig = open(os.path.join(ROOT, APP)).read()
caught = 0
try:
    base = checks()
    if base:
        print(f"ERROR the unmutated tree fails: {base}")
        sys.exit(2)
    for name, a, b in M:
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            continue
        open(os.path.join(ROOT, APP), "w").write(orig.replace(a, b, 1))
        try:
            r = checks()
        finally:
            open(os.path.join(ROOT, APP), "w").write(orig)
        if r and r[0] == "BUILD":
            print(f"ERROR {name}: does not build: {r[1]}")
            continue
        caught += r is not None
        print(f"{'caught' if r else 'MISSED'}  {name:45s} {' '.join(r) if r else ''}", flush=True)
finally:
    open(os.path.join(ROOT, APP), "w").write(orig)
    os.utime(os.path.join(ROOT, APP))
    run(["make", "--no-print-directory", "app-host"])
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
