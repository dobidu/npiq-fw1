# Enterprise Plan Audit Report

**Plan:** .paul/phases/02-esqueleto-host-first/02-02-PLAN.md
**Audited:** 2026-12-12
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The plan fixes the right numbers and makes them checkable. As written it had
four weaknesses:
- the budget numbers could drift between the document and the code;
- the CPU split ignored the platform's own time inside the render window;
- a 1-cycle-per-instruction estimate could be read as a measurement;
- the store-map check mixed facts about this one unit with rules that hold for every FM-1.

With the upgrades applied I would approve it.

## 2. What Is Solid

- The ceiling is Carlos's decision and is recorded together with its cost (FELUCCA_UAC_DEEP: latency, RAM).
- The estimator refuses to guess: an indirect or unknown call, or an undeclared loop, stops the run.
- The store map is checked against the plat.h rules and the actual dump, before any app writes there.
- The scope is tight: no device, no app, no DSP. Calibration is written down as [M0], not attempted.

## 3. Enterprise Gaps Identified

1. **Two sources for one number.** BUDGETS.md and core/budget.h would both hold the allocations. Sooner
   or later one gets edited without the other.
2. **Platform time inside the render window.** fm1-base runs `uac_service` nested in the audio interrupt,
   plus the DMA interrupt's entry and exit. Treating the whole 60 % as app time overstates what the app gets.
3. **False precision.** Counting one cycle per instruction, with no cache or XIP model, can be off by a
   large factor. Without a stated margin, a "fits" verdict means little.
4. **Reproducibility of the estimate.** The output depends on the objdump binary and the objects. Neither
   was recorded.
5. **Unit facts vs platform rules.** The forbidden regions come from one dump (0xB36014). Another unit,
   such as one with Puya flash, may lay its factory data out differently. Mixing the two kinds of rule hides
   which errors are universal.
6. **Store map permanence.** Once released, moving an object loses users' saves. The plan didn't say the
   map freezes.
7. **Stacks missing from RAM.** The render runs on the interrupt stack. Neither stack was in the table.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Two sources for one number | AC-1, Task 1, verification, files | `core/budget.h` is the source; `tools/cost/check_budget_doc.py` in `make test` fails on a mismatch |
| 2 | Platform time in the render window | AC-1, Task 1 | Separate platform-overhead reserve row, marked unmeasured until M0 |
| 3 | Unit facts vs platform rules | AC-4, Task 3 | Two rule sets: `PLATFORM` (hard) and `UNIT_0xB36014` (labelled; other units may differ) |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | False precision | AC-2, Task 2 | Within budget only if estimate × 2 fits, until calibrated |
| 2 | Reproducibility | AC-2, Task 2 | Report records the objdump path/sha256 and each object's sha256; clear failure if the per-frame loop isn't found |
| 3 | Store map permanence | AC-4, Task 3 | "Frozen from the first public release" stated in FLASH-MAP.md |
| 4 | Stacks | AC-3, Task 1 | `main_stack` and `irq_stack` rows in the RAM table |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | A pipeline/cache-aware cost model | No timing data for the pi32v2 before M0. The ×2 factor plus calibration with C0_TL_CKCNT is the honest path |
| 2 | CI running `make cost` | Same as the 02-01 deferral: revisit after 02-04 |
| 3 | 396 MHz scenario | Out of scope by Carlos's decision (360 MHz) |

## 5. Audit & Compliance Readiness

- **Evidence:** the estimate is reproducible from recorded hashes, and the budget doc is mechanically tied
  to code.
- **Silent failures:** a doc/code drift, a store-map violation and an unlocated loop all fail loudly.
- **Reconstruction:** the cost table and the inputs are printed with every result.
- **Ownership:** the ceiling is Carlos's (recorded); the allocations are Claude's proposal, marked as
  allocations.

## 6. Final Release Bar

- **Must be true:** `make test` includes the doc check; `make cost` prints the probe against 4 896 with the
  ×2 rule; the store map passes both rule sets; the self-tests catch the seeded violations.
- **Remaining risk:** the real cycle cost is unknown until M0. Every allocation is provisional, and the
  document says so.
- **Sign-off:** I would sign with the upgrades applied.

---

**Summary:** Applied 3 must-have + 4 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
