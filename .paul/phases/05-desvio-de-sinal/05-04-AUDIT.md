# Enterprise Plan Audit Report

**Plan:** .paul/phases/05-desvio-de-sinal/05-04-PLAN.md
**Audited:** 2026-12-21
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

The plan is conditionally acceptable. Its core choice is sound: a key-driven envelope instead of a level follower,
applied to each TRACK's buffer before the mix. But as drafted, it **broke the project's central invariant**, the
bit-for-bit block independence. It capped triggers per chunk, and chunk boundaries move with the call split. The
plan also left several states undefined:
- what counts as a key event;
- what the envelope does while PUMP is skipped;
- the release floor's timing.

With the fixes applied I would approve it.

## 2. What Is Solid

- **Key-driven envelope from the event list.** It is exact to the sample, costs nothing per key sample, and reuses
  event offsets that every golden already proves block-independent.
- **Duck on the TRACK's buffer before the mix call.** core/mix stays untouched and the sends follow the duck for
  free. The skip is one compare, so old goldens cannot move.
- **The reserved `signal[].pump` byte (05-01) used as the per-TRACK amount.** No format churn beyond one 8 B block,
  following the master and FX blocks' pattern.
- **No chunk-length array.** The envelope is rebuilt per TRACK from one start state. That respects the 208 B left in
  the engine and the small audio stack.
- **Ramps reuse NPIQ_MIX_RAMP.** It is the same smoothing contract as the mix, already proven split-independent.

## 3. Enterprise Gaps Identified

1. **Trigger cap per chunk (NPIQ_PUMP_TRIG_MAX 8, drop the rest) is split-dependent.** A call of 7 frames and one of
   1 000 frames cut chunks at different places, so which trigger is "the ninth" changes. The golden would differ by
   block size, the exact failure the project gates on. Also, 8 is not safe: a dense RICOCHET on the kick can put
   dozens of key events in a chunk.
2. **"Key event" undefined.** Unclear whether FM/CLOUD note-offs (vel 0) key, and whether a muted key TRACK still
   keys. Either reading changes the sound and the tests.
3. **Trigger ordering.** Live hits sit at offset 0 of the first chunk and sequencer events are not globally sorted.
   "Sorted, merged" was asserted without a mechanism, which is a latent bug source.
4. **Skipped state undefined.** If the envelope is not advanced while PUMP is off, turning it on later replays a
   stale release from whenever it was last left. That is an audible artefact and a non-deterministic-looking one.
5. **Release floor arithmetic wrong.** "Exactly 0 within 12 τ" with a 1e-6 floor is false: e^-12 = 6.1e-6. A test
   written to the plan would fail, or be loosened ad hoc.
6. **Attack onset semantics.** "Starts moving at n0" did not say whether sample n0 carries the first step. The
   off-by-one mutant ("one sample late") needs a fixed definition to be caught.
7. **RAM code headroom.** 1 932 B are left, and the plan only promised to "record" .app_ram. RAM code calling XIP
   already broke the 05-03 build (relocation truncated). The plan needs a rule.
8. **Manual hit under split tests.** A hit lands at "the next call's start", which depends on call boundaries by
   contract. If it is included in split tests, they fail for the wrong reason.
9. **Cross-thread words.** The hit request and the UI word were not stated as single aligned words with one writer.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Key event undefined (gap 2) | AC-1 | Key event = key TRACK (and instrument) event with vel > 0, sequencer or live, bounces included; a muted key TRACK still keys ("ghost kick"), documented |
| 2 | Trigger cap breaks block independence (gaps 1, 3) | AC-4, Task 1, Task 2 mutants and cost, verification | 256-bit offset mask per chunk (32 B): sorted and de-duplicated by construction, no cap, nothing dropped; same-sample events are one trigger; test with 64 key events in a chunk across every split; cost worst case = NPIQ_ENGINE_EV_MAX key events |
| 3 | Skipped state undefined (gap 4) | AC-3, Task 1, mutants, verification | While skipped, key events are ignored and env is 0/IDLE; with depth > 0 and every amount 0 the envelope still runs for the UI word |
| 4 | Release floor arithmetic (gap 5) | AC-2 | 0 once below 1e-6, within 14 τ (e^-14 = 8.3e-7) |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Attack onset off-by-one (gap 6) | AC-2 | Sample n0 carries the first attack step; n0 − 1 does not |
| 2 | Key change mid-envelope | AC-3, tests | Envelope kept; only the next key event differs |
| 3 | RAM code rule (gap 7) | AC-5 | Only the walk and the duck are RAM code, calling nothing outside RAM; over 45 056 → checkpoint (raise the line or pump_take to XIP) |
| 4 | Manual hit vs split tests (gap 8) | AC-4 | Split tests use sequencer and live key events only; the manual hit is tested on its own |
| 5 | Cross-thread words (gap 9) | AC-4 | Hit request and UI word: single aligned volatile 32-bit words, one writer each |
| 6 | State size with the mask | AC-4, Task 1 | Assert ≤ 128 B (state + block copy + mask) |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Ducking the KIT's other instruments under a KIT key | Needs a KIT bus split; it is a design choice for the checkpoint, not a defect |
| 2 | Tempo-synced release | Out of scope by the plan; ms values cover the demo; SCENE/phase 7 may revisit |
| 3 | External key (MIDI / USB audio) | Phase 7 at the earliest; no input path exists yet |

## 5. Audit & Compliance Readiness

- **Evidence:** golden pump_beat at every block size with gcc = clang, ≥ 20 mutants, cost and sizes, RT review in
  EVIDENCE. Defensible.
- **Silent failures:**
  - Coalesced manual hits are counted (pump_merged).
  - Nothing is dropped any more, so no hidden loss.
  - The skip rule is explicit and tested.
- **Reconstruction:** apply and hit counters plus the UI word make a run's PUMP activity observable after the fact.
- **Ownership:** budget lines move only with Carlos's approval; the checkpoint owns the two design rules (key TRACK
  not ducked, returns not ducked).

## 6. Final Release Bar

**Must be true before shipping:**
- Every old golden is unchanged.
- pump_beat is identical at all splits, including a dense-RICOCHET key.
- No trigger is dropped.
- The skip leaves no stale envelope.
- .app_ram is within its line or decided at the checkpoint.

**Remaining risks:**
- CPU: the whole render is already at 167 % (M0 decides).
- RAM code headroom is thin.

With the upgrades applied I would sign off.

---

**Summary:** Applied 4 must-have + 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
