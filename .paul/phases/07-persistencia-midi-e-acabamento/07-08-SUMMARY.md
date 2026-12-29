---
phase: 07-persistencia-midi-e-acabamento
plan: 08
subsystem: ui
tags: [device, m0, lcd-dma, navigation, setup, save-undo, fm1-emu, mutation]

requires:
  - phase: 07-07
    provides: the npiq 07-07 package installed on the FM-1 at the first device session
provides:
  - the first device session on record (M0 open, AC-01 PASS, 02-05 PASS, M1 by ear)
  - panel fixes M0-UI-01..05 on the host
  - a navigation model walk in make app-test, and make emu-nav (hint)
  - docs/DEVICE-TEST-07-08.md for the next device session
affects: [phase 8, 03-08 B1, the next device session]

tech-stack:
  added: []
  patterns:
    - "canvas_take(): lcd_sync before any write of the shared LCD canvas"
    - "stale probe: every band on the panel equals a fresh paint of the state"
    - "knob toggles set by direction, never XOR per call"

key-files:
  created: [tests/gen_nav_check.py, tests/mutate_m0ui.py, tools/emu/emu_nav.py, docs/DEVICE-TEST-07-08.md,
            app/npiq/tests/save_hold.txt, app/npiq/tests/knob_hold.txt,
            .paul/phases/07-persistencia-midi-e-acabamento/07-08-EVIDENCE.md]
  modified: [app/npiq/app.c, Makefile, HANDOFF.md, docs/APP.md, docs/CONTROLS.md, docs/UI.md, docs/EMULATOR.md,
             docs/M0-CHECKLIST.md, docs/M0-ROUNDTRIP.md, docs/ACCEPTANCE-STATUS.md, CHANGELOG.md]

key-decisions:
  - "M0 opened without the tested Pico key (#8): Carlos"
  - "D1-a: undo only from SAVE held 1 s with no key, cue before release; 300-999 ms nothing"
  - "D2-a: EDIT_HOLD_MS 1500, SAY_MS 2000 (HANDOFF 0.9.2)"
  - "NAV_TAP_MS 600 for HOME and FX (Claude's recommendation in Carlos's absence; to confirm on the unit)"

duration: one day (2026-12-28, plan to unify)
completed: 2026-12-28
description: "First device session recorded; five panel traps (torn band, SETUP toggle, SAVE undo, knob hold, HOME/FX taps) fixed on the host with a navigation walk and emu check"
type: Summary
about: "npiq FW-1"
---

# Phase 7 Plan 08: the first device session and its panel fixes — Summary

**The FM-1's first session is on record (M0 open, AC-01 PASS, npiq installed). Five panel traps it found are fixed on the host: the torn band (lcd DMA), SETUP toggles, SAVE's undo, the knob value hold and the HOME/FX tap window. A model walk and fm1-emu back the navigation.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | 2026-12-28 (one session, Carlos away 2 h mid-APPLY) |
| Tasks | 3 + 1 checkpoint, completed |
| Commits | 3f6a733 (plan, audit), 10b18ce (Task 1), 893abd0 (Tasks 2-3) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: device session on record | Pass | M0-CHECKLIST decision row; AC-01 hashes, 148 sectors head 0, c8d3d829; 02-05 PASS (M0-UI-01); M1 "PASS by ear, B1 to confirm", 03-08 open; no dump, no private path in the tree (history keeps old ones: deviation) |
| AC-2: M0-ROUNDTRIP matches the tools | Pass | step 4 lines fixed; head/kept lines at step 5; "Seen on the unit" sector paragraph |
| AC-3: SETUP toggle by direction | Pass | setup.txt multi-frame turns both ways, midi by direction, OCT+ flips, no change = no flag; mutants caught |
| AC-4: SAVE cannot undo by accident | Pass | save_hold.txt at 250 / 400 / 950 / 1100 / 2500 ms and REC cancel (limits kept a frame away: the simulator sees input every 16 ms, audit S3); cue `undo` before release |
| AC-5: knob value readable | Pass | knob_hold.txt; HANDOFF 0.9.2, APP.md, CONTROLS.md give 1500 / 2000 ms |
| AC-6: nothing else moved | Pass | test gcc/clang, sanitize, cost, ui-rules, app-test, app-device rc 0; core/ platform/ untouched; no golden change; .app_ram 46 064, SRAM free 12 368; all 23 mutation scripts catch every mutant (mutate_m0ui 20/20) |
| AC-7: next device session has a script | Pass | docs/DEVICE-TEST-07-08.md: install (WRITE), 2.1-2.10, B1, M0-UI-02 table, C2-C4, legends; outputs to the private notes |
| AC-8: band reaches the panel whole | Pass (host) | canvas_take() = lcd_sync before draw_band, opening, splash; canvas_raced 0; both removal mutants caught. On the unit: DEVICE-TEST 2.8 |

## Accomplishments

- **M0-UI-05 traced to its cause in code:** fm1-base's `lcd_blit` returns with the DMA still reading the canvas; npiq drew the status band over it. The emulator copies DMA bytes at start, so only reading the code found it.
- **Navigation verified two ways:** a 400-step model walk (screen, page, no stale band after every step) now runs in `make app-test`. `make emu-nav` gave 23 of 23 screens identical between fm1-emu and the simulator, compared in RGB565.
- **The device script is ready.** The 07-08 package is `fa16c89f…`, 616 895 B, not installed.

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| D1-a undo from 1 s with cue | slow tap undid the tempo | HANDOFF 5.5.4 kept in spirit; SAVE_UNDO_MS |
| D2-a 1500 / 2000 ms | 800 ms unreadable on the panel | HANDOFF 0.9.2 |
| NAV_TAP_MS 600 (HOME, FX) | 300–600 ms presses went nowhere; "any length" broke 07-05's peek (AC-17) | must be confirmed on the unit (DEVICE-TEST 2.9, §4) |
| canvas_take before canvas writes | the same pattern as fm1-base gfx.c | any future canvas writer must call it |

## Deviations from Plan

| Type | Count | Impact |
|------|-------|--------|
| Scope additions | 3 | AC-8 (M0-UI-05, Carlos's report mid-APPLY); M0-UI-02 fix (NAV_TAP_MS, page init) beyond "repro script only"; navigation walk + emu-nav (Carlos asked for them) |
| Auto-fixed | 3 | HANDOFF went to 0.9.2, not 0.9.1 (already 0.9.1); mutate_layers' stale HOME pattern; emu key name OCT- → OCTDN |
| Deferred | 4 | audit D1–D4 (M0-UI-02 root cause on the unit, build id in about, undo restores tempo, encoder counts per detent) |

Private Windows paths remain in git history (they were replaced in the tree only). This is recorded in EVIDENCE.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| "Any release navigates" broke legend.txt/help.txt | 600 ms window; peek tests hold 650 ms |
| FX held + ARP opened SIGNAL (tape.txt) | another button under FX counts as use (fx_b0) |
| emu_nav first run 10/23 | key name and RGB565 rounding; 23/23 after |

## Skill audit

No change to `core/` or `platform/`, so no required skill applied. Skill audit: nothing owed.

## Next Phase Readiness

**Ready:**
- the 07-08 package, and the device script for the next session on Windows.

**Concerns:**
- NAV_TAP_MS was decided without Carlos and is not yet checked on the panel.
- B1 (1 min with no cut) is still open, so 03-08 stays open.
- The REC slow-tap rule is unchanged: check it on the unit.

**Blockers:**
- None on the host. The device steps need Carlos and his confirmation for the WRITE.

---
*Phase: 07-persistencia-midi-e-acabamento, Plan: 08*
*Completed: 2026-12-28*
