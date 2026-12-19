# Enterprise Plan Audit Report

**Plan:** .paul/phases/04-fm-cloud-e-desvio-de-tom/04-04-PLAN.md
**Audited:** 2026-12-19
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

The plan was conditionally acceptable as written. The structure is right: voice first, then cost, then the count
chosen from numbers, the same order that worked for FM in 04-02. But four points would have let the result be
decided after the measurement, or left the code and the decision inconsistent:
- the aliasing pass mark was to be set by the auditor after measuring;
- the losing oscillator method was to be removed before Carlos chose;
- the worst case for cost was not defined;
- "a test hook" in core/ was left open.

With these fixed, I would approve it for APPLY.

## 2. What Is Solid

- **Same API as FM.** The event-vector API and render contract are the FM's (restrict out, events counted,
  block-independent). 04-05 can reuse 04-03's wiring pattern instead of inventing a second one.
- **Boundaries.** The engine, app, budget lines and existing goldens are fenced off. The fm hash is pinned.
- **Stop rule.** The rule and the checkpoint keep the decision about lines with Carlos, as 2026-12-13 requires.
- **RAM.** RAM code (3 304 B) and engine room (6 976 B) are measured up front, not discovered in 04-05.

## 3. Enterprise Gaps Identified

1. **AC-3: the pass mark came after the measurement.** The threshold was "set by /aliasing-auditor", which lets
   the result define the bar.
2. **AC-3 vs the checkpoint.** The losing method was removed in Task 2, so Carlos could not choose it at the
   checkpoint.
3. **AC-6: no fixed worst case.** Skipping silent oscillators could make the printed figure optimistic, which is
   the FM 04-02 trap again.
4. **AC-1: test hook in core/.** A "test hook" means test-only symbols in core/, and the voice and the test could
   use two separate spread formulas.
5. **Start phase undefined.** The policy for oscillator phases at note-on was not stated. It decides the
   determinism, the click behaviour and whether the "in phase × N" test is even meaningful.
6. **tan prewarp needs libm.** The SVF's prewarp needs tan, which core/ does not have without libm. Its error was
   not in the AC-4 tolerance.
7. **Subnormal state.** Long releases at high resonance can leave subnormal state, and FTZ on the pi32v2 is
   unverified.
8. **Voice stealing.** With releases up to 10 s, almost every note-on steals. "Oldest note" stealing would cut
   held notes before dying tails.
9. **Velocity and glide.** Neither was specified, although the demo uses glide.
10. **Mip-map tables.** Their rodata size and their reads from XIP flash were not stated.
11. **The decision had no task.** No task applied the checkpoint decision: removing the loser, setting V and N,
    re-running the checks, and re-recording the golden under guard.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Aliasing threshold after measurement | AC-3, verification | Fixed before measuring: SAR ≥ 60 dB over 20 Hz–16 kHz and each alias ≥ 70 dB below the fundamental, notes up to 96. It moves only with Carlos. If neither method passes, the numbers go to the checkpoint. Octave switches and glides through them are measured too. |
| 2 | Loser removed before the decision | AC-3, Task 2, new Task 4 | Both methods stay behind the switch until the checkpoint. Task 4 removes the loser and re-runs goldens, mutations and cost. |
| 3 | Worst case undefined | AC-6, verification | Worst case defined: all voices × N oscillators, pulse, a filter update every tick, DRIFT, EV_MAX steals with crossfade. Skipping silence never lowers the printed worst case. |
| 4 | Test hook in core/ | AC-1 | No test-only symbols. N = 1 renders plus an exported `npiq_cloud_spread()` that the voice itself uses. |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Start-phase policy | AC-1 (new block) | Free-running phases, seeded at pool init. A `phase_reset` patch field exists for the in-phase test. A retrigger or steal never resets phase. |
| 2 | tan without libm | AC-4, files, boundaries | The prewarp is added to dspmath.h (an addition only). Its error is bounded and goes into the test's tolerance. |
| 3 | Subnormal state | AC-4, verification | Noise then silence, 60 s each, with no subnormal state checked by fpclassify. The flush is per tick. |
| 4 | Steal order | AC-4 | Quietest voice in release first, then the oldest held note, with a test. |
| 5 | Velocity and glide | AC-4 | Velocity through a 128-entry table. Glide per voice from its last pitch; no mono-legato mode. |
| 6 | Tables in flash | AC-3 | The rodata size is stated against the app slot. XIP cache misses are noted for the M0 calibration. |
| 7 | Decision not applied | new Task 4 | Applies V, N and method. The cloud_demo golden may be re-recorded once, under GOLDEN_UPDATE/REASON; no other golden may change. |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Real cycles and XIP cache misses of the CLOUD path | Measurable only on the device. This is the M0 calibration, already a deferred issue. |
| 2 | Pulse-width modulation, LFO, noise oscillator | Outside this plan's scope (SOUND screen and later plans). Nothing here depends on them. |
| 3 | Patch storage format for CLOUD | Belongs to 04-05 (patch selection) and phase 7 (persistence). The patch struct here is const factory data. |

## 5. Audit & Compliance Readiness

- **Evidence.** Every claim lands in 04-04-EVIDENCE.md: aliasing table, cost table with the defined worst case,
  RT report, mutation list, RAM code figure and the checkpoint decision.
- **Silent failures.** Invalid events are counted. Thresholds are fixed in advance. A failing method goes to the
  checkpoint, not to a quiet choice. The goldens are guarded.
- **Reconstruction.** The cloud_demo golden can change only once, with a REASON tied to the checkpoint.
- **Ownership.** Budget lines and the aliasing threshold change only with Carlos.

## 6. Final Release Bar

- **Must be true before this ships:**
  - AC-1 to AC-8 pass;
  - the worst case printed as defined;
  - the threshold reported for both methods;
  - Task 4 applied;
  - make app-device unchanged.
- **Remaining risk:**
  - CLOUD will very likely not fit 170 cycles at ×2 with a useful (V, N). The checkpoint will probably need a
    provisional waiver, as FM did.
  - The instrument's summed lines are then further over until the M0 calibration. This risk is accepted and
    visible.
- **Sign-off.** I would sign this plan with the upgrades applied.

---

**Summary:** Applied 4 must-have + 7 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
