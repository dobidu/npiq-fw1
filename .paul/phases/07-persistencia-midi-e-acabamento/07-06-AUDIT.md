# Enterprise Plan Audit Report

**Plan:** .paul/phases/07-persistencia-midi-e-acabamento/07-06-PLAN.md
**Audited:** 2026-12-28
**Verdict:** conditionally acceptable → ready for APPLY once the upgrades below are in (they are applied)

---

## 1. Executive Verdict

Conditionally acceptable. The plan is well bounded (no core/, no platform/, format v1 frozen, settings 8 B), but as
written three of its acceptance criteria could not pass against today's code:

- the settings would never survive a reboot, because `settings_load` zeroes `rsv`;
- "bidu" turned 180° is not "npiq" pixel for pixel, because the label i is not rot180-symmetric;
- AC-7's "nothing else moves" contradicts the plan's own changes (STAGE p2 label, GLO in the help, GLO's light).

Two side effects were also left unspecified: midi off with notes sounding, and clock int while following. With the
upgrades applied I would sign it.

## 2. What Is Solid

- **The tempo path.** `npiq_set_bpm` writes the single word `seq.bpm_pending`, which the sequencer takes at a block
  boundary. This is the same handover `bpm N` and the clock follower already use, so it needs no core change and no
  new RT path, and the claim that audio goldens stay identical is sound.
- **The settings write.** It reuses the stopped, settled `slots_frame` gate (RT-01), so no new flash path is added.
- **The opening.** It is a pure function of t, drawn band by band, testable by ui_render scenes, with no libm and no
  writable globals.
- **Decision 4 (a).** It follows the existing `u = rot180 n` convention: one source, and turned pairs exact by
  construction.
- **The boundaries.** They are explicit: settings size and version, project v1, budget lines, the 07-05 LAYER rows.

## 3. Enterprise Gaps Identified

1. **Settings bits are wiped at boot.** `settings_load` runs `set.rsv[0] = set.rsv[1] = 0` (app.c ~1001). Every bit
   would read 0 after a reboot, so AC-2 and AC-4 fail.
2. **midi off with notes sounding.** Holding all output back leaves notes hanging on the receiver, and a running
   clock out stops without a Stop.
3. **The i is not rot180-symmetric.** label.txt draws i with its dot at row 0; rot180 puts the dot at row 11. Task 1's
   check "end of turn equals npiq drawn plainly" cannot pass.
4. **Band tearing.** A word 48 px tall (4 × 12) spans two 40-px bands. Drawing two bands a frame from a per-band t
   tears the word mid-turn.
5. **Unlisted golden moves.** STAGE p2's KNOB 2 label (blank → `tempo`), the 07-05 help-* goldens (GLO rows) and
   possibly the leds expects (GLO lit) move, but AC-7 says only decision 4's move.
6. **Undo and unsaved state for the tempo control.** The undo snapshot holds bpm100, but nothing says the tempo control
   opens a gesture or marks the project unsaved.
7. **The `bpm` command.** If it now shares the refusing setter, old scripts change under F8.
8. **The opening's layout.** "bidu" at 4× is 128 × 48 px, and its turning circle has a radius of about 68 px. Its
   overlap with "fm-1" on 240 × 240 is unspecified, and so is clipping.
9. **The opening's time base.** t = 0 at app_splash would let a slow app_ui_init eat the opening. A key already down at
   boot is not covered.
10. **`about`.** It has no version source, and the read-only row's response to KNOB 1 / OCT+ is unstated.
11. **SEL + KNOB 2 on STAGE p2.** A possible collision with the SEL LAYER is not checked.
12. **A failed settings write.** It sets save_rc −5 and is not retried, which is silent.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | settings_load zeroes rsv | AC-2, Task 2, mutants, verification | keep `rsv[0] & SET_BITS`, clear unknown bits and rsv[1]; reboot test; mutant |
| M2 | midi off / clock int side effects | AC-4, Task 2, mutants | offs (and Stop) go first, then out held; clock int = loss path, transport keeps running |
| M3 | i not rot180-symmetric | AC-5, Task 1 | last turn step = rot180(word) exactly; the hold = plain "npiq"; the difference is only the i's dot, counted |
| M4 | band tearing / time base | AC-5, Task 2, mutants | t latched per screen pass; t = 0 at the first main-loop frame; key down at boot skips and is masked |
| M5 | unlisted golden moves | AC-7, Task 2, verification | four named groups, each with REASON, regenerated group by group after a run showing only that group failing |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | tempo undo / unsaved; `bpm` command | AC-3, Task 2, mutants | `tempo_set(bpm100, from_panel)`: the panel opens a gesture and marks unsaved; the command is unchanged |
| S2 | opening layout on 240 × 240 | AC-5, Task 1 | the bounding circle and the other word's box never overlap (checked at each step); clip, no wrap |
| S3 | about's source and read-only behaviour | Task 2 | APP_VERSION define; KNOB 1 / OCT+ on about do nothing, counted |
| S4 | SEL + KNOB 2 collision | Task 2 | the self-check proves no existing SEL action there; SEL legend unchanged |
| S5 | a failed settings write is silent | AC-2 | bits stay applied in RAM; retried at the next stopped, settled leave or slot change |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| D1 | No visible indication on screen of a failed settings write | The same as today's slot write (−5 not shown); a UI for store errors is phase-wide and belongs to 07-07's close or later |
| D2 | Legibility of the SETUP rows and the opening on the real LCD | [M0]: the host goldens are the evidence before the gate |
| D3 | The RT of the new main-loop paths (tempo setter, midi off flush) | Already scheduled in 07-07 by the plan's boundaries; none of them runs in the audio path |

## 5. Audit & Compliance Readiness

- **Evidence.** It comes from goldens with REASON, named expects (setup_row, setup_val, settings_bits, opening,
  opening_ms), the mutants and the build numbers. Every moved artefact is now attributable to one decision.
- **Silent failures.** The settings wipe (M1) was a silent failure: green tests that stop at "set in RAM" would have
  hidden it. The reboot test now closes it. A failed write stays silent on screen (D1), but it is counted.
- **Reconstruction.** Settings bits are visible through the `settings_bits` expect; the opening's state through
  `opening` and `opening_ms`.
- **Ownership.** Carlos owns the decisions (1–5, all (a)), the budget lines, the STOP rule and the checkpoint.

## 6. Final Release Bar

- **Before it ships:**
  - settings bits survive a host reboot;
  - midi off leaves no hung note;
  - the opening's frames match rot180 exactly and are tear-free;
  - moved goldens are exactly the four listed groups;
  - .app_ram unchanged, SRAM spare holds, .bss ≤ +32 B;
  - mutate_setup catches every mutant.
- **Remaining risk if shipped as-is (pre-audit):** settings never persist; notes hang on midi off; the golden churn
  is unexplained.
- **Sign-off:** yes, with M1–M5 and S1–S5 in.

---

**Summary:** Applied 5 must-have + 5 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
