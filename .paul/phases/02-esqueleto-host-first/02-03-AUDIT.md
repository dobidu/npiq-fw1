# Enterprise Plan Audit Report

**Plan:** .paul/phases/02-esqueleto-host-first/02-03-PLAN.md
**Audited:** 2026-12-12
**Verdict:** conditionally acceptable → ready after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The structure is right: a band renderer, a generated font, reference images, and
acceptance criteria measured from pixels. As written, though, two checks let the renderer grade itself:
- contrast was taken from the renderer's own text records;
- the dots were to be found by colour, when the kick and the snare share the same colour.

The LENS rounding was also left unspecified, so a borderline value could flip between 14 and 15 px. With
the upgrades applied I would approve it.

## 2. What Is Solid

- **Integer-only drawing.** Host and target produce the same pixels by construction, so golden PNGs can be
  bit-exact without any tolerance.
- **The font source states only one glyph of each rotation pair.** q, p and u are derived, so they can't drift.
- **Generated code is checked against its generator.** `make test` regenerates the font and compares it.
- **A human checkpoint covers what no test can.** Taste in font shapes and layout is Carlos's call.

## 3. Enterprise Gaps Identified

1. **Self-graded contrast.** Text records come from the renderer, so a renderer bug could report a colour
   it never wrote.
2. **Ambiguous dot detection.** The kick and the snare are both KIT orange, and colour alone can't tell
   them apart.
3. **Unspecified rounding.** 20 ms at ±25 ms is 14.4 px. Other values sit on .5, and the AC tolerance
   hides the rule.
4. **Non-deterministic PNG bytes.** A tIME or tEXt chunk would change the hash on every run.
5. **Silent text clipping.** Clipping keeps writes in bounds, but a label cut off by its box would pass
   unnoticed.
6. **Font provenance.** It wasn't stated that the font is original and under the project licence.
7. **Checkpoint logistics.** Copying files to a Windows folder adds a write outside the repo for no benefit.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Self-graded contrast | AC-5 | Contrast measured on the PNG's pixels inside each text box |
| 2 | Ambiguous dot detection | AC-4 | Dots found within their step columns; ZERO-LINE row found from grid pixels |
| 3 | Unspecified rounding | AC-4 | Integer formula, round half away from zero, clamp ±18 |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | PNG bytes not deterministic | Task 2 | Only IHDR/IDAT/IEND chunks |
| 2 | Silent text clipping | AC-5 | A test fails on any text clipped by its box |
| 3 | Font provenance | Task 2 (docs/UI.md) | Stated: original work, GPL-3.0-only |
| 4 | Checkpoint logistics | Checkpoint | Open via `\\wsl.localhost`; 3× copies under build/ui/ |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Cost of drawing a band in cycles (two bands per 33 ms) | Needs the main loop on the device; 02-04 can estimate it, and 02-05 [M0] measures it |
| 2 | A perceptual AC-18 test beyond shape masks | The masks prove shape; a perceptual test needs the full screen set (phase 7) |
| 3 | Comparing with the fm1-base simulator's `shot` | Needs the npiq app (02-04) |

## 5. Audit & Compliance Readiness

- **Evidence:** golden PNG hashes and history, pixel-level measurements, and the font regenerated and
  compared on every test run.
- **Silent failures:** clipped text, out-of-band writes, drift between the font source and the C header,
  and red appearing outside recording or step lock all fail loudly.
- **Ownership:** Carlos approves the look at the checkpoint; the tests prove the numbers.

## 6. Final Release Bar

- **Must be true:** AC-13, AC-14 and AC-18 proven from pixels; gcc and clang produce identical PNGs;
  Carlos approves at the checkpoint.
- **Remaining risk:** the look on the real panel (colour, gamma, the slow newer panel) is unknown until
  02-05 [M0].
- **Sign-off:** I would sign with the upgrades applied.

---

**Summary:** Applied 3 must-have + 4 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
