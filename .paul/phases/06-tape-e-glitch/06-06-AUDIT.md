# Enterprise Plan Audit Report

**Plan:** .paul/phases/06-tape-e-glitch/06-06-PLAN.md
**Audited:** 2026-12-26
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The fix itself is right (06-05's R4 analysis: a stale decimator plus an unfaded write), and
the golden discipline is sound. But the plan left the tail's ownership between `npiq_tape_play` and
`npiq_tape_rec` unspecified. It did not say how the tail is represented, although app/ reads `enum npiq_tape_rec`.
It did not specify the seam weight during a fade. And its test could not kill its own mutants: a fade of 8 samples
passes the 2nd-difference bound. With the upgrades applied I would approve it.

## 2. What Is Solid

- The golden prediction is committed before the code, and a golden outside the prediction stops the work. This is
  the same control that held in 06-01 to 06-05.
- `pw = 1` writes with the old expression exactly. Steady passes are then bit for bit by construction, not by luck.
- dub 100 / input 0 must leave the line bit for bit. This is a strong, exact oracle.
- Scope stays at R4. RT-01 and USB input stay in phase 7. No budget line moves without Carlos.

## 3. Enterprise Gaps Identified

1. **Tail representation.** A new enum value would change what app/ sees: `live.c:759` sets the writing flag, and
   `app.c:1709` and `app.c:1911` read the reel state and the query word. That conflicts with the "app/ untouched"
   boundary.
2. **Split ownership.** Play plans the writes (wplan, the zone, the seam, `tape_window`'s `writing`). Rec computes
   pw. Nothing said the two count the same samples, or what happens at the loop end (w = len, no writes) or at the
   loop start.
3. **The seam weight under a fade.** At pos 0 the seam is multiplied by `dub_tgt`. When pw < 1, the old sample is
   kept by `1 + pw(dub−1)`, not by `dub`.
4. **Test strength.** The bound alone does not kill the fade-length mutant: the step over 8 samples is about
   0.0072, under 0.01112.
5. **Transitions not defined:** disarm in FIRST or WAIT; re-arm during the tail; erase, panic or stop during a fade.
6. **Block-size independence** (AC-03) is not re-checked with pw carried across chunk boundaries.
7. **Stop or panic while armed.** The write still ends with no fade, which is a punch-out of its own. The plan is
   silent on it.
8. **The "before" WAVs.** Their source was vague. The RAM and struct-size evidence was not named.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Tail as an enum value breaks app/'s rec readers | AC-8, boundaries, Task 1 4b | The tail is a counter with rec = IDLE; the enum keeps 4 values; UI shows idle for 1.45 ms |
| 2 | Play/rec ownership of the tail is unspecified | Task 1 4b | Play plans exactly 32 tail writes; rec derives pw over the same samples; test cross-checks 32 entries and the untouched line |
| 3 | Seam weight wrong under a fade | AC-7 | Through pos 0 the seam uses 1 + pw(dub−1) |
| 4 | test_punch cannot kill the fade-length mutant | Task 1 4c, verification | A reference model within 1 LSB a sample |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Transitions undefined | AC-7 | FIRST/WAIT disarm, re-arm in the tail, erase/panic/stop, loop end and loop start defined and tested |
| 2 | Block independence with pw | Task 1 4c | One punch case at blocks 1, 7, 64, 256, 4096 |
| 3 | Stop or panic step while armed | Task 2 step 6, checkpoint | Measured, reported, put to Carlos; no code |
| 4 | "Before" WAVs | Task 1 4d | Copied to the scratchpad before the core edit |
| 5 | RAM evidence | Task 1 4e, verification | sizeof(npiq_tape), .bss, .app_ram before and after |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Fade shape (linear vs raised cosine) | Linear matches every other TAPE ramp; the reference model and bound decide |
| 2 | live.c's writing flag excludes the tail | 1.45 ms of UI state; no audible or visible effect at the UI's frame rate |
| 3 | Average CPU of the decimator while disarmed | make cost already counts the armed path; real cost at M0 (decision 3a) |

## 5. Audit & Compliance Readiness

- **Evidence:** EVIDENCE holds the prediction commit, the first-diff table, the R4 before and after values, cost
  and RAM, the mutant logs and the RT report. This is defensible.
- **Silent failures:** the punch rows are now gated, and golden drift outside the prediction stops the work.
- **Reconstruction:** the jump mode's index file and the test cases can replay every punch.
- **Ownership:** each budget line and the checkpoint belong to Carlos.

## 6. Final Release Bar

- **Must hold:** the four must-haves are in test_punch and the code; alias-phase6's punch rows pass; only the three
  predicted goldens move; 5/5 new mutants are killed.
- **Remaining risk:** a stop or panic while armed still leaves a step. It is reported to Carlos, not fixed.
- **Sign-off:** yes, with the upgrades applied.

---

**Summary:** Applied 4 must-have + 5 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
