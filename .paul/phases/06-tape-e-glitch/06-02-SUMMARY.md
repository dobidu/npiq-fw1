---
phase: 06-tape-e-glitch
plan: 02
subsystem: core/tape slices, TRACK 4 events into the TAPE, app KEYS/STEPS on TAPE, cost model
tags: [tape, slices, chopper, crossfade, velocity-gain, track4, deviation, keys, steps, c99]
requires:
  - phase: 06-tape-e-glitch
    provides: the TAPE engine (06-01): line, heads, zone, crossfaded restarts (NPIQ_TAPE_XF), the loop word, erase
  - phase: 03-relogio-sequenciador-kit
    provides: the sequencer's stamped events (DRAG, JITTER, chance, conditions, RICOCHET), KEYS/STEPS
provides:
  - 8 equal slices (k = note & 7): a TRACK 4 event jumps the head to its slice with the 06-01 crossfade and plays on
  - slice gain slewing to vel/127 over exactly NPIQ_TAPE_XF; reset to 1 at the loop start
  - landing rules A1-A4 (chunk parity, held during a crossfade, under the write head to w + HEAD, skips counted)
  - a live TAPE key through one UI-written word (key_req), taken at the call's start; the note still stamped for REC
  - KEYS with focus TAPE (white key w plays slice w & 7), STEPS with focus TAPE (fresh step k holds note 48 + k & 7)
  - npiq_pattern_tape_clear: the app boots with TRACK 4's steps off (M6 a)
  - golden tape_slices, make demo-tape's tape_slices.wav, the cost model's event scans (PLAY_SCAN)
affects: [06-03 glitch LAYER (repeat/freeze act on the same head), 06-04 TAPE screens (slice marks, counters), M0 CPU calibration (render x2 9 518.2), RAM margins (.app_ram 104 B left)]
key-files:
  created: [tests/golden/tape_slices.sha256, .paul/phases/06-tape-e-glitch/06-02-EVIDENCE.md]
  modified: [core/tape/tape.h, core/tape/tape.c, core/engine.c, core/npiq.h, core/seq/demo.c, core/seq/demo.h,
             app/npiq/app.c, app/npiq/keys.c, app/npiq/keys.h, app/npiq/steps.c, app/npiq/steps.h,
             app/npiq/tests/tape.txt, host/render.c, host/tape_tone.c, host/ui_render.c, tests/test_tape.c,
             tests/mutate_tape.py, tests/golden/README.md, tools/cost/render_cost.py, Makefile,
             docs/TAPE.md, docs/CORE.md, docs/CONTROLS.md, docs/ALIASING.md, docs/BUDGETS.md, CHANGELOG.md]
key-decisions:
  - "N = 8 equal fixed slices; an event jumps and plays on (chopper); velocity = gain (Carlos, draft)"
  - "The live TAPE key goes through a UI-written word taken by npiq_tape_begin, not take_notes: KIT + SEQ stays 3 062.6 under its 3 063 line"
  - "White key w plays slice w mod 8, black keys nothing (matches STEPS)"
  - "M6 (a): TRACK 4's boot steps cleared; M5 kept (REC with focus TAPE arms the TAPE only); A7 (two jumps for a step 0 off the grid) accepted"
  - "TAPE cost 851.5 -> 1 022.4 x2 reported, not a gate; render x2 9 518.2"
patterns-established:
  - "A UI-to-render request that must not touch the render's hot function: one aligned word with a count, acked by the render (last wins, never torn)"
  - "Code in npiq_render's inlined helpers moves register allocation and KIT + SEQ: measure make cost after any engine.c change"
  - "Cost model loops told apart by shape (leaf loop, byte load, compare with a TRACK id), with an expected count that fails loudly"
duration: one day (plan 14:15, audit 16:46, apply 20:36, checkpoint 23:54)
started: 2026-12-24T14:15:00-03:00
completed: 2026-12-25T00:30:00-03:00
description: "TAPE slices: TRACK 4 events (sequencer and keys) jump the head to one of 8 slices with the 06-01 crossfade and a velocity gain; every older golden bit for bit; boot pattern clears TRACK 4 (M6 a)"
type: Summary
about: "npiq FW-1"
---

# Phase 6 Plan 02: TAPE slices Summary

**The TAPE is now a chopper. Each TRACK 4 event, from the sequencer or a key, jumps the read head to one of 8 equal
slices (k = note mod 8). The jump uses 06-01's crossfade, and the level slews to vel/127. The head then plays on at
the TAPE's speed and direction. DRAG, JITTER, chance and RICOCHET act on the jumps as they do on the KIT's hits. Every
older golden is bit for bit; one new golden, `tape_slices`, was added. At the checkpoint Carlos approved the demo,
accepted A7, chose M6 (a) (TRACK 4 boots with no steps), kept M5 and confirmed the key route and white-key mapping.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | one day (2026-12-24) |
| Tasks | 3 of 3 (2 auto, 1 checkpoint:human-verify) |
| Commits | a28e091 (plan), 30f754e (audit), d9f5644 (apply), 77a9915 (checkpoint M6 a) |
| Files | 28 changed since the audit, +1 164 / −38 (1 golden added) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: A slice plays from its exact start | Pass | `test_slice_start` (8 slices × forward/reversed × speeds: exact start, fraction 0, gain at vel/127 in exactly XF), `test_slice_landing` (A1, block sizes 1/7/64/256/1000/random identical, gcc = clang), `test_slice_near` (A3), `test_slice_late` (A2, second difference under 06-01's restart bound), `test_slice_gain` |
| AC-2: The loop and the empty TAPE | Pass | `test_slice_loop`: a loop start alone restarts at HEAD with gain 1; an event on its sample is one jump; step 0 moved by DRAG is two jumps (A7, accepted by Carlos). `test_slice_skips`: empty, first pass, stopped, erasing, quiet return, fade path; L follows a new first pass and an erase |
| AC-3: DEVIATION and the app | Pass, with deviations 1–2 (confirmed) | `test_slice_engine`: > 60 TRACK 4 events of a DRAG/JITTER/chance/RICOCHET pattern reach the TAPE, > 6 bounces; key: plays, stopped = skip, key-up nothing, panic drops, taken once, clamp and mask. `tape.txt`: STEPS step note 50; KEYS white keys 5, 9, 3 → slices 5, 1, 3; armed notes record note 54. M6 (a) applied, M5 kept |
| AC-4: Nothing else moves; cost, RAM and RT stated | Pass | 13 older audio goldens and 30 UI scenes bit for bit (prediction held); `tape_slices` 32d9d299… at every block size, gcc = clang; `sizeof(npiq_engine)` 24 532 unchanged; `.app_ram` 45 464 of 45 568; TAPE 851.5 → 1 022.4, render ×2 9 347.3 → 9 518.2; RT approved (no S1/S2/S3); mutants 410/410 (tape 101/101) |

## Accomplishments

- Sequenced and played slices of a recorded loop, with the three DEVIATIONs acting on them, and the same output at
  every block split.
- The live key reaches the TAPE with no code in the render's hot note path, so KIT + SEQ stays 3 062.6 of 3 063.
- `make demo-tape` writes `tape_slices.wav` (77 jumps, 0 skipped, 0 late, 0 near); Carlos approved it.

## Task Commits

| Task | Commit | Type | Description |
|------|--------|------|-------------|
| Plan | `a28e091` | docs | 06-02 PLAN, golden prediction committed before code |
| Audit | `30f754e` | docs | 6 must-have and 6 strongly-recommended findings applied (A1–A7, M5, M6) |
| Tasks 1–2 | `d9f5644` | feat | core/tape slices, key word, app KEYS/STEPS, golden, cost model, tests, mutants, docs, EVIDENCE |
| Task 3 | `77a9915` | feat | checkpoint: approved; `npiq_pattern_tape_clear` at boot (M6 a) |

## Files Created/Modified

| File | Change | Purpose |
|------|--------|---------|
| `core/tape/tape.h`, `tape.c` | Modified | slice state (sg, held, key_req/key_ack), counters, `tape_due`, `tape_slice`, `tape_noslice`, landing and key blocks (+48 B) |
| `core/engine.c`, `core/npiq.h` | Modified | `bus_chunk` passes the events to `npiq_tape_play`; `npiq_note_push` writes `key_req` |
| `core/seq/demo.c`, `demo.h` | Modified | `npiq_pattern_tape_slices`, `npiq_pattern_tape_clear` |
| `app/npiq/app.c`, `keys.*`, `steps.*` | Modified | TAPE KEYS/STEPS notes, boot clear, expectation hooks |
| `app/npiq/tests/tape.txt` | Modified | slice, KEYS, STEPS and REC scenario |
| `host/render.c`, `tape_tone.c`, `ui_render.c` | Modified | `--tape-slices`, demo scene clears TRACK 4 |
| `tests/test_tape.c`, `mutate_tape.py` | Modified | 250 checks; 101 mutants (30 new) |
| `tests/golden/tape_slices.sha256`, `README.md`, `Makefile` | Created/Modified | the new golden and `demo-tape` |
| `tools/cost/render_cost.py` | Modified | `tape_slice` event, scan classifier, PLAY_SCAN row |
| `docs/TAPE.md`, `CORE.md`, `CONTROLS.md`, `ALIASING.md`, `BUDGETS.md`, `CHANGELOG.md` | Modified | slices, key route, controls, no new nonlinear path, cost |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| Key through `key_req`, taken in `npiq_tape_begin` | Code in `take_notes`/`pools_live` pushed KIT + SEQ to 3 064.x over its 3 063 line | Line unchanged; a sequencer event on the call's first sample wins over a key; a key overwritten before the render takes it is lost (last wins) |
| White keys only, w mod 8 | Code-key index would map black keys to slices and skip slices on white keys | Same as STEPS; black keys silent on TAPE |
| M6 (a): `npiq_pattern_tape_clear` at boot | Boot pattern's 7 TRACK 4 steps (note 60) chopped slice 4 seven times a loop | A fresh loop plays whole; length and rate kept (loop clock) |
| M5 kept | No REC change in 06-02 | A TAPE key becomes a step only with the notes armed on another focus first |
| A7 accepted | A step 0 off the grid is musically two events | Two jumps in that bar, tested |
| Cost reported | Static model upper bound; M0 calibrates | TAPE 1 022.4, render ×2 9 518.2 (212 %) |

## Deviations from Plan

### Summary

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 6 | key route, white keys, boot note 60, redundant term, harness, late counting; all confirmed or harmless |
| Scope additions | 1 | `npiq_pattern_tape_clear` (checkpoint M6 a) |
| Deferred | 0 | — |

**Total impact:** the key route is the only structural change; it keeps the CPU line and was approved.

### Auto-fixed Issues

1. **Key route** (Task 1): plan put the key in `take_notes`; KIT + SEQ went to 3 064.0–3 064.5. Moved to a UI-written
   word. Verified by `make cost` (3 062.6) and engine key tests.
2. **White-key mapping** (Task 2): code-key index gave black keys slices; built white key w → slice w mod 8.
   Confirmed at the checkpoint.
3. **Boot note 60** (Task 2): the audit's text said slice 0; tape.txt measured slice 4. Resolved by M6 (a).
4. **Redundant FIRST term** removed from `tape_noslice` (a first pass runs only with len 0); mutants replaced.
5. **`eng()` harness** runs the demo beat, so its TRACK 4 steps slice; its checks did not move.
6. **`slice_late`** counts holds; a held event replaced by a newer one is not counted separately.

Other fixes during apply: A7 mutant needed a slice before the loop start (harness arming widened to `2L+2`); cost
model refined to leaf loops; one mutant pattern re-anchored; demo UI scene cleared too (app-test png); the flags
clearing mutant is equivalent and removed with a note.

### Deferred Items

None from this plan. Open items carried in STATE (TAPE cost in XIP, aliasing T2–T5) are 06-01's.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| KIT + SEQ 3 064.x after code in `take_notes` | Key word route (deviation 1) |
| A7 mutant escaped (no crossfade at 100 % on loop start) | Slice placed before the loop start in `test_slice_loop` |
| `render_cost.py` raised on extra loops | Classifier limited to leaf loops with byte load and TRACK compare |
| app-test png mismatch after M6 (a) | `ui_render --scene demo` clears TRACK 4 as the app does |

## Skill audit

All required skills invoked ✓: /dsp-implementer and /rt-safety-reviewer (Task 1; approved, no findings),
/aliasing-auditor (Task 2; no new nonlinear path, docs/ALIASING.md).

## Next Phase Readiness

**Ready:**
- Slice jumps, held events and per-event gain on the TAPE head: 06-03's repeat/freeze/half speed can drive the same
  head.
- Counters (`slices`, `slice_last`, `slice_skips`, `slice_late`, `slice_near`) for 06-04's screens.

**Concerns:**
- `.app_ram` 104 B left; engine 44 B left; 06-03/06-04 must stay in the app's .bss or XIP.
- Render ×2 9 518.2 against 4 496 (212 %): M0 decides.

**Blockers:** None for the host plans; device steps stay [M0].

---
*Phase: 06-tape-e-glitch, Plan: 02*
*Completed: 2026-12-25*
