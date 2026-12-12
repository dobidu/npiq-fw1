# 02-03 Evidence — band renderer, npiq font, static STAGE

All runs on 2026-12-12, WSL2, from `make clean`. Nothing touched the FM-1. The toolchain is the same as in
02-01/02-02.

## Final run

| Command | Exit | Key lines |
|---|---|---|
| `make test` | 0 | test_core 69/0 and test_ui 84/0 on gcc and clang; `stage png ok`; `ui golden ok (gcc): 5 scenes`, same on clang; audio golden `d065e8d6…` unchanged; `font ok`; `ui rules ok` |
| `make sanitize` | 0 | test_core 69/0, test_ui 84/0 under ASan + UBSan + float-cast-overflow, gcc and clang |
| `make target` | 0 | JieLi clang, no warnings; symbol check ok on core/ and ui/; ui/ sizes below |
| `make cost` | 0 | 206 cycles/frame (unchanged: ui/ is not on the audio path) |

## Results by acceptance criterion

| AC | Check | Result |
|---|---|---|
| AC-1 | ui/ includes only stdint (grep rule in `make ui-rules`) | pass |
| AC-1 | no malloc, stdio, libm or writable global in ui/ objects (`check_core_symbols.sh`, host nm and JieLi nm) | pass |
| AC-1 | clipping: every primitive at 19 extreme coordinates (INT_MIN … INT_MAX) on bands 0, 80, 200, with guard words, plus 2 401 lines over int16 extremes | guards intact; ASan/UBSan clean |
| AC-1 | band seams: a diagonal drawn band by band gives 240 px, all on x = y | pass |
| AC-1 | no string literal in ui/*.c; no full-screen buffer | grep rules pass; seeded literal (a comment) caught |
| AC-2 | font regenerated and compared each `make test` | `font ok`; a one-cell edit to label.txt → `FAIL ui/font_npiq.h is stale` |
| AC-2 | x-height of x, n, o = rows 2–9 (8 px); label 12 px; big digits 0–9 ink rows 0–11 → 24 px | pass |
| AC-2 | b/q, d/p, n/u exact 180° rotations, both directions | pass (q, p, u derived in the generator) |
| AC-2 | all 21 strings: every byte has a glyph, length ≤ 7 | pass |
| AC-2 | "bidu" → "npiq": b, d, u → q, p, n exact; i's stem symmetric, dot lands below | pass, with the i dot as the declared exception (deviation D1) |
| AC-3 | 5 scenes; gcc PNG = clang PNG = golden | `ui golden ok` on both |
| AC-3 | golden protected | `make golden-ui` → refusing; with GOLDEN_UPDATE=1 but no REASON → refusing |
| AC-3 | PNG read by an independent reader (Python zlib + struct, CRC checked, 240 × 240 RGB8, filter 0) | pass |
| AC-3 | red only in `rec` | 233 red px in rec, 0 elsewhere; rec.png swapped into basic → `FAIL red` |
| AC-4 (AC-13) | drag20: ZERO-LINE row found from grid pixels = 60; kick +0 px; snare **+14 px** | pass; basic.png in drag20's place → `FAIL AC-13: snare +0.0 px` |
| AC-4 | LENS text in the KIT LANE's lower-left corner | pass |
| AC-4 | integer LENS: 20/25 → 14, −20 → −14, 2.5/10 → ±5 (half away from zero), clamp ±18, INT_MIN/INT_MAX | pass |
| AC-5 (AC-14) | every text box: exactly fg + bg colours in the PNG, contrast measured on pixels | worst **21.00:1** over 66 texts; a faked grey record → FAIL |
| AC-5 | label ink ≤ 12 px, edited value ink ≥ 24 px; exactly one big value in the knob band in `editing` | pass |
| AC-5 | no text clipped by its box, no missing glyph, text never dimmed (fg = white everywhere) | pass on all 5 scenes |
| AC-6 (AC-18) | four point states in grey → four different masks; every LANE labelled at its fixed row | pass |

## Sizes on the target (`objdump -h`)

| Object | Bytes | Of which |
|---|---|---|
| draw.o | 1 852 | text 1 824, rodata 28 |
| font.o | 2 040 | text 820, rodata 1 220 (the font) |
| stage.o | 2 141 | text 2 122 |
| strings.o | 188 | rodata 168 |
| **total** | **6 221** | |

The band is 19 200 B against `NPIQ_RAM_CANVAS` 23 040 B.

## Hashes

- `tests/golden/ui/ui.sha256`:
  - basic `b22d14fd…`
  - drag20 `43d4e7da…`
  - states `098508dc…`
  - editing `7cfb6a03…`
  - rec `32d9ca4c…`
- `ui/font_npiq.h` `4ff1a3bf…`; `tools/font/gen_font.py` `7c18caa2…`.

## Deviations

| # | What | Why |
|---|---|---|
| D1 | "bidu" → "npiq" is exact for b, d, u; the i's dot lands below | No dotted i is its own 180° rotation. The opening animation moves the dot. Test checks the rest, docs/UI.md says so |
| D2 | Fixtures in `host/ui_fixtures.c` (not in the plan's file list) | test_ui and ui_render share them |
| D3 | `ui/strings.c` added; string table is char arrays | A pointer table is relocated data under PIE (nm `d`) and would fail the writable-global rule |
| D4 | Text is opaque (box filled with bg) | Contrast can be measured from pixels; text never melts over data |
| D5 | Inputs clamped to ±32 767 in every primitive | UBSan found an int overflow at `box_x1 = INT_MIN` in the first run; fixed |
| D6 | `make target` reports section sizes with `objdump -h` | The JieLi toolchain has no `size` |
