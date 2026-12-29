#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of plan 07-05 (the LAYERS' legends, the help, the lights): the tables (a key, an action, an
# argument, a step's keys past the length, the emphasis), the overlay's one gate (worn, red, skipped), the 300 ms edges,
# the release's redraw, one LAYER at a time, the sub-states, HOME's tap and hold, what help ignores, REC's and SEL's
# lights, a turn ending the legend, and (Task 3) the breath and SAVE's blink. Each mutant is written into its file, then
# the checks run in order until one fails: tests/test_ui.c (built with gcc), the overlay goldens (host/ui_render
# against tests/golden/ui/ui.sha256), and the simulator (make app-host) on legend.txt, help.txt, leds.txt (with
# tests/check_leds.py) and the generated self-check (tests/gen_layers_check.py), the shots against ui_render's
# app-* references. The mutant is caught if one fails. A pattern that no longer applies, or a mutant that does not
# build, is an error of this script, never a pass. The originals are always restored (and touched). Nothing else may
# build while it runs. Run from anywhere: python3 tests/mutate_layers.py (MUT_ONLY="a,b": only the mutants whose names
# contain a or b).
#
# Not a mutant, with the reason (equivalent): the overlay's bands passed to the wear pass (the return after ovl_band
# dropped). The wear pass changes the data colours only (ui/palette.h's whitelist) and the overlay draws none.
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mutlay-")
LAY = "app/npiq/layers.c"
APP = "app/npiq/app.c"
STG = "ui/stage.c"
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c",
        "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/util/fixed.c",
        "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c",
        "core/voice/kit.c", "core/voice/fm.c", "core/voice/fm_sine.c", "core/voice/fm_patches.c", "core/pitch/tuning.c",
        "core/pitch/pmod.c", "core/pitch/mts.c", "core/voice/cloud.c", "core/voice/cloud_saw.c",
        "core/voice/cloud_patches.c", "core/tape/tape.c"]
UI = ["ui/draw.c", "ui/font.c", "ui/stage.c", "ui/strings.c", "ui/wear.c", "ui/opening.c"]   # (opening: 07-06)
SCENES = ["legend-arp", "legend-save", "legend-copy", "legend-fx", "legend-rec-keys", "legend-rec-steps",
          "legend-sel-keys", "legend-sel-steps", "help-stage", "help-stage2", "help-time", "help-time2", "help-pitch",
          "help-pitch2", "help-sound", "help-sound2", "help-signal", "help-signal2"]
SCRIPTS = [s for s in ["legend", "help", "leds"] if os.path.exists(os.path.join(ROOT, f"app/npiq/tests/{s}.txt"))]
# (name, file, text, mutant)
M = [
    # the tables
    ("arp: w7 / w8 swapped", LAY, "KW(7, UI_S_REV, LACT_REV, 0), KW(8, UI_S_HALF, LACT_HALF, 0)",
     "KW(7, UI_S_HALF, LACT_HALF, 0), KW(8, UI_S_REV, LACT_REV, 0)"),
    ("arp: repeat 1/4 says 1/8", LAY, "B(UI_S_W, 2, 0, UI_S_REP, 4, LACT_REPEAT, 0, WK(2))",
     "B(UI_S_W, 2, 0, UI_S_REP, 4, LACT_REPEAT, 1, WK(2))"),
    ("save: slot 8 not listed", LAY, "KW(5, bot, act, 4), KW(6, bot, act, 5), KW(7, bot, act, 6), KW(8, bot, act, 7)",
     "KW(5, bot, act, 4), KW(6, bot, act, 5), KW(7, bot, act, 6), NO"),
    ("fx: the hit on w2", LAY, "{ KW(1, UI_S_HIT, LACT_HIT, 0), NO,", "{ KW(2, UI_S_HIT, LACT_HIT, 0), NO,"),
    ("rec: OP4 mutes TRACK 3", LAY, "KOP(4, UI_S_MUTE, LACT_MUTE, 3)", "KOP(4, UI_S_MUTE, LACT_MUTE, 2)"),
    ("rec steps: the type not listed", LAY, "NO, NO, NO, MUTE4, TYPES, NO, NO, NO, NO, NO, NO }",
     "NO, NO, NO, MUTE4, NO, NO, NO, NO, NO, NO, NO, NO }"),
    ("steps' keys: past the length listed", LAY,
     "    return b->act == LACT_CLEAR || b->act == LACT_STEP ? b->keys & whites_in : b->keys;",
     "    (void)whites_in;\n    return b->keys;"),
    ("sel: OP1 focuses FM", LAY, "KOP(1, UI_S_KIT, LACT_FOCUS, 0)", "KOP(1, UI_S_KIT, LACT_FOCUS, 1)"),
    ("sel steps: SCENE A / B swapped", LAY, "UI_S_SCENE_A, 0, LACT_SCENE, 0,", "UI_S_SCENE_A, 0, LACT_SCENE, 1,"),
    ("find: a range's argument not counted", LAY, "            *arg = t[i].arg + n;", "            *arg = t[i].arg;"),
    ("hi: nothing strong", LAY, "        if (on)\n            hi = (uint16_t)(hi | 1u << i);", "        (void)on;"),
    ("help: SEQ says save", LAY, "H(UI_S_SEQ, UI_S_KEYMODE)", "H(UI_S_SEQ, UI_S_SAVE)"),
    # the overlay's gate (ui/stage.c)
    ("overlay: over the status band", STG, "    else if (band >= 1 && band <= 4 && m->ovl != UI_OVL_NONE && m->blk) {",
     "    else if (band >= 1 && band <= 5 && m->ovl != UI_OVL_NONE && m->blk && band < 6) {"),
    ("overlay: strong frame red", STG, "UI_BAND_H - 2, strong ? UI_C_TEXT : UI_C_GRID);",
     "UI_BAND_H - 2, strong ? UI_C_RED : UI_C_GRID);"),
    ("overlay: never drawn", STG, "    else if (band >= 1 && band <= 4 && m->ovl != UI_OVL_NONE && m->blk) {",
     "    else if (0) {"),
    ("overlay: a range drawn without its end", STG, "        if (!which && b->n1) {", "        if (0) {"),
    # the app: edges, the redraw, one LAYER, the sub-states
    ("legend at 250 ms", APP, "now - ui.lay_t0 >= HOLD_MS && !ui.lay_turned", "now - ui.lay_t0 >= HOLD_MS - 50u && !ui.lay_turned"),
    ("legend at 350 ms", APP, "now - ui.lay_t0 >= HOLD_MS && !ui.lay_turned", "now - ui.lay_t0 >= HOLD_MS + 50u && !ui.lay_turned"),
    ("help at 250 ms", APP, "ui.home == HOME_HELD && now - ui.home_t0 >= HOLD_MS)", "ui.home == HOME_HELD && now - ui.home_t0 >= HOLD_MS - 50u)"),
    ("release: bands 1-4 not redrawn", APP, "        ui.m.hi = hi;\n        ui.dirty |= 0x1Eu;", "        ui.m.hi = hi;"),
    ("one LAYER: the last one down wins", APP, "    for (i = 0; i < 5u && ui.lay_btn == LAY_NONE; i++)", "    for (i = 0; i < 5u; i++)"),
    ("an ignored FX holds", APP, "b == B_FX ? ui.fx_down :", "b == B_FX ? (int)(plat_buttons() >> B_FX & 1u) :"),
    ("SAVE + REC: no copy state", APP, "((btn >> B_REC & 1u) ? LAYER_COPY : LAYER_SAVE)", "LAYER_SAVE"),
    ("REC: the mode ignored", APP, "(st.mode == STEPS_MODE_KEYS ? LAYER_REC_KEYS : LAYER_REC_STEPS)", "LAYER_REC_STEPS"),
    ("a turn keeps the legend", APP, "now - ui.lay_t0 >= HOLD_MS && !ui.lay_turned", "now - ui.lay_t0 >= HOLD_MS"),
    # HOME
    ("HOME: a hold is a tap", APP, "        tap = ui.home == HOME_HELD && !ui.home_turned && now - ui.home_t0 < NAV_TAP_MS;",
     "        tap = ui.home == HOME_HELD && !ui.home_turned;"),
    ("HOME: under a LAYER heard", APP, "        if (ui.lay_btn != LAY_NONE)\n            ui.home = HOME_IGN;",
     "        if (0)\n            ui.home = HOME_IGN;"),
    ("help: keys heard", APP, "        ui.mask_k |= rawk & ~ui.home_k0;", "        (void)ui.home_k0;"),
    ("help: buttons heard", APP, "        ui.mask_b |= raw & ~ui.home_b0 & ~(1u << B_HOME);", "        (void)ui.home_b0;"),
    ("help: ignored until HOME let go only", APP, "    ui.mask_b &= raw;                    /* let go: heard again */",
     "    ui.mask_b &= (raw >> B_HOME & 1u) ? raw : 0u;   /* let go: heard again */"),
    # the lights
    ("lights: REC and SEL as before", APP, "    if (ui.lay_state >= LAYER_REC_KEYS && (ui.m.ovl == UI_OVL_LEGEND || ui.lay_used)) {",
     "    if (0) {"),
    ("lights: listed keys left dark", APP, "        ui.led_dim = (ui.led_dim & m) | (m & ~(ui.led_bright | ui.led_mid));",
     "        ui.led_dim &= m;"),
    # the breath and SAVE's blink (Task 3)
    ("SAVE blinks at 2 Hz", APP, "(plat_ms() / 500u & 1u)", "(plat_ms() / 250u & 1u)"),
    ("breath: never set", APP, "        if (ns != ui.dim_ns) {", "        if (0) {"),
    ("breath: set every frame", APP, "        if (ns != ui.dim_ns) {", "        if (1) {"),
    ("breath: a 2 s period", LAY, "    return layers_breath_tab[ms % LAYERS_BREATH_MS * LAYERS_BREATH_N / LAYERS_BREATH_MS];",
     "    return layers_breath_tab[ms % 2000u * LAYERS_BREATH_N / 2000u];"),
    ("breath: an entry off", LAY, "    2000, 2118, 2234,", "    2100, 2118, 2234,"),
    ("lights: a REC tap flashes the table", APP,
     "    if (ui.lay_state >= LAYER_REC_KEYS && (ui.m.ovl == UI_OVL_LEGEND || ui.lay_used)) {",
     "    if (ui.lay_state >= LAYER_REC_KEYS) {"),
]
ONLY = [w for w in os.environ.get("MUT_ONLY", "").split(",") if w]
if ONLY:
    M = [m for m in M if any(w in m[0] for w in ONLY)]
cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]


def run(cmd, timeout=600):
    try:
        r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, timeout=timeout)
        return r.returncode, r.stdout + r.stderr
    except subprocess.TimeoutExpired:
        return 1, "timeout"


objs = []
for i, c in enumerate(CORE):
    o = os.path.join(S, f"c{i}.o")
    rc, out = run(cc + ["-c", c, "-o", o])
    if rc:
        print(f"ERROR core does not build: {out[:200]}")
        sys.exit(2)
    objs.append(o)
gold = {}
for line in open(os.path.join(ROOT, "tests/golden/ui/ui.sha256")):
    h, n = line.split()
    gold[n] = h
run(["python3", "-I", "tests/gen_layers_check.py", os.path.join(S, "layers_check.txt")])


def checks():
    """the first check that fails: (name, detail); None if all pass; ("BUILD", ...) if the mutant does not build"""
    rc, out = run(cc + ["tests/test_ui.c", "host/png.c", "host/ui_fixtures.c", "app/npiq/layers.c"] + UI +
                  ["-lm", "-o", S + "/tu"])
    if rc:
        return ("BUILD", out[:300])
    rc, out = run([S + "/tu"])
    if rc:
        return ("test_ui", next((l for l in out.splitlines() if "FAIL" in l), "rc"))
    rc, out = run(cc + ["host/ui_render.c", "host/png.c", "host/ui_fixtures.c", "app/npiq/live.c", "app/npiq/layers.c"]
                  + UI + objs + ["-lm", "-o", S + "/ur"])
    if rc:
        return ("BUILD", out[:300])
    for sc in SCENES:
        p = os.path.join(S, sc + ".png")
        rc, out = run([S + "/ur", "--scene", sc, "--out", p])
        if rc or hashlib.sha256(open(p, "rb").read()).hexdigest() != gold[sc + ".png"]:
            return ("golden", sc)
    for sc in ["app-legend-arp", "app-legend-save", "app-help-stage"]:
        run([S + "/ur", "--scene", sc, "--out", os.path.join(S, "ref_" + sc + ".png")])
    rc, out = run(["make", "--no-print-directory", "app-host"])
    if rc:
        return ("BUILD", out[-300:])
    sim = "app/npiq/build/host/npiq_host"
    for s in SCRIPTS:
        rc, out = run([sim, f"app/npiq/tests/{s}.txt", S])
        open(os.path.join(S, s + ".log"), "w").write(out)
        if rc:
            return (s, next((l for l in out.splitlines() if "FAIL" in l), "rc"))
        if s == "leds":
            rc, out = run(["python3", "-I", "tests/check_leds.py", os.path.join(S, "leds.log")])
            if rc:
                return ("check_leds", next((l for l in out.splitlines() if "FAIL" in l), "rc"))
    rc, out = run([sim, os.path.join(S, "layers_check.txt"), S])
    if rc:
        return ("self-check", next((l for l in out.splitlines() if "FAIL" in l), "rc"))
    for a, b in [("legend-arp", "app-legend-arp"), ("legend-save", "app-legend-save"), ("help-stage", "app-help-stage")]:
        rc, out = run(["python3", "-I", "tests/check_app_sim.py", "png", os.path.join(S, a + ".png"),
                       os.path.join(S, "ref_" + b + ".png")])
        if rc:
            return ("png", a)
    return None


origs = {f: open(os.path.join(ROOT, f)).read() for f in {m[1] for m in M}}
caught = 0
try:
    base = checks()
    if base:
        print(f"ERROR the unmutated tree fails: {base}")
        sys.exit(2)
    for name, f, a, b in M:
        o = origs[f]
        if o.count(a) != 1:                # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {o.count(a)} times")
            continue
        open(os.path.join(ROOT, f), "w").write(o.replace(a, b, 1))
        try:
            r = checks()
        finally:
            open(os.path.join(ROOT, f), "w").write(o)
        if r and r[0] == "BUILD":
            print(f"ERROR {name}: does not build: {r[1]}")
            continue
        caught += r is not None
        print(f"{'caught' if r else 'MISSED'}  {name:45s} {' '.join(r) if r else ''}", flush=True)
finally:
    for f, o in origs.items():
        open(os.path.join(ROOT, f), "w").write(o)
        os.utime(os.path.join(ROOT, f))
    run(["make", "--no-print-directory", "app-host"])
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
