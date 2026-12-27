#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# npiq FW-1 - mutations of plan 07-04's follower (Task 2, app/npiq/clockin.c): the tempo's fit (slope, centre, window,
# clamps, the gap and the doubled F8), the bpm formula, pulse 0 and D, the start's frame (rounding, carry, late, taken
# back), the phase lock (sign, gain, regimes, deadband, hysteresis, acquiring again), lost and relock, the ports, the
# transport table (FA / FB / FC / SPP), the panel, the render's line. Each mutant is written into clockin.c, then
# tests/test_clockin.c is built with gcc against core/ (built once) and run; the mutant is caught if it fails. A pattern
# that no longer applies, or a mutant that does not build, is an error of this script, never a pass. The original is
# always restored (and touched). Run from anywhere: python3 tests/mutate_clockin.py (MUT_ONLY="a,b": only the mutants
# whose names contain a or b).
#
# Not a mutant, with the reason (equivalent): the line's centre's fraction dropped (an error under one 24 MHz tick).
# Not a mutant, with the reason (equivalent): the references not cleared at pulse 0. Each internal pulse k comes D
# (3 blocks) after its F8 k, whose reference is written first, so a stale one is never read.
# Not a mutant, with the reason (equivalent): the tempo still made while lost. No F8 comes in, so the period and the
# last phase error do not change, and the same tempo is "written" again: an equal value is never written.
# Not a mutant, with the reason (within the stamps' jitter): pulse 0's target from its stamp instead of the fitted
# line. They are the same when the window restarted; on a running grid they differ by the stamp's jitter (0.5 ms).
# Not a mutant, with the reason (not observable on the host): the two NPIQ_BARRIER()s (compiler barriers between the
# main loop's words and the audio context's; one thread on the host). Their place is reviewed (/rt-safety-reviewer).
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = tempfile.mkdtemp(prefix="npiq-mutci-")
F = os.path.join(ROOT, "app/npiq/clockin.c")
CORE = ["core/engine.c", "core/voice/probe.c", "core/mix/out.c", "core/mix/mix.c", "core/mix/limiter.c",
        "core/wear/wear.c", "core/fx/fx.c", "core/fx/echo.c", "core/fx/reverb.c", "core/pump/pump.c", "core/util/fixed.c",
        "core/clock/clock.c", "core/seq/seq.c", "core/seq/demo.c", "core/seq/scene.c", "core/seq/sanitize.c",
        "core/voice/kit.c", "core/voice/fm.c", "core/voice/fm_sine.c", "core/voice/fm_patches.c", "core/pitch/tuning.c",
        "core/pitch/pmod.c", "core/pitch/mts.c", "core/voice/cloud.c", "core/voice/cloud_saw.c",
        "core/voice/cloud_patches.c", "core/tape/tape.c"]
# (name, text, mutant)
M = [
    # the fit
    ("fit: slope not refitted", "            c->p = sxy / sxx;             /*", "            (void)sxy;             /*"),
    ("fit: slope halved", "            c->p = sxy / sxx;             /*", "            c->p = 0.5f * sxy / sxx;             /*"),
    ("fit: centre at the oldest", "    c->ct = r + (uint32_t)(int32_t)my;", "    c->ct = r;"),
    ("fit: centre number at the oldest", "    c->cn = n0 + (uint32_t)mx;", "    c->cn = n0;"),
    ("fit: window of 1", "    if (c->wn < CI_WIN)\n        c->wn++;", "    c->wn = 1u;"),
    ("fit: own slope from 2", "    if (m >= CI_FIT || (m >= 2u && c->p <= 0.0f)) {", "    if (m >= 2u) {"),
    ("fit: slope never before CI_FIT", "    if (m >= CI_FIT || (m >= 2u && c->p <= 0.0f)) {", "    if (m >= CI_FIT) {"),
    ("line_at: fraction of the number dropped", "((float)(int32_t)(n - c->cn) - c->cnf)", "((float)(int32_t)(n - c->cn))"),
    ("filtered time: the stamp", "    return c->seen >= 2u ? line_at(c, n) : t;", "    return t;"),
    # numbering
    ("gap: not numbered past", "            c->ext_n += m;\n            n += m;", "            (void)m;"),
    ("gap: threshold 2.5 periods", "        } else if (gap > 1.5f * p) {", "        } else if (gap > 2.5f * p) {"),
    ("doubled: kept", "            c->gaps_dropped++;\n            return CI_NONE;", "            c->gaps_dropped++;"),
    ("restart: never", "        if (restart && (d > (float)CI_JUMP || d < -(float)CI_JUMP)) {", "        if (0) {"),
    ("restart: always", "        if (restart && (d > (float)CI_JUMP || d < -(float)CI_JUMP)) {", "        if (restart) {"),
    ("restart: period dropped", "    c->seen = c->p > 0.0f ? 2u : 1u;\n}\n\n/* F8 number n", "    c->seen = 1u;\n    c->p = 0.0f;\n}\n\n/* F8 number n"),
    ("new port: period kept", "            c->seen = 0;\n            c->p = 0.0f;\n        }\n        f8(", "            c->seen = 0;\n        }\n        f8("),
    # bpm
    ("bpm: >> 3", "    uint32_t q = (uint32_t)(p + 0.5f) >> 2, bpm;", "    uint32_t q = (uint32_t)(p + 0.5f) >> 3, bpm;"),
    ("bpm: no clamp", "    if (bpm < 2000u || bpm > 30000u) {\n        c->clamped++;", "    if (0) {\n        c->clamped++;"),
    # pulse 0 and the start
    ("pulse 0: D dropped", "        c->start_target = ft + CI_D;", "        c->start_target = ft;"),
    ("pulse 0: tick dropped", "        c->start_tick_req = c->start_tick;", "        c->start_tick_req = 0u;"),
    ("pulse 0: acquiring skipped", "        c->state = CI_ST_ACQ;\n        c->acq_left = CI_ACQ;\n        c->k_seen = CI_NONE;",
     "        c->state = CI_ST_LOCK;\n        c->acq_left = 0u;\n        c->k_seen = CI_NONE;"),
    ("start_at: floor", "        fr = ((uint32_t)d + CI_TPF / 2u) / CI_TPF;", "        fr = (uint32_t)d / CI_TPF;"),
    ("start_at: never carried", "        if (fr >= n)\n            return 0;", "        if (fr >= n)\n            fr = n - 1u;"),
    ("start_at: late not counted", "        c->start_late++;", "        (void)0;"),
    ("start_at: cancel ignored", "    if (c->start_cancel == req) {", "    if (0) {"),
    ("FC: start not taken back", "        c->start_cancel = c->start_req;   /* a start not yet taken is taken back */", "        (void)0;"),
    # the phase lock
    ("phase: sign", "            f = (float)e / (CI_KP * c->p);", "            f = -(float)e / (CI_KP * c->p);"),
    ("phase: gain x 4", "            f = (float)e / (CI_KP * c->p);", "            f = 4.0f * (float)e / (CI_KP * c->p);"),
    ("phase: none", "            f = (float)e / (CI_KP * c->p);", "            f = 0.0f;"),
    ("phase: D dropped", "        c->err = (int32_t)(t - (ref + CI_D));", "        c->err = (int32_t)(t - ref);"),
    ("regime: locked at +-4 %", "        float lim = c->state == CI_ST_LOCK ? CI_LOCK_MAX : CI_ACQ_MAX;", "        float lim = CI_ACQ_MAX;"),
    ("regime: acquiring at +-0.5 %", "        float lim = c->state == CI_ST_LOCK ? CI_LOCK_MAX : CI_ACQ_MAX;", "        float lim = CI_LOCK_MAX;"),
    ("deadband: none", "        if (c->state != CI_ST_LOCK || e > (int32_t)CI_DEADBAND || e < -(int32_t)CI_DEADBAND) {", "        if (1) {"),
    ("hysteresis: none", "    if (!(c->running && c->state == CI_ST_ACQ) && out + CI_HYST(out) > c->bpm_written &&", "    if (0 &&"),
    ("never locked", "        if (c->acq_left && --c->acq_left == 0u)\n            c->state = CI_ST_LOCK;", "        (void)0;"),
    ("acquiring again: never", "        if (c->state == CI_ST_LOCK && (c->err > (int32_t)CI_REACQ || c->err < -(int32_t)CI_REACQ)) {", "        if (0) {"),
    ("ref: always the line", "        if (c->fk[k & (CI_RING - 1u)] == k) {", "        if (0) {"),
    ("no ref: skipped", "        } else if (c->seen >= 2u && c->ext_n != 0u) {   /* its F8 not in yet", "        } else if (0) {   /* its F8 not in yet"),
    ("no ref: one pulse off", "ref = line_at(c, c->n8 + (k - (c->ext_n - 1u)));", "ref = line_at(c, c->n8 + (k - c->ext_n));"),
    ("written while stopped and playing alike", "    if (c->running && playing && c->k_seen != CI_NONE) {", "    if (c->k_seen != CI_NONE) {"),
    ("written when unchanged", "    if (out == c->bpm_written)\n        return 0;\n    if (!(c->running", "    if (!(c->running"),
    # lost and relock
    ("lost: never", "        c->state = CI_ST_LOST;\n        c->losts++;", "        c->losts += 0u;"),
    ("lost: after 30 periods", "        (int32_t)(now - c->last) > (int32_t)((float)CI_LOST * c->p)) {\n        if (c->state == CI_ST_IDLE",
     "        (int32_t)(now - c->last) > (int32_t)(30.0f * c->p)) {\n        if (c->state == CI_ST_IDLE"),
    ("relock: never", "    if (c->state == CI_ST_LOST && c->running && !c->start_wait) {", "    if (0) {"),
    ("relock: from 0", "            k = c->k_last + (uint32_t)round_f((float)d / c->p);", "            k = 0u;"),
    ("relock: no acquiring", "        c->acq_left = CI_ACQ;\n        c->relocks++;", "        c->state = CI_ST_LOCK;\n        c->relocks++;"),
    ("gone: never", "        if (c->state == CI_ST_IDLE || c->state == CI_ST_IGNORED) {   /* stopped and gone", "        if (0) {   /* stopped and gone"),
    # ports and the transport
    ("ports: any", "        if (c->port && c->port != port && c->state != CI_ST_LOST) {", "        if (0) {"),
    ("FB while playing: restarts", "        if (st == 0xFBu && c->running && !c->ignored) {", "        if (0) {"),
    ("FA while playing: no stop", "            c->todo |= 1u << CI_DO_STOP;  /* FA while playing restarts", "            (void)0;  /* FA while playing restarts"),
    ("SPP x 24", "c->spp * 96u", "c->spp * 24u"),
    ("SPP kept after use", "        c->spp = CI_NONE;                 /* used by this FB, or cleared by FA */", "        (void)0;"),
    ("SPP while playing: taken", "    if (c->running) {\n        c->spp_ignored++;", "    if (0) {\n        c->spp_ignored++;"),
    ("FC while stopped: taken", "        if (!c->running && !c->start_wait) {\n            c->fc_ignored++;", "        if (0) {\n            c->fc_ignored++;"),
    ("FC: no stop", "        c->todo |= 1u << CI_DO_STOP;\n    }\n}", "    }\n}"),
    ("panel PLAY: always plays", "        c->play_ignored++;                /* an external clock runs", "        return 1;                /* an external clock runs"),
    ("panel STOP: not ignored", "    c->ignored = 1u;\n    c->running = 0;", "    c->running = 0;"),
    ("source: int while following", "    if (!c->port || (c->seen < 2u && !c->running && !c->start_wait))", "    if (1)"),
    # the render's line
    ("line: never moves", "    c->a_t += (uint32_t)(off / 16);", "    (void)0;"),
    ("line: follows each call", "    c->a_t += (uint32_t)(off / 16);", "    c->a_t += (uint32_t)off;"),
    ("pulse: start flag ignored", "    if (start)\n        c->pn = 0;", "    (void)start;"),
]
ONLY = [w for w in os.environ.get("MUT_ONLY", "").split(",") if w]
if ONLY:
    M = [m for m in M if any(w in m[0] for w in ONLY)]
cc = ["gcc", "-std=c99", "-O2", "-ffp-contract=off"]
objs = []
for i, c in enumerate(CORE):
    o = os.path.join(S, f"c{i}.o")
    r = subprocess.run(cc + ["-c", c, "-o", o], cwd=ROOT, capture_output=True, text=True)
    if r.returncode:
        print(f"ERROR core does not build: {r.stderr[:200]}")
        sys.exit(2)
    objs.append(o)
orig = open(F).read()
caught = 0
try:
    for name, a, b in M:
        if orig.count(a) != 1:             # a pattern that no longer applies is the script's error, not a pass
            print(f"ERROR {name}: pattern found {orig.count(a)} times")
            continue
        open(F, "w").write(orig.replace(a, b, 1))
        r = subprocess.run(cc + ["tests/test_clockin.c", "app/npiq/clockin.c"] + objs + ["-lm", "-o", S + "/tt"],
                           cwd=ROOT, capture_output=True, text=True)
        open(F, "w").write(orig)
        if r.returncode:
            print(f"ERROR {name}: does not build: {r.stderr[:200]}")
            continue
        try:
            t = subprocess.run([S + "/tt"], cwd=ROOT, capture_output=True, text=True, timeout=300)
            rc, out = t.returncode, t.stdout
        except subprocess.TimeoutExpired:
            rc, out = 1, "FAIL test_timeout"
        fails = sorted({l.split()[1] for l in out.splitlines() if l.startswith("FAIL test_")})
        if rc and not fails:
            fails = [f"rc={rc}"]
        ok = rc != 0
        caught += ok
        print(f"{'caught' if ok else 'MISSED'}  {name:45s} {' '.join(fails)}", flush=True)
finally:
    open(F, "w").write(orig)
    os.utime(F)
print(f"{caught} of {len(M)} caught")
sys.exit(0 if caught == len(M) else 1)
