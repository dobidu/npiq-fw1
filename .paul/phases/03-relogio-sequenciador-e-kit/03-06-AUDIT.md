# Enterprise Plan Audit Report

**Plan:** .paul/phases/03-relogio-sequenciador-e-kit/03-06-PLAN.md
**Audited:** 2026-12-13
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The core change is well bounded: new fields default to values that draw no hash, so the
goldens stay identical. The plan has four real gaps:
- it could ship a STAGE that lies about the new fields;
- in STEPS mode, TIME could show a page other than the one being edited;
- the RICOCHET throw has no chance semantics;
- cost would be checked at the typical case, not the worst.

With these fixed I would approve it.

## 2. What Is Solid

- Defaults chosen so no new hash is drawn (jitter 0 keeps the early return, chance 100 skips the roll). Bit-identity of
  both goldens is a hard, testable bar, and the boundaries already protect it.
- The instrument chance has its own salt and is rolled after the step chance and condition. The step's existing
  probability stream is untouched; independence is tested (joint rate ≈ product).
- JITTER reuses the existing per-instrument hash `(t << 4) | i`. Changing one instrument cannot move another's offset.
- Pixel identity of the STAGE references at the defaults; TIME gets new references, not edits of old ones.
- Budget lines stay with Carlos; STOP if over.
- Page 2 and isolate-by-hold are explicitly out of scope, with owners (03-07, phase 7).

## 3. Enterprise Gaps Identified

1. In STEPS mode the KIT bands would follow the playhead page while STEPS edits another page. The edit would be
   invisible, violating "every knob / key moves something visible".
2. The STAGE's LANES keep drawing TRACK-only JITTER and step-only chance. After 03-06 they would misreport what plays,
   breaking the 03-03 invariant "dot = sound".
3. Chance vs RICOCHET is undefined. Does a skipped throw still cut the ball? Do the bounces play? Live notes vs chance
   is also unstated.
4. The cost check is unspecified for the worst case. With 0.4 line of margin, a typical-case count would hide an
   overrun.
5. The plan said "kit_hitsI from the engine counters if present, else counted in the app": the app cannot see events.
   That check is unverifiable as written.
6. Pending deltas keyed by "the focus": a focus change while PENDING would move a turned delta onto another
   instrument.
7. KNOB 4 has no unit, and the knob band always draws a unit string. Behaviour is undefined.
8. TIME references must go through the protected golden-ui path (a single sha256 over all refs). Without per-file
   evidence, a STAGE reference change could hide inside the regeneration.
9. sizeof(npiq_pattern) grows, and the pattern is held in four places. The growth is not recorded.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | STEPS page invisible on TIME | AC-2, AC-3, Task 2, Task 3 script | KIT bands show STEPS' page; non-KIT focus band = edit page; simulator checks |
| 2 | STAGE misreports new fields | new AC-3b, Task 2 | STAGE halo / dot state use TRACK + instrument JITTER and chance product; pixel-identical at defaults |
| 3 | Chance vs RICOCHET / live notes undefined | AC-1, Task 1 | chance decides the throw (no bounces, no ball cut if skipped); live notes bypass chance |
| 4 | Cost not at worst case | AC-1, Task 1, verification | every KIT event drawing the hash; trips updated and documented |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Per-instrument hits unobservable | AC-1, Task 1, Task 3 | `inst_hits[8]` in the engine; app_expect kit_hitsI reads it |
| 2 | Deltas keyed by focus | Task 3 | keyed by instrument; PENDING burst with a focus change in time.txt |
| 3 | KNOB 4 unit | Task 3 | blank unit draws nothing; test_ui |
| 4 | Reference regeneration hides changes | Task 2, verification | per-file sha256 of existing refs in EVIDENCE; golden-ui with REASON |
| 5 | Pattern growth unrecorded | Task 1 | static assert; size in EVIDENCE |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | KNOB 4 (rico count) shows no visible change when no RICOCHET step is in view | 03-07's figure gives RICOCHET its visible ruler; on page 1 the bounces drawn on RICOCHET steps change |
| 2 | Closed / open hat dots share a colour in the hats band | positions and DEVIATION differ; labels are the cue; revisit with /dataviz in phase 7 |
| 3 | Instrument chance as a per-step lock | phase 7 (locks of other parameters) |
| 4 | Persisting the new fields | phase 7 save format (versioned from its first save) |

## 5. Audit & Compliance Readiness

- **Evidence:** RT review, goldens, per-file reference hashes, cost at the worst case, mutation list, simulator
  expectations. With the upgrades, defensible.
- **Silent failure:** the main risks were a STAGE that lies and cost hidden by the typical case. Both are now covered
  by tests.
- **Reconstruction:** decisions D-groups, D-pages, D-rico4, D-chance confirmed at the checkpoint; budget decisions
  owned by Carlos.

## 6. Final Release Bar

- **Must be true:** goldens and STAGE references unchanged; worst-case cost within the lines or Carlos's decision
  recorded; STAGE and TIME both draw what plays; STEPS edits visible on TIME.
- **Remaining risk:** the CPU margin (0.4 line) may force a budget decision mid-APPLY.
- **Sign-off:** I would sign it with the upgrades applied.

---

**Summary:** Applied 4 must-have + 5 strongly-recommended upgrades. Deferred 4 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
