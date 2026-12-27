#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of MIDI (plan 07-03): the render's tap in core/engine.c (the merge, the pulse's frame, the
# room rule, the MIDI-in mark) and app/npiq/midi.c (the time line, the ring's room, off before on, orphans, the
# KIT / TAPE note offs, Start / Stop, no echo, the parser, the CC map and its scales). Each mutant is written into its
# file; then tests/test_midi_tap.c and test_midi.c are built with gcc and run. The mutant is caught if a test fails. A
# pattern that no longer applies, or a mutant that does not build, is an error of this script, never a pass. The
# originals are always restored. Run from anywhere: python3 tests/mutate_midi.py
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
E = os.path.join(ROOT, "core/engine.c")
MD = os.path.join(ROOT, "app/npiq/midi.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/util/fixed.c",
        "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/voice/kit.c", "core/voice/fm.c",
        "core/voice/fm_sine.c", "core/voice/fm_patches.c", "core/pitch/tuning.c", "core/pitch/pmod.c",
        "core/pitch/mts.c", "core/voice/cloud.c", "core/voice/cloud_saw.c", "core/voice/cloud_patches.c",
        "core/mix/limiter.c", "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c",
        "core/pump/pump.c", "core/tape/tape.c", "core/seq/scene.c", "core/seq/sanitize.c"]
TESTS = [(["tests/test_midi_tap.c"], []), (["tests/test_midi.c", "app/npiq/midi.c"], [])]
# (name, text, mutant, file)
M = [
    # the tap (core/engine.c)
    ("tap: ons take the offs' room", "    if (t->n >= t->cap || ((kind & NPIQ_MIDI_ON) && t->cap - t->n <= t->keep)) {",
     "    if (t->n >= t->cap) {", E),
    ("tap: semis truncated", "    int32_t s = cents >= 0 ? (cents + 50) / 100 : -((50 - cents) / 100);",
     "    int32_t s = cents / 100;", E),
    ("tap: pool's MIDI-in mark lost", "    uint32_t kind = track | (f->pad ? NPIQ_MIDI_EXT : 0u);", "    uint32_t kind = track;", E),
    ("tap: off carries the on's velocity", "        tap_put(t, base + f->offset, kind, f->note, 0, 0);",
     "        tap_put(t, base + f->offset, kind | NPIQ_MIDI_ON, f->note, 0, 0);", E),
    ("tap: pulse off by one frame", "        po = m - NPIQ_FAR(npiq_clock_samples_since)(c, c->tick - pt);\n    for (;;) {",
     "        po = m + 1u - NPIQ_FAR(npiq_clock_samples_since)(c, c->tick - pt);\n    for (;;) {", E),
    ("tap: next pulse at the wrong tick", "            pt += NPIQ_MIDI_TICKS_PER_PULSE;", "            pt += 1u;", E),
    ("tap: no start mark", "NPIQ_MIDI_PULSE | (pt == 0u ? NPIQ_MIDI_START : 0u)", "NPIQ_MIDI_PULSE", E),
    # not mutated: the e->playing test before the first pulse. Stopped, the clock does not advance (pt >= tick0 =
    # clock.tick), so dropping it changes nothing: an equivalent mutant, kept as a guard. pt += 12 is equivalent too:
    # at most one pulse a chunk up to 300 BPM (367 frames a pulse, chunks of 256)
    ("tap: KIT note = the seq note", "tr == NPIQ_TRACK_KIT ? v->inst : v->note", "v->note", E),
    ("tap: KIT live mark lost", "(v->step == 0xFEu ? NPIQ_MIDI_EXT : 0u)", "0u", E),
    ("tap: pos not advanced", "    t->pos = base + m;", "    t->pos = base;", E),
    ("tap: CLOUD skipped", "            tap_pool(t, &e->cloud_r, NPIQ_TRACK_CLOUD, &ci, at, base, tcc);", "            ci++;", E),
    ("tap: live KIT not marked", "    ev->step = (uint8_t)(0xFFu - (q->id >> 31));", "    ev->step = 0xFFu;", E),
    ("tap: live pool not marked", "    f->pad = (uint8_t)(q->id >> 31);", "    f->pad = 0;", E),
    ("attach keeps counts", "    t->lost_on = t->lost_off = 0;", "", E),
    # app/npiq/midi.c: the line
    ("no latency", "    base = o->anchor_t + (o->frames - o->anchor_f) * MIDI_TICKS_PER_FRAME + MIDI_L;",
     "    base = o->anchor_t + (o->frames - o->anchor_f) * MIDI_TICKS_PER_FRAME;", MD),
    ("re-lock on any jitter", "        if (off > (int32_t)MIDI_RELOCK || off < -(int32_t)MIDI_RELOCK) {", "        if (off != 0) {", MD),
    ("never re-lock", "        if (off > (int32_t)MIDI_RELOCK || off < -(int32_t)MIDI_RELOCK) {", "        if (0) {", MD),
    ("frames not counted", "    o->frames += n;", "", MD),
    ("frame not stamped", "uint32_t due = base + x->frame * MIDI_TICKS_PER_FRAME, tr", "uint32_t due = base, tr", MD),
    # the ring
    ("ring: no room kept", "    if (used + 1u + extra > MIDI_RING)", "    if (used + 1u > MIDI_RING)", MD),
    ("ring: index not advanced", "    o->w = w + 1u;", "    o->w = w;", MD),
    ("peek before due", "    if ((int32_t)(s->due - now) > 0)\n        return 0;", "", MD),
    ("pop does not advance", "    o->r = o->r + 1u;", "    o->r = o->r;", MD),
    # owed notes
    ("pool: no off before a retrigger", "            put_off(o, due, ch, o->held_sent[k][i]);\n            held_drop(o, k, i);\n            o->retrigs++;",
     "            held_drop(o, k, i);\n            o->retrigs++;", MD),
    ("pool: sent note collision ignored", "o->held_raw[k][i] == x->note || o->held_sent[k][i] == sent", "o->held_raw[k][i] == x->note", MD),
    ("pool: orphan off sent", "    o->orphans++;                        /* not owed", "    put_off(o, due, k + 1u, x->note);\n    o->orphans++;                        /* not owed", MD),
    ("pool: semis ignored", "    int32_t s = (int32_t)x->note + x->semis;", "    int32_t s = (int32_t)x->note;", MD),
    ("pool: no clamp", "    uint32_t sent = (uint32_t)(s < 0 ? 0 : (s > 127 ? 127 : s)), i", "    uint32_t sent = (uint32_t)s & 127u, i", MD),
    ("pool: map full ignored", "    if (o->nheld[k] >= MIDI_ASSOC) {", "    if (0) {", MD),
    ("short: no retrigger off", "        put_off(o, due, ch, note);\n        o->retrigs++;", "        o->retrigs++;", MD),
    ("short: off at its on", "        o->sfifo[t].until = due + MIDI_SHORT;", "        o->sfifo[t].until = due;", MD),
    ("short: offs not merged", "        shorts_until(o, due, 0);\n", "", MD),
    ("short: dead entry sent", "    if (o->sfifo[h].gen == o->short_gen[tr][k] && short_clear(o, tr, k))", "    if (short_clear(o, tr, k))", MD),
    ("short: gen not bumped", "    o->short_gen[tr][k]++;               /* its FIFO entry", "    /* its FIFO entry", MD),
    ("short: full FIFO not popped", "    if (o->st - o->sh >= MIDI_SFIFO)\n        short_pop(o, due, 0);", "", MD),
    ("short: off at the call's time", "        put_off(o, own ? o->sfifo[h].until : due,", "        put_off(o, due,", MD),
    ("short: owed count kept", "    o->nshort--;", "", MD),
    ("TAPE slice note", "    return tr == 0u ? midi_kit_note[k] : MIDI_TAPE_NOTE0 + k;", "    return tr == 0u ? midi_kit_note[k] : MIDI_TAPE_NOTE0;", MD),
    ("TAPE channel", "    uint32_t ch = tr == 0u ? 0u : 3u, note", "    uint32_t ch = tr, note", MD),
    # clock, transport, echo
    ("no Start", "                (void)put(o, due, MIDI_RT(0xFAu), midi_owed(o) + 1u);", "", MD),
    ("no Stop", "        (void)put(o, end, MIDI_RT(0xFCu), 0u);", "", MD),
    ("stop leaves notes", "        offs_all(o, end);\n", "", MD),
    ("all-off ignored", "        offs_all(o, base);\n", "", MD),
    ("forget ignored", "        o->nheld[0] = o->nheld[1] = 0;\n        o->short_on[0] = o->short_on[1] = 0;", "", MD),
    ("MIDI-in echoed", "        if (x->kind & NPIQ_MIDI_EXT)\n            continue;", "", MD),
    # in
    ("velocity 0 is an on", "        m.kind = b ? MIDI_IN_ON : MIDI_IN_OFF;", "        m.kind = MIDI_IN_ON;", MD),
    ("CIN not checked", "    if ((st >> 4) != cin || a > 0x7Fu", "    if (a > 0x7Fu", MD),
    ("data byte not checked", "    if ((st >> 4) != cin || a > 0x7Fu || (cin != CIN_PC && b > 0x7Fu))", "    if ((st >> 4) != cin)", MD),
    ("KIT note table", "{ 36u, 38u, 42u, 46u, 39u, 45u, 50u, 37u }", "{ 36u, 38u, 42u, 46u, 39u, 45u, 50u, 49u }", MD),
    # CC map
    ("cents on every TRACK", "    else if (cc == 22u && (ch == NPIQ_TRACK_FM || ch == NPIQ_TRACK_CLOUD))", "    else if (cc == 22u)", MD),
    ("KIT instrument CCs on any channel", "    else if (ch == NPIQ_TRACK_KIT && cc >= 102u && cc <= 117u) {", "    else if (cc >= 102u && cc <= 117u) {", MD),
    ("TRACK CCs past channel 4", "    if (ch >= NPIQ_TRACKS)\n        return t;", "", MD),
    ("jitter CC range", "        t.kind = cc < 110u ? MIDI_CC_IDRAG : MIDI_CC_IJITTER;", "        t.kind = cc < 109u ? MIDI_CC_IDRAG : MIDI_CC_IJITTER;", MD),
    ("centre off by one", "        return (int32_t)(((v - 64u) * (uint32_t)reach + 31u) / 63u);", "        return (int32_t)(((v - 64u) * (uint32_t)reach + 31u) / 64u);", MD),
    ("centre out not rounded", "        d = ((uint32_t)x * 63u + r / 2u) / r;", "        d = ((uint32_t)x * 63u) / r;", MD),
    ("span not rounded", "    return (v * max + 63u) / 127u;", "    return (v * max) / 127u;", MD),
]

files = sorted({m[3] for m in M})
origs = {f: open(f).read() for f in files}
caught = 0
errors = 0
try:
    for name, a, b, f in M:
        orig = origs[f]
        if orig.count(a) != 1:
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            errors += 1
            continue
        open(f, "w").write(orig.replace(a, b, 1))
        cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
        rs = [subprocess.run(cc + inc + srcs + CORE + ["-o", f"{S}/t{k}"], cwd=ROOT, capture_output=True,
                             text=True) for k, (srcs, inc) in enumerate(TESTS)]
        open(f, "w").write(orig)
        bad_build = [r for r in rs if r.returncode]
        if bad_build:
            print(f"ERROR {name}: does not build: {bad_build[0].stderr[:300]}")
            errors += 1
            continue
        fails = []
        for k, (srcs, inc) in enumerate(TESTS):
            r = subprocess.run([f"{S}/t{k}"], cwd=ROOT, capture_output=True, text=True, timeout=900)
            if r.returncode:
                fails.append(os.path.basename(srcs[0]))
        caught += bool(fails)
        print(f"{'caught' if fails else 'MISSED'} {name}: {', '.join(fails) if fails else 'every test passed'}")
finally:
    for f, o in origs.items():
        open(f, "w").write(o)
        os.utime(f)
print(f"{caught} of {len(M)} caught, {errors} errors")
sys.exit(0 if caught == len(M) and errors == 0 else 1)
