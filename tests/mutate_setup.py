#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of plan 07-06 (SETUP, the settings, the tempo control, the opening): the settings' bits, what a
# record from before or after 07-06 means, when the write is taken, the tempo's step, clamp, refusal and undo, the
# cursor, OCT-, the opening's skip, its time per pass, its last frame and its turn, CLEAN through the row, midi off,
# clock int. Each mutant is written into its file, then the checks run in order until one fails: tests/test_ui.c (gcc),
# the SETUP and opening goldens (host/ui_render against tests/golden/ui/ui.sha256), and the simulator (make app-host)
# on setup.txt, opening.txt, tempo.txt and tempo_cmd.txt, with app-test's comparisons (the shots against ui_render, the
# opening's frames against its goldens, the knob's recording against the command's). The mutant is caught if one
# fails. A pattern that no longer applies, or a mutant that does not build, is an error of this script, never a pass.
# The originals are always restored (and touched). Nothing else may build while it runs. Run from anywhere:
# python3 tests/mutate_setup.py (MUT_ONLY="a,b": only the mutants whose names contain a or b).
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mutset-")
APP = "app/npiq/app.c"
OPN = "ui/opening.c"
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c",
        "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/util/fixed.c",
        "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c",
        "core/voice/kit.c", "core/voice/fm.c", "core/voice/fm_sine.c", "core/voice/fm_patches.c", "core/pitch/tuning.c",
        "core/pitch/pmod.c", "core/pitch/mts.c", "core/voice/cloud.c", "core/voice/cloud_saw.c",
        "core/voice/cloud_patches.c", "core/tape/tape.c"]
UI = ["ui/draw.c", "ui/font.c", "ui/stage.c", "ui/strings.c", "ui/wear.c", "ui/opening.c"]
SCENES = ["opening-0", "opening-bidu-half", "opening-npiq", "opening-fm-half", "opening-end", "setup", "setup-cursor2",
          "help-setup"]
OPENING = ["0", "bidu-half", "npiq", "fm-half", "end"]
# (name, file, text, mutant)
M = [
    # the settings
    ("bits: clock int / midi off swapped", APP, "#define SET_CLK_INT  0x02u", "#define SET_CLK_INT  0x04u"),
    ("rsv 0: midi off", APP, "    midi_off_rt = (uint8_t)((set.rsv[0] & SET_MIDI_OFF) != 0u);",
     "    midi_off_rt = (uint8_t)((set.rsv[0] & SET_MIDI_OFF) == 0u);"),
    ("load: rsv zeroed again (M1)", APP, "    set.rsv[0] &= (uint8_t)SET_BITS;", "    set.rsv[0] = 0;"),
    ("load: unknown bits kept", APP, "    set.rsv[0] &= (uint8_t)SET_BITS;", "    (void)0;"),
    ("write: taken while playing", APP, "        sv.slot_at = plat_ms() - SLOT_HOLD_MS;",
     "        sv.slot_at = plat_ms() - SLOT_HOLD_MS;\n        (void)plat_store_save(OBJ_SETTINGS, &set, sizeof set);"),
    ("write: a failed one not retried (S5)", APP, "            ui.su_flags |= SU_FAILED;", "            (void)0;"),
    # the tempo
    ("tempo: 0.5 BPM a detent", APP,
     "                if (tempo_set((int32_t)bpm100 + e * (sel ? 10 : 100), 1))",
     "                if (tempo_set((int32_t)bpm100 + e * (sel ? 10 : 50), 1))"),
    ("tempo: 0.1 without SEL", APP,
     "                if (tempo_set((int32_t)bpm100 + e * (sel ? 10 : 100), 1))",
     "                if (tempo_set((int32_t)bpm100 + e * (sel ? 100 : 10), 1))"),
    ("tempo: not clamped", APP, "    v = clampi(v, (int)NPIQ_BPM100_MIN, (int)NPIQ_BPM100_MAX);",
     "    v = clampi(v, 1, 99999);"),
    ("tempo: taken under F8", APP, "    if (panel && clock_leads()) {", "    if (panel && clock_leads() && 0) {"),
    ("tempo: bpm command refused under F8", APP, "    if (panel && clock_leads()) {", "    if (clock_leads()) {"),
    ("tempo: no undo gesture (S1)", APP, "        slots_gesture(view());           /* the undo's",
     "        (void)0;           /* the undo's"),
    ("setup tempo row: 10 BPM a detent", APP, "        if (tempo_set((int32_t)bpm100 + e * (sel ? 10 : 100), 1))\n            show_edit(0,",
     "        if (tempo_set((int32_t)bpm100 + e * (sel ? 10 : 1000), 1))\n            show_edit(0,"),
    # the cursor, the leave
    ("cursor: no wrap", APP, "    ui.su_row = (uint8_t)((ui.su_row + e % (int)SU_ROWS + (int)SU_ROWS) % (int)SU_ROWS);",
     "    ui.su_row = (uint8_t)clampi(ui.su_row + e, 0, (int)SU_ROWS - 1);"),
    ("cursor: no scroll", APP, "        ui.su_top = (uint8_t)(ui.su_row - 3u);", "        ui.su_top = ui.su_top;"),
    ("OCT-: not leaving", APP, "        if (down >> B_OCTDN & 1u)\n            setup_back();",
     "        if (0)\n            setup_back();"),
    ("back: page 1 always", APP, "    if (ui.su_from & 0x10u)\n        set_screen(from);", "    (void)0;"),
    ("about: changes something", APP, "        HOST_COUNT(su_ro);               /* about: read only */",
     "        set.rsv[0] ^= SET_CLEAN;"),
    # CLEAN, midi, clock
    ("clean row: not the command", APP, "    ui.clean = (uint8_t)((set.rsv[0] & SET_CLEAN) != 0u);", "    (void)0;"),
    ("midi off: pending offs dropped (M2)", APP, "        midi_take(&mo, &none, t24, n, 0);",
     "        mo.r = mo.w;\n        (void)none;"),
    ("midi off: new notes still out", APP, "    if (midi_off_rt) {                   /* SETUP's midi off",
     "    if (0) {                   /* SETUP's midi off"),
    ("midi off: CC still out", APP, "        if (mid.resync || !mid.listen || midi_off_rt) {",
     "        if (mid.resync || !mid.listen) {"),
    ("clock int: FC stops the transport", APP, "            if (clock_int()) {           /* SETUP's clock int",
     "            if (clock_int() && m.a != 0xFCu) {           /* SETUP's clock int"),
    ("clock int: F8 followed", APP, "            if (clock_int()) {           /* SETUP's clock int",
     "            if (0) {           /* SETUP's clock int"),
    # the opening
    ("opening: not skippable", APP, "    if (raw | rawk) {                    /* skipped:", "    if (0) {                    /* skipped:"),
    ("opening: the skip press acts", APP, "        ui.mask_b |= raw;\n        ui.mask_k |= rawk;\n        ui.open_state = OPEN_DONE;",
     "        ui.open_state = OPEN_DONE;"),
    ("opening: t per band (M4)", APP,
     "        ui.open_t = (uint16_t)t;         /* (the length is under 65 536 ms) */\n    }",
     "    }\n    ui.open_t = (uint16_t)(now - ui.open_t0);"),
    ("opening: last frame bidu", OPN, "        glyphs_plain(b, ui_str(UI_S_OPN_NPIQ), UI_OPEN_X, UI_OPEN_Y_A, -1);",
     "        box_turned(b, ui_str(UI_S_OPN_BIDU), 0, 4, UI_OPEN_X, UI_OPEN_Y_A, 0);"),
    ("opening: turn table entry 6 off by one", OPN, "8192, 4240, 0,\n", "8192, 4240, 4240,\n"),
    ("opening: steps off by one", OPN, "    k = 1u + (t - t0) / step;", "    k = (t - t0) / step;"),
    ("opening: never ends", APP, "        if (t >= ui_opening_len()) {", "        if (t >= 0x7FFFFFFFu) {"),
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
other = open(os.path.join(ROOT, "app/npiq/tests/tempo_cmd.txt")).read()
other = other.replace("bpm 12650\n", "bpm 12600\n").replace("expect bpm100 12650\n", "expect bpm100 12600\n")
open(os.path.join(S, "tempo_other.txt"), "w").write(other.replace("tempo_cmd.wav", "tempo_other.wav"))


def fails(out):
    return next((l for l in out.splitlines() if "FAIL" in l), "rc")


def checks():
    """the first check that fails: (name, detail); None if all pass; ("BUILD", ...) if the mutant does not build"""
    rc, out = run(cc + ["tests/test_ui.c", "host/png.c", "host/ui_fixtures.c", "app/npiq/layers.c"] + UI +
                  ["-lm", "-o", S + "/tu"])
    if rc:
        return ("BUILD", out[:300])
    rc, out = run([S + "/tu"])
    if rc:
        return ("test_ui", fails(out))
    rc, out = run(cc + ["host/ui_render.c", "host/png.c", "host/ui_fixtures.c", "app/npiq/live.c", "app/npiq/layers.c"]
                  + UI + objs + ["-lm", "-o", S + "/ur"])
    if rc:
        return ("BUILD", out[:300])
    for sc in SCENES:
        p = os.path.join(S, sc + ".png")
        rc, out = run([S + "/ur", "--scene", sc, "--out", p])
        if rc or hashlib.sha256(open(p, "rb").read()).hexdigest() != gold[sc + ".png"]:
            return ("golden", sc)
    for sc in ["demo", "app-setup"]:
        run([S + "/ur", "--scene", sc, "--out", os.path.join(S, "ref_" + sc + ".png")])
    rc, out = run(["make", "--no-print-directory", "app-host"])
    if rc:
        return ("BUILD", out[-300:])
    sim = "app/npiq/build/host/npiq_host"
    for s in ["setup", "opening", "tempo", "tempo_cmd"]:
        rc, out = run([sim, f"app/npiq/tests/{s}.txt", S])
        if rc:
            return (s, fails(out))
    rc, out = run([sim, os.path.join(S, "tempo_other.txt"), S])
    if rc:
        return ("tempo_other", fails(out))
    pairs = [("setup.png", "ref_app-setup.png"), ("setup-clean-row.png", "setup-clean-cmd.png"),
             ("opening-stage.png", "ref_demo.png"), ("opening-skip.png", "ref_demo.png")]
    pairs += [(f"opening-{o}.png", os.path.join(ROOT, f"tests/golden/ui/opening-{o}.png")) for o in OPENING]
    for a, b in pairs:
        rc, out = run(["python3", "-I", "tests/check_app_sim.py", "png", os.path.join(S, a), os.path.join(S, b)])
        if rc:
            return ("png", a)
    rc, out = run(["python3", "-I", "tests/check_app_sim.py", "same", os.path.join(S, "tempo_knob.wav"),
                   os.path.join(S, "tempo_cmd.wav"), os.path.join(S, "tempo_other.wav")])
    if rc:
        return ("same", fails(out))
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
