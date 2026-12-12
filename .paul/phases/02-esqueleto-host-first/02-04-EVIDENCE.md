# 02-04 Evidence — the npiq app on fm1-base

All runs on 2026-12-12, WSL2, from `make clean`.

- **No device was touched.** No fm1-base device tool ran, and the `.fwsc` was built, not installed.
- **fm1-base is unchanged:** `git -C platform/fm1-base status --short` prints nothing.

## Final run

| Command | Exit | Key lines |
|---|---|---|
| `make test` | 0 | test_core 69/0 and test_ui 84/0 on gcc and clang; audio golden `d065e8d6…` and ui goldens unchanged; then `make app-test` (below) |
| `make sanitize` | 0 | 69/0 and 84/0 on both compilers |
| `make target` | 0 | core/ and ui/ symbol checks ok |
| `make cost` | 0 | 206 cycles/frame (unchanged) |
| `make app-device` | 0 | the six fm1-base checks pass (below); `npiq.fwsc` 616 895 B, identity `FM-1_479700`, **not installed** |

## `make app-test` (host simulator)

| AC | Check | Result |
|---|---|---|
| AC-2 | `audio.txt`: `master 4096`, 10 s WAV. `check_app_sim.py audio` | **441 088 frames (10.00 s) equal** to `npiq_render`'s output, converted the way the simulator does (16 bit). Offset: block 7, the blocks rendered during boot and the 40 ms `master` step. 882 079 non-zero samples |
| AC-2 | the simulator's WAV tap | `host/plat_host.c` after `app_render`, before nothing else: `(int16_t)((s / 8388608.0f) * 32767.0f)`. The renderer gets `APP_GAIN(4096)` = 4096 |
| AC-3 | `stage.txt`: shot after boot. `check_app_sim.py png` | **pixel-identical (RGB565)** to `ui_render --scene basic` |
| AC-3 | at most two bands per frame | `expect bands_max 2` ok; `expect dirty 0` ok; 6 blits for the boot screen |
| AC-4 | `controls.txt` (15 expect lines) | all ok: SELECT 20 detents → DRAG 20; edit column 0, then −1 after 900 ms; K1 −5 → 15; K2 3 → JITTER 3; PRESET 7, ALGO 12; SEL+SELECT → focus 1 |
| AC-4 | `check_app_sim.py controls` | KIT dots at +14 px with DRAG 20 at ±25 ms; big value in KNOB 1's column, then back to its label; focus bar only on the FM LANE |
| AC-1 | `check_store_map.py --app-h` | app.h ok: 3 objects in the map's order and offsets; swapped offsets → FAIL |

Negative checks:
- A wrong `expect drag 21` → `FAIL expect drag == 21, got 20`, exit 1.
- Audio compared against a seed-7 render → FAIL (no block offset matches).

## Device build (`build.py app/npiq`)

| Check | Result |
|---|---|
| `.ram_text` | 1 048 insns, no calls |
| app RAM code (`.app_ram`) | 632 B, 4 functions, all calling only RAM code |
| 64-bit multiply inlined beside a load | none |
| soft-double routines | none |
| image and SRAM | image 80 744 B; SRAM 61 736 B of 475 136 (RAM code 4 040 B, .data + .bss 26 116 B, pool 31 572 B); 413 400 B free, 8 192 kept spare |
| register access | felucca-bsp only |
| hashes | `npiq.fwsc` `f75a977b…`, `npiq.elf` `f640b26e…` |

The pool's 31 572 B include the canvas: 240 × 48 × 2 = 23 040 B. The STAGE band is drawn into it, with no buffer
of npiq's own.

## Deviations

| # | What | Why |
|---|---|---|
| D1 | `ui_band.px` is now a pointer to caller storage (ui/target.h, tests, ui_render) | To draw into fm1-base's canvas and stay within `NPIQ_RAM_CANVAS`, with no second 19 200 B buffer. Goldens unchanged |
| D2 | The app swaps each pixel's bytes before `lcd_blit` | fm1-base's `lcd_blit` (device/lcd.c) sends memory as is. 02-03's docs/UI.md had named `fm1_lcd_blit` (which swaps); corrected |
| D3 | `NPIQ_INLINE` (always_inline) for the RNG helpers, besides `NPIQ_HOT` | A RAM-section helper called from `npiq_init` (flash) failed to link ("relocation truncated to fit"); fm1-base's rule: helpers that RAM code uses are always_inline |
| D4 | `stack_check` off | In the pinned fm1-base it needs an `ir` pass to emit `*.opt.ll`; deferred to the device measurement (02-05 [M0]) |
| D5 | `ui/stage.c`'s `clampi` renamed `stage_clamp`; `host/ui_fixtures.c` without `string.h` | One unit holds all of ui/; the target toolchain's libc headers aren't relied on |
| D6 | `check_store_map.py --app-h` added | The plan asked for a check that app.h equals the map |
| D7 | `words.tsv` with a provisional URL | fm1-base's build requires the screen-reader words file and its URL line; the URL is not published yet |
| D8 | Audio compared at 16 bits, after a block offset | The simulator records 16-bit and starts recording after boot (allowed by the plan's boundary) |
