# Enterprise Plan Audit Report

**Plan:** .paul/phases/05-desvio-de-sinal/05-03-PLAN.md
**Audited:** 2026-12-20
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The plan's architecture is right: lines outside the engine, attached by the caller,
half-rate int16 lines, a bounded loop, numbers fixed before measuring. But as written it had one internal
contradiction: a power-of-two echo line does not fit in `NPIQ_RAM_ECHO`. It also left four things undefined:
- when an effect runs or is skipped;
- the converters' latency and their odd-frame phase;
- what a synced time does when it is longer than the line;
- the guarantee the old goldens need, since a pattern may carry non-zero sends with a zeroed FX block.

Each could have produced a wrong golden, a click or an out-of-bounds read. With the upgrades applied, I would approve it.

## 2. What Is Solid

- **The lines live outside `npiq_engine` and the app or host passes them in.**
  - This keeps the rule that `core/` has no writable global.
  - It respects the 520 B left in the engine struct.
  - Without a buffer the effect is off, which is easy to test.
- **Lines are int16 at Fs/2.** This is the only way 1 s of echo fits in 44 KiB, and it matches how `budget.h` sized the line in 02-02.
- **Saturation inside the echo loop** is what bounds the self-oscillation, by design.
- **The thresholds are fixed in AC-2 and AC-3 before measuring:** ±1 sample, T60 within ±15 %, density, and L/R correlation.
- **The 05-02 lessons carry over:**
  - a tick aligned to the absolute frame count;
  - entry sanitising;
  - clearing in pieces;
  - a switch off the 32-frame tick in the golden;
  - cost shown per stage.

## 3. Enterprise Gaps Identified

1. A power-of-two echo line of 32 768 samples needs 64 KiB, but `NPIQ_RAM_ECHO` is 45 056 B. The plan contradicted its own RAM line.
2. The half-rate converters add group delay, and a block can start on an odd frame. Neither was specified. The echo time and block independence both depend on them.
3. The run and skip rule was vague: "the input send has been silent for a line length" breaks at feedback ≥ 100 % and with the return at 0.
4. The old goldens' bit-exactness was argued from "every send 0", but the 05-01 SIGNAL block allows non-zero sends. The safety has to come from the zeroed FX block, not from the sends.
5. At slow tempo, a synced time (up to 1 bar) can be longer than the line. There was no clamp and no counter.
6. The sync table was written "1/16 … 1 bar", not as an exact list.
7. The engine-state budget covered the echo only. PUMP (05-04) still needs room in the 520 B.
8. The read-head bounds under wow and slew overshoot were not stated.
9. The reverb's "pre-delay taken from the first line" had no parameter in the block.
10. The app's 60 KiB of static buffers were not checked against the RAM lines.
11. The panic sequence did not say what happens to a send or a return that arrives while the lines are clearing.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | A power-of-two echo line does not fit in 44 KiB | Task 1 (Attach) | No power of two; wrap by one compare-and-subtract; minimum lengths stated |
| M2 | Converter latency and odd-frame phase | Task 1 (Half rate) | Phase = absolute frame & 1, pending samples kept in state, D_conv subtracted from the echo delay and printed |
| M3 | Run and skip rule undefined | AC-4 | Exact run rule: return target or smoothed return > 0, or the line is ringing (peak counter); the loop keeps running unheard at return 0 |
| M4 | Old goldens with non-zero sends | AC-4, verification | A zeroed FX block never runs (no write, no sum, bus untouched); explicit check |
| M5 | Synced time longer than the line | Task 1 (FX block) | Clamped to [20 ms, line − guard] and counted (`fx_time_clamps`); a tempo change makes the head glide |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | Sync table vague | Task 1 | 12 exact entries; values above 12 clamped |
| S2 | Engine-state budget | Task 1 (Engine) | Echo, reverb, `fx_in` and converters ≤ 360 B, static assert, ≥ 160 B left for PUMP |
| S3 | Read-head bounds | Task 1 (Echo) | Kept within [D_conv + 2, len − 2], clamped and tested at 20 ms and at the line end |
| S4 | Pre-delay without a parameter | Task 2 | Pre-delay removed |
| S5 | App buffers against the RAM lines | Task 3 | Static assert in `app.c` plus the layout check; .bss growth recorded from the map file |
| S6 | Panic sequence | Task 1 (Tests) | Fixed order: fade → stop → clear → clean; sends ignored and returns held until clean |
| — | Mutants for the new rules | Task 2 | Five more mutants; at least 23 caught |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| D1 | Hermite in place of linear interpolation | Already conditional on AC-2 failing; the measurement decides |
| D2 | ADAA on the loop saturation | The aliasing verdict goes to the checkpoint, and 05-06 handles the WEAR saturation |
| D3 | Tuning the reverb's stereo width | AC-3 already fixes |ρ| ≤ 0.5; finer taste goes to the checkpoint's listening |

## 5. Audit & Compliance Readiness

- **Evidence:**
  - goldens at every block size, with gcc and clang;
  - thresholds fixed before measuring;
  - an aliasing grid committed before measuring;
  - cost per stage;
  - EVIDENCE with the rc of every run.
- **Silent failures:** clamps are counted (`fx_time_clamps`, head bounds), the RAM layout check fails on overflow, and NaN entry is tested.
- **Reconstruction:** D_conv, the mapping tables, and the FDN lengths and matrix go in `docs/FX.md`.
- **Ownership:** Carlos decides at the checkpoint (order in the chain, cost, RAM, aliasing).

## 6. Final Release Bar

What must be true before this ships:
- The old goldens and the 18 scenes are unchanged, including the case of a zeroed FX block with non-zero sends.
- 120 % feedback stays bounded for 60 s.
- T60 holds within ±15 %.
- No allocation, libm or writable global.
- No line or buffer goes over its RAM line.

Remaining risks:
- The cost will very likely exceed the ECHO and REVERB lines, and `.app_ram` will likely pass 40 960. Both are decided at the checkpoint or the M0, as in 05-01 and 05-02.

I would sign this plan with the upgrades applied.

---

**Summary:** Applied 5 must-have + 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
