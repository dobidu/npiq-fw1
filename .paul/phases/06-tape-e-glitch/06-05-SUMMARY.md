---
phase: 06-tape-e-glitch
plan: 05
subsystem: audits (aliasing, RT), host tools (tape_tone, tape_aliasing), app-side mutants, demo
tags: [tape, aliasing, rt-safety, mutation, punch-in, hermite, crossfade, demo, c99]
requires:
  - phase: 06-tape-e-glitch
    provides: the TAPE engine (06-01), slices (06-02), glitch head (06-03), screens' read side (06-04)
provides:
  - make alias-phase6 (P2 half speed under a slow TAPE, J1 173 jumps) and docs/ALIASING.md "Phase 6 close" with the closing table T1-T5, P2, J1, R4
  - RT review of the whole TAPE path and the UI's read/write side (AC-10 for phase 6): approved with S3
  - tests/mutate_live_tape.py (16); 449/449 mutants over 14 scripts
  - make demo-phase6 and render.c --tape-glitch-slow (demo only)
  - words.tsv freeze, repeat, half
  - R4 found: a punch-in mid-loop prints an unfaded step (0.0576, 5x the restart bound)
affects: [06-06 (R4 punch fade), phase 7 (USB input to the TAPE, RT-01 single-writer words), M0 (TAPE cost)]
key-files:
  created: [tests/mutate_live_tape.py, .paul/phases/06-tape-e-glitch/06-05-EVIDENCE.md, app/npiq/web/words/212adcb831.json]
  modified: [host/tape_tone.c, tools/alias/tape_aliasing.py, Makefile, host/render.c, tests/test_live.c, app/npiq/words.tsv,
             docs/ALIASING.md, docs/TAPE.md, CHANGELOG.md]
key-decisions:
  - "1a: P2 accepted (T2's images, same level at any speed)"
  - "2a: TAPE USB input in phase 7 beside USB-MIDI"
  - "3a: TAPE cost decided at M0"
  - "4a: R4 punch-in fixed in 06-06 before phase 6 closes"
patterns-established:
  - "An audit run that finds a step away from its gated events traces it to the cause before reporting (R4)"
  - "Mutant misses become test checks in the same plan, never accepted"
duration: ~3h
completed: 2026-12-26
description: "Phase 6 audits closed on host: P2 over as T2 (accepted), J1 173 jumps under the restart bound, RT approved with S3, 449/449 mutants, demo-phase6; R4 punch-in found and sent to 06-06"
type: Summary
about: "npiq FW-1"
---

# Phase 6 Plan 05: phase 6 close (audits) Summary

**P2 is over the threshold as classified (T2's Hermite images, at the same level at any speed, moved down by v × k)
and accepted. Every one of J1's 173 jumps is under 06-01's restart bound. The RT review of the whole TAPE path is
approved with one S3. Mutants are 449/449. The demo and words are done. J1's overdub run found R4: a punch-in mid-loop
prints a step 5× the bound. Carlos chose to fix it in 06-06 before the phase closes.**

## Acceptance Criteria Results

| Criterion | Status | Notes |
|---|---|---|
| AC-1: grid committed before measuring | Pass | e07e3c3, the header only; AC-1 word for word, plus the points it leaves open |
| AC-2: Phase 6 closed in one table | Pass | ALIASING "Phase 6 verdicts": T1–T5, P2, J1, and R4 added; costed remedies; sources |
| AC-3: TAPE path RT-clean | Pass | Approved with S3 (RT-01: key_req/erase_req single-writer RMW; for phase 7). Execution model, each interleaving, npiq.dis widths, no 64-bit division or soft-double |
| AC-4: scan/fill mutants | Pass | 16/16 after two test_live checks were added (14/16 at first); the 13 older scripts 433/433 |
| AC-5: phase demo | Pass | build/demo-phase6: 5 WAVs, 4 PNGs ×3, README; words.tsv 12 own words |
| AC-6: nothing else moves | Pass | Every audio golden and the 34 UI scenes bit for bit (gcc, clang); cost, .app_ram and SRAM unchanged; all checks rc=0; emu-smoke pass |

## Accomplishments

- `make alias-phase6`. `tape_tone` gains a `glitch` mode (the word through glitch_req, measured past the glide) and a
  `jump` mode (slices, repeat wraps, gestures, loop starts, DUB with slice_near, and the punch positions).
- R4: an unexplained step away from every jump was traced to the punch-in. The decimator rests while disarmed, and the
  write has no fade. The step is reported with a costed remedy (about +1.5 cycles/frame ×2).
- The RT report covers the call graph from `npiq_render` / `bus_chunk`, sections A–D and the UI words, with npiq.dis
  load and store widths.
- `--tape-glitch-slow` plays P2 to the ear. The goldens are re-confirmed bit for bit after it.

## Task Commits

| Task | Commit | Description |
|---|---|---|
| Grid (AC-1) | `e07e3c3` | the P2/J1 grid in tape_aliasing.py's header, before any run |
| Tasks 1–2 | `919525b` | alias-phase6, ALIASING close, RT report, mutants, demo, words, EVIDENCE |
| Task 3 (checkpoint) | `35b3655` | 1a 2a 3a 4a in EVIDENCE, STATE, PROJECT, ROADMAP |

## Decisions Made

| Decision | Rationale | Impact |
|---|---|---|
| 1a P2 accept | the images are T2's, at the same level at any speed; a 25 % clamp only moves their frequency | no build |
| 2a USB input in phase 7 | the same driver work as USB-MIDI | ROADMAP phase 7 scope, with RT-01's rule |
| 3a TAPE cost at M0 | calibration first, as phases 4–5 | stays reported, not gated |
| 4a R4 in 06-06 | a punch-in is the TAPE's normal gesture; its step is 5× the bound | new plan 06-06; the phase transition moves after it |

## Deviations from Plan

| Type | Count | Impact |
|---|---|---|
| Finding outside the grid | 1 | R4 → decision 4 → plan 06-06 |
| Tool changes after the first run | 1 | the punch rows and the loop row only; the other J1 rows identical |
| Files outside the plan's list | 2 | tests/test_live.c (+2 checks, for two missed mutants); app/npiq/web/words/212adcb831.json (generated) |
| Method, written before the run | 1 | J1 window 64 before the take to 64 after the crossfade; sidebands per frame |

Details in 06-05-EVIDENCE.md "Deviations".

### Deferred Items
- R4, the punch fade and primed decimator: plan 06-06 (4a).
- RT-01 (S3), single-writer RMW words: phase 7's USB-MIDI plan.
- The audit's D1–D3: J1's audibility on the device [M0]; mutants for tape_tone's modes; T1–T5 re-measure (alias-tape
  reran them, unchanged).

## Next Phase Readiness

**Ready:** phase 6's audits are on record; 06-06 has its cause, remedy, cost and the test that measures it
(`tape_tone jump`'s punchin rows).

**Concerns:** 06-06 changes core/tape (the record path). tape_glitch's 7a arm will move: golden prediction required.

**Blockers:** none.

---
*Phase: 06-tape-e-glitch, Plan: 05*
*Completed: 2026-12-26*
