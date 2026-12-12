---
phase: 02-esqueleto-host-first
plan: 02
subsystem: budgets
tags: [cpu-budget, ram-budget, static-analysis, flash-map, persistence-layout]
requires:
  - phase: 02-esqueleto-host-first (02-01)
    provides: core/, make target, the probe, sizeof(npiq_engine)
provides:
  - core/budget.h (the one source of the CPU and RAM numbers; checked against docs/BUDGETS.md by make test)
  - AC-09 ceiling: 60 % = 4 896 cycles/frame at 360 MHz, FELUCCA_UAC_DEEP
  - make cost (static cycle estimate per frame over the linked target objects)
  - RAM layout: packed, 26 KiB free; TAPE 256 KiB = 5.94 s
  - docs/FLASH-MAP.md store map (checked by tools/cost/check_store_map.py)
affects: [02-04 fm1.toml (ram_layout packed, companion, FELUCCA_UAC_DEEP, APP_CANVAS_PX, APP_STORE_MAP), phases 3-5 cost lines, phase 7 persistence]
key-files:
  created: [core/budget.h, docs/BUDGETS.md, docs/FLASH-MAP.md, tools/cost/target_cost.py, tools/cost/test_target_cost.py, tools/cost/check_budget_doc.py, tools/cost/check_store_map.py, .paul/phases/02-esqueleto-host-first/02-02-EVIDENCE.md]
  modified: [tests/test_core.c, tests/sizeof_engine.c, Makefile]
key-decisions:
  - "CPU ceiling 60 % + FELUCCA_UAC_DEEP (Carlos)"
  - "ram_layout = packed (fixed is 11 KiB short at TAPE 256 KiB)"
  - "Projects as plat_file (12 KiB, 8 slots) in the data area; store objects for settings, panel, TUNINGs; nothing at 0xFC000"
duration: ~1.5h, 2026-12-12
completed: 2026-12-12T17:30:00-03:00
description: "CPU ceiling fixed (60 % = 4 896 cycles/frame) and split, RAM layout chosen (packed), static cycle estimator (probe 206 cycles/frame), and a checked flash store map"
type: Summary
about: "npiq FW-1"
---

# Phase 2 Plan 02: CPU and RAM budgets, estimator, store map — Summary

**The numbers later phases must fit now live in `core/budget.h`, and `make test` keeps the docs in step with them.
AC-09's ceiling is 4 896 cycles per frame, and today's probe estimates at 206. RAM fits with the packed layout,
26 KiB to spare. npiq's flash store map has been checked against fm1-base's rules and this unit's dump.**

## Acceptance Criteria Results

| Criterion | Status | Notes |
|---|---|---|
| AC-1: ceiling written and split | Pass | 60 % = 4 896; 13 lines = 4 370 (platform 400, reserve 500), 526 unallocated; doc = header, drift caught |
| AC-2: static estimate from target objects | Pass | `make cost`: 206 cycles/frame (4.2 %; ×2 = 8.4 %); refuses on unknown, indirect or loop; hashes recorded; 8 unit tests |
| AC-3: RAM fits, layout chosen | Pass | packed: 448 512 / 475 136 B; fixed 11 KiB short → packed; engine budget tested on host and target |
| AC-4: store map valid for this unit | Pass | 11 entries, 54 of 73 sectors; PLATFORM and UNIT_0xB36014 rules apart; 10 seeded violations caught |

## What Was Built

| File | Purpose |
|---|---|
| `core/budget.h` | CPU ceiling, split, uncertainty factor; RAM areas and items |
| `docs/BUDGETS.md` | the reasoning, the RAM table and the layout choice, the estimator's method and result, calibration plan [M0] |
| `docs/FLASH-MAP.md` | flash regions, project size estimate, the map, what M0's first install writes |
| `tools/cost/target_cost.py` (+ tests) | static per-frame cycle estimate over `objdump` of the linked target objects |
| `tools/cost/check_budget_doc.py` | the doc's `NPIQ_…` rows must equal budget.h |
| `tools/cost/check_store_map.py` | map rules: platform (hard), unit facts (labelled), npiq's own |
| `Makefile` | `make cost`; `make test` runs the doc, store map and estimator checks |

## For 02-04 (npiq's fm1.toml and app.h)

`ram_layout = "packed"`, `companion = true` (needed for `plat_file`), `FELUCCA_UAC_DEEP=1`,
`APP_CANVAS_PX (240u * 48u)`, `APP_STORE_MAP` from FLASH-MAP.md, no Bluetooth, the audio path as
`PLAT_RAM_CODE`, 360 MHz.

## Deviations

| # | What | Impact |
|---|---|---|
| D1 | Projects as `plat_file`, not store objects | Needs `companion = true`; a project is kept whole and power-cut safe |
| D2 | Budget compile-time checks also in `tests/sizeof_engine.c` | The target compiler checks them too |
| D3 | `make cost` links an ELF | Needed to resolve calls |
| D4 | A third rule set `NPIQ` in the map check | Stricter than the platform; kept apart |

## Deferred / Concerns

- Every cycle figure is a model until calibrated with `C0_TL_CKCNT` on the device (02-05 [M0]).
- `NPIQ_CYC_PLATFORM` (400) is a guess at time fm1-base spends inside the render window.
- Eight project slots and the project format are proposals until phase 7. The map freezes at the first public release.
- RT-02 measured: the three calls per frame cost ~35 of the probe's 206 cycles. Revisit only if a TRACK's loop shows the same.
