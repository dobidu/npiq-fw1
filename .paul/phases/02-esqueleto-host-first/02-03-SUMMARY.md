---
phase: 02-esqueleto-host-first
plan: 03
subsystem: ui
tags: [band-renderer, bitmap-font, golden-png, pixel-checks]
requires:
  - phase: 02-esqueleto-host-first (02-01, 02-02)
    provides: Makefile harness, golden protection, symbol check, canvas budget 23 040 B
provides:
  - ui/ band renderer (240 x 40 RGB565, lcd_blit format), primitives, palette, strings.h
  - the npiq font (ui/font/*.txt -> ui/font_npiq.h, make font)
  - static STAGE (ui/stage.c) and five reference PNGs in tests/golden/ui
  - tests/test_ui.c and tests/check_stage_png.py (AC-13, AC-14, AC-18, reserved red)
affects: [02-04 (blit bands on the device and in fm1-base's simulator), phase 3 (fill the STAGE view model from the sequencer), phases 5 and 7 (WEAR on screen, other screens)]
key-files:
  created: [ui/target.h, ui/palette.h, ui/strings.h, ui/strings.c, ui/draw.h, ui/draw.c, ui/font.h, ui/font.c, ui/font_npiq.h, ui/font/label.txt, ui/font/digits.txt, ui/stage.h, ui/stage.c, tools/font/gen_font.py, host/png.c, host/png.h, host/ui_fixtures.c, host/ui_fixtures.h, host/ui_render.c, tests/test_ui.c, tests/check_stage_png.py, tests/golden/ui/*.png, tests/golden/ui/ui.sha256, docs/UI.md]
  modified: [Makefile, tests/golden/README.md]
key-decisions:
  - "Text opaque, white on black (21:1); unlit pictograms never text"
  - "Point states: disc, half-filled ring, ring, dotted ring (mute)"
  - "Out-of-focus LANES: same LENS, data at 40 %, no wire; LENS text in the focus LANE's lower-left corner"
  - "Big digits advance 15 so -999 fits a 60 px knob column"
duration: ~2h, 2026-12-12
completed: 2026-12-12T20:30:00-03:00
description: "Band renderer, the npiq font and a static STAGE rendered to reference PNGs; AC-13, AC-14, AC-18 proven from pixels; approved by Carlos"
type: Summary
about: "npiq FW-1"
---

# Phase 2 Plan 03: band renderer, npiq font, static STAGE — Summary

**`ui/` draws the screen one band at a time in 19 200 B, the same on host and target. The npiq font exists, with
its rotation pairs tested. The STAGE renders to five reference PNGs, which gcc and clang produce byte-identical.
AC-13, AC-14 and AC-18 are measured from the pixels by an independent reader. Carlos approved the look on
2026-12-12.**

## Acceptance Criteria Results

| Criterion | Status | Notes |
|---|---|---|
| AC-1: pure, bounded band renderer | Pass | stdint only; no malloc/stdio/libm/writable global (host and JieLi nm); guard words at INT_MIN…INT_MAX; band seams exact; ASan/UBSan clean |
| AC-2: npiq font | Pass | regeneration checked; x-height 8, label 12, digits 24; b/q d/p n/u exact; strings covered; "bidu"→"npiq" exact except the i's dot (D1) |
| AC-3: STAGE reference PNGs | Pass | 5 scenes, gcc = clang = golden; protected `make golden-ui`; independent decoder; red only in `rec` |
| AC-4: AC-13 | Pass | ZERO-LINE found at row 60; kick +0 px, snare +14 px; LENS text in the corner |
| AC-5: AC-14 | Pass | worst contrast 21:1 measured on pixels over 66 texts; no clipped text; edited value 24 px |
| AC-6: AC-18 | Pass | four point states, four grey masks; LANES labelled at fixed rows |
| Checkpoint | Approved | Carlos, 2026-12-12 ("Ok, proceed") |

## Numbers

- `ui/` on target: 6 221 B (font 1 220 B).
- Band: 19 200 B of the 23 040 B canvas budget.
- Tests: test_ui has 84 checks; with test_core's 69, that is 153 per compiler.

## Deviations

| # | What | Impact |
|---|---|---|
| D1 | The i's dot is the one non-exact letter in "bidu"→"npiq" | The opening animation moves the dot; documented in docs/UI.md |
| D2 | `host/ui_fixtures.c` added | Shared by tests and renderer |
| D3 | `ui/strings.c`, with the table as char arrays | Under PIE, a pointer table would be writable data |
| D4 | Opaque text | Contrast can be measured from pixels |
| D5 | Inputs clamped to ±32 767 | UBSan found an int overflow in the first run; fixed |
| D6 | Section sizes via `objdump -h` | The JieLi toolchain has no `size` |

## Skill audit

| Expected | Invoked | Notes |
|---|---|---|
| /plugin-test-harness (required, phase 2) | ✓ (procedure applied, as in 02-01) | golden, properties, sanitizers, gcc/clang agreement |
| /impeccable, /dataviz (optional) | ○ | Carlos reviewed the PNGs at the checkpoint instead; no gap |

## Deferred

- Cycle cost of drawing a band (two bands per 33 ms): estimate in 02-04, measure in 02-05 [M0].
- The look on the real panel (colour, gamma, the slower newer panel): 02-05 [M0].
- Comparison with fm1-base's simulator `shot`: 02-04.
