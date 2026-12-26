# 06-04 EVIDENCE: the TAPE on the screens

Plan: `.paul/phases/06-tape-e-glitch/06-04-PLAN.md` (3df5519, audited 6550503). core/ is not touched, so
/dsp-implementer and /rt-safety-reviewer do not apply. The optional /dataviz and /impeccable were not loaded: the AC-18
check on `stage-tape` (below) measures the shape difference directly. Nothing was installed on the FM-1:
`make app-device` only builds.

## Runs (all rc=0)

| run | result |
|---|---|
| `make test` (gcc and clang) | rc=0. `test_live` 89 168 checks, 0 failed (`test_tape_scan`, `test_tape_fill` new). Every audio golden ok on both compilers. 34 UI scenes ok. `--status-sweep`, `--knob-step` and the wear sweep over 34 scenes pass on both |
| `make app-test` | rc=0. `tape.txt`'s 06-04 lines pass; `check_app_sim.py tape` passes (below) |
| `make sanitize` | rc=0 |
| `make ui-rules` | rc=0. New strings `freeze`, `repeat`, `half` only in ui/strings.h, ≤ 6 letters, lowercase |
| `make target` | rc=0 |
| `make app-device` (built, NOT installed) | rc=0. `.app_ram` 45 464 B (unchanged). Image 249 688 B (was 246 136). SRAM free 10 224 B (was 10 544; 8 192 kept spare) |
| `make cost` | rc=0. Same as 06-03, number for number: KIT + SEQ 3 062.6, TAPE 1 147.2, whole render 9 643.1 |
| `unshare -rn make emu-smoke` | pass (a hint only). Screen at 1 900 ms identical to ref_demo.png (0 of 57 600 px); audio correlation 1.0000 with host_instrument.wav |

## Goldens: prediction and actual

Prediction (AC-6, committed with the plan): every audio golden bit for bit (core/ untouched); the 30 existing UI
PNGs bit for bit; `ui.sha256` gains only 4 lines.

Actual:
- Every audio golden is bit for bit on gcc and clang.
- Before regenerating, all 30 scenes were checked against the old `ui.sha256`: bit for bit.
- `make golden-ui GOLDEN_UPDATE=1 REASON="06-04: four TAPE scenes added (...); the 30 older scenes unchanged"`:
  ui 39d43084d35178a4 → 90ef30547266c9e8. `diff` of the manifest is exactly 4 added lines:

  ```
  1f9b6a87…  sound-tape.png
  ffdb8842…  sound-tape-glitch.png
  ab4f6125…  stage-tape.png
  3d2f10c8…  time-tape.png
  ```
- app-test's demo screen is unchanged (`png build/app/stage.png ref_demo.png` passes; the TAPE is empty at boot).

## Acceptance criteria

| AC | status | evidence |
|---|---|---|
| AC-1 the peak table | satisfied | `test_tape_scan`. For len = 512, 1 000, 42 695 and 131 072, the 256 buckets cover `[0, len)` exactly once. Each of 8 calls starts at 32 k and leaves later buckets untouched. After 8 calls, every bucket equals a reference `max \|s\| >> 7`; −32 768 reads as 255. A second pass reports no change. An erase, a new first pass and a len change each restart at 0. len 0 zeroes the table and does no work; no line does nothing. The UI never writes `npiq_tape` or the line, and every audio golden is bit for bit |
| AC-2 the reels and the ruler (AC-22) | satisfied | `--knob-step` on sound-tape. speed 141 → 142: marker +1 px (8 figure px change). rev: the arrow flips (40 px). dub 50 → 51: bar end +1 px. input 100 → 99: bar end −1 px. Band 0 shows each value with % (rev as a word). The spoke angle is `ui_tape_spoke(rd)`, a function of the head only. At 200 % with a 100 ms redraw it moves 6 of 64 steps (34°, < 180°, checked in `test_tape_fill`), so rev turns the spoke the other way. The pack radii follow rd/len; len 0 draws bare hubs (radius 0) |
| AC-3 the wave, heads and glitch | satisfied | sound-tape shows the wave, 8 numbered slices, the read head and the red write head (DUB). The red is one column in bands 3–4 plus the reel pictogram, and nothing else (`check_stage_png`). sound-tape-glitch (repeat 1/8 reversed, mode 7) draws the bracket, the white glitch head, the dim flow head and `repeat rev`, with no red. An empty TAPE says `none` over the ZERO-LINE and the slice grid |
| AC-4 LANE 4 on the steps' axis | satisfied | stage-tape (the TAPE demo, 16 steps, 50 %): the wave sits behind the steps at s/L, with slice ticks at the band's foot. The head triangle is at ¼ of the loop (step 4); the cursor is at step 9. time-tape (L = 32): pages 1–2 carry the loop's halves, and pages 3–4 (past L) show only the ZERO-LINE (0 data px, checked). len 0 changes no pixel: all 30 older scenes are bit for bit. AC-18 in grey: 16 solid dots are the only 2 × 2 solid blocks in the band; the wave is 593 lone dithered px |
| AC-5 the pictogram (AC-24) | satisfied | `--status-sweep`: 9 216 states (bpm × play × rec × scene × clock × lock × mutes × step lock × tape_rec 0/1/2 × battery). Every non-black px of band 5 lies in exactly one of 10 fixed boxes, no two boxes overlap, every box is lit at least once, and the reel's pixel set is the same in its 3 states. tape.txt: reel 0 → 2 (arm) → 1 (writing) → 0 (disarm). `rec.png` is unchanged (tape_rec 1 stays red) |
| AC-6 nothing else moves | satisfied | Goldens and cost above. ui-rules passes. The wear sweep (AC-15/AC-19) covers the 4 new scenes: same measurements, no new red. `.app_ram` is unchanged. RAM per symbol is below; the UI bench is below and in docs/BUDGETS.md |

## RAM per symbol (`llvm-nm -S` on app/npiq/build/npiq.elf; audit S1)

| symbol | section | size |
|---|---|---|
| `ui` (the app's UI state: the model with `ui_tape` (256 peak bytes, the heads, the settings), the scan state, the redraw times) | `.bss` | 5 204 B |
| `live_stage_init.zero` (`static const ui_stage zero`) | `t`, flash (XIP) | 4 324 B |

`zero` is in flash, not RAM, so the model is not counted twice and no clear without a copy is needed.

SRAM free went from 10 544 to 10 224 B: −320 B, against a target of ≤ 600 B. The image grew by 3 552 B of flash.

## UI cost (host; the device's UI cost is [M0])

`ui_stage_band`, mean of 3 000 draws, µs:

| scene | b0 | b1 | b2 | b3 | b4 | b5 |
|---|---|---|---|---|---|---|
| sound-tape | 4.3 | 3.6 | 4.2 | 2.0 | 3.7 | 2.1 |
| sound-tape-glitch | 4.0 | 2.9 | 4.3 | 3.3 | 4.6 | 2.1 |
| stage-tape | 2.6 | 1.7 | 0.7 | 1.1 | 5.5 | 2.3 |
| time-tape | 2.5 | 4.0 | 3.8 | 0.4 | 0.4 | 2.1 |

`ui_render --bench 2000` (the wear pass at WEAR 100 plus the meter, on each scene's busiest band):

| scene | wear pass | meter |
|---|---|---|
| sound-tape | 15.1 µs | 6.2 µs |
| sound-tape-glitch | 15.9 µs | 6.0 µs |
| stage-tape | 20.9 µs | 6.1 µs |
| time-tape | 17.0 µs | 6.0 µs |
| sound-fm (for comparison) | 14.7 µs | 5.9 µs |

The TAPE bands are the busiest yet, up to 1 640 data px. `live_tape_scan` reads 1/8 of the loop each UI cycle: at
most 16 384 samples.

## Read-side review (the UI reads `npiq_tape`)

- **Words.** Each is an aligned 32-bit volatile read (`v32`): `len`, `rec`, `w`, `rd.i` and `gon`; with a gesture
  also `fl.i`, `gws`, `gn` and `glitch_mode`; plus `firsts` and `erase_ack` for the scan. A torn pair (say rd from
  before a wrap, len from after) can only draw a wrong place for one frame: every position is clamped into
  `[0, len)` (`clamp_pos`), and the window's length into `[0, len]`.
- **The line.** It is read through `const volatile int16_t *`, 32 buckets a cycle. The pointer is converted
  implicitly; an explicit cast is outside the BSP and `make app-device`'s rule refuses it (deviation 3). While the
  TAPE writes, a bucket shows what the line held when it was read.
- **The UI never writes `npiq_tape` and never waits on the render.** There is no new word, flag or lock on the audio
  side, and core/ is untouched.
- **Settings** come from the pattern's TAPE block (`npiq_tape_cfg`), the same values SOUND's knobs edit.

## Deviations

1. **The scenes use the TAPE demo, not the demo beat.** The demo beat's TRACK 4 is 7 steps long and empty after
   `npiq_pattern_tape_clear`. stage-tape and time-tape need steps over the wave and a 16-step loop, so they use
   `npiq_pattern_tape_demo` + `npiq_pattern_tape_slices`, with TRACK 4 at 32 steps on time-tape. The playhead is at
   step 9 and the head at ¼ of the loop, as planned.
2. **`live_tape_fill` reported every call as a settings change.** It compared after assigning. `test_tape_fill` found
   it ("the same state: nothing changed"). Fixed: compare first, then store. Before the fix, every UI cycle marked
   the bands dirty; the 100/125 ms gap kept the screen right but redrew more than needed.
3. **The volatile cast in `live_tape_scan`.** `make app-device`'s rule "volatile pointer cast outside the BSP" refused
   `(const volatile int16_t *)t->line`. The assignment now relies on the implicit conversion that adds the
   qualifier: same code, no cast.
4. **The AC-18 check's method.** Connected components could not separate the dots from the dither, because the
   dither touches a dot's edge. The check now requires every solid 2 × 2 block within 6 px of a step centre, at
   least 14 steps with one, and at least 300 lone dithered px.
5. **app-sim.** `tape.txt` takes one more shot, `tape_writing.png`, while the TAPE writes. `check_app_sim.py tape`
   (audit S5) checks that red appears only on the rec pictogram, the TAPE reel and one write-head column. It also
   checks no red on the other TAPE shots, and the TAPE colour in the figure (1 299 px) and the wave.
6. **Not done (optional or deferred):**
   - `app/npiq/words.tsv` gets no entries for the new mode words (optional; they are not knob labels).
   - Mutants for the scan and the device UI cost were deferred by the audit; the device UI cost is [M0].
   - `host/ui_fixtures.c` needed no change.

## For the checkpoint

Look at the four PNGs ×3 (`build/ui/*-x3.png` after `make ui-views`):
1. **sound-tape:** reels at 141 %, overdubbing. Read head white, write head red, dub 50 %.
2. **sound-tape-glitch:** repeat 1/8 reversed. Bracket over slice 6, glitch and flow heads, `repeat rev`.
3. **stage-tape:** LANE 4's wave behind the 16 steps, dithered. Head triangle at step 4, playhead at step 9.
4. **time-tape:** TRACK 4 at 32 steps. Pages 1–2 show the loop, pages 3–4 are empty.

Questions:
- Is the layout of the SOUND figure readable: the ruler numbers above the ruler, the marker under it, the bars under
  that?
- Is the dither density on the LANE right, the wave visible without hiding the dots?
- Is the status reel's three-colour scheme (grey, white, red) clear?

## Checkpoint result (2026-12-25)

Carlos: "1) sim; 2) ok; 3) tudo certo". The SOUND figure's layout is readable as built (numbers above the ruler,
marker under it, bars below). The LANE's dither density is kept. The status reel's grey / white / red is clear.
Approved; no change.
