#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of plan 07-07 (the phase 7 close): RT-03's waiting KEYS key-ups (kept on a refusal, cleared
# when taken, pushed again every frame on FM and CLOUD, through every key-up path: the keys, leaving KEYS, a load's
# edits_drop; the script's queue gate on the panel's pushes) and D1 (a failed settings write said, and written again).
# Each mutant is written into app/npiq/app.c, the simulator is built (make app-host) and keysup.txt, setup.txt, keys.txt,
# fm.txt, cloud.txt and midi.txt run in order until one fails: the mutant is caught. A pattern that no longer applies, or
# a mutant that does not build, is an error of this script, never a pass. The original is always restored (and
# touched). Nothing else may build while it runs. Run from anywhere: python3 tests/mutate_close7.py
# (MUT_ONLY="a,b": only the mutants whose names contain a or b).
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APP = "app/npiq/app.c"
OUT = "build/mutate_close7"
# (name, text, mutant)
M = [
    ("refused key-up not kept", "        up_wait[k][w] |= bit;", "        (void)bit;"),
    ("taken key-up not cleared", "        up_wait[k][w] &= ~bit;", "        (void)w;"),
    ("no retry", "    keys_up_retry();\n    if (st.mode", "    if (st.mode"),
    ("retry on FM only", "    for (k = 0; k < 2u; k++)\n        for (i = 0; i < 128u; i++)\n            if (up_wait[k]",
     "    for (k = 0; k < 1u; k++)\n        for (i = 0; i < 128u; i++)\n            if (up_wait[k]"),
    ("edits_drop bypasses the wait", "        (void)keys_push(&ups[i]);\n    keys_sync(&ks, plat_keys());",
     "        (void)LIVE_PUSH(&ups[i]);\n    keys_sync(&ks, plat_keys());"),
    ("leaving KEYS bypasses the wait", "            (void)keys_push(&ups[i]);\n        keys_sync(&ks, keys);",
     "            (void)LIVE_PUSH(&ups[i]);\n        keys_sync(&ks, keys);"),
    ("panel push not gated (M1)", "    int rc = LIVE_PUSH(n);", "    int rc = npiq_note_push(&eng, n);"),
    ("D1: failed write not said", "            slot_say(sv.slot, UI_S_FAIL);   /* said, as a failed TUNINGs write",
     "            (void)0;   /* said, as a failed TUNINGs write"),
    ("D1: failed write not retried", "            ui.su_flags |= SU_FAILED;", "            (void)0;"),
    ("erase gate blind to owed notes (review RT-01)", "    if (playing_now() || ks.sounding || notes_owed()) {",
     "    if (playing_now() || ks.sounding) {"),
    ("key-up pushed with a note-on's velocity", "                n.vel = 0;\n                n.id = keys_id(&ks);",
     "                n.vel = 1;\n                n.id = keys_id(&ks);"),
]
ONLY = [w for w in os.environ.get("MUT_ONLY", "").split(",") if w]
if ONLY:
    M = [m for m in M if any(w in m[0] for w in ONLY)]


def run(cmd, timeout=600):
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
    for s in ["keysup", "setup", "keys", "fm", "cloud", "midi"]:
        rc, out = run(["app/npiq/build/host/npiq_host", f"app/npiq/tests/{s}.txt", OUT])
        if rc:
            return (s, fails(out))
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
