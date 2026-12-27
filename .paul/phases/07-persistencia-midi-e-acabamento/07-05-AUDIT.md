# Enterprise Plan Audit Report

**Plan:** .paul/phases/07-persistencia-midi-e-acabamento/07-05-PLAN.md
**Audited:** 2026-12-27
**Verdict:** conditionally acceptable → ready for APPLY after the upgrades below

---

## 1. Executive Verdict

Conditionally acceptable. The scope is main-loop UI only (core/ and platform/ untouched), the single-table design for
AC-17 is right, and the checks are mostly measurable. Four gaps would have produced either an unbuildable task order,
a false "bit for bit" claim, a flaky LED check, or a self-check that cannot fail by name. With those fixed I would sign.

## 2. What Is Solid

- One table (layers.c) drives both the legend and the key lights: the AC-17 invariant is structural, not a convention.
- The table describes behaviour, it does not drive it: no key's action can change by accident (boundary + self-check).
- Zeroed overlay = old screen: every existing golden stays a regression oracle.
- plat_dim_ns exists in fm1-base with APP_DIM_LEVELS (host keeps `dim_ns`); the breath needs no platform change.
- Label font has a–z, 0–9: `w16`, `op1`, `rep64` render; 6 glyphs = 47 px fit a 60 px block.
- Negative check for the 2 Hz SAVE: the checker is proven able to fail.

## 3. Enterprise Gaps Identified

1. Task 1 renders legend PNGs "from the tables Task 2 exposes", but Task 2 creates layers.c; ui_render does not link
   app code beyond live.c. Task order broken.
2. AC-1 "the screen it covered comes back bit for bit (the same bands as before)" is false when state changes during
   the hold (SEL turns the focus; ARP plays keys; the playhead moves). Stale redraw would pass a weak test.
3. app.c has 61 dirty-marking sites plus animated sources (playheads, residual, TAPE figures, wear tick, strobe guard);
   gating the overlay at each site is fragile — one missed site paints data over the legend.
4. check_leds "no off↔lit toggle faster than 1 Hz" would fire on the user's own key presses in the 20 s script
   (ARP held keys, LAYER buttons): false failures, or a rule loosened ad hoc during APPLY.
5. The self-check's "inside it the effect the block names" has no defined observable: a row swapping two actions
   could pass.
6. plat_dim_ns every frame: on the device it reprograms the scan's pulse each call; needless writes.
7. `ui` is a static in .bss (SRAM); blk[16] + timers grow it. The plan only bounded .app_ram.
8. Strings' pixel width vs the block not tested.
9. Hold edge cases (LAYER released during help; HOME tap after an ignored LAYER) unspecified.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| M1 | Task order: tables needed by Task 1 | Task 1 action + files | layers.[ch] created in Task 1 as data only, linked into ui_render/test_ui via Makefile; Task 2 wires the app |
| M2 | Release redraw / overlay gate | AC-1, Task 1, Task 2 | Redraw from the current model; checksum = pre-hold when unchanged, = fresh render when changed; one gate in ui_stage_band, not at the dirty sites; test over every screen kind |
| M3 | LED toggle rule vs user input | AC-5, Task 3 | Log input events and beats; a change in such a frame is exempt; second negative check (synthetic 2 Hz blink with no input) |
| M4 | Self-check observable undefined | AC-2, Task 2 | Named predicate table (action → observable); swapped-action mutant must fail by name |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| S1 | plat_dim_ns each frame | AC-5, Task 3 | Call only on table-value change, ≤ 64 per 4 s, counted on host |
| S2 | SRAM .bss growth unbounded | AC-6, verification | Overlay .bss ≤ 64 B; SRAM free ≥ spare or STOP |
| S3 | String width vs block | Task 1 test_ui | Every table string ≤ 58 px |
| S4 | Hold edge cases | Task 2 | Release rules for HOME/LAYER interleavings, covered in scripts |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| D1 | Breath and legend legibility on the real LEDs/screen | [M0]: nothing runs on the device before M0; host + emu hint now |
| D2 | Average dim brightness rises (glow 1 = 1 600 ns today, breath mean 2 000 ns) | Decision 4 taken by Carlos; visible at checkpoint, tunable by table only |
| D3 | /impeccable review of the block layout | Optional; the checkpoint PNGs decide |

## 5. Audit & Compliance Readiness

- Evidence: goldens (new names only), self-check per state, LED log + checker with two negative checks, mutants,
  EVIDENCE.md. Defensible.
- Silent failures: overlay gate centralised (M2) and named predicates (M4) close the two silent-pass paths.
- Reconstruction: legend.txt/help.txt/leds.txt replay deterministically on the host.
- Ownership: decisions 0–6 recorded with Carlos's approval; budget lines untouched; STOP rule covers SRAM.

## 6. Final Release Bar

- Must be true: M1–M4 implemented and their checks failing on their mutants; all old goldens byte-identical;
  core/ and platform/ no diff; SRAM spare held.
- Remaining risk if shipped as is: on-device look of the breath and legend ([M0]).
- Sign-off: yes, with the upgrades applied.

---

**Summary:** Applied 4 must-have + 4 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
