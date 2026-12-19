---
phase: 04-fm-cloud-e-desvio-de-tom
plan: 03
subsystem: core/engine + app
tags: [fm, engine, sequencer, keys, ramcode, cost, golden, c99]

requires:
  - phase: 04-02
    provides: FM voice pool (core/voice/fm.*), factory patch init, V = 2 provisional, NPIQ_CYC_FM waiver 846.8
  - phase: 04-01
    provides: core/pitch (TUNING, pmod)
  - phase: 03-05
    provides: live-note queue and stamps, keys.c
provides:
  - FM TRACK (track 1) in the engine: sequencer notes with a one-step gate, live notes with key-ups
  - factory patches off/bass/bell/lead/keys, chosen with SEL + ALGORITHM on FM
  - fm_beat golden, tests/test_engine_fm.c, tests/mutate_engine_fm.py
  - FM part in make cost; FM audio path as RAM code on the device build
affects: [04 CLOUD, PITCH screen (RICOCHET rise), SOUND screen, M0 calibration, 03-08 device plan]

tech-stack:
  added: []
  patterns:
    - "NPIQ_FAR(fn): XIP set-up code calls RAM code through a pointer (plain call on host)"
    - "out-of-line hot glue, one loop a function, each costed with its own bound read from the headers"
    - "note ownership = pending-gate table + live_own mask (no separate sequencer mask)"

key-files:
  created:
    - tests/test_engine_fm.c
    - tests/mutate_engine_fm.py
    - tests/golden/fm_beat.sha256
    - app/npiq/tests/fm.txt
    - app/npiq/tests/fm_demo.txt
  modified:
    - core/engine.c
    - core/engine.h
    - core/util/hot.h
    - core/budget.h
    - core/voice/fm_patches.c
    - app/npiq/app.c
    - app/npiq/keys.c
    - app/npiq/units/core_unit.c
    - tools/cost/render_cost.py
    - docs/CORE.md
    - docs/BUDGETS.md

key-decisions:
  - "NPIQ_RAM_RAMCODE 24 576 -> 32 768 (Carlos, checkpoint); NPIQ_RAM_FREE 26 624 -> 18 432"
  - "FM_GLUE_MAX 142.3 at x2 accepted as the engine's FM figure"
  - "No carry: 3 live FM notes a call, the 4th waits (D1)"
  - "Stop releases only the sequencer's FM notes; held keys sound on (D2)"

duration: ~1 day (one session, 2026-12-18)
started: 2026-12-18T21:29:00-03:00
completed: 2026-12-18
description: "FM TRACK plays in the engine and the app: one-step gate, live key-ups, 5 factory patches, fm_beat golden, RAM code line moved to 32 768"
type: Summary
about: "npiq FW-1"
---

# Phase 4 Plan 03: FM TRACK in the engine, sequencer and app — Summary

**TRACK 1 now plays the FM pool. Notes come from the sequencer with a one-step gate (DRAG, JITTER, RICOCHET,
mono glide) and from KEYS with key-ups. There are 5 factory patches, picked with SEL + ALGORITHM. The old goldens
are unchanged and a new fm_beat golden was added. The FM audio path is RAM code; the RAM code line was moved to
32 768 at the checkpoint.**

## Performance

| Metric | Value |
|--------|-------|
| Started | 2026-12-18 21:29 (PLAN) |
| Completed | 2026-12-18 |
| Tasks | 4 of 4 (3 auto + 1 checkpoint:decision) |
| Files changed | 38 (+1 796 / −88) |
| Commits | 12 (26e1f05 … 19dc44e) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: FM events at their exact sample | Pass | 40 random patterns with every TRACK playing: 3 694 events match the reference built from npiq_seq_block. Order at the same sample is ON before OFF. The mono test sees ≥ 17 overlaps and 0 restarts. Gate taken at note start. Pending table of 4 (proof: 3) |
| AC-2: Live notes play and release | Pass | vel 0 on a non-KIT TRACK = note-off, no stamp. Ownership by pending gate + `live_own`; each case tested (D11: `seq_own` removed as dead state) |
| AC-3: Silent stays silent, new FM golden | Pass | d065e8d6, 8f882216, 9 UI scenes unchanged (gcc + clang). fm_beat 0e87274d identical at blocks 1/7/64/128/1000/random; protected by GOLDEN_UPDATE/REASON |
| AC-4: Render contract with FM inside | Pass with deviations | set_patch once a call in fm_begin; out buffer is the engine's. Event bound proven at compile time without carry (D1: 3 live FM notes a call, the 4th waits; past 12 counted in `fm_dropped`). Stop releases only the sequencer's notes (D2). Panic fades the pool. RT approved with S3 (RT-04 S1 memset fixed) |
| AC-5: Cost and RAM stated | Pass | KIT+SEQ 3 060.9 / 3 063, SEQ 226.0 / 240, pool 846.8 (waiver), engine FM code 142.3 (FM_GLUE_MAX), FM total 989.1 vs line 230 (M0 decides). RAM code 29 464 B: over the old 24 576, fits the new 32 768 with 3 304 B left |
| AC-6: Heard in the simulator | Pass | app script fm: KEYS recorded = core's `--fm-patch 4` render bit for bit; key-ups release. demo-app fm_patches.wav peak 0.41. Carlos approved at the checkpoint |
| AC-7: Nothing regresses | Pass | make test, sanitize, target (symbols ok), cost, app-test (8 scripts), app-device (built, NOT installed). mutate_engine_fm 18/18, mutate_fm 26/26, fm hash aeb52a04 |

## Accomplishments

- Engine routes FM: sequencer events + live notes → `npiq_fm_render`. Out-of-line glue (`fm_begin`, `fm_live`,
  `fm_chunk`, `fm_seq_note`, `fm_offs_until`, `off_find`, `off_drop`) is costed loop by loop. Constants are read from
  the headers.
- The app plays FM. SEL + ALGORITHM picks the patch (names in ui/strings.h). KEYS remembers each held note and sends
  its key-up even with REC or SEL down. Leaving KEYS releases held notes.
- The device link works with the FM: the pool's helpers and set-up chain are RAM code, and set-up reaches them
  through `NPIQ_FAR`. Nothing was installed.

## Task Commits

| Task | Commit | Description |
|------|--------|-------------|
| PLAN / AUDIT | `26e1f05`, `723cf17` | plan; audit (4 must-have, 6 strongly-recommended) |
| Task 1: FM in the engine | `2e083aa`, `0b3321b`, `41044d6` | routing, test_engine_fm, fm golden, docs, RT review |
| Task 2: cost, RAM code, mutations | `1336099`, `057770a`, `7798ebb` | glue out of line, FM in make cost, RAM code, 18/18 |
| Task 3: the app | `545aba3`, `642de8f` | patch on SEL + ALGORITHM, key-ups, fm scripts, evidence |
| Task 4: checkpoint | `ec1c914`, `19dc44e` | state; RAM code line 32 768 |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| NPIQ_RAM_RAMCODE 24 576 → 32 768 (Carlos) | FM path out of the XIP cache's way; 360 KB of SRAM free | NPIQ_RAM_FREE 18 432; 3 304 B of RAM code left for CLOUD's path: **tight** |
| FM_GLUE_MAX 142.3 accepted | Measured; 66.6 of it is a patch change, now counted | make cost fails if it grows |
| Patches and one-step gate as built | Approved by ear (fm_patches.wav) | Levels are starting points; SOUND screen later |
| D1–D13 accepted | see 04-03-EVIDENCE.md | — |

## Deviations from Plan

| Type | Count | Impact |
|------|-------|--------|
| Design changes (D1, D2, D4, D10, D12) | 5 | No carry, stop keeps held keys, patch in an engine slot, patch on SEL + ALGORITHM, KEYS release on leaving |
| Auto-fixed / build needs (D5, D6, D8, D9, D11) | 5 | Test moved to TRACK 2, unity includes, HOT markers on pmod/tuning, NPIQ_FAR, seq_own removed |
| Wording / tuning (D3, D7, D13) | 3 | Plan text vs code, patch levels −8, mutation list |

**Total impact:** no scope added; every deviation keeps the old goldens and the frozen fm hash. Carlos accepted
all of them at the checkpoint.

### Deferred Items
- RICOCHET rise (cents) on FM is not applied: deferred to the PITCH screen plan.
- FM total 989.1 vs NPIQ_CYC_FM 230: decided by the ×2 calibration at M0 (existing deferred issue).
- Real-cycle check of the FM path: M0 (audit deferral 3).
- RAM code has 3 304 B left. CLOUD's audio path must be measured against it before it is planned.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| memset in engine.o (check_core_symbols) | explicit stores; the clear moved into the mix loop |
| KIT+SEQ path 3 063.9 > 3 063 | live FM branch out of line (`fm_live`) → 3 060.9 |
| Device link "relocation truncated" | NPIQ_HOT on the reached functions; set-up chain in RAM via NPIQ_FAR |
| First fm golden too loud (+8.8 dB vs KIT) | patch levels −8; golden re-recorded before any commit |
| Mutations 15/18 at first | hardened worst-case test, 4-step pattern, seq_own removed → 18/18 |

## Skill Audit

| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer | ✓ | Task 1 (core/engine.c) |
| /rt-safety-reviewer | ✓ | Task 1 review in 04-03-EVIDENCE.md: RT-04 S1 fixed, RT-05 S3; approved with S3. The Task 2 restructure (out-of-line glue, `fm_live`) was not re-reviewed by the skill. Same rules were checked by hand: no alloc, no libc (check_core_symbols), bounded loops (make cost) |
| /aliasing-auditor | – | no new waveform; required at the phase 4 close |

## Next Phase Readiness

**Ready:**
- FM TRACK sounds end to end on the host and the simulator. The device image builds.
- The engine has the pattern for adding a pooled TRACK: a pending table, ownership, an event bound with no carry,
  and glue costed in make cost.

**Concerns:**
- CPU: FM at 430 % of its line until the M0 calibration.
- RAM code: 3 304 B left after FM.
- Free packed RAM is down to 18 KiB.

**Blockers:** None for the next host plan (CLOUD). Device work waits for M0.

---
*Phase: 04-fm-cloud-e-desvio-de-tom, Plan: 03*
*Completed: 2026-12-18*
