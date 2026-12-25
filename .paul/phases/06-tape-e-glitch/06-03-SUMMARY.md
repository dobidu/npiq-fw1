---
phase: 06-tape-e-glitch
plan: 03
subsystem: core/tape glitch head, app ARP LAYER, render demo, cost model
tags: [tape, glitch, freeze, repeat, stutter, reverse, half-speed, layer, arp, c99]
requires:
  - phase: 06-tape-e-glitch
    provides: the TAPE engine (06-01) and slices (06-02): heads, crossfaded restarts (NPIQ_TAPE_XF), the slice gain, the UI-written request word pattern (key_req)
  - phase: 03-relogio-sequenciador-kit
    provides: the app's buttons, LAYERs, LED levels and the tempo (bpm100)
provides:
  - a second TAPE read head: the flow head moves silently through the gesture, the glitch head sounds; the release crossfades back to the flow
  - freeze (1 024 half-rate samples), repeat 1/4-1/64 (window from the tempo, clamped to the loop and to 2 x XF), reverse and half speed (1 - p/254), stacked
  - rules G1-G6: one gain per head, flow moves silently (loop start, slices), windows and zone on the sounding head, stop/erase/panic end the gesture, per-sample speed, word fields
  - one UI-written word (glitch_req via npiq_glitch_push) taken at the call's first half-rate sample with no crossfade
  - the ARP LAYER in the app: ARP held + white keys 1-8, last freeze/repeat key wins, one LAYER at a time with FX/REC/SEL
  - golden tape_glitch, make demo-tape's tape_glitch.wav (armed variant 7a), cost row GSTEP
affects: [06-04 TAPE screens (glitch_mode, glitch_win, counters), 06-05 closing (aliasing case under 50 %), M0 (touch pressure, CPU calibration x2 9 643.1)]
key-files:
  created: [tests/golden/tape_glitch.sha256, .paul/phases/06-tape-e-glitch/06-03-EVIDENCE.md]
  modified: [core/tape/tape.h, core/tape/tape.c, core/engine.c, core/npiq.h, app/npiq/app.c, app/npiq/tests/tape.txt,
             host/render.c, tests/test_tape.c, tests/mutate_tape.py, tests/golden/README.md, tools/cost/render_cost.py,
             Makefile, docs/TAPE.md, docs/CORE.md, docs/CONTROLS.md, docs/ALIASING.md, docs/BUDGETS.md, CHANGELOG.md]
key-decisions:
  - "Gestures act on the TAPE playback only (1a); a second read head, the flow moves on silently and the release returns to it (2a)"
  - "ARP + white keys: 1 freeze, 2-6 repeat 1/4-1/64 (not quantized), 7 reverse, 8 half speed; black keys nothing; last freeze/repeat key wins; rev and half stack"
  - "Intensity fixed at 127 (APP_GLITCH_PRESSURE) until touch pressure at [M0]; an armed TAPE records the gesture (7a)"
  - "Checkpoint: demo approved; half speed under 50 % TAPE speed accepted as heard (no T2 a); 26 ms dropout accepted; LAYER exclusivity as built confirmed"
  - "TAPE cost 1 022.4 -> 1 147.2 x2 reported, not a gate; render x2 9 643.1"
patterns-established:
  - "A second state copy for a head (fl/rd) is cheaper than replaying the flow: the release lands where the no-gesture run is, sample and fraction"
  - "Device code: no 64-bit division (no __udivdi3); exact 32-bit formulas checked by a typedef"
  - "A branchy per-sample step goes out of line (NOINLINE) and is counted on purpose in the cost model, not hidden in the loop classifier"
duration: one day (plan 06:16, audit 06:18, apply 07:21, checkpoint 14:00, 2026-12-25)
started: 2026-12-25T01:30:00-03:00
completed: 2026-12-25T14:00:00-03:00
description: "TAPE glitch LAYER: ARP held + white keys freeze, repeat 1/4-1/64, reverse and half speed on a second read head while the flow moves on silently; every older golden bit for bit; tape_glitch golden; checkpoint approved"
type: Summary
about: "npiq FW-1"
---

# Phase 6 Plan 03: TAPE glitch LAYER Summary

**Holding ARP turns the white keys into TAPE gestures: freeze, repeat 1/4 to 1/64, reverse and half speed. Each
gesture plays on a second read head while the flow head moves on silently, so the release crossfades back to the
place where the loop would have been without the gesture. Every older golden is bit for bit; one new golden,
`tape_glitch`, was added. At the checkpoint Carlos approved the demo, accepted the half-speed case under 50 % as heard
and the 26 ms dropout, and confirmed the LAYER exclusivity as built.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | one day (2026-12-25) |
| Tasks | 3 of 3 (2 auto, 1 checkpoint:human-verify) |
| Commits | b2725cc (plan), 97b63c0 (audit), 6f5d553 (apply) |
| Files | 23 changed in the apply, +1 427 / −45 (1 golden added) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: Freeze and repeat | Pass | `test_glitch_freeze` (1 024 from the flow's integer position, level 127/127), `test_glitch_repeat` (300, 5 000; clamps 20 000 → loop, 10 → 2 × XF; forward and reversed), `test_glitch_keys` (fresh press re-takes, mode 3 = repeat), `test_glitch_return` (2nd difference 0.00458 vs bound 0.01112), `test_glitch_split` |
| AC-2: Reverse, half speed, stacking, return | Pass | reverse negates, half 1 − p/254, they stack with no jump; after release the flow head equals the no-gesture run, sample and fraction; G2 at loop start and slices |
| AC-3: Skips, record, panic, erase | Pass | skips counted once a press; stop/panic/erase end the gesture (G4); overdub while frozen finite and block independent (G3); dropout ≤ 568 half-rate samples (25.7 ms) under ½ gain, accepted |
| AC-4: The app's LAYER | Pass, with deviation 4 (confirmed) | `tape.txt`: tap, freeze, repeat 1/8 = 5 337, fallback to key 1, stack 14, black key, 1/4 = 10 674 mode 15, release, rev alone 5, exclusivity with FX/SEL/REC, empty skip, LEDs |
| AC-5: Nothing else moves; cost, RAM and RT stated | Pass | 14 older audio goldens and 30 UI scenes bit for bit (prediction held); `tape_glitch` aac30ed1… at every block size, gcc = clang; `sizeof(npiq_engine)` 24 532; `.app_ram` 45 464 unchanged; KIT + SEQ 3 062.6; TAPE 1 022.4 → 1 147.2; RT approved (one S3 fixed); mutants 433/433 (tape 124/124) |

## Accomplishments

- Four TAPE gestures under one held button, stackable, that never lose the loop's place.
- A gesture on an armed TAPE prints into the loop (7a), heard on the passes after.
- No RAM-code growth: the glitch lives in core/tape (XIP through `NPIQ_FAR`) and the app's .bss.

## Task Commits

| Task | Commit | Type | Description |
|------|--------|------|-------------|
| Plan | `b2725cc` | docs | 06-03 PLAN, golden prediction committed before code |
| Audit | `97b63c0` | docs | 6 must-have and 6 strongly-recommended findings applied (G1–G6, S1–S4) |
| Tasks 1–2 | `6f5d553` | feat | glitch head in core/tape, word, ARP LAYER, golden, demo, cost, tests, mutants, docs, EVIDENCE |
| Task 3 | (this UNIFY) | docs | checkpoint approved by Carlos |

## Files Created/Modified

| File | Change | Purpose |
|------|--------|---------|
| `core/tape/tape.h`, `tape.c` | Modified | flow/sounding head state, `tape_glitch`, `tape_glitch_end`, NOINLINE `tape_glitch_step`, word take in `npiq_tape_begin`, counters |
| `core/engine.c`, `core/npiq.h` | Modified | `npiq_glitch_push` writes `glitch_req` |
| `app/npiq/app.c` | Modified | ARP LAYER (arp_button, arp_word, glitch_window in 32 bits), exclusivity, LEDs, hooks |
| `app/npiq/tests/tape.txt` | Modified | ARP scenario |
| `host/render.c` | Modified | `--tape-glitch`, `--tape-glitch-armed` |
| `tests/test_tape.c`, `mutate_tape.py` | Modified | 384 checks; 124 mutants (23 new, 6 re-anchored) |
| `tests/golden/tape_glitch.sha256`, `README.md`, `Makefile` | Created/Modified | the new golden, `golden-tape-glitch`, `demo-tape` |
| `tools/cost/render_cost.py` | Modified | `tape_glitch` event, GSTEP row |
| `docs/TAPE.md`, `CORE.md`, `CONTROLS.md`, `ALIASING.md`, `BUDGETS.md`, `CHANGELOG.md` | Modified | glitch section, word, ARP row, aliasing note, cost table |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| Second read head (2a) | The release must land where the loop would be | Flow moves silently; one extra `tape_move` per sample |
| Word through `glitch_req`, taken at the call's start with no crossfade | Same pattern as `key_req`; keeps KIT + SEQ at 3 062.6 | A word during a crossfade waits (`glitch_late`); last wins |
| Mode 3 plays as repeat (RT-01 S3) | Every value of a shared word defined | No mode reads as the reverse bit |
| 32-bit tempo window | Target has no `__udivdi3` | Same exact value, typedef-checked |
| Half under 50 % accepted (checkpoint) | Heard as acceptable; T2 (a) not needed now | Open in docs/ALIASING.md as a known case |
| 26 ms dropout accepted (checkpoint) | Freeze + overdub at non-100 % speed only | Bound tested (FREEZE + XF) |
| Cost reported | Static model upper bound; M0 calibrates | TAPE 1 147.2, render ×2 9 643.1 (214 %) |

## Deviations from Plan

### Summary

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 5 | test seam, wrong test expectations, window clamp at len, LAYER exclusivity scope, render's fixed loop; all confirmed or harmless |
| Scope additions | 0 | — |
| Deferred | 0 new | audit's 3 deferred stand (tempo change while held, touch pressure [M0], quantized start) |

**Total impact:** no structural change from the plan; deviation 4 confirmed at the checkpoint.

### Auto-fixed Issues

1. **Test seam:** `sl_loop`'s step at 0 | 1 shows with or without a gesture; `seam = 1` and a run-relative bound.
2. **Test expectations** (split 5 takes, erased skip 1, flow test with a half-only word, keys step XF + 1, repeat
   wrap formula) fixed in the tests, not the code.
3. **Window clamp at `len`:** the whole loop never wraps; `gn = 0` special case removed; 20 000 > len tested.
4. **One LAYER at a time** built between ARP and FX/REC/SEL; FX + REC and FX + SEL unchanged. Confirmed by Carlos.
5. **`--tape-glitch`** disarms at 4.08 s with no pattern edit; `--tape-glitch-armed` only for the demo WAV.

Other fixes during apply: the first `make app-device` failed on `__udivdi3` (32-bit formula); the gesture step moved
out of line after the cost classifier saw a third inner loop; 4 escaped mutants caught by stronger tests; 6 older
mutant anchors re-anchored; `-Werror=maybe-uninitialized` under sanitize fixed.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| `__udivdi3` link failure on the target | Exact 32-bit formula `2250000000/(17·bpm100)` |
| `make cost`: "3 event scans and 2 other inner loops" | NOINLINE `tape_glitch_step`, counted as GSTEP |
| 4 escaped mutants | Release head check, block independence while recording, old head direction, take during crossfade |
| app-test: unknown `fxdown` hook | `sig_fxdown` |

## Skill audit

All required skills invoked ✓: /dsp-implementer and /rt-safety-reviewer (Task 1; approved, RT-01 S3 fixed),
/aliasing-auditor (Task 2; no new nonlinear path; half under 50 % noted, accepted).

## Next Phase Readiness

**Ready:**
- `glitch_mode`, `glitch_win`, `glitches`, `glitch_skips`, `glitch_late` for 06-04's screens.
- The ARP LAYER's LEDs; the screens can show the gesture.

**Concerns:**
- `.app_ram` 104 B left; engine 44 B left; SRAM free 10 544 B: 06-04's screens stay in the app's .bss or XIP.
- Render ×2 9 643.1 against 4 496 (214 %): M0 decides.

**Blockers:** None for the host plans; device steps stay [M0].

---
*Phase: 06-tape-e-glitch, Plan: 03*
*Completed: 2026-12-25*
