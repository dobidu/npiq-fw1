# Enterprise Plan Audit Report

**Plan:** .paul/phases/02-esqueleto-host-first/02-04-PLAN.md
**Audited:** 2026-12-12
**Verdict:** conditionally acceptable, then ready after the upgrades below

## 1. Executive Verdict

The scope is right: integrate, test in the simulator, and build for the device without installing. There were four
gaps:
- **A shared dev identity with HELLO.** Two firmwares under one identity would confuse an installer.
- **An unstated simulator master setting.** The audio bit-exactness check would fail for a reason that has nothing
  to do with the audio path.
- **No check on tracked build output.** Nothing stopped the build's .fwsc from being committed.
- **No statement on render/UI sharing.** The plan said nothing about what the render path and the UI share. Phase 3
  will make that a real concurrency question.

## 2. What Is Solid

- The wrapper units keep fm1-base untouched and reuse core/ and ui/ unchanged.
- The audio check compares against the existing golden render, so it is independent of the app.
- The screen check compares against ui_render's output, so the platform's blit path is tested end to end on the host.
- The plan has an explicit no-install boundary and keeps the submodule clean.

## 3. Gaps

1. dev id_prefix shared with HELLO.
2. Simulator MASTER default not set in the audio script.
3. Where the simulator taps the WAV is unknown (before or after the platform's output stage).
4. Build artefacts could be committed.
5. The render/UI shared-state contract is unstated.

## 4. Upgrades Applied

### Must-Have

| # | Finding | Section | Change |
|---|---|---|---|
| 1 | MASTER default | Task 2 | `master 4096` first in audio.txt |
| 2 | Untracked artefacts | AC-5 | git ls-files check: no .fwsc, .bin or build output tracked |

### Strongly Recommended

| # | Finding | Section | Change |
|---|---|---|---|
| 1 | Shared id_prefix | Task 1 | npiq gets its own provisional id_prefix |
| 2 | WAV tap point | Task 2 | Located and recorded in the evidence |
| 3 | Shared-state contract | AC-5 | Stated: the view model is UI-only for now; APP.md says what phase 3 changes |

### Deferred

| # | Finding | Rationale |
|---|---|---|
| 1 | The cost of drawing a band in cycles (two bands per 33 ms) | Measured in 02-05 [M0]; there is no cycle model for the UI loop on the host |
| 2 | Browser emulator build (--web) | Not needed for M0; it is a later convenience |

## 5. Final Release Bar

The simulator proves the audio is bit-exact, the STAGE is pixel-identical, and the controls work. The device
build passes every check of its own. Nothing is installed.

**Summary:** applied 2 must-have and 3 strongly-recommended upgrades; deferred 2.
