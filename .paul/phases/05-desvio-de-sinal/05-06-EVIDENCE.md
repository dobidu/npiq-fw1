# 05-06 EVIDENCE — wear visual, CLEAN SCREEN, strobe meter and guard

Date: 2026-12-23. Branch `phase-1-recon`. Task commits: b5d6b24 (Task 1), 62048b0 (Task 2), Task 3 (this file).

## Runs (all rc=0)

| Command | Result |
|---|---|
| `make test` (gcc and clang) | every test binary 0 failed; `test_wear_ui` 817 checks; `test_strobe` 18 checks; "AC-15 wear sweep ok (gcc/clang): 30 scenes"; "ui golden ok: 30 scenes"; gcc and clang agree (d065e8d6, fm aeb52a04, cloud 981c5389) |
| `make sanitize` | rc=0, including `test_wear_ui`, `test_strobe` and `ui_render --scene stage-wear100 --sweep --visible 15` |
| `make target` | rc=0, `ui/wear.c` builds for pi32v2 |
| `make cost` | rc=0; the whole render ×2 still 7 963.2 cycles/frame (nothing in core/ changed) |
| `make ui-rules` | "ui rules ok": strings only in strings.h, no libc headers, no full-screen buffer |
| `make app-test` | "simulator scripts ok: … signal wear_ui"; "wear_ui ok: no red; CLEAN SCREEN = WEAR 0; at WEAR 100 the measure identical, 3389 data px worn" |
| `make demo-app` | 17 shots `build/demo-app/wear-ui-{stage,time,pitch,signal}-{0,40,70,100}.png` + `wear-ui-stage-100-clean.png` |
| `make app-device` | built, NOT installed; `.app_ram` 44 928 B; image 237 680 B |
| `unshare -rn make emu-smoke` | pass (a hint): screen 7 colours, audio correlation 1.0000 with the host render |

## Goldens

- Audio unchanged: core d065e8d6, kit 8f882216, fm_beat 0e87274d, cloud_beat 4ce52326, cloud_demo 03313963,
  pitch_beat 66e60cb9, sound_beat f9cbb208, mix_beat 2010241f, wear_beat 605a4d60, fx_beat c14492f1, fm aeb52a04,
  cloud 981c5389, pump_beat a77518bb. `git diff c4c33ef -- core/` is empty.
- UI: `make golden-ui GOLDEN_UPDATE=1 REASON="05-06 wear visual scenes (6 appended; 24 unchanged)"`,
  ui 75204950a10261d8 → 886a1c96816b9065. The diff of `ui.sha256` adds 6 lines and changes none.
  `stage-clean` hash = `basic` hash (b22d14fd…).

## AC-15 sweep (`ui_render --sweep`)

All 30 scenes × WEAR 33/50/66/83/100 × tick 0..15 (80 renders each). For every scene:
- the measure is identical (any pixel outside the data set and not black, text boxes, x < 44, bands 0 and 5);
- there is no new red;
- CLEAN SCREEN at WEAR 100 equals WEAR 0.

Share of the data changed at WEAR 100, tick 5:

| Scene | % of data px changed |
|---|---|
| basic / stage-wear100 | 67.9 (the gate is ≥ 15 %) |
| states | 68.8 |
| pitch-fm | 66.2 |
| sound-fm | 55.9 |
| time2-kit | 72.8 |
| signal-p1-wear | 59.5 |

Text boxes per band: at most 14, in SIGNAL page 2. Every other scene has 6 or fewer.

## AC-19 (wear_ui.txt, playing 4 s at each WEAR)

| Screen | WEAR 0 | WEAR 50 | WEAR 100 | Band luminance at WEAR 100 (lum1..4, of 10 000) |
|---|---|---|---|---|
| STAGE | flash_max 0 | 0 | 0 | 829, 72, 135, 127 |
| TIME p1 | 0 | 0 | 0 | 326, 129, 141, 96 |
| PITCH p1 (FM) | 0 | 0 | 0 | 154, 259, 98, 87 |
| SIGNAL p1 (FM) | 0 | 0 | 0 | 212, 123, 171, 584 |

- Across the whole run: `bands_max` 2, `strobe_held` 0, `strobe_forced` 0, `wear_skipped` 0.
- An edit at WEAR 100 (KNOB 1 turned while playing) is drawn in the next frame (`dirty0` 0 after 40 ms).
- The animation steps 4 ticks a second (`wear_since` 4 over 1 s). With CLEAN SCREEN on it steps 0.
- **Reading.** The bands sit at 0–8.3 % luminance (mostly black screens), so a 10 % change of a 2-band mean is out
  of reach even at WEAR 100. The guard never had to hold anything in the app. The meter and the guard are proven by
  `test_strobe`:
  - steady: 0 changes;
  - 2 / 4 / 8 changes a second are counted as 2 / 4 / 8;
  - with the guard: 2 → 2, and 4 and 8 → 3, held, every hold under 1 s;
  - a two-band run counts one band's swings; a one-band region does not exist;
  - a 9 % wobble counts nothing;
  - the first screen is no change.
- The in-app probe `lum0..5` shows that the meter reads real bands.

## Cost (stated, not gated)

**Host** (`ui_render --bench 1000`, gcc -O2): the pass at WEAR 100 on each scene's busiest band, and the meter.

| Scene | Pass | Meter |
|---|---|---|
| basic | 6.3 µs | 5.9 µs |
| time-kit | 16.9 µs | 5.5 µs |
| time2-kit | 15.3 µs | 5.5 µs |
| pitch-fm | 11.3 µs | 5.6 µs |
| sound-fm | 12.0 µs | 5.5 µs |
| signal-p1-wear | 14.5 µs | 5.5 µs |
| signal-p2 | 14.5 µs | 5.6 µs |

The first version (no row skip, the trail searched per pixel) took about 29 µs everywhere. Its rewrite gives
identical pixels (the 30 hashes and the sweep are unchanged).

**Target estimate.** This is a static count from `objdump -d -mcpu=r3 build/target/ui/wear.o`, at 1 instruction a
cycle and then the project's ×2 uncertainty:
- **Per pixel:** classifying a black pixel takes about 10 instructions, a data pixel about 20. The layer loop takes
  17 a pixel and the write loop about 20 a pixel. Rows with no data stop after the classifying pass.
- **Data rows per band** (measured from the goldens): basic 7, pitch-fm 13–21, signal-p1 27–36, time-kit 36 (the
  cursor spans the band).
- **Pass:** a row with data costs about 11 300 instructions, a row without about 2 200. A worst band (40 data rows)
  is about 0.45 M instructions, about 0.90 M cycles with the ×2: 2.5 ms at 360 MHz. A basic lane band is about 0.15 M
  instructions, 0.30 M cycles with the ×2 (0.8 ms).
- **Meter:** 15 instructions a pixel, 0.14 M a band, 0.29 M cycles with the ×2 (0.8 ms).

**In 05-05's render ×2 table** (cycles per audio frame; 44 117.6 frames/s; a frame has 8 160 cycles):

| Line | cycles/frame |
|---|---|
| the whole instrument render ×2 (unchanged) | 7 963.2 against 4 496 (177 %) |
| UI: the wear tick at WEAR ≥ 66, sustained (16 band passes + meters a second, worst bands) | ≈ 432 |
| UI: the worst frame continued (2 worn bands drawn every 33 ms: 2 passes + 2 meters, worst bands) | ≈ 1 619 |
| what is left of a frame beside the render ×2 | 8 160 − 7 963.2 = 196.8 |

Band drawing itself (`ui_stage_band`) and the 12.8 ms DMA blit are not counted here, as in 05-05. The UI cost was
never in the render's budget. Against the ×2 render estimate it does not fit. **M0 decides**, with the render ×2
line; this is added to STATE Deferred. CLEAN SCREEN removes the pass and the tick, and the meter stays.

## Sizes

- `sizeof(npiq_engine)` on the target: 24 456 (unchanged). `.app_ram`: 44 928 B (unchanged).
- `.data+.bss`: 118 844 → 119 452 B (+608: the meter's 15 regions × 8 change times and the `ui` fields).
  `ui_stage` + 3 B.
- `ui_band`: 16 → 180 B (`wrect[20][4]` int16 + 2 bytes). It lives on `draw_band`'s stack, not in `.bss`.
- **Stack** (from `objdump` of `npiq.elf`; stack_check is still deferred):
  - `draw_band`'s frame is now `sp += -200` plus 12 saved registers. Before it was about 36 + 48, from the old 16 B
    `ui_band`.
  - `ui_wear_band` is `sp += -508` plus 13 saved registers (two 240-byte rows).
  - The pass runs after the band renderers return, so it does not stack on them. The deepest new chain is
    `app_frame` (40 + 52) → `draw_band` (200 + 48) → `ui_stage_band` (76 + 52) → `ui_wear_band` (508 + 52),
    about 1 028 B.

## Deviations (auto-fixed or by measurement)

1. **The AC-15 sweep's home.** It is in `host/ui_render --sweep` (the scene builders live there), run by
   `make test` on all 30 scenes. `tests/test_wear_ui.c` holds the unit tests: palette, stages, protected pixels,
   text boxes, unknown colours, the box limit, luminance.
2. **`UI_WEAR_RECTS` is 20, not 16.** SIGNAL page 2 records 14 boxes in one band, and the audit asks for ≥ 4
   spare. The sweep now fails a scene that leaves fewer.
3. **The strobe API.** It is `strobe_note(band, lum)` plus `strobe_frame(ms)`, which evaluates the regions once a
   frame, so two bands drawn in one frame are one change, not two. `strobe_count` was added for the tests. The plan
   had `strobe_note(..., frame)`.
4. **The pass's structure.** The ripple and rotation build one data layer per row. One right-to-left write then puts
   data or knock-out, else ghost, else trail. This matches the plan's order (ripple, rotation, ghost, trail,
   dither) and reads only the band as drawn.
5. **Optimization in Task 3:**
   - rows with no data are skipped;
   - the black pixel is tested first;
   - the trail is found in the same reverse pass.

   The pixels are identical.
6. **AC-18 on the wear scenes.** `check_stage_png.py` checks that every LANE is labelled and has its data inside its
   band (position, the redundant cue), that no text box changed (AC-14 as on WEAR 0), and that there is no red. The
   four dot states' *shapes* at WEAR ≥ 66 are not asserted: the knock-out and ripple change them by design.
   CLEAN SCREEN is the way out. **For the checkpoint.**
7. **Extra probes and tools.** The probes `wear_snap` / `wear_since`, `flash_reset`, `lum0..5` and `dirty0`, and
   `ui_render --bench N`.
8. **PITCH in `wear_ui.txt`** runs with focus FM (the KIT has no pitch: an empty screen).
9. **`flash_max` is 0 everywhere in the app.** This is reported, not hidden: the screens are too dark for the 10 %
   step (see AC-19).

## For the checkpoint

- **Images:**
  - `tests/golden/ui/{stage-wear50,stage-wear100,time-wear100,pitch-wear100,signal-p1-wear100,stage-clean}.png`;
  - `build/demo-app/wear-ui-*.png`.
- **Track-coloured marks** that wear because they are data by colour: the STAGE / TIME step cursor (the lane's
  colour; in time-kit it spans the band), the FM algorithm's focus outline, the SOUND envelopes, the DRIFT depth
  bars. Compare `wear-ui-time-0.png` with `wear-ui-time-100.png`.
- **Cost:** about 432 cycles/frame sustained and about 1 619 for the worst frame, against the 196.8 left beside the
  render ×2. M0 decides.
- **/impeccable:** not run (optional skill).
