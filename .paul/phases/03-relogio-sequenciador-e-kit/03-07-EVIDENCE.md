# 03-07 EVIDENCE — TIME page 2, the RICOCHET figure

Skills loaded before Task 1: /dsp-implementer (adapted to C99), /rt-safety-reviewer (report below).

## Task 1 — core/ shares the ball's gaps and reports the last bounce (AC-1)

### What changed

| Where | Change |
|---|---|
| `core/seq/seq.c` | `ball_hit`'s gap loop moved into inline `rico_gaps_fill(grav, bounce, count, gap)` and `rico_gaps_order(dir, gap, n)`, and the keep16 expression into `rico_keep16(decay)`. `ball_hit` calls them, keeping its early return between the two. Exported `npiq_rico_gaps(r, gap)` (clamps, fill, order) and `npiq_rico_keep16(decay)` (clamps) call the same helpers: one copy of the rule |
| `core/seq/seq.h` | declarations, with the onset formula |
| `core/engine.h` / `.c` | `volatile uint8_t rico_k[NPIQ_VOICES + 1]`, `NPIQ_RICO_K_NONE` 0xFF. Set to NONE at init and at the transport's start; written with `ev->bounce` in the event loop (voice = KIT instrument, or 8 + track − 1); a live KIT note sets 0 |
| `tests/test_seq.c` | `test_rico_gaps`: 2 000 random settings against the sequencer (onsets exact, velocities, count), the two extremes, early-rest and inverted coverage; every grav × bounce × count × dir (304 000) against an oracle written from docs/SEQ.md, with 2 452 gaps at the 2 ms edge; clamping; keep16 values |
| `tests/test_engine.c` | `test_rico_k`: NONE at init; 0 after the hit; 1..8 in order; other voices untouched; 2 mid-ball, then 0 after a live kick; stopped unchanged; a stale value cleared at start |
| docs | SEQ.md (proof row, API), CORE.md (`rico_k`), BUDGETS.md ("The gap rule shared (03-07)") |

### D1 — the optimiser's layout and the cost map

The audit asked for `SEQ_LOOP_TRIPS` to be re-derived after the move. The first two versions changed the merge's layout:

| Version | Layout | Model, × 2 |
|---|---|---|
| 03-06 | `@12` (380) ⊃ `@45` (121) ⊃ `@495` (13); `ball_hit` inside `@12` | 230.3 |
| helper by pointer | `@12` (122) and `@45` (137) overlapping; `ball_hit` (the `@176` / `@88` loops) in `@34` only | 256.6 |
| two helpers, by pointer | same | 260.5 |
| by value, `rico_keep16` clamping | same | 257.2 |
| **by value, decay clamped once (kept)** | `@12` (381) ⊃ `@45` (121) ⊃ `@495` (13), `ball_hit` inside `@12`; `@176` 11 instructions (was 14) | **226.0** |

The 256–260 figures were an overcount, not a slowdown. `ball_hit` runs only for a step's hit (at most 11 a block), but in
those layouts its code sat in the region bounded `@34`. I kept the source form that gives the 03-06 layout. The 12 loops
and their roles are the same, so `SEQ_LOOP_TRIPS` (`1,4,2,@64,@11,@39,@34,@12,@45,@495,@176,@88`) is unchanged and still
true. Loop table now:

| Loop | Insns 03-06 | Insns 03-07 | Bound |
|---|---|---|---|
| chunk | 945 | 946 | 1 |
| TRACKS | 515 | 516 | 4 |
| steps | 406 | 406 | 2 |
| locks | 10 | 10 | @64 |
| KIT instruments | 216 | 216 | @11 |
| insertion | 23 | 23 | @39 |
| merge, entry and bounce write | 413 | 412 | @34 |
| merge, through a queue event | 380 | 381 | @12 |
| merge, every round | 121 | 121 | @45 |
| ball scan | 13 | 13 | @495 |
| gaps thrown | 14 | 11 | @176 |
| gaps reversed | 5 | 5 | @88 |

A comment at `rico_keep16` and in BUDGETS.md records the sensitivity.

### Checks

| Check | Result |
|---|---|
| `make test` | rc 0; goldens d065e8d6 / 8f882216 on gcc and clang in every block size; `test_rico_gaps`, `test_rico_k` ok; budget doc ok |
| `make sanitize` | rc 0 |
| `make target` | `sizeof(npiq_engine)` 13 064 → 13 076 (+12: `rico_k[12]`) |
| `make cost` | sequencer 226.0 of 240 (was 230.3); render 3 060.5 of 3 063 (was 3 058.9: `rico_k` +1.6) |

### RT review (/rt-safety-reviewer) — entry point `npiq_render`

Call graph touched: `npiq_render` → `take_transport` (11 byte stores at start) → `take_notes` (1 byte store per live KIT note) →
`instrument_chunk`'s event loop (1 byte store per event) → `npiq_seq_block` → `ball_hit` → inline `rico_gaps_fill`,
`rico_gaps_order`, `rico_keep16`. `npiq_rico_gaps` / `npiq_rico_keep16` are called only from the UI, on its own pattern
copy, and touch no shared state.

- A (forbidden): no allocation, lock, I/O, system call or printf. Loops are bounded (count ≤ 16, n/2 ≤ 8, 11 voices).
- B (contracts): n = 0 unchanged; block-size independence proven by the goldens in every block size.
- C (communication): `rico_k` is single bytes, written only by the render (one core: ISR vs main loop) and read by
  the UI; a byte store cannot tear. No ordering is needed: the marker is a display hint, read once a frame (AC-6).
- D (numeric): integer only; `g * rq` < 2^32 (compile-time asserts, unchanged); no division per bounce.

RT-01 [S3] core/engine.c, event loop: the index `NPIQ_KIT_INSTR + ((track − 1) & 3)` could reach 11, one past 11
voices, if an event ever carried track 4. The sequencer never emits that.
  Rule: 20 §A (no out-of-bounds write in the callback, defensive bound).
  Fix (applied): `rico_k[NPIQ_VOICES + 1]`, the 12th byte in what was padding (`sizeof` unchanged by it).

Count: S1 0, S2 0, S3 1 (fixed). No black boxes. **Verdict: approved.**

### Mutations (core)

| # | Mutation | Caught by |
|---|---|---|
| C1 | `npiq_rico_gaps` does not reverse inverted gaps | test_rico_gaps |
| C2 | `npiq_rico_gaps` does not clamp | test_seq aborts (count 255 writes past `gap[16]`): a failed run |
| C3 | `npiq_rico_keep16` does not clamp | test_rico_gaps (keep16(255)) |
| C4 | the rest rule moved one sample (≥ 88 → > 89 × 128) in the shared helper | the documented-rule oracle (2 488 gaps wrong). Survived before that oracle was added: the sequencer and the figure change together, so only an independent oracle sees it |
| C5 | `rico_k` gets bounce − 1 | test_rico_k |
| C6 | a live note does not set `rico_k` | test_rico_k |
| C7 | the start does not reset `rico_k` | test_rico_k |
| C8 | init leaves `rico_k` at 0 | test_rico_k |

## Task 2 — the figure and the decay bars in ui/, filled from the pattern (AC-2, AC-3)

### What changed

| Where | Change |
|---|---|
| `ui/stage.h` | `ui_stage.page` (TIME: 1 or 2) and `ui_rico` (n, mark, inv, ticks, track, label, rise, tick_ms, total_ms, landing x[17], arc h[16], bar[17], tick_x[10]); geometry `UI_FIG_*`, `UI_BAR_*` |
| `ui/stage.c` | `fig_band` (bands 1-2: one figure drawn whole into each band, the primitives clip), `bars_band` (band 4); band 3 is `lane_band` on the band `live_rico` copied in. A model with `page != 2` draws exactly as before |
| `ui/strings.h` | `grav`, `bounce`, `count` (id `BCOUNT`: `UI_S_COUNT` is the enum's size), `decay`, `inv`, `s` |
| `app/npiq/live.c` | `live_rico`: `live_time`, then band 3 = page 1's focus band (`band_focus = 2`), then the figure from `npiq_rico_gaps` / `npiq_rico_keep16`. `live_time` sets `page = 1` |
| `host/ui_render.c` | scenes `time2-kit` (kick at the defaults, marker on bounce 3) and `time2-fm` (inverted, rise +120, count 5 at rest after 4, no marker) |
| `tests/test_live.c` | `test_rico_figure` (below) |
| `tests/check_stage_png.py` | TIME2 rules |
| `Makefile` | `UI_SCENES` + 2; `test_live` links `-lm` (the float oracle) |
| `tests/golden/` | `make golden-ui GOLDEN_UPDATE=1 REASON=...`: ui.sha256 `8201b1f6d0e709f4` → `bf1fef1bf48c4b4e`, two lines added |
| `docs/UI.md` | "TIME, page 2: the RICOCHET figure (03-07)", the two scenes, the checks |

### The figure against the physics (`test_rico_figure`)

The oracle is float, written from docs/SEQ.md: first gap 2 s / grav, each next × r where r = round(256 bounce / 100) / 256
(the restitution as the sequencer holds it; with bounce / 100 the 16th landing drifts 2-3 ms, which is the ratio's
quantisation and not the drawing). At rest once a gap is under 88 samples, reversed when inverted. Checked:

- landings within 1 px of x0 + cum_ms × 187 / total_ms, and in order;
- arcs within 1 px of 43 (g/gmax)², at least 1;
- T the smallest with at most 10 ticks;
- tick columns within 1 px;
- bars within 0.5 px of the keep16 iteration, and within 1 px of 30 (1 − decay)^k;
- total within 1 ms;
- mark −1 past the ball;
- inv and rise copied;
- the voice and colour.

Cases: the defaults; the longest (grav 1, bounce 95, count 16: 16 bounces, 22 277 ms, T 5000 × 4); the shortest
(grav 100, bounce 1: one gap of 882 samples = 19.99 ms, T 10 × 1, mark 5 → −1); inverted with rise and a rest before
count (n 4, the last arc the tallest); crowded (grav 1, bounce 30: landings share a column, not spread); 2 000 random
settings. 84 215 checks.

Two findings while writing it:

- **The ticks came from the rounded total.** A 109.6 ms ball was drawn with 11 ticks' worth, so T jumped to 20.
  `live_rico` now counts ticks from the ball's exact length in samples.
- **A tick on the end itself falls either side.** At an exact multiple (20 ms = 882.35 samples, played as 882) the
  oracle allows m − 1 or m within 0.05 of a multiple. The shortest ball therefore has 1 tick inside; its end carries
  the total label.

Band 3 (AC-3):

- `lane_eq` on the model, and `ui_stage_band` pixels, for the KIT (snare focus: page 1's band 2 → page 2's band 3,
  every pixel equal) and FM (page 2 and page 3 in focus).
- Page 2's bands 1, 2 and 4 differ from page 1's.
- A page-1 model carrying a figure still draws page 1.

### check_stage_png TIME2 rules

For `time2-kit` and `time2-fm`:

- bands 1, 2 and 4 hold only black, the voice's colour, GRID grey and white;
- every text in them is white;
- the voice is named at the left of band 1;
- the hit's bar covers rows 167..196 (30 px);
- band 3 carries the LENS text (it is the focus LANE);
- the figure has ≥ 100 px of the voice's colour.

The general rules also cover both scenes: no red, text contrast 21:1, no clipped or missing glyph.

### Deviation

- **Rise on two lines.** The left column has 43 px; `+120ct` is 47 px wide. The rise is drawn as `+120` over `ct`,
  where the plan's text says "+120ct". Same content, two lines.

### Checks

| Check | Result |
|---|---|
| `make test` | rc 0; ui golden 9 scenes on gcc and clang; the 7 earlier PNGs byte-identical (`sha256sum -c` of the old ui.sha256 before regenerating: all OK); core goldens d065e8d6 / 8f882216 unchanged; stage png ok; ui rules ok |
| `make sanitize` | rc 0 |
| `make target` | `ui/stage.o` 2 379 → 4 209 B (.text 2 360 → 4 190) |

The 7 earlier PNGs (sha256, unchanged):

| PNG | sha256 (first 12) |
|---|---|
| basic | b22d14fde92b |
| drag20 | 43d4e7da7c27 |
| states | 098508dca0ef |
| editing | 7cfb6a03b9aa |
| rec | 32d9ca4c71d7 |
| time-kit | f26316257f6e |
| time-fm | fc4a31083e62 |

The 2 new ones:

| PNG | sha256 (first 12) |
|---|---|
| time2-kit | 04a6def9e001 |
| time2-fm | 8a3b120f0867 |

### Mutations (ui / live)

Every mutation compiles. A first run had three die in the compiler (an unused variable, a const write, an unused
function); they were rewritten so the tests, not the build, decide.

| # | Mutation | Caught by |
|---|---|---|
| U1 | arcs linear in the gap, not squared | test_rico_figure (arc 1: 26 px, physics 15.6) |
| U2 | band 3 not replaced by the focus band | test_rico_figure (band_focus) |
| U3 | bars barely decay (`keep \| 0xF000`) | test_rico_figure (bar 1: 29 px, iteration 25.5) |
| U4 | ticks from the rounded ms | test_rico_figure (T 20, expected 10) |
| U5 | arcs read from the wrong end | test_rico_figure (arc 0: 1 px, physics 43) |
| U6 | mark kept past the ball | test_rico_figure (shortest) |
| U7 | band 3 draws the figure, band 4 the LANE | the band 3 pixel check |
| U8 | `live_time` does not reset page 1 | test_rico_figure (page 1 after page 2) |
| U9 | landing scale 2 px short | test_rico_figure (landing 2: 168, physics 169.4) |

The harness restored each file with its old mtime, so the last mutated object stayed in `build/`. The mutation runs
are valid: each edit is newer and forces a rebuild. The tree was rebuilt after touching the sources (rc 0 above), and
the harness now touches on restore.

## Task 3 — ENV pages, page-2 knobs and the marker in the app (AC-4, AC-5, AC-6, AC-7)

### What changed

| Where | Change |
|---|---|
| `app/npiq/app.c` | **ENV in TIME turns the page.** `ui.tpage` 1 ↔ 2, every band dirty. HOME returns to the STAGE and resets the page, so the next ENV opens page 1. `lane_build` calls `live_rico` on page 2. |
| | **Knobs.** `rico_knob`: grav, bounce, count (page 1's `irico` / `trico`) and decay of the focus voice. Deltas are kept per voice in `want.igrav/ibounce/idecay[8]` and `tgrav/tbounce/tdecay[4]`; the handover applies them (`rico_take`) in `npiq_pattern_rico_set`'s ranges. Labels are grav / bounce / count / decay; a held step keeps page 1's. |
| | **Marker.** `follow_render` reads the focus voice's `rico_k` once a frame, on page 2 only; playing and not NONE, that ball is filled. A change dirties bands 1–2 only. On page 2 a playhead change redraws band 3 only. |
| | **Host only.** `gm` (the one-sample-a-call measure), `render_hold`, `fixture_voice`, `mark_moves`, and the `app_expect` keys below. |
| `app/npiq/tests/time2.txt` | the script (below) |
| `app/npiq/tests/time2_demo.txt`, `Makefile` | `make demo-rico` → `build/app/rico/`; `app-test` runs `time2` and `check_app_sim.py time2` |
| `app/npiq/tests/time.txt` | one comment: "ENV again: nothing (page 2 is plan 03-07)" now says page 2. Expectations unchanged and passing |
| `tests/check_app_sim.py` | `time2` (below) |
| docs | CONTROLS (ENV pages, page-2 knobs, the held step on both pages), APP (page 2, marker, RAM, host-only fixtures, `app_expect` keys), CHANGELOG 03-07, ROADMAP |

### time2.txt (every expectation passes)

- **Navigation.** STAGE → ENV page 1 → ENV page 2 → ENV page 1 → HOME → ENV opens page 1 → ENV page 2. Shots before
  and after are pixel-equal (`check_app_sim`).
- **Page 2 on the kick** (the demo's ball):
  - stopped: `rico_mark` −1, `bands_max` 2, `dirty` 0;
  - `fig_n` 4, `fig_gap1` 500 (50.0 ms), `fig_gap1s` 2206. The expected numbers were computed apart from the code,
    from docs/SEQ.md's integer rule.
- **Knobs:**
  - grav 40 → 50, bounce 55 → 60, count 4 → 6, decay 30 → 20, each shown (`edit` 0..3), back to the labels after
    800 ms;
  - ranges: grav 1..100, bounce 1..95, decay 0..100, count 1..16.
- **The click alone with one RICOCHET step** (b10, w2):
  - count 8 → 3;
  - playing, the snapshot window opens and closes 1 000 ms into a loop: `hitsince7` 8 over two loops (4 a loop);
  - `rico_mark` > 0 while playing.
- **grav 10 → 20:** `fig_gap1` 1000, `fig_gap1s` 4412; armed, `bounce_gap1` 4412 and `gap_err` 0 (to the sample).
- **The marker is page 2's:**
  - on page 1, playing, 2 s: `marksince` 0;
  - back on page 2: `marksince` > 1.
- **Burst while PENDING with a focus change.** The render is held (`render_hold`), so the first detent's publish
  stays PENDING across the change. Result: `want_waits` > 0; the high tom (inst 6) `igrav` 11, still 11
  after the render goes on; the click `igrav` 22; `fig_gap1` 909.
- **Stopped:** `rico_mark` −1.
- **FM:**
  - `rico_fixture` makes its ball inverted with rise +120: `fig_n` 8, `fig_gap1` 57 (the smallest gap first);
  - `tgrav` 15 → 10, `tdecay` 20;
  - step 1 converted to RICOCHET, grav 100, playing: `marksince` > 1 (FM's own voice).
- **Held step on page 2** (the snare's step 5): `heldon` 1; KNOB 1 = its lock (`edit` 0, `igrav` unchanged); KNOB 3
  does nothing (`irico` 8); released: `lock4` set.
- **The sound (AC-5):**
  - kick, snare and closed hat at chance 0 (page 1's KNOB 3); the click alone, recorded to `t2_click.wav`;
  - `check_app_sim` finds the onsets with `check_onsets.py`'s detector (samples over max / 8, a new onset after
    20 ms under it): two balls, first gaps 90.92 and 90.92 ms;
  - the figure: 90.9 ms (4 011 samples = 90.917 ms). Within 1 ms.

`check_app_sim.py time2` also checks:

- no red but in the held shot, and there only in KNOB 1–2 and the padlock;
- the four knob labels and the voice's figure (≥ 100 px of its colour) on every page-2 shot;
- a filled ball only in the playing shot;
- `inv` only on FM;
- ENV lit on page 2 and not after HOME.

### Deviations (for Carlos at the checkpoint)

- **D-fixture.** No control sets a ball's direction or rise before phases 4 / 7 (Carlos, 03-07), yet the plan's
  time2.txt and demo need an inverted ball with rise. Host-only `expect rico_fixture 0` makes the focus voice
  inverted with rise +120 ct at the next handover, the way `hitsnap` is a side effect. It is not a control, and it
  does not exist on the device (`#ifdef PLAT_HOST`).
- **D-hold.** The PENDING window is at most one audio block (5.8 ms), so the plan's burst with a focus change was
  timing luck: mutation A1 survived it. Host-only `expect render_hold 0` / `render_go 0` hold the render (silence,
  no block start) so the publish surely stays PENDING across the change.
- **D-measure.** `bounce_gap1` is measured by rendering one sample a call while armed. The output does not depend
  on the split, which the goldens prove for block size 1. The measure is exact to the sample, rather than read
  from a block's events.
- **Additions.** Keys `fig_gap1s` and `gap_err` (the plan compares samples with samples), `marksnap` / `marksince`
  (AC-6's "on page 1 the bounces redraw nothing"). On page 2 a playhead change redraws band 3 only: bands 1, 2
  and 4 do not depend on it.

### Checks

| Check | Result |
|---|---|
| `make test` | rc 0; goldens d065e8d6 / 8f882216 (gcc, clang); ui golden 9 scenes; simulator scripts stage, audio, controls, steps, keys, time, time2 ok; `check_app_sim` png, audio, controls, steps, keys, time, time2 ok; budget doc 35 rows |
| `make sanitize` | rc 0 |
| `make target` | `sizeof(npiq_engine)` 13 076 (Task 1); `ui/stage.o` 4 209 B |
| `make cost` | within the lines: sequencer 226.0 of 240 (Task 1); render 3 060.5 of 3 063 |
| `make app-device` | built, **not installed**: app RAM code 18 420 → 18 452 B, 30 functions, all with their RAM callees; image 111 792 → 115 544 B; SRAM 98 868 B of 475 136, free 376 504 → 376 268 B; no inlined 64-bit multiply, no soft doubles; register access clean. Warnings: only fm1-base's own (pre-existing) |
| `make demo-rico` | `build/app/rico/`: play.wav, 10 shots, leds.txt |

RAM: `want` +144 B, `ui_stage` 3 124 → 3 198 B, `ui` ~8 B; host-only extras.

### Mutations (app)

Each was run with `make app-test`; the harness touches the restored file.

| # | Mutation | Caught by |
|---|---|---|
| A1 | the handover applies a voice's grav to the focus instrument | time2.txt burst (`igrav` 12 for 11). Survived until D-hold |
| A2 | ENV does not turn back to page 1 | time2.txt (`tpage` 2 for 1) |
| A3 | the marker read on page 1 too | time2.txt (`marksince` 4 for 0) |
| A4 | stopped keeps the marker | time2.txt (`rico_mark` 3 for −1) |
| A5 | HOME keeps page 2 | time2.txt (`band_focus` 2 for 1: page 2 opened after HOME) |
| A6 | the marker reads the next TRACK's voice | time2.txt FM (`marksince` 0). Survived until FM got a playing RICOCHET step |
| A7 | bounce 2 % a detent | time2.txt (`ibounce` 65 for 60) |

Mutations in all: core C1–C8, ui/live U1–U9, app A1–A7. That is 24, all caught (AC-7: at least 8).

## Checkpoint (AC-8)

2026-12-13: Carlos approved (`make demo-rico`). Confirmed: D-grav (grav shown as a plain number, the ruler
carries the ms), D-fixture, D-hold, D-measure, and the two-line rise (`+120` over `ct`).
