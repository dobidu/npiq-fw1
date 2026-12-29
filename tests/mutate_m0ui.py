#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of plan 07-08 (the first device session's panel findings): M0-UI-01 the knob value's hold,
# M0-UI-02 the navigation buttons' tap window (HOME, FX) and the page start, M0-UI-03 SETUP's toggles by direction,
# M0-UI-04 SAVE's undo hold and its cue, M0-UI-05 the canvas taken (lcd_sync) before a band is drawn; and the stale-band
# check of the navigation walk itself (a forgotten redraw). Each mutant is written into app/npiq/app.c, the simulator is
# built (make app-host) and the scripts run in order until one fails: the mutant is caught. A pattern that no longer
# applies, or a mutant that does not build, is an error of this script, never a pass. The original is always restored
# (and touched). Nothing else may build while it runs. Run from anywhere: python3 -I tests/mutate_m0ui.py
# (MUT_ONLY="a,b": only the mutants whose names contain a or b).
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APP = "app/npiq/app.c"
OUT = "build/mutate_m0ui"
NAV = os.path.join(OUT, "nav_check.txt")
# (name, text, mutant)
M = [
    # M0-UI-01
    ("knob value back to 800 ms", "#define EDIT_HOLD_MS 1500u", "#define EDIT_HOLD_MS 800u"),
    # M0-UI-02
    ("HOME tap window back to 300 ms", "        tap = ui.home == HOME_HELD && !ui.home_turned && now - ui.home_t0 < NAV_TAP_MS;",
     "        tap = ui.home == HOME_HELD && !ui.home_turned && now - ui.home_t0 < HOLD_MS;"),
    ("HOME peek navigates", "        tap = ui.home == HOME_HELD && !ui.home_turned && now - ui.home_t0 < NAV_TAP_MS;",
     "        tap = ui.home == HOME_HELD && !ui.home_turned;"),
    ("FX tap window back to 300 ms", "        if (!ui.fx_used && now - ui.fx_t0 < NAV_TAP_MS)",
     "        if (!ui.fx_used && now - ui.fx_t0 < FX_HOLD_MS)"),
    ("FX peek navigates", "        if (!ui.fx_used && now - ui.fx_t0 < NAV_TAP_MS)", "        if (!ui.fx_used)"),
    ("a turn under FX ignored", "        if (ui.fx_down)\n            ui.fx_used = 1;\n    }",
     "        if (ui.fx_down)\n            (void)0;\n    }"),
    ("a button under FX ignored", "        if (pressed || (btn & ~ui.fx_b0))", "        if (pressed)"),
    ("pages start at 0", "    ui.tpage = ui.ppage = ui.spage = ui.gpage = ui.stpage = 1;", "    (void)0;"),
    # the walk's own check: a redraw forgotten (a new screen owes every band; here only the knob band)
    ("new screen redraws band 0 only", "    ui.m.edit = -1;\n    ui.dirty |= 0x3Fu;\n}\n\n/* ------------------------------------------------------------------ SETUP",
     "    ui.m.edit = -1;\n    ui.dirty |= 1u;\n}\n\n/* ------------------------------------------------------------------ SETUP"),
    # M0-UI-03
    ("SETUP knob flips again", "        if (flip)\n            set.rsv[0] ^= su_rows[r].bit;",
     "        if (1)\n            set.rsv[0] ^= su_rows[r].bit;"),
    ("midi's on taken as the bit set", "on_set = su_rows[r].bit == SET_MIDI_OFF ? 0u : 1u;", "on_set = 1u;"),
    ("no change still flagged", "        if (set.rsv[0] == was) {\n            setup_rows();\n            return;",
     "        if (0) {\n            setup_rows();\n            return;"),
    # M0-UI-04
    ("undo at the tap limit again", "                else if (now - sv.t0 >= SAVE_UNDO_MS)\n                    sv.undo_req = 1;",
     "                else if (1)\n                    sv.undo_req = 1;"),
    ("undo hold 300 ms", "#define SAVE_UNDO_MS 1000u", "#define SAVE_UNDO_MS 300u"),
    ("no cue before the release", "            slot_say(sv.slot, UI_S_UNDO);\n        } else", "            (void)0;\n        } else"),
    ("cue not kept up", "            ui.edit_at = now;            /* held on", "            (void)now;            /* held on"),
    ("cue not taken back", "            ui.m.edit = -1;              /* the cue taken back", "            (void)0;              /* the cue taken back"),
    ("REC does not cancel the armed undo", "        sv.armed = 0;\n    } else if (now - sv.t0 >= SAVE_UNDO_MS) {",
     "        (void)0;\n    } else if (now - sv.t0 >= SAVE_UNDO_MS) {"),
    # M0-UI-05
    ("band drawn without the canvas", "    ui_band b;\n    canvas_take();\n    band_paint(k, &b);",
     "    ui_band b;\n    band_paint(k, &b);"),
    ("opening drawn without the canvas", "        canvas_take();\n        ui_opening_band(&b, ui.open_t);",
     "        ui_opening_band(&b, ui.open_t);"),
]
ONLY = [w for w in os.environ.get("MUT_ONLY", "").split(",") if w]
if ONLY:
    M = [m for m in M if any(w in m[0] for w in ONLY)]
SCRIPTS = ["app/npiq/tests/knob_hold.txt", "app/npiq/tests/save_hold.txt", "app/npiq/tests/setup.txt",
           "app/npiq/tests/signal.txt", "app/npiq/tests/help.txt", "app/npiq/tests/legend.txt",
           "app/npiq/tests/opening.txt", NAV]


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
    return None


os.makedirs(os.path.join(ROOT, OUT), exist_ok=True)
rc, out = run([sys.executable, "-I", "tests/gen_nav_check.py", NAV, "400", "708"])
if rc:
    print(f"ERROR the walk was not written: {out}")
    sys.exit(2)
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
