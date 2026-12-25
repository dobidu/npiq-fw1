# Enterprise Plan Audit Report

**Plan:** .paul/phases/06-tape-e-glitch/06-03-PLAN.md
**Audited:** 2026-12-25T02:00:00-03:00
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The architecture is right: a second read head under a UI-written word, with nothing in
the render's note path, keeps the CPU line where it is. The draft, though, describes the glitch head as if 06-01's
machinery had several heads. It does not. There is one sounding head, `rd`, plus one fading `old` head. They share a
single gain `g · sg`. The windows, the zone check, the loop start and every slice act on `rd`.

Built as written, the plan has two faults:
- A slice during a gesture would jump the sounding glitch head and start a crossfade.
- Entry and release would step whenever the flow's slice gain differs from the gesture's level.

Those gaps are fixed below as rules G1–G6. With them in place, I would approve it.

## 2. What Is Solid

- **Level word, not event.** A request with a press count, taken once a call at `npiq_tape_begin`. This is 06-02's
  proven `key_req` pattern: no lock, no tearing, and no code in `take_notes` or `pools_live`. KIT + SEQ stays at
  3 062.6.
- **Flow head with unchanged arithmetic, and a bit-for-bit prediction committed before code.** Every older golden
  guards the restructuring.
- **Skips counted, panic and erase covered, pressure fixed behind a named constant.** M0 connects real pressure
  without touching the core.
- **Boundaries.** They protect 06-01/06-02's rules, the budget lines and the device.

## 3. Enterprise Gaps Identified

1. **One gain for two heads.** Output is `g · sg · v`, and the crossfade mixes two reads under it. When the flow's
   slice gain (for example 40/127) differs from the glitch level (127/127), a switch steps unless both the gain and
   the crossfade move over the same XF.
2. **Flow-head paths write the sounding head.** `tape_loop_start` and `tape_slice` set `old = rd` and `xf = XF`. During
   a gesture this would crossfade the glitch output and hold events behind glitch crossfades (A2).
3. **The window and zone are computed on `rd`.** During a gesture they must follow the sounding head, or the glitch
   head reads the zone at full gain.
4. **No rule for stop, erase or panic while a gesture is held.** Without one, the state is ambiguous: the gate
   falls, but the gesture would come back on restart.
5. **"Half computed once at take" conflicts with the speed glide and direction changes.** It needs a per-sample
   multiply, and the window wrap must check both ends.
6. **The word's field widths are unstated.** A 17-bit window cannot hold 131 072. The wrap of a 4-bit count is
   unargued.
7. **Golden splits on odd frames** would move the take by one half-rate sample between block splits.
8. **The cost model's loop classifier fails on new loops** unless its expected counts are updated deliberately.
9. **ARP and FX (and REC, SEL) LAYERs can be held together.** Precedence is unspecified.
10. **The UI's tempo-to-window maths is untested** against a hand value.
11. **A frozen window crossed by the write head (7a) gives a dropout** of unknown length.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | One gain for two heads | Objective (G1), Task 1 tests, mutants | Separate glitch level and `sg_flow`; the sounding gain slews in step with each crossfade; test with vel 40 under a gesture at 127 |
| 2 | Loop start and slices crossfade the sounding head | Objective (G2), Task 1 tests, mutants | During a gesture they move the flow head directly: no crossfade, no hold; counters kept |
| 3 | Windows and zone on `rd` | Objective (G3), Task 1 tests, mutants | Evaluated on the sounding head (and the old one in a crossfade) |
| 4 | Stop, erase and panic while held | Objective (G4), Task 1 tests, mutants | The gesture ends, is marked taken and needs a new press |
| 5 | Speed glide and direction | Objective (G5), Task 1 tests, mutants | Per-sample `s × k`, both-end wrap check, tested with a glide and a direction flip |
| 6 | Word field widths and count wrap | Objective (G6), Task 1 tests | 17-bit window saturated by the UI and clamped by the core; count wrap argued in tape.h |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Golden word changes on odd frames | Task 2 (S1) | Scripted changes on even frames |
| 2 | Cost classifier counts | Task 2 (S2) | Update counts deliberately and report |
| 3 | LAYER precedence | Task 2 (S3) | One LAYER at a time; the first held wins |
| 4 | UI window maths | Task 2 (S4) | `glitch_win` hook checked against a hand value |
| 5 | Dropout under the write head | Task 1 G3 test, checkpoint item 5 | Measured, bounded, listened to |
| 6 | Tests and mutants of G1–G6 | Verification | Checklist line |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | The repeat window does not follow a tempo change while held | Stated in the scope limits; a press re-takes it; tempo changes during a stutter are rare |
| 2 | Real pressure (APP_TOUCH) | [M0] 03-08 by the roadmap; the API already takes the value |
| 3 | Quantized gesture start | Carlos chose an immediate start (decision 4); revisit by ear |

## 5. Audit & Compliance Readiness

Evidence is reproducible:
- a golden checked at every block split, gcc = clang;
- mutants for each rule;
- counters for every skipped or late request;
- EVIDENCE with cost before and after;
- an RT review.

No silent failures: skips, late takes and wraps are counted and readable by the app and the tests. The plan does not
touch the device, flash or budget lines; every change of line stays with Carlos.

## 6. Final Release Bar

**Must be true before this ships:**
- G1–G6 implemented and tested;
- older goldens bit for bit;
- KIT + SEQ 3 062.6;
- `.app_ram` within its line;
- the checkpoint heard.

**Remaining risks:**
- the TAPE's cost grows further (reported, not gated, until M0);
- the 7a dropout is audible, but measured.

With the upgrades, I would sign it.

---

**Summary:** Applied 6 must-have + 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
