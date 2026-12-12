# Enterprise Plan Audit Report

**Plan:** .paul/phases/03-relogio-sequenciador-e-kit/03-01-PLAN.md
**Audited:** 2026-12-12
**Verdict:** conditionally acceptable, then ready after the upgrades below

## 1. Executive Verdict

The design is right. An exact rational integer clock, hash-based DEVIATIONS (so results don't depend on call
order or block size), and onsets checked on audio as well as in the event log together give real proof of AC-04,
AC-05 and AC-07.

Four gaps would have let a timing bug through:
- **Unbounded total offset.** The combined offset was not bounded, so the lookahead window could be exceeded.
- **No tempo-change rule.** Behaviour on a tempo change was undefined.
- **Untested wrap.** The 32-bit sample counter wraps after 27 hours of running, and nothing tested it.
- **Muddled oracle text.** One task carried a self-contradictory instruction about the test oracle.

## 2. What Is Solid

- The integer rational clock (gcd 12 288 → 17 / 11 718 750) is exact at Fs = 24 MHz/544.
- Lookahead bounded at half a step keeps every product in 32 bits.
- Each JITTER and probability decision is a pure function of (seed, TRACK, step, loop), so it repeats
  bit-for-bit.
- The plan does not touch the audio golden.

## 3. Gaps

1. Total offset (DRAG + JITTER + lock) was not clamped. Two half-step parts could add up to a full step.
2. Tempo change while events are queued was unspecified.
3. Counter wrap after 27 h was untested.
4. Task 1's oracle instruction was contradictory.
5. Hash provenance: the candidate hashes are public domain or Unlicense, which are not on the licence list.

## 4. Upgrades Applied

### Must-Have

| # | Finding | Section | Change |
|---|---|---|---|
| 1 | Total offset | AC-2 | Clamped to ±½ step in total |
| 2 | Counter wrap | Task 1 | Test across 2^32 |
| 3 | Oracle text | Task 1 | Rewritten: 64-bit C oracle in the test |

### Strongly Recommended

| # | Finding | Section | Change |
|---|---|---|---|
| 1 | Tempo change | AC-2 | Rule stated and tested |
| 2 | Hash provenance | Task 2 | Own mixing function, avalanche and uniformity tests, no copied code |

### Deferred

| # | Finding | Rationale |
|---|---|---|
| 1 | External clock sync and swing presets | Phase 7 (HANDOFF 5.6); swing is DRAG on even steps |
| 2 | Audible check of the timing by ear | M1 gate, on the device |

**Summary:** applied 3 must-have and 2 strongly-recommended upgrades; deferred 2.
