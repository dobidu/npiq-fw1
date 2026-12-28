---
phase: 07-persistencia-midi-e-acabamento
plan: 06
subsystem: ui (SETUP screen, opening renderer, font), app/npiq (SETUP, settings bits, tempo control, clock int, midi off, opening), tests
tags: [setup, settings, tempo, clock-int, midi-off, opening, rot180, font, mutation, c99]
requires:
  - phase: 07-persistencia-midi-e-acabamento
    provides: 07-02 settings record and its stopped-and-settled write, slots_gesture (undo); 07-03 MIDI out (midi_take, midi_all_off); 07-04 clock in (clockin_source, the loss path); 07-05 help tables, overlay, HOME/LAYER masks
  - phase: 05-signal
    provides: 05-06 CLEAN SCREEN flag and the wear pass
provides:
  - UI_SCREEN_SETUP (5) on GLO: clean, tempo, clock auto/int, midi on/off, about; SELECT cursor (wraps, scrolls), KNOB 1 / OCT+ change, OCT- / GLO back to the screen and page
  - settings bits in settings_t.rsv[0] (SET_CLEAN 1, SET_CLK_INT 2, SET_MIDI_OFF 4); load keeps SET_BITS; write at the leave, stopped and settled, retried after a failure
  - tempo_set(v, panel): STAGE p2 KNOB 2 and SETUP's row (1 BPM, 0.1 with SEL, an undo gesture, refused with `ext` while an outside clock leads); the host's bpm unchanged
  - clock int (F8/FA/FB/FC/SPP counted and ignored; while leading, the loss path); midi off (owed offs and Stop first, then nothing; MIDI in still plays)
  - ui/opening.[ch]: "bidu" turns into "npiq", fm-1's m into a w (12 steps of 15 degrees, Q14 table, inverse map), 2.2 s, a pure function of t, drawn band by band
  - font: w = rot180 m (m redrawn with symmetric arches)
  - host: SETUP / opening expects, set_raw, opening 0|1, msent/cc snapshots; check_app_sim "same"
affects: [07-07 (RT review of app_render's midi-off branch and the new main-loop paths; the close), M0 (SETUP and opening legibility, the opening's timing on the device)]
key-files:
  created: [ui/opening.c, ui/opening.h, app/npiq/tests/setup.txt, app/npiq/tests/opening.txt, app/npiq/tests/tempo.txt,
            app/npiq/tests/tempo_cmd.txt, tests/mutate_setup.py, tests/golden/ui/opening-*.png (5),
            tests/golden/ui/setup.png, setup-cursor2.png, help-setup.png]
  modified: [ui/font/label.txt, ui/font_npiq.h, ui/stage.c, ui/stage.h, ui/strings.h, app/npiq/app.c, app/npiq/app.h,
             app/npiq/layers.c, app/npiq/layers.h, app/npiq/units/ui_unit.c, host/ui_render.c, tests/test_ui.c,
             tests/check_app_sim.py, tests/golden/ui/ui.sha256, tests/golden/README.md, Makefile,
             docs/APP.md, docs/CONTROLS.md, docs/UI.md, docs/BUDGETS.md, CHANGELOG.md]
key-decisions:
  - "Decisions 1-5 all (a) (Carlos 2026-12-27): tempo on STAGE p2 KNOB 2; SETUP rows clean/tempo/clock/midi/about; a row a band; w = rot180 m; the opening bidu -> npiq, fm-1 -> fw-1"
  - "The .bss line for 07-06 is 48 B (Carlos 2026-12-28, (a)): span +48 B, symbols +29 B, the rest section alignment"
  - "The opening is off in the simulator unless a script says opening 1, so every older script boots unchanged"
patterns-established:
  - "A screen-pass latch for animations drawn two bands a frame: t taken when band 0 starts, every band of the pass from it"
  - "A skip press (or one held since boot) goes into the same mask as HOME's, released only when let go"
  - "Panel vs command setters: tempo_set(v, panel) — the panel path owns refusal and undo, the command path is today's"
  - "Two recordings compared sample for sample from the first sound, with a third that must differ (check_app_sim same)"
duration: ~2 sessions
completed: 2026-12-28
description: "SETUP on GLO with persistent settings (clean, clock int, midi off), a playable tempo on STAGE p2 KNOB 2, and the bidu -> npiq / fm-1 -> fw-1 opening"
type: Summary
about: "npiq FW-1"
---

# Phase 7 Plan 06: SETUP, the tempo control, the settings, the opening — Summary

**GLO opens SETUP: clean, tempo, clock auto/int, midi on/off and about, kept across power-off in the same 8-byte
settings record. The tempo is playable on STAGE page 2 KNOB 2. At boot "bidu" turns into "npiq" and fm-1's m turns
into a w.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | ~2 sessions |
| Completed | 2026-12-28 |
| Tasks | 3 auto + 1 checkpoint (approved, with the .bss line (a)) |
| Files | 99 changed since the plan (2 145 +, 143 −), goldens included |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: GLO is SETUP | Pass | setup.txt: open, cursor wrap/scroll, OCT−/GLO back to the screen and page, GLO lit, help and legend on SETUP, `bands_max 2`; shot = ui_render app-setup; test_ui 2 674/0 |
| AC-2: CLEAN SCREEN stays | Pass | row = command (shots equal); power keeps it; `set_raw 255` reads 7, `set_raw 0` as before; not written while playing, written 500 ms after STOP; failed write retried (S5); settings_t 8 B, SET_VERSION 1 |
| AC-3: the tempo is playable | Pass | 1 BPM / 0.1 with SEL, clamped 20–300; one undo gesture; saved and restored; refused with `ext` under F8, `bpm` still taken; knob render = command render sample for sample (268 032 frames), a third tempo differs; audio goldens identical |
| AC-4: clock int, midi off | Pass | F8/FA/FC ignored and counted, status `int`, PLAY works; while an outside clock leads, the loss path (play on, `clk_state 3`), auto follows again; midi off: owed offs and Stop out, then no notes, clock or CC; MIDI in plays; both kept by power |
| AC-5: the opening | Pass | app shots at whole passes = the 5 opening goldens; t latched per pass; a skip press does nothing else (HOME, a key, a button held at boot); STAGE after = demo; test_opening (rot180 exact, i's dot only, no band-sized flash); emu-smoke: screen identical at 3.4 s, audio correlation 1.0 |
| AC-6: the glyphs | Pass | w = rot180 m; turned pairs exact; goldens in 4 groups with REASON (w/m 59 scenes; stage2-morph; 10 help-*; leds none) |
| AC-7: nothing else moves | Pass (line moved by Carlos) | test (gcc, clang), sanitize, ui-rules, cost, app-test, app-device pass; core/ and platform/ no diff; .app_ram 46 064; SRAM free 12 384 (spare 8 192 holds); .bss span +48 B over the planned 32 → Carlos (a): line 48 B; mutate_setup 31/31 |

## Accomplishments

- SETUP as a sixth screen built from the band renderer, never worn, with its own help block and goldens.
- Settings that mean "as before" at 0, survive power-off, are written only stopped and settled, and retry after a
  flash failure — without changing the record's size or version.
- A tempo control that goes the command's way into the render (proved by equal recordings), with refusal under an
  outside clock and undo.
- The opening as a pure function of time, latched per screen pass, skippable without side effects; the font's m/w
  became one source.

## Task Commits

| Task | Commit | Description |
|------|--------|-------------|
| Task 1: w = m turned, the opening renderer | `0d96911` | font, ui/opening.[ch], 5 opening scenes, test_opening |
| Task 2: SETUP, tempo, settings, opening in the app | `7e9dbee` | app.c, ui/stage, layers help, 3 golden groups + 3 SETUP scenes, 4 scripts |
| Task 3: mutants, budgets, docs | `4a31a07` | mutate_setup 31/31, emu-smoke timing, docs, evidence |
| UNIFY | (this commit) | SUMMARY, STATE, ROADMAP, the .bss decision |

## Deviations from Plan

| # | Deviation | Why | Impact |
|---|-----------|-----|--------|
| 1 | The opening runs in the simulator only after `opening 1` | every older script's boot timing stays unchanged | the device always runs it; opening.txt covers it |
| 2 | GLO's help block takes MASTER/volume's place in the encoder row | the row has four blocks; MASTER is printed on the panel | 10 help goldens moved (group 3) |
| 3 | `ext` shows for as long as an outside clock leads, not 800 ms | the refusal lasts as long as the cause | label follows clockin_source |
| 4 | The version string lives in strings.h ("0.1"), not APP_VERSION in app.h | UI strings only in strings.h | about reads it |
| 5 | KNOB 2's column shows whole BPM; the tenths only in SETUP | big digits fit 3 figures in 60 px | tenths visible in SETUP's tempo row |
| 6 | midi turned back on while playing resumes F8 without FA | a mid-pattern FA would restart the receiver | documented in APP.md |
| 7 | emu-smoke presses PLAY at 3.5 s (was 2.0) | the device's opening ends about 2.9 s after power-on in the emulator; a press during it only skips | hint target only |
| 8 | .bss span +48 B against the planned 32 | section alignment (symbols +29 B) | Carlos (a): the line is 48 B |
| 9 | AC-3's "marks the project unsaved (SAVE's pending light)" | the app has no unsaved mark: SAVE lights only while a save waits | the edit is visible to proj_same / undo as any other edit |

Auto-fixed during APPLY: the comment quote in ui/stage.c (ui-rules); opening.txt's skip test (two presses in
different milliseconds are a skip and a fresh press — script fixed, not the app); setup.txt gained the
outside-clock-leading case after the first mutant run missed "FC stops the transport"; `cc_since` added because CC
goes out through plat_midi_send directly.

## Deferred

- D1 (audit): no on-screen notice of a failed settings write (as for the slot write) — 07-07 or later.
- D2 (audit): SETUP rows and the opening on the real LCD, and the opening's start time on the device — [M0].
- D3 (audit): RT review of the new paths in 07-07 — note: one of them is in the render: app_render's midi-off branch
  (a stack copy of the tap header and `midi_take(..., 0)`), besides the main-loop tempo setter and midi_all_off.

## Skill audit

No required skill applies: core/ and platform/ untouched (SPECIAL-FLOWS: /dsp-implementer, /rt-safety-reviewer,
/embedded-systems are required only for plans touching core/ or platform/). The RT review of app_render's new branch
is scheduled in 07-07 (D3). /impeccable (optional) not used: the layout follows the 07-05 band renderer.

## Next Phase Readiness

**Ready:** 07-07 (the phase's close): RT review of the 07-05/07-06 paths, the deferred items, the phase's checks.

**Margins after 07-06:** SRAM free 12 384 (spare 8 192); .app_ram 46 064 of 46 080 (16 B); image 284 788 B; cost
unchanged.

**Blockers:** None.

---
*Phase: 07-persistencia-midi-e-acabamento, Plan: 06*
*Completed: 2026-12-28*
