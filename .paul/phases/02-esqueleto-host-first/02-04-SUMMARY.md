---
phase: 02-esqueleto-host-first
plan: 04
subsystem: app
tags: [fm1-base, simulator, ram-code, integration]
requires:
  - phase: 02-esqueleto-host-first (02-01..02-03)
    provides: core/, ui/, budgets, flash map
provides:
  - app/npiq (fm1.toml, app.h, app.c, wrapper units, simulator scripts)
  - make app-test (in make test), make app-device (build only)
  - tests/check_app_sim.py; check_store_map.py --app-h
  - docs/APP.md, docs/CONTROLS.md
affects: [02-05 [M0] (install app/npiq after hello's round trip; measure cycles, stacks, panel), phase 3 (sequencer feeds the render and the view model)]
key-decisions:
  - "The band draws into fm1-base's canvas; ui_band.px is a pointer"
  - "Audio path = RAM code via NPIQ_HOT; shared helpers always_inline"
  - "npiq dev identity FM-1_479700 (provisional)"
duration: ~2h, 2026-12-12
completed: 2026-12-12T23:00:00-03:00
description: "The npiq app on fm1-base: core/ audio bit-exact and the STAGE pixel-identical in the host simulator, controls driving the view model; the device package builds with all fm1-base checks green, not installed"
type: Summary
about: "npiq FW-1"
---

# Phase 2 Plan 04: the npiq app on fm1-base — Summary

**The skeleton runs on the platform in fm1-base's host simulator:**
- the audio is core/'s render, equal over 10 s;
- the screen is ui/'s STAGE, pixel-identical;
- the panel's controls move the view model.

**The device package builds** with RAM code and fm1-base's checks green, using 61.7 KB of the 464 KiB SRAM. Only
installing remains, and it waits for M0.

## Acceptance Criteria Results

| Criterion | Status | Notes |
|---|---|---|
| AC-1: builds for host and device with 02-02's settings | Pass | packed, companion, UAC deep, canvas 240 × 48, store map checked against app.h; register, ROM, RAM-code and mul64 checks ok |
| AC-2: audio is core/ alone, bit-exact | Pass | 10.00 s equal at the simulator's 16 bits (D8); RAM code 632 B, 4 functions; golden unchanged |
| AC-3: STAGE on the platform's screen | Pass | pixel-identical to ui_render; ≤ 2 bands per frame; no extra buffer (canvas reused, D1) |
| AC-4: control map in the simulator | Pass | 15 expect lines and shot checks; docs/CONTROLS.md says what works now |
| AC-5: limits | Pass | no device contact; submodule clean; no build output tracked; all make targets pass |

## Deviations

D1–D8 in 02-04-EVIDENCE.md. The two that matter later:
- **D2:** fm1-base's `lcd_blit` wants the bytes swapped.
- **D4:** `stack_check` is off, so the stack is measured on the device instead.

## Skill audit

| Expected | Invoked | Notes |
|---|---|---|
| /embedded-systems (required) | ✓ (procedure applied; skill loaded earlier in the session) | RAM code, far calls, canvas reuse, stack check gap recorded |
| /rt-safety-reviewer (required, core/ touched) | ✓ (procedure applied) | The audio path is unchanged except for its section; app_render only calls npiq_render; no shared state with the UI |
| /plugin-test-harness (required) | ✓ | simulator scripts as tests, negative checks |

## Next

- **02-05 [M0]**, blocked until Carlos opens M0:
  - the hello round trip, then install app/npiq;
  - measure the render with `C0_TL_CKCNT`, the stack depth, the panel colours and the band blit time.
- **In the meantime**, phase 3 (clock, sequencer, KIT) can start on the host.
