# Enterprise Plan Audit Report

**Plan:** .paul/phases/08-endurecimento-e-1-0/08-01-PLAN.md
**Audited:** 2026-12-28
**Verdict:** conditionally acceptable → acceptable once the upgrades below are applied (they are)

---

## 1. Executive Verdict

Conditionally acceptable. The plan is well-bounded: no core/ or platform/ change, no flash write, a read-only channel,
and the install is left to Carlos. Its weakness was the measurement itself. As written, it could produce numbers that
cannot be compared with the model, a worst case that could saturate the unit before anything was read, and an AC-20
result that depends on knob turns and on how notes are paired. Those would make 08-02's calibration and budget
decisions indefensible. With the four must-haves applied, I would approve it.

## 2. What Is Solid

- **Readout through APP_LOG (LG), with no plat_stats_enable.** The numbers leave without any flash write, and the
  CLAUDE.md limit holds.
- **One writer per counter, and a sequence-word snapshot.** This is the correct lock-free pattern for a
  single-core audio interrupt.
- **The tool's whitelist (LG and NP frames only).** The documented clear, install and radio commands of
  fm1_remote can never be sent by accident.
- **D1 as a checkpoint.** crash_history is a platform flash write, and the plan puts that decision with Carlos
  instead of making it.
- **The split into 08-01 and 08-02.** Budget decisions are kept out of the build that measures.

## 3. Enterprise Gaps Identified

1. **Worst case all or nothing.** If W saturates the render, the main loop, USB and the readout starve, and the
   session yields nothing for the worst case.
2. **Comparability.** The calibration factor was defined against "the model" without fixing the model's figure for
   each measured state. The figures also include the TIMER5 ticks nested in the render.
3. **AC-20 reproducibility.** A pattern reached by knob turns cannot be matched with the host's list. Pairing notes
   by order hides a lost or extra note.
4. **Sum overflow.** The 32-bit cycle sum wraps after about 48 minutes of blocks. The 30-minute run is close, with
   no reset contract.
5. **The probe's cost was asserted (40 cycles) but not verified.**
6. **The host check of the readout lines was vague** ("if it has one").
7. **A measuring state could reach a slot through a SAVE tap**, overwriting the user's project in flash with the
   worst case.
8. **Windows tools staged without hashes**, unlike the packages.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | Worst case could saturate before anything is read | AC-3, AC-4, AC-6 | W takes level 1..4 (KIT, +FM, +CLOUD, +TAPE/WEAR/echo/reverb/PUMP/SIGNAL); the script climbs and stops at the first level with late halves |
| M2 | Calibration against a different state | AC-1, AC-4, verification | The model's cycles per frame written for idle, demo and W1..W4 before the session; the readout also gives the nested ticks and plat_cpu_pct |
| M3 | AC-20 pattern not reproducible; pairing hides lost notes | AC-3, Task 2 | M command sets midi_expect's exact pattern; the host checks M note for note; missing or extra notes are reported and FAIL |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | Sum overflow | AC-1 | The counters saturate with a "sat" flag; the log run resets after each read (10 s windows) |
| S2 | Probe cost unverified | Task 1 verify, verification | Instruction count from the target objdump, ≤ 40 a block |
| S3 | Host check of the lines vague | Task 1 action, files | Simulator "perf log" plus tests/check_perf_log.py in app-test |
| S4 | Measuring state could be saved | AC-4, mutants | SAVE and copy refused (`busy`) while W/M are in force; a load, D or power cycle ends the state |
| S5 | Tools staged without hashes | Task 2 | DEVICE-TEST lists the tools' sha256, checked before use |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| D1 | The LG poll every 10 s perturbs what it measures | The cost is main-loop USB work, not render; it shows up in pass_us and can be quantified in 08-02 by comparing a window with no read |
| D2 | AC-21 (same screen on host and device) needs a screen capture path | 08-04's scope; fm1_remote "screen" is words, not pixels |
| D3 | The probe stays in the release build? | 08-04 decides (compile-out flag or keep it as a diagnostic); it is costed here either way |

## 5. Audit & Compliance Readiness

- **Evidence:** the readout carries the build id; the CSV is timestamped by the tool; EVIDENCE records the hashes
  of the package and the tools. With M2, each factor traces to the same state on both sides.
- **Silent failures:** saturation is flagged (S1); refused NP frames are counted; lost MIDI notes FAIL (M3).
- **Reconstruction:** with D1-a, a crash in the run leaves the platform's record, read read-only.
- **Ownership:** the install, D1 and every budget decision stay with Carlos.

## 6. Final Release Bar

- **Must be true before this plan ships:** every M and S item above in the delivered code and tests; no core/ or
  platform/ diff; no flash write in new code; the package built, not installed.
- **Remaining risk:** cycle counts include cache-miss behaviour of XIP code, which varies with layout. The factor is
  per build, and 08-02 must say so.
- **Sign-off:** I would sign it with these changes.

---

**Summary:** Applied 3 must-have and 5 strongly recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY.

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
