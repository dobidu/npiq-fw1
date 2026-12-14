# Enterprise Plan Audit Report

**Plan:** .paul/phases/04-fm-cloud-e-desvio-de-tom/04-02-PLAN.md
**Audited:** 2026-12-14
**Verdict:** conditionally acceptable → ready after the changes below

---

## 1. Executive Verdict

Conditionally acceptable. The plan's split is sound: measure one voice before wiring it, decide the voice count with
the numbers. But as written it left four things open:
- **onset timing:** envelopes on a 32-sample tick could start a note up to 31 samples late. That silently breaks
  the project's core promise, that TIME DEVIATION is exact to the sample.
- **the render's event contract:** no bound, no order rule, no handling of bad input.
- **tolerances:** AC-1 and AC-4 had no numbers, so the tests could pass anything.
- **the cost figure:** it was not tied to a worst path, so the voice-count decision could rest on an optimistic
  number.

All four are fixed in the plan. I would approve it now.

## 2. What Is Solid

- **The plan only measures, it does not wire anything.** Engine, goldens and budget lines are untouched until
  Carlos decides, so a bad cost cannot leak into the render.
- **Two sine methods are measured, not assumed.** The XIP cache-miss caveat for a rodata table is stated, so the
  model's blind spot is named.
- **V is set at init, not compiled in.** The checkpoint choice changes a number, not the code.
- **The aliasing audit sits in the plan that creates the nonlinearity,** not at the phase close.
- **Boundaries:** the pitch core API is frozen, and so is everything outside core/voice/fm.

## 3. Enterprise Gaps Identified

1. **Onset quantised to the tick.** An attack that starts at the next tick moves every FM note late by 0–31
   samples. Nothing would show it, because the pitch is right.
2. **Event contract undefined:**
   - no maximum count per call, so the cost model has nothing to count;
   - no order rule;
   - nothing said about offset ≥ n, note > 127 or vel 0.
3. **AC-1 tolerance** was "the sine method's stated error". That ignores how a modulator's error grows downstream
   (×2π·index per stage). The test would either fail spuriously or be loosened by hand.
4. **AC-4 tolerances:** "documented bound" and "stated peak" are not testable.
5. **Same-note retrigger:** two voices could hold one note, and a note-off would then release only one of them.
6. **Mode switch while sounding:** behaviour unspecified.
7. **Settings changed during a note:** when they apply was not stated, and the concurrency contract with the UI was
   left open (the 04-03 handover).
8. **Cost figure:** not tied to the worst path. Note events, the crossfade and pmod_set were not counted.
9. **RAM:** no bound on sizeof(npiq_fm) against NPIQ_RAM_ENGINE_MAX.
10. **Velocity curve:** unspecified, so AC-3's "−40 dB" could not be checked against a formula.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Onset quantised to the tick | AC-3, Task 1, verification | Envelopes share pmod's tick phase; the attack ramps from the note's sample; onset exact to the sample with attack 0 |
| 2 | Event contract | AC-6, Task 2 | NPIQ_FM_EV_MAX = 2 × steps + live notes a call; offset order; out-of-order events applied at the current position and counted |
| 3 | AC-1 tolerance not derivable | AC-1 | Tolerance = e + 2π·index·e per stage, printed, tested at level 80 and at the full index |
| 4 | AC-4 untestable bounds | AC-4 | Peak ≤ voice amplitude (crossfade weights sum to 1); feedback energy above Fs/4 < −30 dB at fb 7, notes 24 and 48, and averaging must improve it |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Same-note retrigger, bad input | AC-5 | One voice per note; note-off for a note not sounding is a no-op and counted; note > 127, vel 0, offset ≥ n refused and counted |
| 2 | Mode switch | AC-5 | Switching releases all voices with the 32-sample fade; mono = voice 0 |
| 3 | Settings timing, concurrency | Task 1 | Most settings take effect at the next note; pmod acts at once; patch read by pointer; UI-write / block-start swap contract in fm.h and CORE.md |
| 4 | Cost not worst path | AC-7 | Worst path defined: all operators, tick, feedback, crossfade, EV_MAX note events, pmod_set once a block |
| 5 | RAM bound | AC-7, verification | sizeof(npiq_fm) ≤ 4 096 B with 6 voices and scratch |
| 6 | Velocity curve | AC-3 | gain_dB = −(s/7)·40·(127−vel)/126 |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Oversampling as an aliasing cure | Cost far above the line; the plan already measures and offers key-scaled index or an explicit choice |
| 2 | XIP cache-miss cost of a rodata sine table | Cannot be measured before M0; documented as an M0 calibration item if the table wins |
| 3 | Patch storage format in npiq_pattern | 04-03 adds the fields where the engine reads them (one layout change) |

## 5. Audit & Compliance Readiness

- **Evidence:** EVIDENCE.md gets the aliasing report, the RT report, the mutations, the cost table, both sine
  methods' numbers, and the derived tolerances printed by the tests.
- **No silent failures:** every refused input (bad note, out-of-order event, stack overflow, stray note-off) is
  counted, not dropped.
- **Reconstruction:** deterministic renders (bit-identical on gcc and clang, any block size) make any report
  reproducible.
- **Ownership:** the voice count and any budget line change belong to Carlos at the checkpoint, never to APPLY.

## 6. Final Release Bar

- **Before the plan is called done:**
  - the onset is exact to the sample;
  - the event bound is enforced and counted in `make cost`;
  - the tolerances are derived and printed;
  - sizeof(npiq_fm) ≤ 4 096 B;
  - the aliasing and RT reports are in EVIDENCE;
  - the goldens are unchanged.
- **Remaining risk:**
  - the model cost is uncalibrated (the ×2 factor stands in until M0);
  - the sound of the aliasing mitigation is Carlos's call.
- **Sign-off:** yes, with the changes applied.

---

**Summary:** Applied 4 must-have + 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
