#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of the project format and the sanitizer (plan 07-02): app/npiq/project.c (the head, the
# sections, the refusals, the CRC, the layout word, the decode's clamps), core/seq/sanitize.c (every range, the locks'
# compaction, the own-0 rules), the KIT settings' clamp and lock_clear's zeroed slot. Each mutant is written into its
# file; then tests/test_sanitize.c, test_project.c and test_project_flash.c are built with gcc and run. The mutant is
# caught if a test fails. A pattern that no longer applies, or a mutant that does not build, is an error of this
# script, never a pass. The originals are always restored. Run from anywhere: python3 tests/mutate_project.py
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mut-")
PJ = os.path.join(ROOT, "app/npiq/project.c")
SN = os.path.join(ROOT, "core/seq/sanitize.c")
K = os.path.join(ROOT, "core/voice/kit.c")
Q = os.path.join(ROOT, "core/seq/seq.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/util/fixed.c",
        "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/voice/kit.c", "core/voice/fm.c",
        "core/voice/fm_sine.c", "core/voice/fm_patches.c", "core/pitch/tuning.c", "core/pitch/pmod.c",
        "core/pitch/mts.c", "core/voice/cloud.c", "core/voice/cloud_saw.c", "core/voice/cloud_patches.c",
        "core/mix/limiter.c", "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c",
        "core/pump/pump.c", "core/tape/tape.c", "core/seq/scene.c", "core/seq/sanitize.c"]
FLASH_INC = ["-Wno-unused-function", "-Iapp/npiq", "-Iplatform/fm1-base/include", "-Iplatform/fm1-base/device",
             "-Itests"]
TESTS = [(["tests/test_sanitize.c"], []), (["tests/test_project.c", "app/npiq/project.c"], []),
         (["tests/test_project_flash.c", "tests/flash_nor.c", "app/npiq/project.c"], FLASH_INC)]
# (name, text, mutant, file)
M = [
    # project.c: the head and the writer
    ("magic not checked", "    if (get32(p) != NPIQ_PROJECT_MAGIC)\n        return NPIQ_PE_MAGIC;", "", PJ),
    ("newer major taken", "    if (get16(p + 4) > NPIQ_PROJECT_MAJOR)\n        return NPIQ_PE_NEWER;", "", PJ),
    ("newer major as a bad head", "        return NPIQ_PE_NEWER;", "        return NPIQ_PE_HEAD;", PJ),
    ("major 0 taken", "    if (get16(p + 4) != NPIQ_PROJECT_MAJOR)\n        return NPIQ_PE_HEAD; ", "    if (0)\n        return NPIQ_PE_HEAD; ", PJ),
    ("layout word not checked", "    if (get32(p + 12) != npiq_project_layout())\n        return NPIQ_PE_LAYOUT;", "", PJ),
    ("head bytes not checked", "    if (hb < NPIQ_PROJECT_HEAD || hb > n)", "    if (hb > n)", PJ),
    ("short head taken", "    if (!p || n < NPIQ_PROJECT_HEAD)\n        return NPIQ_PE_SHORT;\n    if (get32",
     "    if (!p)\n        return NPIQ_PE_SHORT;\n    if (get32", PJ),
    ("section head past the end", "        if (n - at < NPIQ_PROJECT_SECT)\n            return NPIQ_PE_SHORT;", "", PJ),
    ("section past the end", "        if (len > n - at)\n            return NPIQ_PE_SHORT;", "", PJ),
    ("pattern size not checked", "    if (!pat || npat != (uint32_t)sizeof(npiq_pattern))", "    if (!pat)", PJ),
    ("repeated pattern: the last", "        if (tag == NPIQ_PT_PATTERN && !pat)", "        if (tag == NPIQ_PT_PATTERN)", PJ),
    ("SCENE A from B's section", "        else if (tag == NPIQ_PT_SCENE_A && !f->a)", "        else if (tag == NPIQ_PT_SCENE_B && !f->a)", PJ),
    ("unknown section not skipped", "        at += len;                             /* unknown", "        at += 0;                             /* unknown", PJ),
    ("pattern not sanitized", "    fixed = npiq_pattern_sanitize(out->pat);", "    fixed = 0;", PJ),
    ("SCENE not sanitized", "    copy_in(s, src, n);\n    return npiq_scene_sanitize(s);", "    copy_in(s, src, n);\n    return 0;", PJ),
    ("short SCENE copied", "    if (!src || n != (uint32_t)sizeof *s) {", "    if (!src) {", PJ),
    ("morph not clamped", "        out->morph = m > NPIQ_SCENE_MORPH_MAX ? NPIQ_SCENE_MORPH_MAX : m;", "        out->morph = m;", PJ),
    ("tempo not clamped", "        out->bpm100 = t < NPIQ_BPM100_MIN ? NPIQ_BPM100_MIN : (t > NPIQ_BPM100_MAX ? NPIQ_BPM100_MAX : t);",
     "        out->bpm100 = t;", PJ),
    ("morph missing: kept", "    out->morph = 0;\n    if (f.m", "    if (f.m", PJ),
    ("encode morph unclamped", "    m[0] = (uint8_t)(in->morph > NPIQ_SCENE_MORPH_MAX ? NPIQ_SCENE_MORPH_MAX : in->morph);",
     "    m[0] = (uint8_t)in->morph;", PJ),
    ("encode CRC skips data", "    w->crc = npiq_project_crc(w->crc, (const uint8_t *)src, n);", "", PJ),
    ("encode ignores a failed put", "        w->bad = 1;\n        return;", "        return;", PJ),
    ("CRC polynomial", "0xEDB88320u", "0xEDB88321u", PJ),
    ("CRC not inverted", "    return ~crc;\n}", "    return crc;\n}", PJ),
    ("layout word skips a byte", "        for (k = 0; k < 4u; k++) {", "        for (k = 0; k < 3u; k++) {", PJ),
    ("sections count 3", "    put16(h + 8, 4u);", "    put16(h + 8, 3u);", PJ),
    ("major written 0", "    put16(h + 4, NPIQ_PROJECT_MAJOR);", "    put16(h + 4, 0u);", PJ),
    ("tempo written short", "    put32(m + 4, in->bpm100);", "    put16(m + 4, in->bpm100);", PJ),
    ("get16 high byte lost", "    return (uint32_t)b[0] | (uint32_t)b[1] << 8;", "    return (uint32_t)b[0];", PJ),
    # sanitize.c
    ("on not clamped", "        s->on = (uint8_t)san_u(s->on, 0u, 1u, &n);", "", SN),
    ("note not clamped", "        s->note = (uint8_t)san_u(s->note, 0u, 127u, &n);", "", SN),
    ("velocity 0 allowed", "        s->vel = (uint8_t)san_u(s->vel, 1u, 127u, &n);", "        s->vel = (uint8_t)san_u(s->vel, 0u, 127u, &n);", SN),
    ("chance not clamped", "        s->prob = (uint8_t)san_u(s->prob, 0u, 100u, &n);", "", SN),
    ("cond A over B", "        s->cond_a = (uint8_t)san_u(s->cond_a, 0u, s->cond_b, &n);", "", SN),
    ("flags kept whole", "        if (s->flags & (uint8_t)~(NPIQ_STEP_FILL | NPIQ_STEP_RICOCHET)) {", "        if (0) {", SN),
    ("nlocks over 16 kept", "    uint32_t i, j, k = 0, have = c->nlocks > NPIQ_LOCKS_MAX ? NPIQ_LOCKS_MAX : c->nlocks;",
     "    uint32_t i, j, k = 0, have = c->nlocks;", SN),
    ("bad lock step kept", "        if (l->step >= NPIQ_STEPS_MAX || l->param >= NPIQ_LOCK_PARAMS || dup) {",
     "        if (l->param >= NPIQ_LOCK_PARAMS || dup) {", SN),
    ("bad lock param kept", "        if (l->step >= NPIQ_STEPS_MAX || l->param >= NPIQ_LOCK_PARAMS || dup) {",
     "        if (l->step >= NPIQ_STEPS_MAX || dup) {", SN),
    ("repeated lock kept", "        if (l->step >= NPIQ_STEPS_MAX || l->param >= NPIQ_LOCK_PARAMS || dup) {",
     "        if (l->step >= NPIQ_STEPS_MAX || l->param >= NPIQ_LOCK_PARAMS) {", SN),
    ("velocity lock not clamped", "            l->value = (int16_t)san_i(l->value, 1, 127, &n);", "", SN),
    ("unused locks not zeroed", "        u->step = u->param = 0;\n        u->value = 0;", "", SN),
    ("length 0 kept", "    c->length = (uint8_t)san_u(c->length, 1u, NPIQ_STEPS_MAX, &n);",
     "    c->length = (uint8_t)san_u(c->length, 0u, NPIQ_STEPS_MAX, &n);", SN),
    ("div not clamped", "    c->div = (uint8_t)san_u(c->div, 0u, NPIQ_DIVS - 1u, &n);", "", SN),
    ("jitter not clamped", "    c->jitter = (uint8_t)san_u(c->jitter, 0u, 100u, &n);", "", SN),
    ("live not clamped", "    c->live = (uint8_t)san_u(c->live, 0u, 1u, &n);", "", SN),
    ("drop not clamped", "    c->drop = (uint8_t)san_u(c->drop, 0u, 100u, &n);", "", SN),
    ("TRACK rico not clamped", "        n += san_rico(p, t, 0u, &c->rico);", "", SN),
    ("TAPE not clamped", "        (void)npiq_pattern_tape_set(p, sp < 0 ? 0u : (uint32_t)sp, g->rev, g->dub, in);", "", SN),
    ("TAPE input inverted", "        uint32_t in = g->input_off > 100u ? 0u : 100u - g->input_off;",
     "        uint32_t in = g->input_off > 100u ? 100u : 100u - g->input_off;", SN),
    ("KIT cents kept", "    if (t == NPIQ_TRACK_KIT && b->cents != 0) {", "    if (0) {", SN),
    ("own 1 not through the setter", "    if (b->own) {                         /* (own > 1 too", "    if (0) {                         /* (own > 1 too", SN),
    ("own 0: table not held", "    b->table = (uint8_t)san_u(b->table, 0u, NPIQ_TUNINGS - 1u, &n);", "", SN),
    ("own 0: ref not held", "    b->ref = (uint8_t)san_u(b->ref, 0u, NPIQ_TUNING_DEGREES - 1u, &n);", "", SN),
    ("own 0: cents not held", "    b->cents = (int8_t)san_i(b->cents, -NPIQ_PITCH_CENTS_MAX, NPIQ_PITCH_CENTS_MAX, &n);", "", SN),
    ("own 0: rates clamped to min", "    b->drift_rate = (uint16_t)san_u(b->drift_rate, 0u, NPIQ_PMOD_DRIFT_RATE_MAX, &n);",
     "    b->drift_rate = (uint16_t)san_u(b->drift_rate, NPIQ_PMOD_DRIFT_RATE_MIN, NPIQ_PMOD_DRIFT_RATE_MAX, &n);", SN),
    ("own 0: glide not held", "    b->glide_ms = (uint16_t)san_u(b->glide_ms, 0u, NPIQ_PMOD_GLIDE_MAX, &n);", "", SN),
    ("signal not clamped", "        k = npiq_pattern_signal_set(p, t, &p->signal[t]);\n        n += k > 0 ? k : 0;", "", SN),
    ("KIT jitter not clamped", "        p->kit_jitter[i] = (uint8_t)san_u(p->kit_jitter[i], 0u, 100u, &n);", "", SN),
    ("KIT drop not clamped", "        p->kit_drop[i] = (uint8_t)san_u(p->kit_drop[i], 0u, 100u, &n);", "", SN),
    ("KIT rico not clamped", "        n += san_rico(p, NPIQ_TRACK_KIT, i, &p->kit_rico[i]);", "", SN),
    ("KIT sound not clamped", "        k = npiq_kit_set_clamp(i, &p->kit[i]);\n        n += k > 0 ? k : 0;", "", SN),
    ("FM factory not held", "    n += san_sound(&p->fm_sound.own, &p->fm_sound.factory, p->fm_sound.pad, NPIQ_FM_FACTORY);", "", SN),
    ("FM own 0 patch clamped", "    if (p->fm_sound.own)\n        n += npiq_pattern_fm_sound_set", "    if (1)\n        n += npiq_pattern_fm_sound_set", SN),
    ("CLOUD own 1 patch not clamped", "    if (p->cloud_sound.own)\n        n += npiq_pattern_cloud_sound_set", "    if (0)\n        n += npiq_pattern_cloud_sound_set", SN),
    ("master not clamped", "    n += npiq_pattern_master_set(p, &p->master);", "", SN),
    ("FX not clamped", "    n += npiq_pattern_fx_set(p, &p->fx);", "", SN),
    ("PUMP not clamped", "    n += npiq_pattern_pump_set(p, &p->pump);", "", SN),
    ("SCENE cents on KIT", "        int32_t cmax = (t == 1u || t == 2u) ? NPIQ_PITCH_CENTS_MAX : 0;",
     "        int32_t cmax = NPIQ_PITCH_CENTS_MAX;", SN),
    ("SCENE wear not clamped", "    s->wear = (uint8_t)san_u(s->wear, 0u, NPIQ_WEAR_MAX, &n);", "", SN),
    ("SCENE mutes not masked", "    if (s->mutes & (uint8_t)~((1u << NPIQ_TRACKS) - 1u)) {", "    if (0) {", SN),
    ("SCENE version not set", "    s->version = (uint8_t)NPIQ_SCENE_VERSION;\n    s->pad = 0;\n    return n;", "    s->pad = 0;\n    return n;", SN),
    ("san_u low bound uncounted", "    if (v < lo) { (*n)++; return lo; }\n    if (v > hi) { (*n)++; return hi; }\n    return v;\n}\n\nstatic int32_t",
     "    if (v < lo) { return lo; }\n    if (v > hi) { (*n)++; return hi; }\n    return v;\n}\n\nstatic int32_t", SN),
    # kit.c clamp, seq.c lock_clear
    ("kit clamp counts nothing", "    n = (c.tune != s->tune) + (c.decay != s->decay)", "    n = 0 * (c.tune != s->tune) + (c.decay != s->decay)", K),
    ("kit clamp leaves level", "    s->level = c.level;\n", "", K),
    ("kit clamp keeps pad", "    s->pad = 0;\n    return n;", "    return n;", K),
    ("lock_clear leaves the slot", "            c->lock[c->nlocks].value = 0;\n", "", Q),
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
        rs = [subprocess.run(cc + inc + srcs + CORE + ["-lm", "-o", f"{S}/t{k}"], cwd=ROOT, capture_output=True,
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
