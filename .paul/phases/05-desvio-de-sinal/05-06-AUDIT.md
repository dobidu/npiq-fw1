# Enterprise Plan Audit Report

**Plan:** .paul/phases/05-desvio-de-sinal/05-06-PLAN.md
**Audited:** 2026-12-22T15:30:00-03:00
**Verdict:** conditionally acceptable (acceptable after the upgrades below, which are applied)

---

## 1. Executive Verdict

Conditionally acceptable. The architecture (a post-pass over already drawn bands, protected pixels, an AC-15 sweep
over every scene, CLEAN SCREEN equal to WEAR 0 bit for bit) is the right shape. But as written, "data pixel" was a
blacklist (anything not BLACK/GRID/TEXT/RED). That lets measure-coloured greys (e.g. `ui_dim(UI_C_TEXT)` in SOUND) and
the pass's own output (trail shades) be worn again, and the guard's 1 s cap had an undefined state. With the
upgrades applied I would approve it for APPLY.

## 2. What Is Solid

- The post-pass leaves the band renderers alone, so the 24 old scene hashes are protected by construction (wear 0
  returns at once).
- Every text reaches the screen through `ui_text` (checked: font.c has no other text writer). Recording its box in
  `ui_band` therefore covers all text, coloured labels included.
- The ghost partner table is used instead of complementary colours, which keeps red (AC-23) out by design.
- The strobe meter is pure, has host unit tests and is separate from the app. The guard holds only animated redraws.
- Integers only, a stack buffer of one row at most, no heap. `core/` is untouched and the audio goldens are pinned.

## 3. Enterprise Gaps Identified

1. **Blacklist data rule.** `ui_dim(TEXT)` greys (SOUND word_num, line 661/734) and any future grey count as data, so
   they would ripple and dither. HANDOFF §5.5.2 says the measure never wears. The AC-15 test also compared only
   GRID/TEXT/RED, so it would not catch this.
2. **Step feedback.** With trail before ghost and "data = not BLACK/GRID/TEXT/RED", the ghost copies trail pixels
   and the dither knocks them out. The order and pixel counts are undefined. Shade values could also collide with
   dim values.
3. **AC-23 (red reserved) not tested over the sweep.** Only the partner table guarded it. Half/quarter shades and
   the rotation output were never enumerated against red.
4. **Guard cap state undefined.** The plan says "held ≤ 1 s, strobe_may is true by then", but that is not guaranteed
   when neighbour bands keep changing. A forced draw must be a counted state, and flash_max must hold with it at 0.
5. **Slot starvation.** At WEAR ≥ 66, the wear tick dirties 4 bands every 250 ms against 2 slots a frame. Nothing
   said an edit band (knob band 0) takes priority over animated ones. A knob turn could lag (HANDOFF: the UI
   answers the hand).
6. **Meter time base.** The 1 s window was counted in frames. Frame rates differ between host and target, so it
   must be in ms.
7. **Cost blind spot.** The whole render ×2 is already at 177 % of its budget (M0 decides). The plan measured the
   pass "not gated" but in a separate unit, so the M0 decision would lack the worst frame (2 bands + 2 passes + 2
   meter passes).
8. **Stack growth unmeasured.** `draw_band` keeps `ui_band` on the stack (+~130 B) while stack_check is deferred.
9. **Track-coloured measure-like marks.** The STAGE step cursor (lane colour), the FM algorithm focus outline, the
   envelope and the DRIFT depth bars are "data" by colour and will wear. That is a product decision, not a defect,
   but it was implicit.
10. **The AC-19 metric is a proxy.** Mean luminance per run of bands is not the same as "area > 1 band changes".
    A half-band flash spread over two bands can move a run's mean less than a full flash would.

## 4. Upgrades Applied to Plan

### Must-Have (Release-Blocking)

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Blacklist data rule (gap 1) | AC-1, AC-2, Task 1 | Data set = whitelist of 8 colours (`ui_wear_is_data_colour`). Every other colour is protected. The AC-15 sweep compares every non-data, non-black pixel, plus text boxes, x < UI_LANE_X0−4 and bands 0/5. |
| 2 | Step feedback (gap 2) | AC-1, Task 1 | Order ripple → rotation → ghost → trail → dither. Steps read only the data set. A test proves the shades are disjoint from the data set and BLACK/GRID/TEXT/RED. |
| 3 | AC-23 over the sweep (gap 3) | AC-2, Task 1, verification | No new red in any wear render. The writable colour set is enumerated and checked red-free. |
| 4 | Guard cap state (gap 4) | AC-4, Task 2, verification | Forced draw after 1 s counts `strobe_forced` (expect key). wear_ui requires 0. |
| 5 | Slot starvation (gap 5) | AC-4, Task 2, verification | Edit and screen-change bands take the slots first. wear_ui turns a knob at WEAR 100 and checks band 0 is drawn that frame. |

### Strongly Recommended

| # | Finding | Plan Section Modified | Change Applied |
|---|---------|----------------------|----------------|
| 1 | Meter time base (gap 6) | AC-4, Task 2 | `strobe_note` / `strobe_may` take ms. The window is 1 000 ms. |
| 2 | Cost blind spot (gap 7) | Task 3, verification | Worst frame in the same table/unit as 05-05's render ×2 (against 4 496). Added to STATE Deferred as an M0 item. |
| 3 | Stack growth (gap 8) | Task 3, verification | `ui_band` growth and `draw_band` frame size before/after (objdump) in EVIDENCE. |
| 4 | Track-coloured marks (gap 9) | Checkpoint item 2 | Shown at wear 0 vs 100. Carlos decides whether any becomes protected (protect rect, no renderer pixel change). Boundary added: recording a rect is not a drawing change. |
| 5 | Text-box capacity | Task 1 | The most boxes in any band is measured. UI_WEAR_RECTS 16 must exceed it by ≥ 4. |
| 6 | Host command collision | Task 2 | `clean` checked free in plat_host.c / app_host_cmd. |

### Deferred (Can Safely Defer)

| # | Finding | Rationale for Deferral |
|---|---------|----------------------|
| 1 | AC-19 metric is a mean-luminance proxy (gap 10) | It is conservative for the pass's whole-band animation (the tick redraws whole bands). The plan's boundary now documents it as a proxy in docs/UI.md. A per-pixel area meter would cost one more band buffer, which RAM does not have. Revisit at M0 with the device capture (AC-21). |
| 2 | wear_tick wrap (uint8) | 256 is a multiple of the 32-tick period (16 ripple × 8 rotation / 4 colours), so the wrap is seamless. No action. |
| 3 | Target cycle accuracy | Estimated from objdump. Real numbers come only at M0, by Carlos's standing rule. |

## 5. Audit & Compliance Readiness

- **Evidence:** EVIDENCE now has to carry flash_max, held and forced counts per screen and WEAR, the worst-frame
  cost in the M0 table, sizes and the stack delta. That is reconstructable.
- **Silent failures:** forced draws (`strobe_forced`), skipped bands (`wear_skipped`) and the red check are all
  counted or tested. The whitelist removes the "new colour silently wears" failure mode.
- **Ownership:** the cursor/outline classification and the stage strength are Carlos's at the checkpoint. The cost
  goes to the M0 gate.

## 6. Final Release Bar

- **Must be true:** the AC-15 sweep (whitelist) and the AC-23 check pass on every scene at every wear/tick. The 24
  old hashes and the audio goldens are unchanged. flash_max ≤ 3 with strobe_forced 0. A knob band is never delayed
  by animation. CLEAN SCREEN equals WEAR 0 bit for bit.
- **Remaining risk:** UI-loop cost on the target (already over budget before this plan; M0 decides). The AC-19
  proxy metric.
- **Sign-off:** I would sign it with the upgrades applied.

---

**Summary:** Applied 5 must-have + 6 strongly-recommended upgrades. Deferred 3 items.
**Plan status:** Updated and ready for APPLY

---
*Audit performed by PAUL Enterprise Audit Workflow*
*Audit template version: 1.0*
