# Enterprise Plan Audit Report

**Plan:** .paul/phases/07-persistencia-midi-e-acabamento/07-08-PLAN.md
**Audited:** 2026-12-28
**Verdict:** conditionally acceptable, ready for APPLY now that the upgrades below are applied

---

## 1. Executive Verdict

Conditionally acceptable. The plan does three things:
- it ties two of the three traps to their exact lines (setup_change flips on every call; a late SAVE release undoes, and undo_swap swaps bpm100);
- it keeps the audio path, core/ and platform/ out of scope;
- it puts a checkpoint on the two HANDOFF-fixed numbers.

As first drafted, it had four weak points:
- it would have shown the D1-a undo hold no more than the old 300 ms one, which leaves the same trap, only later;
- it would have recorded M1 as PASS with B1 still unconfirmed;
- it did not guard against Carlos's Windows user name and private paths, which the notes contain, reaching git;
- it gave no rollback to the npiq build now on the unit.

With the upgrades applied, I would approve it.

## 2. What Is Solid

- **Root causes come from the code, not guessed.** The trap lines are setup_change ~1866 and save_button ~1241, and undo_swap swaps bpm100. The fixes are small and local.
- **Change control.** The HANDOFF numbers change only through Carlos's checkpoint.
- **Boundaries.** core/, platform/, the goldens, settings_t, the SET_* meanings and the audio thread stay unchanged. Every test target and mutation run is required, and the STOP rule applies.
- **Safety.** No device action is taken from WSL. Carlos installs on Windows with a script, one confirmed WRITE.
- **M0-UI-02.** It is not guessed at and waits for a guided repro.

## 3. Enterprise Gaps Identified

1. **Invisible threshold.** Raising the undo hold to 1000 ms with no cue still makes a release past 1000 ms a surprise.
2. **Overclaimed gate.** The notes leave B1 ("1 min, no cut") unconfirmed in words. Marking M1 approved overstates the evidence.
3. **Privacy.** The notes carry an absolute Windows path with the user name, and dump locations.
4. **No rollback to known-good npiq.** The only way back would be to factory (ROUNDTRIP 4–6). Also, `--info` cannot tell builds apart: both report FM-1_479700.
5. **Consistency check.** Other knob toggles already set by direction; SETUP is the outlier. The plan should prove there is no other per-frame flip, since that would be a candidate cause of M0-UI-02.
6. **Simulator time resolution.** Tests at 299 and 300 ms only mean something if the simulator's ms step is fine enough.
7. **Timing dependants.** Existing scripts or scenes may depend on the 800 and 1300 ms numbers.
8. **HANDOFF change trail.** An amendment of the source of truth needs a version bump and a Key Decisions row.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | User name and private paths could reach git | AC-1, boundaries, verification | Paths written as $HOME\npiq-private\...; no user name; a grep check |
| M2 | M1 recorded as PASS with B1 unconfirmed | AC-1, verification | "PASS by ear, B1 to confirm"; 03-08 stays open with only B1 |
| M3 | The undo hold is invisible (D1-a) | AC-4, Task 2 | A panel cue once the undo hold is reached, cancelled by a key or REC; a release between the limits changes nothing, counters included |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | No known-good npiq rollback; `--info` identity is the same for both builds | Task 3 | Keep the 07-07 package as npiq-07-07.fwsc; prove the installed build by sha256, the done line and AC-3 behaviour |
| S2 | Possible other per-frame toggles | Task 2, verification | Grep every encoder path for `^=` and record the result; fix any other one and name it as an M0-UI-02 candidate |
| S3 | Simulator ms resolution at the limits | Task 2 | Check the plat_ms step; if coarse, test the frames on both sides of each limit and record the resolution |
| S4 | HANDOFF amendment trail | Task 2 | Version 0.9 → 0.9.1 dated; a PROJECT Key Decisions row per decision |
| S5 | Scripts or scenes that depend on the old timings | Task 2 | Update them with the reason; a golden or PNG change only with GOLDEN_UPDATE=1 REASON=M0-UI-01, named in EVIDENCE |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| D1 | The root cause of M0-UI-02 | No repro detail yet; the device script collects it |
| D2 | A build id in SETUP's about row, to tell builds apart on the unit | The sha256 check before install already proves the build; a new string and feature are better in phase 8 |
| D3 | Undo restores the tempo it swapped | That is the 07-02 decision (3a); only the gesture was the trap |
| D4 | Encoder counts per physical detent on the unit | Direction-set toggles do not depend on it; measure it on the device if knob feel stays odd |

## 5. Audit & Compliance Readiness

- **Evidence.** Quoted tool outputs and hashes go in 07-08-EVIDENCE, and decisions go in M0-CHECKLIST and STATE. The private notes stay outside git, so the audit trail can be rebuilt without exposing dumps.
- **Silent failures.** The undo cue and the rule that a turn into the current state writes nothing remove two silent outcomes. A failed settings write is already said (07-07 D1).
- **Ownership.** Every WRITE is Carlos's, on Windows, confirmed step by step. The HANDOFF numbers are Carlos's at the checkpoint.

## 6. Final Release Bar

Before the new package goes to the unit:
- AC-1 to AC-7 met;
- all test targets and mutants pass;
- no golden change without a named reason;
- the repo grep shows no private paths;
- the rollback package is set aside.

What stays open: M0-UI-02 is unexplained until the repro, and M1 waits on B1.

With those two items listed as open, I would sign it.

---

**Summary:** Applied 3 must-have + 5 strongly-recommended upgrades. Deferred 4 items.
**Plan status:** Updated and ready for APPLY. The D1/D2 checkpoint is the first step of APPLY.

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
