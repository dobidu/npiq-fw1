# Enterprise Plan Audit Report

**Plan:** .paul/phases/07-persistencia-midi-e-acabamento/07-04-PLAN.md
**Audited:** 2026-12-27
**Verdict:** conditionally acceptable → ready after the upgrades below (applied)

---

## 1. Executive Verdict

Conditionally acceptable. The architecture is sound: the follower is in the app and host-testable, the core change is
small, and the RAM decision has been made. Before the upgrades, four gaps would have shipped audible or untestable
behaviour:

- The phase lock would retune the tempo-synced ECHO.
- The bpm formula needed a 64-bit division.
- The start was anchored to the wrong message.
- The timing ACs would have been measured against the follower's own estimate.

With the upgrades applied I would approve it.

## 2. What Is Solid

- **Tempo and phase lock in the app (decision 1 (a)).**
  - The core clock, every sequencer golden and the KIT+SEQ cost line (3 062.6 of 3 063) stay untouched.
  - Jitter is filtered before it reaches the notes.
- **The start at a fixed frame with a constant D (decision 2 (a)).** A constant offset can be calibrated in a DAW; a
  variable one cannot.
- **clockin.[ch] does not include plat.h.** All times come from the caller, so the follower is deterministic and can
  be mutation-tested on the host.
- **Decision 7 (a): TAPE 248 KiB.**
  - It frees RAM once, at build time.
  - It adds no run-time length change.
  - 5.76 s still meets HANDOFF §5.1 (≥ 4 s).
  - The length is not used as a mask anywhere: only `n < NPIQ_TAPE_LEN` checks, the cap at `w < NPIQ_TAPE_LEN`, and
    the live.c clamps. The 17-bit GLITCH_WIN field still covers it.
- **The boundaries are right:**
  - fm1-base untouched;
  - format v1 frozen;
  - no `bus+usb`;
  - [M0] items marked.

## 3. Enterprise Gaps Identified

- **M1: The ECHO wobbles under the lock.**
  - core/fx/fx.c:200 recomputes the ECHO's delay target whenever `clock.inc` changes and sync is on.
  - With a ±4 % nudge rewritten every frame, the echo tail glides continuously. That is a pitch wobble up to about
    ±68 cents while acquiring, and permanent small Doppler while locked.
  - This is a DEVIATION nobody asked for: the device would change its own sound depending on the clock source.
- **M2: The bpm formula needs a 64-bit division.**
  - `60 × 24e6 × 100 / (24 × period)` has a numerator of 6e9, which is more than 2^32.
  - Written as planned it needs a 64-bit division, which the fm1 rule forbids. The plan stated the rule but not the
    method.
- **M3: The start is anchored to the wrong message.**
  - MIDI 1.0 says a slave starts on the first F8 after Start.
  - Anchoring on FA's own stamp gives a constant phase error equal to the FA-to-F8 gap: from 0 up to one period,
    which is 20.8 ms at 120 BPM.
  - The lock must then pull that error out with the ±4 % nudge, which also makes M1 worse.
- **M4: The timing ACs measure themselves.**
  - AC-3's "internal pulse time" comes from midi.c's time line, which is itself an estimate. On the host, midi_now
    has 1 ms resolution.
  - So measuring AC-3 through the app would compare the follower with its own inputs, and the 0.2 ms bound could not
    fail.
  - No crystal offset between the sender and the FM-1 was modelled, yet that offset is the normal case.
- **M5: The USB block pointer can go stale.**
  - `npiq_engine_tape_input` stores a pointer to a USB block that is valid for only one app_render.
  - The plan did not say when that pointer dies. A missed NULL in a later render would read a stale block, or one
    rewritten by fm1-base.
- **M6: The route switch steps at the master.**
  - Route off: the computer's audio plays after the app at `plat_usb_play_gain`. Route on: it goes through TRACK 4's
    strip, with no play gain.
  - Switching is "read once a render", with no fade in fm1-base.
  - AC-8 covered only the TAPE's input ramp, not this step at the master.
- **S1: TAPE source persistence is open.** The plan said "a spare byte if one exists, else app state", which left the
  boot and load behaviour undefined.
- **S2: Transport edge cases are undefined:**
  - FA while playing;
  - FB while playing;
  - FC while stopped;
  - the lifetime of an SPP.
- **S3: The new hot-path work has no cost line named.** The per-chunk source pick and the monitor add were not tied
  to a cost line or to the STOP rule.
- **S4: The TAPE length change reaches further than the goldens.**
  - 14 places in docs and tests name the length.
  - mutate_tape and test_live use it, and there is the GLITCH_WIN field.
  - The golden prediction has to list all of them.
- **S5: A project saved while following stores the followed tempo.** That behaviour was undocumented.
- **S6: The status band states were not enumerated.** In particular, the band after STOP while F8 keeps coming.
- **S8: The new core code had no named mutants.**

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | Lock retunes the tempo-synced ECHO | New AC-3b; Task 2 action and verify | Two regimes: ±4 % while acquiring, ±0.5 % when locked, a 0.25 ms deadband with the integrator frozen, a write only when bpm100 changes; the ECHO target's spread ≤ 0.5 % measured through npiq_fx_echo_target |
| M2 | bpm formula needs a 64-bit division | Task 2 action | `1 500 000 000 / (period >> 2)`, one 32/32 division a frame; tested at both clamps, at 0 and out of range |
| M3 | Start anchored on FA, not the next F8 | AC-4; Task 2 action | Pulse 0 = the first F8 after FA/FB; FA-to-F8 gaps of 0, ½ and 1 period tested |
| M4 | Self-referential timing truth, no crystal offset | AC-2, AC-3; Task 2 action and verify | ±100 ppm and 10 ppm/min drift; render jitter ±1 ms; errors taken against the true frame × 544 ticks; app-test checks states and counters only |
| M5 | USB block pointer lifetime | AC-7; Task 1 step 5 | npiq_render clears it on return; a poisoned-block test under sanitize |
| M6 | Route switch steps at the master | AC-8; Task 3 | Monitor ramps in; route off in two steps, one render apart; the remaining level change measured and documented |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | Source persistence open | Task 3 | Read the v1 TAPE block before writing code; with no spare byte, not saved and every boot and load starts on `bus` |
| S2 | Transport edge cases | AC-4; Task 2 | FA while playing restarts; FB while playing and FC while stopped are counted and ignored; an SPP serves the next FB only and FA clears it |
| S3 | Cost of the new hot-path work | Task 1 step 8 | Measured against the TAPE and strip lines; a crossing is the STOP rule |
| S4 | TAPE length ripple | Task 1 step 6 | Golden prediction lists the docs, tests and mutants that name the length; a static assert on GLITCH_WIN ≥ the length |
| S5 | Saved tempo while following | Task 3 | The measured tempo is saved, not the nudged one; documented |
| S6 | Status band states | AC-6 | One table: internal; external acquiring, locked, lost; ignored after STOP |
| S8 | Core mutants | Task 1 step 7; verification | Start split, carry, tick modulo, source pick, monitor and pointer clear |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| D1 | Clock out keeps running while following, so a DAW that listens on the same port may see its own tempo | The DAW's port settings decide this; [M0] with Ableton; the SETUP option is in 07-05 (already a scope limit) |
| D2 | D's final value | [M0] by the plan's own boundary; 17.4 ms is provisional, above the host's worst main-loop wait |
| D3 | The USB audio rate mismatch and resampling | fm1-base owns it (boundary); verified on the device at M0 |

## 5. Audit & Compliance Readiness

- **Evidence:** the numbers go in EVIDENCE:
  - settle time, offset D, spread, writes per bar, ECHO target spread;
  - the route switch step both ways;
  - the RAM after decision 7;
  - the cost.
- **Failure prevention:**
  - Every message that is dropped, clamped, late, ignored or out of range has a counter, and each counter has a host
    expect.
  - Timing claims are tested only where the truth is known (the simulated sample clock).
- **Reconstruction:** the golden prediction is committed before the code, and decision 7's golden moves carry REASON.
- **Ownership:** Carlos owns the budget lines and D; the plan's STOP rule covers cost crossings.

## 6. Final Release Bar

**Must be true:**
- AC-1 to AC-9 and AC-3b pass on the host.
- All mutants are killed.
- The SRAM spare holds after the TAPE goes to 248 KiB.
- No golden moves outside decision 7's list.

**Remaining risks:** the real USB stamp jitter and main-loop waits on the FM-1, and D's value. Both are [M0].

**Sign-off:** yes, with the upgrades applied.

---

**Summary:** Applied 6 must-have and 7 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY.

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
