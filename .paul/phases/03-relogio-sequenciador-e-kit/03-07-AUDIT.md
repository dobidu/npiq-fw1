# Enterprise Plan Audit Report

**Plan:** .paul/phases/03-relogio-sequenciador-e-kit/03-07-PLAN.md
**Audited:** 2026-12-13
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The plan's core idea is right: the figure is computed from the sequencer's own gap code
(`npiq_rico_gaps`, shared with `ball_hit`), so it cannot drift from the sound. Three things would have failed in
APPLY or shipped a figure that lies:
- the ruler's tick set stopped at 500 ms, but the longest ball is about 22.3 s (grav 1, bounce 95, count 16);
- moving the gap loop changes the loop order the cost tool matches by position. 03-06 already found one bound
  wrong that way;
- live notes cut a ball without passing through the engine loop that would write `rico_k`, so the marker would stay
  on a dead bounce.

With those fixed, I would approve it.

## 2. What Is Solid

- **One copy of the gap rule.** `ball_hit` and the figure share it, and the goldens prove the move changed no sample.
- **Sample-exact test.** The oracle is 2 000 random settings through `npiq_seq_block`, not a reimplementation.
- **Bounded redraw.** The marker redraws bands 1–2 only, inside the existing two-bands-a-frame limit.
- **Respects earlier work.** The 7 existing UI references and the earlier scripts are protected, and rise / dir stay read-only as Carlos decided.
- **Escalation.** If the cost goes over the lines, APPLY stops and asks Carlos.

## 3. Enterprise Gaps Identified

1. The ruler's tick set {10 … 500 ms} cannot keep 10 ticks or fewer over a 22.3 s ball. Nothing said how the extremes are drawn.
2. Moving the loop shifts `SEQ_LOOP_TRIPS`, which is matched by loop order in the disassembly. The cost model would then be silently wrong.
3. `rico_k` is not written for live notes. They are placed in `ev[0..nl)`, and the loop starts at `nl`. `rico_k` also kept a stale value across stop / start.
4. Band 3 "pixel-identical to page 1" with the LENS needs `band_focus` set to band 3 on page 2. Otherwise the LENS text would be drawn in the wrong band.
5. Marker sampling was unspecified: bounces can be closer than a frame.
6. Landings that round to the same pixel column could have been "spread for legibility", which would falsify the spacing.
7. The simulator check "within 1 sample, measured from the engine's events" had no measuring point: the app sees no event times.
8. The figure shows the whole ball, but the next hit on the voice may cut it. That was not stated.
9. The figure's drawing time per band is not measured. The UI has no cycle line today.
10. rise / dir are read-only, by Carlos's decision.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Ruler range vs long balls (gap 1) | AC-2, verification | Ticks up to 5 000 ms; total in s past 9 999 ms; extremes (22.3 s, single 20 ms gap) drawn and tested; the figure is the uncut ball (gap 8) |
| 2 | Cost-tool loop mapping (gap 2) | Task 1, files, verification | Re-derive `SEQ_LOOP_TRIPS` with justified bounds, old and new tables in EVIDENCE; count call / RAM if not inlined; Makefile and BUDGETS.md in files |
| 3 | `rico_k` with live notes and stale runs (gap 3) | AC-1, Task 1, Task 3 | Live note sets `rico_k` = 0; `NPIQ_RICO_K_NONE` at init and transport start; tested; the app shows no marker on NONE |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | LENS on page 2's band 3 (gap 4) | AC-3, Task 2 tests | Band 3 is `band_focus` on page 2, tested |
| 2 | Marker sampling (gap 5) | AC-6 | One read per frame; skips allowed, never out of order; a change during a redraw is drawn next frame |
| 3 | Overlapping landings (gap 6) | AC-2, Task 2 tests | Radius 2 px; drawn where they fall, never spread; tested |
| 4 | Simulator gap measurement (gap 7) | AC-5 | Measured on play.wav with the `check_onsets.py` onset detector, within 1 ms; the sample-exact proof stays in `test_rico_gaps` |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Marking on the figure where the next hit cuts the ball | Band 3 shows the cut in the pattern; the figure shows the settings. Revisit at the checkpoint if Carlos wants it |
| 2 | UI draw time per band | No UI cycle line exists. The two-bands-a-frame rule bounds it; measure on the device (03-08 [M0]) |
| 3 | Editing rise / dir | Carlos's decision (03-07): PITCH screen in phase 4, dir in phase 7 |

## 5. Audit & Compliance Readiness

Evidence is defensible:
- the goldens, the 2 000-case oracle, the per-file sha256 of the old references and at least 8 named mutations;
- the RT review of the render diff and the re-derived cost loop table, both in EVIDENCE.

The silent failures this audit found are now tests:
- a stale marker;
- a wrong cost bound;
- a ruler that cannot show the ball.

Carlos owns every decision (D-grav at the checkpoint).

## 6. Final Release Bar

Before this plan ships:
- goldens bit-identical;
- `test_rico_gaps` exact;
- `SEQ_LOOP_TRIPS` re-derived and cost within the lines, or Carlos decides;
- the extremes drawn;
- the marker never stale;
- the 7 references unchanged;
- Carlos approves the checkpoint.

Remaining risk: the UI draw time on the device is not measured (03-08), and the CPU margin stays thin (reserve 8.3 %).
I would sign it with the upgrades applied.

---

**Summary:** Applied 3 must-have + 4 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
