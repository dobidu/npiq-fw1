# Enterprise Plan Audit Report

**Plan:** .paul/phases/03-relogio-sequenciador-e-kit/03-05-PLAN.md
**Audited:** 2026-12-13
**Verdict:** conditionally acceptable → ready once the upgrades below are applied (done)

---

## 1. Executive Verdict

Conditionally acceptable. The architecture is right: an SPSC queue taken at a call start keeps block independence, and the render's stamp makes the recording match what was heard. As written, though, the central promise ("what you hear is what is recorded") rested on four things the plan did not define:
- the stamp's arithmetic for long steps (beyond the clock's lookahead);
- what "the next loop" means under handover latency;
- what happens when the pattern or tempo changes between the take and the apply;
- the timing resolution the player actually gets.

With the upgrades below, I would approve it.

## 2. What Is Solid

- **Notes are taken only at a call start, after the pattern, transport and panic.** This is the same rule as the pattern handover (RT-01). Block independence and the goldens are preserved by construction, and the plan proves it: with no note played, the output is bit-equal on every block size.
- **The stamp is computed in the render, from the clock that schedules the steps.** A single source of time, with no UI-side clock to drift.
- **The RECORD op goes through 03-04's steps queue and lock-reach code.** The pattern is never written outside steps_apply, and there is one reach implementation.
- **The cost gate is explicit.** APPLY stops above 2 980 cycles/frame, and no budget line moves without Carlos.
- **Device boundaries and the M0 hold are restated, and velocity and 1 kHz stamping are deferred openly.**

## 3. Enterprise Gaps Identified

1. **npiq_seq_where at 1/4 (384 ticks/step):** the nearest grid can be up to 192 ticks back, and npiq_clock_samples_to only looks forward, up to 340 ticks. The plan gave no exact way to measure a past grid. A silent off-by-N would corrupt every recorded lock on slow divisions.
2. **"In the next loop" is undefined under handover latency.** The edit takes at least one frame plus one block. With 1-step loops at 300 BPM (about 25 ms), or a note near the loop end that wraps to step 0, the property as written would fail or be tested loosely.
3. **Stamp vs edit pattern:** the stamp is computed on the live pattern at the take's tempo. The UI applies it to a possibly newer pattern (length or division changed) and at a possibly different tempo, so the half step differs and the lock reach is wrong. The plan had no defined refusal.
4. **Input timing honesty:** keys are read once per frame, so the player's timing is quantized to the frame period, and latency is one frame plus one block. The plan said "measured at M0" but recorded no host figure. An auditor would call the accuracy claim misleading without it.
5. **Live closed hat → open hat choke** was unspecified. The bit-equality claim against "a sequenced hit" would have been false for CHAT.
6. **The order of the transport start/stop and a note in the same call** was unspecified.
7. **TRACK 1–3 overdub semantics** (note replacement) were unspecified.
8. **Mutation coverage** named targets only generically.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Exact stamp for long steps and past grids | AC-2, Task 1, files_modified | npiq_clock_samples_since (exact, same ceil rule); never calls samples_to past the lookahead; the oracle covers all 6 divisions at 20 and 300 BPM |
| 2 | "Next loop" undefined | AC-5, Task 2 | The property is "the first time step p plays after the edit is live", with whole loops counted, including the wrap to step 0; tested with 1-step loops at 300 BPM and with PENDING |
| 3 | Stamp vs pattern/tempo mismatch | AC-2, AC-5, Task 2, Task 3 | The stamp carries len, div and half (samples); RECORD refused (`rec_refused`) on a len/div change or pos ≥ len; reach from the stamp's half; a script case |
| 4 | Input timing honesty | AC-6, Task 3, verification | Measure the simulator's frame period; write the latency bound and the frame quantization of the player's timing to CONTROLS.md / APP.md / EVIDENCE |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Live CHAT must choke OHAT | AC-1, Task 1 | Choke in the open hat's run, as sequenced |
| 2 | Transport start/stop with a note in the same call | AC-2, Task 1 | The order is fixed (pattern, transport, panic, notes); tests for both cases |
| 3 | TRACK 1–3 overdub | AC-5, Task 2 | An overdub replaces the note (one per step until POLY) |
| 4 | Mutation targets | verification | 8 named mutations required |
| 5 | EVIDENCE and ROADMAP in files_modified | frontmatter | Added |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | A UI indicator for lost stamps (beyond the counter) | Lost needs 16 unread stamps with the UI running at frame rate; counted in app_expect; revisit if it is ever non-zero in a script |
| 2 | 1 kHz key stamping to beat frame quantization | Carlos chose D-timing; the figure is now written down; device measurement in 03-07 [M0] decides |
| 3 | Velocity / pressure | Needs device calibration (APP_KEY_SENSE), 03-07 [M0] |
| 4 | Erase-while-recording / undo | Not in this plan's scope; the REC LAYER covers lock clearing |

## 5. Audit & Compliance Readiness

- **Evidence:** EVIDENCE will hold the RT report, the cost figure, sizeof, the RAM code, the frame period and the named mutations, so it is defensible.
- **Silent failures:** every refusal is counted (queue full, stamps lost, steps queue refused, rec_refused, lock full), and none is silent.
- **Reconstruction:** the stamps carry the id, len, div and half, so a recorded lock can be recomputed from the stamp alone.
- **Ownership:** budget lines and the checkpoint decisions (D-share, D-keysled, D-oct, D-rec, D-tie) stay with Carlos.

## 6. Final Release Bar

- **Must be true before this ships:**
  - the exact stamp on all divisions;
  - the replay property on the first live play;
  - goldens unchanged and no-note bit-equality;
  - cost ≤ 2 980, or Carlos has decided;
  - an RT report with no S1/S2;
  - the latency figure written down.
- **Remaining risk:** the player's timing is quantized to the UI frame. This is a known, chosen trade-off, made visible and measured on the device at M0.
- I would sign it with the applied upgrades.

---

**Summary:** Applied 4 must-have + 5 strongly-recommended upgrades. Deferred 4 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
