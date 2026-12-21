---
phase: 05-desvio-de-sinal
plan: 04
subsystem: core/pump
tags: [pump, ducking, sidechain, envelope, key-mask, c99]
requires:
  - phase: 05-desvio-de-sinal
    provides: mix bus with per-TRACK signal blocks and sends (05-01), WEAR (05-02), FX returns (05-03), bus_chunk
provides:
  - PUMP block in the pattern (8 B: key, depth, attack, hold, release; pattern 2 792 B)
  - per-TRACK amount in signal[].pump
  - key-driven envelope (attack from where it is, hold, exponential release, fall on panic), sample exact, block independent
  - 256-bit key mask per chunk on the stack (no cap, nothing dropped)
  - ducking before the mix (sends ducked, returns not); the key's own TRACK never ducked
  - npiq_engine_pump_hit (manual hit) and npiq_engine_pump_word (UI curve, 0..255) for 05-05
  - pump_beat golden, make demo-pump, make alias-pump, PUMP part in make cost
affects: [05-05 SIGNAL screen, 05-06 close, phase 7 SCENE]
key-files:
  created: [core/pump/pump.c, core/pump/pump.h, core/pump/pump_tables.h, tools/pump/gen_pump_tables.py,
            host/pump_tone.c, tools/alias/pump_aliasing.py, tests/test_pump.c, tests/mutate_pump.py,
            tests/golden/pump_beat.sha256, docs/PUMP.md]
  modified: [core/engine.c, core/engine.h, core/npiq.h, core/seq/pattern.h, core/seq/seq.c, core/seq/demo.c,
             core/seq/demo.h, app/npiq/units/core_unit.c, app/npiq/fm1.toml, host/render.c, Makefile,
             tools/cost/render_cost.py, tests/sizeof_engine.c, tests/mutate_engine_cloud.py, tests/mutate_mix.py,
             tests/mutate_*.py (CORE lists), docs/MIX.md, docs/CORE.md, docs/FLASH-MAP.md, docs/BUDGETS.md, CHANGELOG.md]
key-decisions:
  - "Demo heard and approved (Carlos 2026-12-21)"
  - "RAM option b: pump_take and the once-a-call block functions in XIP, npiq_render in ram_code_allow; .app_ram 44 872 of 45 056, no line moved (Carlos 2026-12-21)"
  - "Cost option a: PUMP 453.1 cycles/frame x2 recorded for M0; no cycle line moves (Carlos 2026-12-21)"
  - "A KIT key never ducks the KIT (the key's own TRACK is the KIT for keys 0..7)"
patterns-established:
  - "Once-a-call set-up code that is over the RAM code line goes to XIP, called from RAM through NPIQ_FAR with the caller in ram_code_allow"
  - "Exponential coefficients from generated tables (double-precision generator) instead of exp2 in RAM code"
duration: one session
started: 2026-12-21T01:43:38-03:00
completed: 2026-12-21T14:00:00-03:00
description: "PUMP: key-driven ducking per TRACK before the mix, sample exact and block independent, pump_beat a77518bb"
type: Summary
about: "npiq FW-1"
---

# Phase 5 Plan 04: PUMP Summary

**PUMP ships on the host: a key event (a KIT instrument, the FM or the CLOUD TRACK, or a manual hit) fires an
attack/hold/release envelope that ducks the other TRACKS before the mix, sample exact under any block split; every
old golden unchanged, new golden pump_beat a77518bb.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | one session (plan 01:43, checkpoint commit 13:54) |
| Tasks | 3 of 3 (2 auto, 1 checkpoint) |
| Commits | 34dd937, b17ab66, c1960a6 |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: PUMP block in the pattern; zero = no PUMP | Pass | 12 old goldens and 18 scenes unchanged; block 8 B, pattern 2 792; clamp count; init = kick key, depth 0 |
| AC-2: The envelope does what it says, measured | Pass | test_pump: start at n0 exactly, attack ±0, hold ±0, release vs table, floor 1e-6, retrigger from where it is, max step, 64-sample ramps |
| AC-3: Keys, routing and the manual hit | Pass | key rule (a KIT key never ducks the KIT), amount 0 bit exact, sends ducked / returns not, hit merging, word, panic fall, stop keeps the envelope, skipped = idle |
| AC-4: Real-time contract | Pass | every split bit for bit (1, 7, 64, 128, 256, 1000, random); check_core_symbols; RT review approved with S2/S3. Mask on the stack and tables instead of exp2: deviations 1–2 |
| AC-5: Golden, cost, RAM stated; nothing regresses | Pass | pump_beat a77518bb at every block, gcc = clang; cost and RAM shown at the checkpoint and decided by Carlos |

## Accomplishments

- `core/pump`: envelope with five phases, attack from the current value (one division a key event), release from a
  generated table floored at 1e-6, 32-sample fall on panic; 40 B of state, engine 24 452 of 24 576.
- Engine wiring: `npiq_pump_begin` builds the 256-bit key mask on `bus_chunk`'s stack, each ducked TRACK (at most two)
  walks the same envelope, `npiq_pump_end` keeps the state; FM and CLOUD ducked inside their pool chunks before mix.
- Tests: test_pump 277 checks (sample-by-sample reference model), mutants 35 of 35, the ten older scripts all caught.
- Aliasing (reported): worst folded sideband −87.5 dBFS (19 kHz sine, 0.5 ms attack); −111.4 dBFS at 10 kHz.

## Task Commits

| Task | Commit | Type | Description |
|------|--------|------|-------------|
| Task 1: PUMP core, block, engine, manual hit, tests | `34dd937` | feat | core/pump, pattern block, engine wiring, test_pump |
| Task 2: demo, golden, cost, mutants, sidebands, docs | `b17ab66` | feat | pump_beat, demo-pump, alias-pump, cost model, PUMP.md, EVIDENCE |
| Task 3: checkpoint (Carlos) | `c1960a6` | perf | block functions to XIP (.app_ram 45 516 → 44 872), cost recorded for M0 |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| RAM option b: `pump_take`, `npiq_pump_set`, `npiq_pump_targets`, `npiq_pump_hit`, the table reads in XIP | They run once a call; saves 644 B with no budget line moved | `npiq_render` in `ram_code_allow`; their cache misses are outside the cost model (M0) |
| Cost option a: recorded for M0 | Same as MIX, WEAR, FX | PUMP 453.1 vs 30; whole render 7 939.5 vs 4 496 (177 %) |
| The per-chunk envelope buffer (option b of the cost) not taken | Stack and golden risk | Can come back if M0 needs cycles |

## Deviations from Plan

### Summary

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 8 | Size and RAM code driven; behaviour as specified |
| Scope additions | 0 | — |
| Deferred | 0 new | — |

**Total impact:** structure changed to fit the engine and the RAM code; every AC holds.

### Auto-fixed Issues

1. Key mask on `bus_chunk`'s stack (32 B), not in the engine: the host engine had no room.
2. Attack and release from generated tables instead of exp2 at a block change: RAM code.
3. Attack step is one division a key event (no stored reciprocal): state size.
4. State compacted (u8 targets, values derived, u16 counters, one float x; `pump_merged` derived): engine size.
5. Init, docs and test functions not HOT; after the checkpoint the once-a-call block functions are XIP too.
6. Cost model: at most two TRACKS ducked, not three (PUMP 669.2 → 453.1); the plan's worst case was wrong.
7. Tour's FM and CLOUD raised so the pump is heard; the tour prints mean depth × env.
8. host/render.c keeps no libm (Newton square root): the mutation scripts link without -lm.

Also fixed along the way: an ASan overflow in `test_engine_splits` (loop bound), the mutate_engine_cloud and
mutate_mix anchors for the new pool signatures, and the PUMP.md key-rule text.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| `.app_ram` 46 664, then 45 516 > 45 056 | Tables, non-HOT init/UI functions, then XIP block functions (checkpoint): 44 872 |
| make cost FAIL (loop in walk; KIT+SEQ 3 065.1) | pump functions fixed at 0 in the R, BUS and CH paths, own `pump_part`; KIT+SEQ 3 062.4 |
| First mutant run 32 of 35 | three tests added (panic drops a hit, depth 50 word, FM key ducks the KIT): 35 of 35 |

## Verification (after the checkpoint change)

`make test`, `sanitize`, `target`, `cost`, `ui-rules`, `app-test`, `demo-pump`, `app-device` (built, NOT installed):
rc=0. `tests/mutate_pump.py` 35 of 35. `unshare -rn make emu-smoke`: pass, correlation 1.0000 (a hint).
Detail in 05-04-EVIDENCE.md.

Skill audit: all required skills invoked ✓ (/dsp-implementer, /rt-safety-reviewer, /aliasing-auditor).

## Next Phase Readiness

**Ready:**
- `npiq_engine_pump_hit` and `npiq_engine_pump_word` for the 05-05 SIGNAL screen ("acionar PUMP", the curve).
- The PUMP block and amounts for the phase 7 SCENE copy and morph.

**Concerns:**
- Engine has 124 B left of 24 576; `.app_ram` 184 B left of 45 056: 05-05 is UI, but anything in core/ will press.
- Whole render ×2 7 939.5 against 4 496 (177 %): M0 decides with the TRACK lines.

**Blockers:** None.

---
*Phase: 05-desvio-de-sinal, Plan: 04*
*Completed: 2026-12-21*
