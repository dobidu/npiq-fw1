# Enterprise Plan Audit Report

**Plan:** .paul/phases/04-fm-cloud-e-desvio-de-tom/04-06-PLAN.md
**Audited:** 2026-12-19
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The plan mirrors the 04-03 FM routing, which was audited and proven, and it protects every
old golden. Three gaps would have let a real excess or a silent change through: the whole instrument render is never
summed against the ceiling (every part sits under its own waiver while the sum is past the ceiling), the "xip"
option assumed the engine's new routing fits the RAM code that is left, and the CLOUD's seed and its behaviour on a
transport start were unstated, although the golden and "fixed seed = repeatable" depend on them. With these applied,
I would approve it.

## 2. What Is Solid

- Step 1 of Task 1 (pool held, no routing, old hashes proven) isolates the first risk before any routing.
- The test reference comes from npiq_seq_block, not from engine output, so it is not circular.
- Event bound as a compile-time check derived from the engine's constants; no second literal.
- The RAM code decision is left to Carlos with both figures measured, and no budget.h line moves before that.
- emu-smoke is recorded and nothing gates on it, as Carlos decided at 04-05.

## 3. Enterprise Gaps Identified

1. No whole-render total. Per-part figures at ×2: KIT + SEQ 3 060.9, FM about 989, CLOUD pool 930.3 plus glue. Their
   sum is past NPIQ_CYC_CEILING − PLATFORM (4 496), and make cost prints no line that says so.
2. The RAM code "xip" option measured only the CLOUD voice. The engine is NPIQ_HOT, so its new CLOUD routing goes
   into the 3 304 B that are left. The xip build itself may not fit, and the plan did not say what happens then.
   Calls from RAM code into XIP need NPIQ_FAR.
3. Seed and transport start were unspecified. npiq_cloud_init takes a seed for its phases and DRIFT. The KIT is
   reseeded on play and the FM is not, and the plan chose neither.
4. npiq_cloud_set_patch (prepare) is outside the CLOUD code figure. The FM counts its patch change in BEGIN.
5. Live split: an FM live note that does not fit waits for the next call. For a CLOUD note, it was not stated that
   a waiting note must not block FM or KIT notes queued behind it.
6. A shared routing moves the FM code. mutate_engine_fm.py's patterns could silently stop applying.
7. The app's default CLOUD patch and the patch name display could change the 9 UI scenes or emu-smoke's host
   reference.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Whole render not summed against the ceiling | AC-6, Task 2, checkpoint, verification | Printed whole-render line at ×2 against CEILING − PLATFORM, marked "over", non-failing, copied to EVIDENCE and shown at the checkpoint |
| 2 | XIP build may not fit RAM code; far calls | AC-6, Task 2, checkpoint, verification | Engine growth recorded; "does not fit" marked; nothing moved out of RAM code without Carlos; NPIQ_FAR checked |
| 3 | Seed / transport start undefined | AC-1, Task 1, verification | Seeded once from the engine's seed; start behaviour decided, documented and tested (play/stop/play bit-identical) |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Patch change outside the cost | AC-6 | CLOUD BEGIN (set_patch/prepare) counted in the CLOUD code figure |
| 2 | Live split between tracks | AC-2, Task 1, verification | A waiting CLOUD note never blocks FM/KIT; 8 + 8 burst test |
| 3 | FM mutants after refactor | AC-8, Task 1 | Patterns re-pointed, same count, a non-applying mutant is an error |
| 4 | App default / UI scenes | AC-3, Task 2 | App boots CLOUD OFF; name shown by the FM's mechanism; a changed scene stops the task |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | HANDOFF 5.1 asks 4 CLOUD voices | V = N = 2 is Carlos's provisional decision until the M0 calibration |
| 2 | Cache misses of XIP code and tables not in the cost model | Measurable only on the device (RT-03, M0) |
| 3 | RICOCHET rise and per-step gate on CLOUD | Scoped to the PITCH screen plan, as on the FM |

## 5. Audit & Compliance Readiness

The evidence trail is adequate: EVIDENCE holds the RT report, both RAM code figures, the whole-render line and the
emu-smoke output. Silent failures are prevented by the counters (cloud_notes, cloud_offs_forced, cloud_dropped),
golden refusal, and mutants that must apply. Ownership of every limit decision stays with Carlos at the checkpoint.

## 6. Final Release Bar

Before this ships: old hashes are unchanged, cloud_beat is equal at every block size, the RT review has no S1 or
S2, the whole-render line is printed, both RAM code figures are recorded, and Carlos decides at the checkpoint.

Risks that remain: CPU over the ceiling in the model until the M0 calibration, and XIP cache behaviour unknown.
Both are stated in the plan, not hidden. I would sign it with those risks written down.

---

**Summary:** Applied 3 must-have + 4 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
