---
phase: 05-desvio-de-sinal
plan: 05
subsystem: ui/signal, core/engine scope, app
tags: [signal, scope, residual, pump, fx-layer, lens, zero-line, c99]
requires:
  - phase: 05-desvio-de-sinal
    provides: mix bus (05-01), WEAR (05-02), echo + reverb sends (05-03), PUMP with npiq_engine_pump_hit / _word (05-04)
provides:
  - scope tap in bus_chunk (clean before WEAR, worn after the limiter), decimated by 4 into app-owned int16 rings, on only while SIGNAL page 1 is shown
  - SIGNAL screen page 1 (residual with ZERO-LINE and LENS, PUMP curve, values) and page 2 (PUMP plunger, ms ruler)
  - knob editing of the master WEAR macro, PUMP amount and block, echo and reverb blocks through the edit queue and the handover
  - ALGORITHM = master WEAR macro on every screen
  - FX LAYER: FX held + white key 1 fires the manual PUMP hit on any screen; notes and steps suppressed while FX is down
  - six SIGNAL UI scenes, signal.txt / signal_demo.txt, mutate_scope.py (25 mutants)
affects: [05-06 wear visual + CLEAN SCREEN, 05-07 close, phase 7 LAYER legends and SCENE]
key-files:
  created: [tests/test_scope.c, tests/mutate_scope.py, app/npiq/tests/signal.txt, app/npiq/tests/signal_demo.txt,
            tests/golden/ui/signal-*.png (6)]
  modified: [core/engine.c, core/engine.h, core/npiq.h, app/npiq/app.c, app/npiq/live.c, app/npiq/live.h,
             app/npiq/keys.c, app/npiq/keys.h, app/npiq/steps.c, app/npiq/steps.h, app/npiq/fm1.toml,
             ui/stage.c, ui/stage.h, ui/strings.h, host/ui_render.c, tools/cost/render_cost.py, Makefile,
             tests/check_app_sim.py, tests/test_ui.c, tests/test_live.c, tests/test_keys.c, tests/test_steps.c,
             tests/mutate_fx.py, tests/sizeof_engine.c, tests/golden/ui/ui.sha256, docs/UI.md, docs/CONTROLS.md,
             docs/APP.md, docs/CORE.md, docs/PUMP.md, docs/BUDGETS.md, CHANGELOG.md]
key-decisions:
  - "Checkpoint approved as presented (Carlos 2026-12-22): readability, knob layout, ALGORITHM = master WEAR, FX + white key 1 = PUMP hit, RAM and config"
  - "Residual jump where wow enters (40 % -5.1 dB -> 50 % +5.6 dB, 48-frame wow delay) kept as the honest DEVIATION"
  - "Residual drawn in the focus TRACK's colour (read by position, AC-18)"
  - "Scope API takes an app-owned npiq_scope * (one engine pointer) because the host engine had no room"
patterns-established:
  - "UI reads of render-written rings: index written last (volatile), copy kept only if the index moved by at most one chunk; exact on one core"
  - "A LAYER button (FX like REC): tap < 300 ms opens, hold or with a key is the LAYER; keys suppressed, key-ups still sent"
duration: one session
started: 2026-12-21T20:40:54-03:00
completed: 2026-12-22T14:10:00-03:00
description: "SIGNAL screen: residual (worn - clean) with ZERO-LINE and LENS, PUMP curve and plunger, master WEAR on ALGORITHM, manual PUMP hit on FX held + white key 1; no sound changes"
type: Summary
about: "npiq FW-1"
---

# Phase 5 Plan 05: SIGNAL Screen Summary

**SIGNAL ships on the host: page 1 draws the residual (worn − clean, 192 columns of 4 frames) on the ZERO-LINE with a
held LENS, the live PUMP curve and the values; page 2 draws the PUMP plunger and its ms ruler. Every SIGNAL block is
editable from the knobs, ALGORITHM turns the master WEAR macro everywhere, and FX held + white key 1 fires the manual
PUMP hit. Every audio golden and the 18 old UI scenes unchanged.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | one session (APPLY 20:40 → Task 3 21:32 on 2026-12-21; checkpoint approved 2026-12-22) |
| Tasks | 4 of 4 (3 auto, 1 checkpoint) |
| Commits | da124ce, 0e6104d, 38c6e98 |
| Files | 47 changed, +2 410 / −37 |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: The scope tap changes no sound and costs little | Pass | 13 goldens unchanged; output bit for bit with/without scope at every split; rings equal at every split; carried phase; SCOPE 23.9 ×2 reported; engine 24 456 target (+4 B); `.app_ram` 44 928 of 45 056. API changed: deviation 1 |
| AC-2: SIGNAL page 1 | Pass | residual, ZERO-LINE in GRID, LENS ±100/25/6 % held 1 s, flat at WEAR 0 (scene + test), curve, values, labels ≤ 6; RMS table in EVIDENCE |
| AC-3: SIGNAL page 2 | Pass | `ui_pump_stroke` tested to the pixel at the ends; ruler span as `ui_env_span`; atk/rel labels (deviation 6) |
| AC-4: The app edits the blocks and fires the hit | Pass | signal.txt: every knob both pages and LAYERs, echo ruler ends and seam, ALGORITHM on SIGNAL and STAGE, FX LAYER in STEPS and KEYS, torn-safe copy (0/64/65/300), bands_max 2, ≤ 8 residual redraws a second, band 5 not starved |
| AC-5: Scenes, checks, nothing regresses | Pass | 6 scenes appended, 18 old unchanged; test, sanitize, target, cost, ui-rules, app-test, demo-app, app-device (built, not installed) rc=0; mutate_scope 25/25, 11 older scripts all caught; emu-smoke pass (hint) |

## Accomplishments

- `core/engine.c`: `scope_tap` (XIP, via `NPIQ_FAR` from `bus_chunk`), clean after the FX returns and worn after the
  limiter, same frame indices, saturating int16 with NaN → 0, index written last; one test and no call when off.
- `ui/stage.c`: SIGNAL pages 1–2 with tested helpers (`ui_scope_px`, `ui_scope_lens_for`, `ui_pump_stroke`).
- `app/npiq`: `signal_knob`, `wear_turn`, `fx_button`, `signal_frame` (curve and residual take turns, live marks
  only when bands 1–3 are clean), `live_scope_snap` / `_keep` / `_lens`, the echo ruler (12 sync values then ms).
- Tests: test_scope 73, test_ui 765, new checks in test_live, test_keys, test_steps; `check_app_sim.py signal`.

## Task Commits

| Task | Commit | Type | Description |
|------|--------|------|-------------|
| Task 1: core scope tap | `da124ce` | feat | scope tap, attach/on/index, test_scope |
| Task 2: SIGNAL screen and app wiring | `0e6104d` | feat | ui pages, app knobs, FX LAYER, scenes, sim scripts |
| Task 3: cost, mutants, docs, evidence | `38c6e98` | test | SCOPE cost part, mutate_scope 25/25, docs, EVIDENCE |
| Task 4: checkpoint (Carlos) | — | — | approved as presented, 2026-12-22 |

## Decisions Made

| Decision | Rationale | Impact |
|----------|-----------|--------|
| Knob layout: page 1 wear/pump/echo/reverb (SEL time/fb/tone/return); page 2 depth/attack/hold/rel (SEL key/decay/damp/return) | Draft decision of 05-05 | phase 7 LAYER legends describe this |
| ALGORITHM = master WEAR macro on every screen | One master value; per-TRACK placeholder gone | controls.txt reads the new meaning |
| FX held + white key 1 = manual PUMP hit | AC-12 without an edit page | key LED lit alone while FX is down |
| RAM: engine 24 456 (120 B left), `.app_ram` 44 928 (128 B left), rings 1 036 B from NPIQ_RAM_FREE, `bus_chunk` in `ram_code_allow` | Fits without moving a line | next core/ or RAM-code growth presses |
| Residual jump at the wow entry kept as the honest DEVIATION | The screen shows what the chain does | no clean-tap alignment planned |
| Residual in the focus TRACK's colour | Read by position (AC-18) | — |

## Deviations from Plan

### Summary

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 8 | Size driven and clarity; every AC holds |
| Scope additions | 0 | — |
| Deferred | 1 | D2 min/max decimation (below) |

**Total impact:** structure adjusted to fit the engine; behaviour as specified.

### Auto-fixed Issues

1. Scope API takes an app-owned `npiq_scope *` (on, index, phase, rings): the host engine had 0 B left; attach refuses only NULL.
2. `seed` and `mode` moved into 64-bit alignment holes of `npiq_engine` (goldens unchanged).
3. NaN guard in `scope_tap`.
4. Saturation written as the echo's pattern (`fx_line_q` is file-local and scales by `NPIQ_FX_SCALE`).
5. `live_signal` takes the four blocks as the knobs show them (a pending edit shows before its handover).
6. Page 2 band 4 uses atk / rel and three columns.
7. Live marks kept by `signal_frame`; the copy split into `live_scope_snap` + `live_scope_keep`.
8. 25 mutants instead of 12; the index order itself is covered by the RT review.

### Deferred Items

- D2: per-column min/max (peak) decimation so the residual reads at WEAR 30–60 between hits (the 17 ms window follows
  the hits) — 05-06 with the wear visual, or later.

## Issues Encountered

| Issue | Resolution |
|-------|------------|
| signal.txt label ids off by one; echo ruler start assumed wrong | Ids and start corrected (demo FX block is sync 0 / time 0) |
| ui-rules flagged a quoted word in a comment | Comment reworded |
| make cost: `scope_tap` counted inside `bus_chunk`'s path; stale cost.elf | Fixed at 0 there with its own SCOPE part; rebuilt |
| mutate_scope first run 22/25 | `test_clean_before_wear`, `test_worn_after_limiter`, two-sided saturation: 25/25 |
| mutate_fx anchor stale (fx_run → wear_run adjacency) | Anchor includes the scope tap: 35/35 |

## Verification

`make test`, `sanitize`, `target`, `cost`, `ui-rules`, `app-test`, `demo-app`, `app-device` (built, NOT installed):
rc=0. `unshare -rn make emu-smoke`: pass, correlation 1.0000 (a hint). Detail in 05-05-EVIDENCE.md.

RT review: approved with S3 (RT-01 FAR into XIP from `bus_chunk`, RT-02 torn-safe test exact on one core, RT-03 `on`
read twice a chunk).

Skill audit: all required skills invoked ✓ (/dsp-implementer, /rt-safety-reviewer). Optional /dataviz and /impeccable
not loaded (AC-18 rules applied from the plan).

## Next Phase Readiness

**Ready:**
- The scope rings and SIGNAL screen for the 05-06 wear visual and CLEAN SCREEN (AC-15, AC-19).
- The FX LAYER for the phase 7 LAYER legends.

**Concerns:**
- Engine 120 B left of 24 576 (host exactly full); `.app_ram` 128 B left of 45 056.
- Whole render ×2 7 963.2 against 4 496 (177 %): M0 decides.
- Residual faint at WEAR 30–60 on stills (D2).

**Blockers:** None.

---
*Phase: 05-desvio-de-sinal, Plan: 05*
*Completed: 2026-12-22*
