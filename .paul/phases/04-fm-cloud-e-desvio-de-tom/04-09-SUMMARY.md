---
phase: 04-fm-cloud-e-desvio-de-tom
plan: 09
subsystem: pitch, engine, app, audit
tags: [aliasing, mts, sysex, tuning, user-tables, handover, phase-close]
requires:
  - phase: 04-07
    provides: per-TRACK PITCH block (TUNING table per TRACK, applied at call start), the next-note TUNING rule
  - phase: 04-08
    provides: the whole phase 4 voice set (FM, CLOUD, patches in the pattern) to audit
  - phase: 04-01
    provides: npiq_tuning_bank, npiq_tuning_set_user (clamp, degree 0), off[(note - ref) mod 12]
provides:
  - docs/ALIASING.md: the phase 4 aliasing audit (FM, CLOUD, KIT, clamped extremes), every remaining alias a stated choice
  - make alias-audit (fm / cloud / kit scripts, kit_tone host tool)
  - core/pitch/mts: MIDI Tuning Standard parser (scale/octave 1- and 2-byte, bulk dump, single note plain and banked)
  - the engine's own tuning bank (bank / bank_in, req / ack handover, bank_take at call start): user tables 8–15 now sound
  - app_sysex (APP_SYSEX): MTS from USB into the app's bank, coalesced publish, refusal probes, PITCH redraw
  - docs/MIDI.md; phase 4's open items routed
affects: [phase 5 (aliasing audit again before close), phase 7 (MTS persistence, dump replies, user table storage), M0 calibration]
tech-stack:
  added: []
  patterns:
    - "A UI-owned whole struct handed to the render by volatile req / ack + barriers, copied in words at call start (bank_take), like the pattern and panic"
    - "The app's copy is the source of truth; the render's copy is published whole and coalesced, so a pending handover never drops input"
    - "KIT aliasing by predicted partials folded about Fs/2 when the voice's rate constants do not all derive from FS"
key-files:
  created:
    - core/pitch/mts.h, core/pitch/mts.c
    - tests/test_mts.c, tests/mutate_mts.py
    - app/npiq/tests/mts.txt, app/npiq/tests/mts_demo.txt, tests/gen_mts_scripts.py
    - docs/ALIASING.md, docs/MIDI.md
    - host/kit_tone.c, tools/alias/kit_aliasing.py, tools/alias/alias_common.py
  modified:
    - core/engine.{h,c}, core/npiq.h
    - app/npiq/app.{h,c}, app/npiq/units/core_unit.c
    - host/fm_tone.c, host/cloud_tone.c, tools/alias/fm_aliasing.py, tools/alias/cloud_aliasing.py
    - tests/mutate_engine_cloud.py, Makefile
    - core/voice/fm_patches.c (comment only), docs/PITCH.md, docs/CORE.md, docs/APP.md, docs/BUDGETS.md, docs/KIT.md, CHANGELOG.md
key-decisions:
  - "Every aliasing verdict accepted (A1–A4 FM, B1–B3 CLOUD, C1–C3 KIT): Carlos 2026-12-20"
  - "D-target: scale/octave → user1 (table 8); tuning program 0–7 → user1–8; 8–127 refused and counted; device ID not filtered"
  - "A refused MTS frame returns 1 (the app's, with a reason), so the platform does not pass it on"
  - "bank_take is counted in the render's own code (KIT + SEQ 3 061.5 of 3 063), not in the FM code: it serves both pools"
patterns-established:
  - "MTS offsets are absolute pitch classes, C subtracted after the absolute values are built; a TRACK reference ≠ C rotates the table (the TUNING model)"
duration: ~4 h (apply, checkpoint, unify)
started: 2026-12-20T01:30:00-03:00
completed: 2026-12-20T04:00:00-03:00
description: "Phase 4 closes on the host: every remaining alias in FM, CLOUD and KIT is measured and accepted, and MTS SysEx from USB writes the user TUNING tables, which now reach the render (heard within 0.035 cent)"
type: Summary
about: "npiq FW-1"
---

# Phase 4 Plan 09: phase close — aliasing audit, MTS SysEx — Summary

**Every phase 4 sound (FM, CLOUD, the KIT, the clamped extremes) is measured against the 04-04 threshold and each
remaining alias is a stated, accepted choice (docs/ALIASING.md). MIDI Tuning Standard SysEx from USB writes the user
TUNING tables 8–15, the engine now owns a tuning bank handed over at call start, and a TRACK on an MTS table is heard
within 0.035 cent of the sent scale in every octave.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | ~4 h (apply → checkpoint → unify) |
| Tasks | 4 of 4 (3 auto, 1 checkpoint) |
| Commits | 0fca22f, 4f9b4cd, baf3d53, 3b8cef8, + unify |
| Files | ~35 modified or created |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: Aliasing audit against a fixed threshold | Pass | Threshold and grid committed before measuring (0fca22f). FM 64-case grid cap on/off, CLOUD 64 cases incl. reso 99 at 8/12/16 kHz, KIT 8 voices default and extreme, extremes (note 127; 120 + DRIFT 100 + vibrato 100 + rise +1200): step ≤ 0.45 Fs (max 0.2843 FM, 0.3084 CLOUD), no NaN/Inf. 04-02/04-04 reruns byte-identical. KIT by predicted partials (kit.c rate constants not all from FS; no core/ change). Verdict per source, all "accept", accepted by Carlos |
| AC-2: MTS writes a user table exactly | Pass | Five forms; one rule (absolute, C subtracted, clamp ±200 c); D-target; checksum; C4 octave + no-change + octave_mismatch; conversions literal + double oracle (0 differ); truncation every prefix under ASan; 10 000 random frames; device ID unfiltered; USB only stated; mts.c in XIP `.text`, not `.app_ram`. Deviation 1 below (refused → 1) |
| AC-3: User tables reach the render, safely | Pass | Engine bank 12-TET at init, both pools on it; every golden unchanged gcc and clang; publish/take req/ack; 2 000 interleavings never see a half bank; ref 0 and ref 4 (rotated) measured; AC-08 from the FM sound: worst 0.0354 c (ref 0), 0.0241 (ref 4), every octave; increments FM and CLOUD ≤ 0.0024 c; panic/stop/patch keep the bank; RT review S1 0 / S2 0 / S3 0, approved |
| AC-4: MTS in the app | Pass | app_sysex into the app's bank (source of truth); 128-frame burst with render held: 5 → 6 publishes, nothing lost, final table = replay; refusals by reason, nothing partial; PITCH band 1 redraws; mts.txt 68 checks; mts_demo.wav (32.5 s) approved by Carlos |
| AC-5: No regression; cost, RAM; items routed | Pass | test, sanitize, target, cost, app-test, demo-app, app-device (built only), ui-rules, emu-smoke pass; goldens + 18 scenes unchanged; mutants mts 20/20, earlier six scripts all caught; bank_take 118 cycles/call in the render (KIT+SEQ 3 061.5 of 3 063; FM 143.5 / CLOUD 89.5 unchanged); sizeof(npiq_engine) 20 988 target; `.app_ram` 31 548 (1 220 B left); every phase 4 item routed |

## Accomplishments

- The aliasing left in phase 4 is no longer an unknown: every source has numbers, a classification, a costed
  alternative and Carlos's decision. The "18.6 kHz hat alias" from 03-02 turned out to be a reflected FM sideband.
- HANDOFF §5.3's "TUNING received by MTS (bulk / single note)" works end to end, from a USB SysEx frame to the heard
  pitch, and the user tables 8–15 (silent 12-TET until now) sound.
- The handover never drops input: the app keeps the truth and publishes whole, coalesced.

## Task Commits

| Task | Commit | Type | Description |
|------|--------|------|-------------|
| Task 1: aliasing audit (threshold first) | `0fca22f` | docs | Threshold and grid fixed before measuring |
| Task 1: aliasing audit (measure) | `4f9b4cd` | test | fm/cloud --audit, kit_aliasing, kit_tone, make alias-audit, docs/ALIASING.md |
| Task 2: MTS parser and engine bank | `baf3d53` | feat | mts.{h,c}, bank/bank_in/req/ack/bank_take, test_mts (121 checks), mutate_mts 20/20, RT review |
| Task 3: app, docs, routing | `3b8cef8` | feat | app_sysex, tuning_handover, mts.txt, mts_demo, MIDI.md, BUDGETS, routed items, emu-smoke |
| Task 4: checkpoint | unify commit | docs | Carlos approved; aliasing decisions recorded |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| Accept A1–A4, B1–B3, C1–C3 | Factory patches pass; fixes move goldens or cost cycles with no budget (hats 4× ≈ +2 360) | Fixes only in a later plan, if heard |
| D-target (scale/octave → user1; program 0–7 → user1–8) | 8 user tables; programs beyond have nowhere to go | Programs 8–127 counted, not stored |
| Refused MTS frame returns 1 | The app needs counts per reason; a malformed MTS frame is not the platform's | Non-MTS frames still pass on |
| bank_take in the render's own code | Serves both pools, counted once | 1.5 cycles left of 3 063 on KIT + SEQ |

## Deviations from Plan

### Summary

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 9 | Essential; no scope creep |
| Plan wording | 4 | Explained, accepted at the checkpoint |
| Deferred | 2 new | Phase 7 |

**Total impact:** no scope added; the plan's wording adjusted where two of its own clauses disagreed or the base
works differently.

### Plan wording

1. **Refused frames return 1** (AC-2 said 0, Task 2 said 1): Task 2 followed; nothing written either way.
2. **APP_SYSEX in `app.h`**, not `fm1.toml`: how fm1-base takes optional app hooks.
3. **Engine tests in `test_mts.c`**, not `test_engine.c`; **`render_cost.py` unchanged** (it walks `npiq_render` and
   found the callee itself); **`check_app_sim.py` unchanged** (`mts.txt` checks itself).
4. **Cost placement**: the plan expected the take in the FM code; it is in the render composition.

### Auto-fixed Issues

1. test_mts bulk no-change expectation (C subtracted: 1234 − h[0]).
2. test_mts 127-entry frame had negative note words; values changed.
3. Mutant "long single-note frame accepted" missed → too-long single-note and banked checks added.
4. A build ran while background mutants patched `core/`: waited and rebuilt clean.
5. AC-08 measured from audio (`heard_audio`, zero crossings) in addition to the increments.
6. `tuning_handover` implicit declaration: moved above both `handover()` call sites.
7. mts.txt focus off by one SELECT.
8. Burst expectations: generator replays the cumulative C subtraction.
9. `mutate_engine_cloud.py` pattern re-pointed at the new `npiq_cloud_init(..., &e->bank, seed)` call.

Plus the two Task 1 documentation findings, fixed: the BELL comment (×4.5 / ×8.61) and docs/KIT.md's 18.6 kHz label.
Goldens unchanged.

### Deferred Items

- MTS: user tables not persisted; dump requests (08 00 / 08 03) not answered → phase 7.
- On-device editing of the 12 user offsets → a later plan; storing them → phase 7.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| KIT + SEQ at 3 061.5 of 3 063 (1.5 left) | Shown at the checkpoint; no line moved; M0 calibration decides |
| RAM code 1 220 B left of 32 768 | Stated in BUDGETS; phase 5's audio path must count it |
| "ack before copy" not testable single-threaded | Covered by barriers and the RT review; documented in mutate_mts.py |

## Skill audit

| Expected | Invoked | Notes |
|----------|---------|-------|
| /aliasing-auditor | ✓ | Task 1, phase 4 close (SPECIAL-FLOWS override) |
| /dsp-implementer, /rt-safety-reviewer | ✓ | Task 2 (core/); RT approved, S1 0 / S2 0 / S3 0 |
| /embedded-systems | – | not required: platform/ untouched (APP_SYSEX is app-side) |

Skill audit: all required skills invoked ✓

## Next Phase Readiness

**Ready:**
- Phase 5 (SIGNAL: WEAR, PUMP, echo, reverb, limiter) can start on the host (Carlos's rule of 2026-12-13): the voice
  set is complete and audited, `alias-audit` exists to rerun before phase 5 closes.

**Concerns:**
- CPU: KIT + SEQ at 3 061.5 of 3 063, whole render ×2 5 074.7 vs 4 496; phase 5 adds the master chain (WEAR 230,
  REVERB 140, ECHO 120, LIMITER 60, PUMP 30 lines unspent so far): every new cycle must come from those lines.
- RAM code 1 220 B left: phase 5's DSP cannot all be RAM code; XIP vs RAM per effect is a phase 5 decision.

**Blockers:** None on the host. Phase 4's [M0] step (cost and listening on the device) stays open with 02-05 and 03-08.

---
*Phase: 04-fm-cloud-e-desvio-de-tom, Plan: 09*
*Completed: 2026-12-20*
