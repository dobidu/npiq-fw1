# Enterprise Plan Audit Report

**Plan:** .paul/phases/05-desvio-de-sinal/05-01-PLAN.md
**Audited:** 2026-12-20
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The architecture is right: the signal block lives in the pattern, it is taken at the
call's start like the sound and pitch blocks, unity is exact, and the summing order is kept. As written, though, one
acceptance criterion could not be met. The gain ramp was tied to "the first chunk of the call", and that length
depends on the call size, so the new golden mix_beat could not be equal at every block size. The limiter's "never
over the threshold" claim also had no rule for float rounding. With the two must-haves applied, I would approve it.

## 2. What Is Solid

- Zeroed block = unity/centre/no sends, with unity as an exact 1.0f multiply and the same order: old goldens move
  only if the code is wrong, and the tests prove it bit for bit.
- Golden peaks were measured against the −1 dBFS threshold before planning, so the limiter passes every old golden
  untouched (the gain snaps to exactly 1.0f).
- The cost overrun (the composition already at 3 061.5 of 3 063) is declared up front and routed to Carlos. It is not
  hidden.
- The aliasing grid is committed before measuring (the 04-04 rule), and verdicts go to the checkpoint without
  changing the limiter.
- Scope is tight: no effect DSP, no screen, no lookahead.

## 3. Enterprise Gaps Identified

1. The ramp length equals the first chunk = min(n, 256). Its length and its start depend on the call size, so
   mix_beat cannot be block-independent. The take also happens at a call boundary, which falls on a different frame
   for each block size.
2. Limiter: g = thr/peak, then x·g in float can come out 1 ulp above thr. The "never over" test would fail at random,
   or would end up with a tolerance that is not in the AC.
3. Send position (pre/post level, pre/post pan) was undefined. 05-03 would build on an ambiguity, and the tests could
   not pin it down.
4. When the "any send on" flag turns off, the buses keep the last chunk's data, which contradicts AC-3's "zeroed
   before the next chunk".
5. Limiter state on init, panic, stop and pattern change was unspecified.
6. The limiter's division (only on frames over the threshold) was not stated in the worst-case cost.
7. The placement of the gain tables (≈1.6 KB of rodata) was not stated against the 1 220 B of RAM code left.
8. A mid-ramp retarget (only possible once the ramp spans calls) was undefined.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | Ramp tied to the chunk; mix_beat not block-independent | AC-2, Task 1, mutants, verification | Fixed NPIQ_MIX_RAMP = 64 samples, carried across chunks and calls, retarget from the gain reached; render.c ends a call exactly at the hand-over frame; mix_beat also checked under --random-blocks; new mutants (ramp tied to chunk, retarget jumps) |
| M2 | Limiter rounding can exceed thr | AC-4, Task 2, verification | Attack computed against thr − 1 ulp, or the product clamped to ±thr; check exact in float, no tolerance |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | Send position undefined | AC-2, Task 1 | Post-level, pre-pan; KIT mono after its level, before its pan; send gains ramp; off silences the sends |
| S2 | Stale send buses when the flag turns off | AC-3, Task 1 | Buses zeroed once on the on → off transition |
| S3 | Limiter state lifecycle | AC-4, Task 2 | 1.0f at init; panic, stop, transport and pattern change don't reset it |
| S4 | Division not in the worst-case cost | AC-4, Task 2 | Worst case = every frame over the threshold (one division per frame); division cycles stated |
| S5 | Table placement vs RAM code | AC-5 | mix.o / limiter.o text and rodata printed; placement in MIX.md and counted |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| D1 | Inter-sample (true) peaks over −1 dBFS after the DAC | The sample-peak limiter is the plan's stated design; a true-peak or lookahead limiter is excluded by the latency boundary; −1 dB of headroom covers most of it |
| D2 | A hard-panned TRACK at +3 dB on one side | Documented in MIX.md; the limiter catches it; the level knobs come in 05-05 |
| D3 | Denormals in the release one-pole | The 1e-6 snap to 1.0f ends the tail; nothing decays toward 0 |

## 5. Audit & Compliance Readiness

Evidence is defensible: goldens with hashes, a new golden created once with a REASON, mutants of at least 12,
EVIDENCE.md with make outputs, an RT review, and an aliasing report written before measuring. Silent failure is
prevented, because overruns are printed rather than hidden and budget lines move only with Carlos. Post-incident
reconstruction works through the signal_applies counter and per-plan evidence. Ownership is clear: Carlos decides
cost, RAM and the aliasing verdicts at the checkpoint.

## 6. Final Release Bar

- Must be true: every old golden is bit for bit; mix_beat is equal at every block size and under random blocks; the
  limiter's output stays at or below thr exactly; at least 12 mutants caught; costs printed against MIX and LIMITER.
- Remaining risk: the instrument composition goes over 3 063 (known, at the checkpoint); the whole render ×2 is
  still over 4 496 (M0); RAM code is tight.
- Sign-off: yes, with M1 and M2 applied.

---

**Summary:** Applied 2 must-have + 5 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
