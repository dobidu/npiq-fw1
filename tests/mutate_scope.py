#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of the SIGNAL screen's scope (plan 05-05): the tap's place in bus_chunk, its decimation and
# carried phase, the mono sum, the saturation, the ring's mask, the index, the on word, attach, the mix buffer left
# alone; and the app side's torn-safe copy and LENS hold (app/npiq/live.c). Each mutant is written into its file;
# then tests/test_scope.c (core/) and tests/test_live.c (the app side, with ui/) are built with gcc. The mutant is
# caught if either test fails. A pattern that no longer applies, or a mutant that does not build, is an error of this
# script, never a pass. The originals are always restored (and touched, so make rebuilds). Never run while building:
# it rewrites core/ and app/ files. Run from anywhere: python3 tests/mutate_scope.py
#
# Not mutated here: the index's store after the data (the UI thread's view; a single-threaded host test cannot see
# the order): the RT review in 05-05-EVIDENCE.md covers it.
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
E = os.path.join(ROOT, "core/engine.c")
L = os.path.join(ROOT, "app/npiq/live.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c",
        "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/tape/tape.c", "core/util/fixed.c",
        "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c", "core/voice/kit.c", "core/voice/fm.c",
        "core/voice/fm_sine.c", "core/voice/fm_patches.c", "core/pitch/tuning.c", "core/pitch/pmod.c",
        "core/pitch/mts.c", "core/voice/cloud.c", "core/voice/cloud_saw.c", "core/voice/cloud_patches.c"]
UI = ["ui/draw.c", "ui/font.c", "ui/stage.c", "ui/strings.c", "ui/wear.c", "ui/opening.c"]
TAP0 = """    if (e->scope && e->scope->on)        /* the SIGNAL screen's scope (plan 05-05): XIP, off unless shown */
        NPIQ_FAR(scope_tap)(e->scope, mix, m, 0u);
"""
TAP1 = """    if (e->scope && e->scope->on)
        NPIQ_FAR(scope_tap)(e->scope, mix, m, 1u);
"""
WEAR = "    npiq_wear_run(&e->wear, mix, m);\n"
LIM = ("    if (src)\n        NPIQ_FAR(npiq_tape_rec_src)(e->tape, mix, m);\n    else if (e->tape)\n        NPIQ_FAR(npiq_tape_rec)(e->tape, mix, m);\n    if (e->tape && e->tape->ext)           /* the next chunk's frames of the outside block */\n        e->tape->ext += 2u * m;\n"
       "    npiq_limit(&e->lim, mix, m);\n")   # the TAPE's record between (plan 06-01; its USB source: 07-04)
# (name, text, mutant, file)
M = [
    # the tap's place in the bus
    ("clean tapped after wear_run", TAP0 + WEAR, WEAR + TAP0, E),
    ("worn tapped before the limiter", LIM + TAP1, TAP1 + LIM, E),
    ("worn tapped before WEAR (both clean)", WEAR + LIM + TAP1, TAP1 + WEAR + LIM, E),
    # the groups (plan 05-07 D2), the index
    ("group not carried (reset each chunk)", "    k = sc->k;\n", "    k = 0u;\n", E),
    ("group's best not carried", "    br = sc->br;\n", "    br = 0;\n", E),
    ("groups of 2", "        if (++k == NPIQ_SCOPE_DECIM) {", "        if (++k == 2u) {", E),
    ("the group's first frame (05-05's point sample)", "        if (k == 0u || r > br) {", "        if (k == 0u) {", E),
    ("the group's last frame on a tie", "        if (k == 0u || r > br) {", "        if (k == 0u || r >= br) {", E),
    ("the smallest residual", "        if (k == 0u || r > br) {", "        if (k == 0u || r < br) {", E),
    ("signed residual, not its size", "        r = r < 0 ? -r : r;\n", "", E),
    ("worn from the group's last frame", "            bw = v;\n        }", "        }\n        bw = v;", E),
    ("index one short", "    sc->n = n + w;", "    sc->n = n + w - (w != 0u);", E),
    ("phase not reported", "    sc->ph = (NPIQ_SCOPE_DECIM - k) & (NPIQ_SCOPE_DECIM - 1u);", "    sc->ph = 0u;", E),
    ("turning on keeps an open group", "        e->scope->k = 0;\n", "", E),
    # the sample
    ("mono sum without the half", "(mix[2u * f] + mix[2u * f + 1u]) * 16384.0f", "(mix[2u * f] + mix[2u * f + 1u]) * 32768.0f", E),
    ("left channel only", "(mix[2u * f] + mix[2u * f + 1u]) * 16384.0f", "(mix[2u * f] + mix[2u * f]) * 16384.0f", E),
    ("no saturation", "    else if (s > 32767.0f)\n        s = 32767.0f;\n    else if (s < -32767.0f)\n        s = -32767.0f;",
     "", E),
    ("saturation at 32000", "    else if (s > 32767.0f)\n        s = 32767.0f;", "    else if (s > 32000.0f)\n        s = 32000.0f;", E),
    ("ring mask off by one", "            sc->clean[(n + w) & (NPIQ_SCOPE_LEN - 1u)] = bc;",
     "            sc->clean[(n + w) & (NPIQ_SCOPE_LEN - 2u)] = bc;", E),
    ("clean and worn rings swapped", "            sc->clean[(n + w) & (NPIQ_SCOPE_LEN - 1u)] = bc;\n            sc->worn[(n + w) & (NPIQ_SCOPE_LEN - 1u)] = bw;",
     "            sc->clean[(n + w) & (NPIQ_SCOPE_LEN - 1u)] = bw;\n            sc->worn[(n + w) & (NPIQ_SCOPE_LEN - 1u)] = bc;", E),
    ("clean scratch from the frame before", "            sc->scratch[f] = scope_q(mix, f);", "            sc->scratch[f] = scope_q(mix, f ? f - 1u : 0u);", E),
    # the mix buffer, the on word, attach
    ("tap writes into the mix buffer", "        int16_t c = sc->scratch[f], v = scope_q(mix, f);",
     "        int16_t c = sc->scratch[f], v = scope_q(mix, f);\n        ((float *)mix)[2u * f] *= 0.5f;", E),
    ("scope_on ignored", TAP0, TAP0.replace("e->scope && e->scope->on", "e->scope"), E),
    ("attach leaves it on", "    s->on = 0;\n    s->n = 0;", "    s->n = 0;", E),
    ("attach keeps the old rings", "        s->clean[i] = 0;\n        s->worn[i] = 0;", "        s->worn[i] = 0;", E),
    ("NULL attach keeps the old scope", "    e->scope = 0;\n    if (!s)\n        return 1u;", "    if (!s)\n        return 1u;", E),
    # the app side: the torn-safe copy, the residual, the LENS hold
    ("torn copy kept (65 entries)", "    return n1 - n0 <= NPIQ_SCOPE_LEN - UI_SIG_COLS;",
     "    return n1 - n0 <= NPIQ_SCOPE_LEN - UI_SIG_COLS + 1u;", L),
    ("torn copy always kept", "    return n1 - n0 <= NPIQ_SCOPE_LEN - UI_SIG_COLS;", "    return 1;", L),
    ("residual from the oldest entries", "        uint32_t j = (n - UI_SIG_COLS + i) & (NPIQ_SCOPE_LEN - 1u);",
     "        uint32_t j = (n + i) & (NPIQ_SCOPE_LEN - 1u);", L),
    ("residual clean - worn", "        int32_t d = (int32_t)worn[j] - (int32_t)clean[j];",
     "        int32_t d = (int32_t)clean[j] - (int32_t)worn[j];", L),
    ("LENS never held", "    if (want == cur || now - *since < 1000u)", "    if (want == cur)", L),
    ("echo ruler: sync and ms seam off by one", "    if (pos < NPIQ_FX_SYNC_MAX) {", "    if (pos <= NPIQ_FX_SYNC_MAX) {", L),
]


def run(binary):
    try:
        t = subprocess.run([binary], cwd=ROOT, capture_output=True, text=True, timeout=900)
        return t.returncode, t.stdout
    except subprocess.TimeoutExpired:
        return 1, "FAIL test_timeout"


files = sorted({m[3] for m in M})
origs = {f: open(f).read() for f in files}
caught = 0
try:
    for name, a, b, f in M:
        orig = origs[f]
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            continue
        open(f, "w").write(orig.replace(a, b, 1))
        cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
        r1 = subprocess.run(cc + ["tests/test_scope.c"] + CORE + ["-o", S + "/ts"], cwd=ROOT, capture_output=True,
                            text=True)
        r2 = subprocess.run(cc + ["tests/test_live.c", "app/npiq/live.c"] + UI + CORE + ["-lm", "-o", S + "/tl"],
                            cwd=ROOT, capture_output=True, text=True)
        open(f, "w").write(orig)
        if r1.returncode or r2.returncode:
            print(f"ERROR {name}: does not build: {(r1.stderr or r2.stderr)[:200]}")
            continue
        rc1, out1 = run(S + "/ts")
        rc2, out2 = run(S + "/tl")
        fails = sorted({l.split()[1] for l in (out1 + out2).splitlines() if l.startswith("FAIL test_")})
        if (rc1 or rc2) and not fails:
            fails = [f"rc={rc1},{rc2}"]
        ok = rc1 != 0 or rc2 != 0
        caught += ok
        print(f"{'caught' if ok else 'MISSED'}  {name:50s} {' '.join(fails)}")
finally:
    for f, orig in origs.items():
        open(f, "w").write(orig)
        os.utime(f)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
