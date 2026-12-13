# ui/ — screen drawing

`ui/` draws the screen in pure C99 with no SDK, no libc beyond `stdint.h`, and no full-screen buffer (HANDOFF 5.5.8).
The same code runs on the host, where it writes PNGs, and on the FM-1 (02-04).

## The band

A screen is six bands of 240 × 40 px. `ui_stage_band(model, band, &out)` redraws one band from state into a
caller-owned `ui_band`, whose `px` points at 9 600 pixels (19 200 B) of row-major native RGB565 that the caller
provides (on the device, fm1-base's canvas: no second buffer). felucca-bsp's `fm1_lcd_blit` takes that format;
fm1-base's own `lcd_blit` (device/lcd.c), which the app uses, sends the bytes as they are, so the app swaps each
pixel's bytes in place (the panel's big-endian order) just before the blit (app/npiq/app.c, `draw_band`). One band fits in the
canvas budget `NPIQ_RAM_CANVAS` (23 040 B, docs/BUDGETS.md).

- Every primitive clips to the band, and inputs are clamped to ±32 767. Lines are Bresenham over the whole line,
  so a shape that crosses bands comes out pixel-identical.
- Integer arithmetic only, so host and target write the same pixels.
- On the target, `ui/` is about 6.2 KB of code and tables (`make target` prints the sizes).

| Band | y | Content |
|---|---|---|
| 0 | 0–39 | knobs: four 60 px columns, KNOB 1–4 |
| 1–4 | 40–199 | LANES: KIT, FM, CLOUD, TAPE, always in this order |
| 5 | 200–239 | status: BPM, pictograms at fixed x |

## LANE

- **Text:** the label sits at x 4. In the LANE in focus, the LENS scale (`±25ms`) sits under it, in the
  lower-left corner, with a 2 px focus bar at x 0.
- **Steps:** they start at x 48, 12 px each (16 per page). A dot is centred in its step column, shifted
  horizontally by its real DEVIATION, clamped to ±2 px so it stays in its column.
- **Grid:** the ZERO-LINE is row 20 of the band (1 px, grid grey), with a ruler tick at each beat (steps 1, 5, 9,
  13).
- **LENS:** `px = round_half_away(dev_tenths × 18 / lens_tenths)`, clamped to ±18. Late (positive) is below.
  20 ms at ±25 ms gives 14 px (AC-13).
- **Focus LANE:** full colour, plus a 1 px wire from the ZERO-LINE to each dot.
- **Other LANES:** data at 40 % brightness on the same LENS, with no wire. Text, grid and ZERO-LINE are never
  dimmed.
- **Point states** are 7 × 7 masks with four shapes, so they read without colour (AC-18):

  | State | Shape |
  |---|---|
  | full | disc |
  | half | ring, lower half filled |
  | hollow (low chance) | ring |
  | mute | dotted ring |

- **JITTER** is a dithered halo. **RICOCHET** is a row of shrinking squares after the dot.
- **Cursor** (03-03): a 1 px line in the LANE's colour at the left edge of the step last played (`ui_lane.cursor`:
  0 none, k + 1 column k), under the dots. The KIT draws several dots on one column, one per instrument.

## TIME, page 1 (03-06)

ENV opens TIME (HANDOFF 5.5.4) for the focus TRACK. The same six bands, the same LANE drawing; `ui_stage.screen`
= `UI_SCREEN_TIME` and four `band_*` fields per LANE band say what each band holds (`app/npiq/live.c`, `live_time`):

| Focus | Band 1 | Band 2 | Band 3 | Band 4 | Focus band |
|---|---|---|---|---|---|
| KIT | kick | snare | hats (closed + open) | rest (clap, low tom, high tom, click) | the focus instrument's group |
| FM / CLOUD / TAPE | steps 1–16 | 17–32 | 33–48 | 49–64 | the playhead's page |

- **KIT:** every band shows the same 16-step page (the playhead's, or STEPS' page in STEPS), with only its group's
  dots; the cursor is in every band. Labels: `kick`, `snare`, `hats`, `rest`.
- **FM / CLOUD / TAPE:** band k is page k, labelled with its first step (`1`, `17`, `33`, `49`, digits in the label
  font). The cursor is only on the playhead's page. In STEPS the focus band is STEPS' page.
- **The length:** the ruler stops at the TRACK's last step (`band_steps`); a page wholly past the length shows the
  ZERO-LINE only. Its label stays white: text is never dimmed (HANDOFF 5.5.2), so the empty band is the cue.
- **The focus band** is drawn as the STAGE's focus LANE (full colour, wires, the LENS text and the focus bar); the
  others at 40 %.
- **Dots** follow the STAGE's rule, which now also counts the instrument: the halo is min(100, TRACK + instrument
  JITTER) % of half a step; the state is the chance the hit sounds, the step's probability × the instrument's (off
  the KIT: the TRACK's) chance. At the defaults the STAGE is pixel-identical to 03-05 (its references unchanged).
- **KNOB 4's value** (rico's bounce count) has no unit: `edit_unit = UI_KNOB_BLANK` leaves the unit row empty.

## Colours and contrast

The colours are HANDOFF 5.5.2's, in `ui/palette.h`:

| Use | Hex |
|---|---|
| KIT | `#FF7A00` |
| FM | `#00E5FF` |
| CLOUD | `#FF2BD6` |
| TAPE | `#C6FF00` |
| text | `#FFFFFF` |
| grid | `#3A3A3A` |
| red (reserved) | `#FF2A2A` |

- **Red** is used only for recording (rec, TAPE rec) and step lock. `check_stage_png.py` fails if a scene
  without those shows red.
- **Held step** (`ui_stage.held`, plan 03-04): while a step that is on is held in STEPS, KNOB 1–2's columns (label
  or value: drag = its time lock, chance) and the step-lock padlock are red; KNOB 3–4's labels are blank
  (`UI_KNOB_BLANK`). Holding a step that is off, or REC, shows no red. With `held` 0 every pixel is as before (the
  ui goldens and reference PNGs are unchanged). `check_app_sim.py steps` counts red pixels in every shot of
  `steps.txt` and the 03-03 scripts.
- **Contrast:** text is opaque white on black, 21:1 (AC-14 needs ≥ 7:1). The check is measured on the PNG's
  pixels inside each text box.
- **Unlit pictograms** are drawn in grid grey and are never text.

## The npiq font

The font is original work, GPL-3.0-only with the project. Its sources are ASCII art, generated into
`ui/font_npiq.h` with `make font`. `make test` fails if the header is stale.

- **Labels** (`ui/font/label.txt`): 7 × 12 cells, advance 8, x-height 8 (rows 2–9, centred so a turned glyph
  stays on the line). Covers a–z, 0–9, and `. , - + % / :`, space and ± (byte 0xB1, `UI_STR_PM`).
- **Big digits** (`ui/font/digits.txt`): drawn on 7 × 12 and doubled to 14 × 24 with 2 px strokes, advance 15.
  The longest value, `-999`, fits a 60 px knob column.
- **Rotation pairs:** q, p and u are declared as `rot180` of b, d and n, so each pair is the same bitmap turned
  180 degrees and cannot drift apart. A test checks this.
- **The opening:** "bidu" turned 180 degrees is "npiq". b, d and u land exactly on q, p and n. The i keeps its
  stem but its dot lands below, so the opening animation moves the dot. That is the one non-exact letter, by
  design.

All on-screen text comes from `ui/strings.h`, an X-macro table. `make test` fails on a string literal in
`ui/*.c`, and checks that every string's bytes have glyphs.

## Host tools and checks

| Command | What |
|---|---|
| `make test` | `tests/test_ui` (clipping, band seams, font, strings, LENS, AC-14 on every scene), renders the scenes with gcc and clang, compares them with `tests/golden/ui/ui.sha256`, runs `tests/check_stage_png.py` |
| `make sanitize` | `test_ui` under ASan + UBSan |
| `make ui-views` | 3× copies in `build/ui/*-x3.png` |
| `make golden-ui GOLDEN_UPDATE=1 REASON="..."` | replace the reference PNGs (history in `tests/golden/README.md`) |

`host/ui_render --scene NAME --out F.png [--scale N] [--text F.txt]` renders one fixture (`host/ui_fixtures.c`):

| Scene | Shows |
|---|---|
| basic | a plain pattern |
| drag20 | AC-13 |
| states | AC-18 |
| editing | a knob turning |
| rec | the only scene with red |
| time-kit | TIME on the KIT (03-06), from the demo beat: snare in focus at chance 70, hats with JITTER |
| time-fm | TIME on FM: a 20-step pattern, page 2 in focus, pages 3–4 past the length |

`time-kit` and `time-fm` are built from the demo pattern through `live_time`, like `--scene demo`.
`tests/check_stage_png.py` checks them too: no red, text contrast, a label on every band, the LENS text in the
focus band only, and nothing but the ZERO-LINE on the pages past the length.

The PNG writer (`host/png.c`) writes only IHDR, IDAT and IEND, so its bytes depend on the pixels alone.
