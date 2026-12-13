---
phase: 03-relogio-sequenciador-e-kit
plan: 04
subsystem: app (STEPS mode), ui
tags: [c99, steps, step-recording, param-lock, led, fm1-base-simulator]

requires:
  - phase: 03-03
    provides: the pattern handover (npiq_edit_begin/publish/sync/view), the app's pending-delta pattern, LANES from the pattern
provides:
  - STEPS mode: the keyboard writes the pattern (white keys = steps of a page, OCT pages, OP1-OP4 TRACK, MONO/RICOCHET type, SEL + ALGORITHM KIT instrument)
  - per-step time lock (DRAG + lock reaches exactly half a step) and chance, from a held key
  - a bounded edit queue applied at the handover, previewed at once on the LEDs and the LANE
  - key LEDs on three levels (cursor bright, step on mid, beat guides dim)
  - the red held state (KNOB 1-2 and the padlock), only while a step that is on is held
affects: [03-05 TIME/KEYS/real-time recording, 03-06 M0 device, phase 7 SCENES/save]

tech-stack:
  added: []
  patterns:
    - "UI edit queue + preview: edits never touch the pattern outside steps_apply (between edit_begin and publish); what is shown = view + queued edits (steps_preview), property-tested equal to the apply"
    - "hold-to-lock: a key toggles at release only if no encoder turned during the hold"
    - "knob reach = the sequencer's clamp, computed in samples (ms10_reaching): no dead travel"

key-files:
  created: [app/npiq/steps.c, app/npiq/steps.h, tests/test_steps.c, app/npiq/tests/steps.txt, app/npiq/tests/steps_demo.txt, .paul/phases/03-relogio-sequenciador-e-kit/03-04-EVIDENCE.md]
  modified: [app/npiq/app.c, app/npiq/live.c, app/npiq/live.h, app/npiq/units/ui_unit.c, ui/stage.c, ui/stage.h, ui/strings.h, tests/check_app_sim.py, Makefile, docs/CONTROLS.md, docs/APP.md, docs/UI.md, CHANGELOG.md]

key-decisions:
  - "D-boot: boots in STEPS; D-inst: SEL + ALGORITHM picks the KIT instrument; D-knobs: KNOB 1 lock, KNOB 2 chance, KNOB 3-4 blank; D-led: bright/mid/dim (confirmed by Carlos)"
  - "D-hold: toggle at release; D-lockoff: a step off loses its lock (confirmed)"
  - "On the KIT a held step is 'on' when the focus instrument plays it (what its key shows); the lock still moves every instrument on the step"
  - "RICOCHET flag is per step: adding an instrument in MONO keeps it"

duration: ~1 session
started: 2026-12-13
completed: 2026-12-13
description: "STEPS mode in the app: the keyboard enters, pages and step-locks the pattern in the simulator, with key LEDs and a red held state; core/ untouched"
type: Summary
about: "npiq FW-1"
---

# Phase 3 Plan 04: STEPS mode Summary

**The keyboard writes the pattern: 16 white keys enter steps page by page, a held step takes a time lock (DRAG + lock reaching exactly half a step) and a chance, key LEDs show steps, cursor and beats, red only while a step that is on is held. Host and simulator; `core/` unchanged.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | one session (2026-12-13) |
| Tasks | 3 auto + 1 checkpoint (approved) |
| Files | 6 created, 13 modified |
| Commits | 64d8a1c (apply), 62247d1 (checkpoint approved) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: STEPS mode and pages | Pass | SEQ toggles; KEYS: keys inert, lights off; OCT within the length, clamp on cut; REC alone does nothing |
| AC-2: step entry | Pass | toggle at release; KIT mask; MONO/RICOCHET conversions; hold rules; release-before-press; queue of 32 (33rd refused); edits during PENDING all arrive (`deferred_any 1`, burst) |
| AC-3: key LEDs | Pass | every case in test_leds; preview = apply on 1 000 random sequences; simulator masks and `leds` lines |
| AC-4: per-step lock | Pass | reach exact at 1/32 and 1/4, 60 and 200 BPM, with DRAG; effective lock shown; 17th refused; REC + key clears; chance 0–100; audio proof: only the locked step moves; simulator `kit_dev1 1324` (30 ms) |
| AC-5: red reserved | Pass | red in the 3 held shots only; none with an off step held, REC held, or in any 03-03 shot; ui goldens and reference PNG unchanged |
| AC-6: no regression | Pass | core/ diff empty; goldens d065e8d6 / 8f882216; cost 2 967.4 / 2 980; RAM code 17 304 B / 26; sizeof 12 392; app RAM +2.8 KiB documented |
| AC-7: Carlos plays it | Pass | approved at the checkpoint (`make demo-steps`) |

## Accomplishments

- `app/npiq/steps.c`: a pure STEPS model (no platform, no allocation, no string) with a bounded queue applied only at the handover, tested by `tests/test_steps.c` (149 checks, gcc/clang/ASan).
- A proof on the engine's audio and the sequencer's events that a per-step lock moves its step alone, by DRAG + lock.
- The lock knob's reach equals the sequencer's clamp to the sample, so no detent is dead and KNOB 1 shows what plays.
- 11 mutations, all caught; one survived until a PENDING burst was added to `steps.txt` (now caught).

## Verification Results

`make test` 0 (test_steps 149/0 both compilers; simulator stage/audio/controls/steps; checks png/audio/controls/steps), `make sanitize` 0, `make target` 0 (12 392), `make cost` 0 (2 967.4 / 2 980), `make app-device` 0 (not installed), `make demo-steps` 0. Detail: 03-04-EVIDENCE.md.

## Deviations from Plan

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 4 | lock reach rounding (D1), PENDING path untested (D11), stale red value on hold (D9), demo script RICOCHET hat (script only) |
| Interpretations | 6 | D2 held-on = focus instrument; D3 lock 0 removed; D4 fresh step clean / flag kept; D5 runtime keymap check; D7 1 324 vs 1 323 ± 1; D8 dot at the reach |
| Scope additions | 3 | extra host words (D6), `demo-steps` + `steps_demo.txt` (D12), `deferred` counter (D11) |
| Other | 1 | D13 glow 1 for dim (buttons one step dimmer than 03-03) |

**Total impact:** essential fixes and test strengthening; no scope creep, no `core/` change. Full table in 03-04-EVIDENCE.md.

### Deferred Items

- From the audit (unchanged): pattern lost at power-off (save, phase 7); platform-reserved key combos vs STEPS checked before install (03-06 [M0]); breathing LEDs and LAYER legends (phase 7); velocity per step (03-05).
- Mid and dim key levels look the same in the simulator's `leds` line (`+`); told apart by `ledmid`/`leddim` and test_leds; the real levels are a device check (03-06 [M0]).

## Skill audit

`core/` untouched: /dsp-implementer and /rt-safety-reviewer (required only on a `core/` change) not triggered; `git diff --stat core/` empty. No gap.

## Next Phase Readiness

**Ready:**
- The edit queue + preview pattern for 03-05's KEYS mode and real-time recording (nearest step + time lock reuse `steps_apply`'s lock path and its exact reach).
- `live_lane_page` for any page view; `ui_stage.held` and `UI_KNOB_BLANK` for other held states.

**Concerns:**
- App RAM +2.8 KiB (`shown_pat`); fine in the packed layout, revisit if RAM gets tight.
- CPU margin still zero (2 967 / 2 980), unchanged; calibrated at M0.

**Blockers:** None for 03-05. 03-06 and 02-05 wait for Carlos to open M0.

---
*Phase: 03-relogio-sequenciador-e-kit, Plan: 04*
*Completed: 2026-12-13*
