# Enterprise Plan Audit Report

**Plan:** .paul/phases/04-fm-cloud-e-desvio-de-tom/04-08-PLAN.md
**Audited:** 2026-12-19
**Verdict:** conditionally acceptable → ready after the upgrades below (applied)

---

## 1. Executive Verdict

Conditionally acceptable. The core mechanism reuses the 04-07 PITCH compare-and-apply, which is proven (counter,
mutants, cost). The engine keeps its own copy, so the pool never points into a pattern the UI edits. The gaps were
about behaviour that the plan left undefined:

- what an edit does to a sounding note;
- which source wins when a factory request and an own = 1 block meet in the same call;
- whether a stored pattern says which factory patch own = 0 means;
- whether the render survives a block nobody clamped (phase 7 loads patterns from flash).

With those upgrades applied I would approve it.

## 2. What Is Solid

- **Engine-owned copy.** The pool points at `fm_sound_in` / `cloud_sound_in`, never at `pat[live]`. There is no torn
  read and no dependence on UI timing. The RT-01 handover model is unchanged.
- **Fixed compare at the call's start, counted.** The cost is bounded and visible in `make cost`. The apply counter
  makes "unchanged = nothing" testable.
- **Factory copy equals factory.** own 1 with a byte-identical copy must reproduce `fm_beat` and `cloud_beat` bit for
  bit. That is a strong oracle and stops "close enough" implementations.
- **Goldens and lines guarded.** Old goldens and the 13 UI scenes are protected; any over-line figure goes to the
  checkpoint; nothing moves to XIP silently.

## 3. Enterprise Gaps Identified

1. **Edit timing undefined.** The code confirms that FM (`op_note`) and CLOUD (`cl_voice_note`) copy the prepared
   patch into the voice at note-on. Turning cutoff on a held pad changes nothing until the next note. The plan
   implied immediate effect ("every knob moves" the figure), and a player will hear silence from the knob.
2. **Precedence between a factory request and own = 1 undefined.** As drafted, `fm_begin` would apply a new
   `fm_patch_req` over an own = 1 patch. The pending own = 0 then arrives one handover later and finds nothing to
   change. The result is a mixed state: the factory sound with own = 1 still in the pattern.
3. **Factory choice not stored.** own 0 points at engine state (`fm_patch_req`) that the pattern does not record. A
   saved project would recall whatever factory patch happens to be selected.
4. **Unclamped blocks reach the render.** Clamping only on the UI side holds today, but the block becomes stored
   data. A corrupt or old-format block could index past tables (osc count, wave) or divide by zero.
5. **Underspecified layout.** The FM page 2 bands 3–4 were left to "the apply picks one". The CLOUD bands 3–4 were
   not specified at all.
6. **Knob-visibility test ambiguous.** The plan did not say which pixels count. The knob band itself always changes,
   which would make the test vacuous.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Edit timing undefined (next note) | AC-1, Task 1, Task 3, Scope, Verification | Edits act at the next note on both engines; written in docs; tested in core and app; named at the checkpoint; live mid-note changes out of scope |
| 2 | Factory request vs own = 1 precedence | AC-1, AC-2, Task 1, Task 3, Verification | own 1 wins and the request is remembered for own 0; tested in one call; app publishes block and request together; the sound switches once |
| 3 | Render safe with any block bytes | AC-1, Task 1, Verification | Prepare guards on index, count and divisor fields; seeded random-block test under sanitize; goldens unchanged |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Factory choice not stored | AC-2, Task 1, Task 3 | `factory` byte in the block (former padding), written with the request; probe checks they agree |
| 2 | Bands 3–4 undecided or unspecified | AC-3, AC-4 | FM page 2 = the page-1 value rows; CLOUD pages 1 and 2 value rows listed |
| 3 | Knob-visibility test ambiguous | AC-5 | Pixels counted in bands 1–4 only, knob band excluded; value-row text counts |
| 4 | Mutants for the new rules | Task 1 | ≥ 12 mutants, precedence and guards included |
| 5 | CLOUD fields left out of editing | Scope | level, velocity sensitivity and phase reset keep the factory value; registered as deferred |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | Live (mid-note) parameter changes (filter sweep on a held pad) | Changes the voices' DSP and cost; the boundary keeps fm.c / cloud.c sound paths. It is named at the checkpoint for a later plan |
| 2 | KIT SOUND page (the KIT's sound settings are already in the pattern) | Scope is FM and CLOUD; app and UI only, no core risk; a later plan |
| 3 | Undo of an own = 0 that drops edits | The undo system is phase 7 (SAVE held); the drop is explicit and documented |

## 5. Audit & Compliance Readiness

- **Evidence.** EVIDENCE.md records the goldens, sizes, cost, RAM code, mutants, RT review and emu-smoke.
- **Silent failures.**
  - Prevented now: a stale apply (counter), a wrong source (precedence test), a corrupt block (random test) and an
    edit that seems to do nothing (documented next-note rule).
  - Remaining hole: the factory byte and the request could drift apart through a path other than SEL + ALGORITHM.
    The probe covers only the app's path; the host API `npiq_fm_patch_select` does not write the pattern.
    Documented.
- **Reconstruction.** The goldens give a fixed beat with a mid-beat handover, so any sound regression has a hash to
  bisect against.
- **Ownership.** Line changes go to Carlos at the checkpoint; the RAM code decision is Carlos's if it does not fit.

## 6. Final Release Bar

- **Must be true before this plan ships:**
  - Old goldens and 13 scenes unchanged.
  - own 1 factory copy is bit-exact.
  - Precedence and next-note rule tested.
  - Random-block test clean under sanitize.
  - RAM code fits, or Carlos has decided.
  - Cost figures shown.
- **Remaining risks:**
  - The CLOUD glue sits exactly at its line (87.9), so the compare will cross it. This is expected and goes to the
    checkpoint.
  - RAM code margin is 1 716 B.
  - Edits not heard on held notes, a UX limit made explicit.
- **Sign-off:** I would sign this with the upgrades applied.

---

**Summary:** Applied 3 must-have + 5 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
