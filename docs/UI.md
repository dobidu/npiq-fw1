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

The blit is a DMA that runs on after `lcd_blit` returns, reading the canvas as it goes: the app waits for it
(`lcd_sync`, in `canvas_take`) before it writes the canvas for the next band (plan 07-08, M0-UI-05: without the wait a
band reached the panel with the next band's top in it).

- Every primitive clips to the band, and inputs are clamped to ±32 767. Lines are Bresenham over the whole line,
  so a shape that crosses bands comes out pixel-identical.
- Integer arithmetic only, so host and target write the same pixels.
- On the target, `ui/` is about 6.2 KB of code and tables (`make target` prints the sizes).

| Band | y | Content |
|---|---|---|
| 0 | 0–39 | knobs: four 60 px columns, KNOB 1–4 |
| 1–4 | 40–199 | LANES: KIT, FM, CLOUD, TAPE, always in this order |
| 5 | 200–239 | status: BPM, pictograms at fixed x |

## STAGE, page 2, and the SCENES (07-01)

- **Page 2.** HOME on the STAGE turns its page (`ui_stage.page` 2). The LANES and the status band are the same as on
  page 1; the knob row has `morph` over KNOB 1, `tempo` over KNOB 2 (plan 07-06; `ext` while an outside clock
  leads), nothing over KNOB 3–4. Under the label is a bar, 52 × 4 px at
  (`UI_MORPH_X`, `UI_MORPH_Y`), filled 1 px per 2 % of `ui_stage.morph`. While KNOB 1 turns, the value shows in big
  digits with `%`. The bar is drawn only on the STAGE's page 2, so a zeroed model draws the STAGE as before.
- **Status band.** The SCENE box shows `a` under 50 % and `b` from 50 % (`scene_b`). The four mute squares are
  filled for the TRACKS muted (`mute_mask`, the nearest SCENE's mutes). Neither moves a pixel.
- **A muted TRACK's LANE** draws every point as the dotted ring (the `mute` state below), in its usual place: it
  keeps sequencing.
- UI goldens: `stage2-morph` (page 2 at 30 %) and `stage-scenes` (b, FM and TAPE muted).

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

## TIME, page 2: the RICOCHET figure (03-07)

ENV on page 1 opens page 2 (`ui_stage.page = 2`, filled by `live_rico`): the focus voice's RICOCHET drawn as the
ball it throws. The voice is the KIT's focus instrument, or the focus TRACK. Bands 1–2 hold one 80 px figure, band 3
the LANE, band 4 the velocity.

| Band | What |
|---|---|
| 1–2 | the figure: a ruler, the hit and each bounce as a ball on it, an arc between two landings |
| 3 | page 1's focus band, pixel for pixel (`band_focus = 2`): the voice's steps, as they play |
| 4 | a bar under each sound, the velocity left |

- **Computed, not drawn by hand:** `live_rico` takes the gaps from `npiq_rico_gaps` and the decay from
  `npiq_rico_keep16`, the functions the sequencer itself uses (docs/SEQ.md), so the figure is the ball that plays.
- **Time is horizontal:** landing k at x0 + its time × the scale that fits the whole ball between x 48 and 235. A
  ball longer than the time to the next hit is drawn whole; the cut shows in the LANE (band 3). Landings closer than
  a pixel share a column: never spread apart, since spacing is the measurement.
- **The arcs:** arc k rises round(43 × (gap_k / gap_max)²) px, at least 1 px: a body's flight height grows with the
  square of its time in the air (h = g t² / 8). Inverted, the gaps grow and the tallest arc comes last.
- **The ruler:** a tick every T ms, T the smallest of 10, 20, 50, 100, 200, 500, 1000, 2000, 5000 ms that gives at
  most 10 ticks in the ball; T at the left (`50ms`), the ball's length at the right (`493ms`, `22.3s` past 9 999 ms).
- **The balls** are radius 2 px, outlined; the bounce that last sounded is filled (the marker, the engine's
  `rico_k`; one read a frame).
- **The bars:** height = the velocity left in % of the hit's (30 px = 100 %), from the render's own keep16 iteration
  from 127; grey lines at 100 % and 50 %, `100%` at the left.
- **Read-only here:** `inv` (inverted) and the rise (`+120` over `ct`) are shown at the left of the figure; rise is
  edited on PITCH (phase 4), the direction later.
- **Colour:** the voice's TRACK colour on black, text white, the ruler and reference lines GRID grey; no red.
- **Knobs:** grav (no unit), bounce (%), count (no unit), decay (%).

## PITCH, page 1 (04-07)

LFO opens PITCH (HANDOFF 5.5.4) for the focus TRACK (`ui_stage.screen = UI_SCREEN_PITCH`, filled by `live_pitch`
in `app/npiq/live.c` from the PITCH settings in force and the render's pitch words). The horizontal axis is the
pitch class, C to B, 16 px a class (`ui_pitch_x`); the ZERO-LINE is 12-TET; the LENS is fixed at ±50 cents
(`±50ct` at the left of the focus band), sharp up (`ui_pitch_px`).

- **Band 1, TUNING:** one dot a class at the table's offset from 12-TET, the natural classes named on top, the
  reference class underlined at the bottom; the table's name at the left (`just`, `auth2`, `user1`).
- **Band 2, pitch (the focus band):** each sounding voice (up to two) a dot at its class, at its whole DEVIATION
  from 12-TET (TUNING + DRIFT + glide + vibrato + rise), with the wire to the ZERO-LINE; two voices on one class
  stand 4 px each side of its centre.
- **Band 3, drift:** DRIFT alone, per voice.
- **Band 4, mod:** the rest: whole DEVIATION − TUNING offset − DRIFT (glide, vibrato, RICOCHET rise).
- **Over-range:** past ±50 cents the dot is hollow at the LENS edge with a 3-px bar each side of it.
- **Knobs:** tuning (the table's name), drift (ct), glide (ms), unison (the CLOUD's spread, ct; `-` on FM). While the TRACK
  plays its patch's pitch (`own = 0`) the values are the patch's and `patch` is written under each column in GRID
  grey; the column being turned is drawn in the TRACK colour.
- **KIT and TAPE:** no pitch: band 2 says `none`, every other band and the knob row empty.

## PITCH, page 2: the DRIFT figure (04-07)

LFO again opens page 2. Bands 1–2 hold the DRIFT figure (drawn whole into each band, clipped): a cents ruler
(0, ±50, ±100; 36 px = 100 cents), the anchor on the ZERO-LINE, dashed lines at ±depth (the cable's reach), and the
float at the first sounding voice's live DRIFT, tied to the anchor by the cable; hollow and resting on the ZERO-LINE
when nothing sounds. Bands 3–4 are page 1's bands 2 and 3. Knobs: rate (Hz, two decimals), vib (ct), vrate (Hz),
delay (ms).

The view model is `ui_pitch` inside `ui_stage` (68 bytes; `ui_stage` 3 266 bytes on the host); nothing else is
added to the screen's RAM: the canvas stays `NPIQ_RAM_CANVAS` = 23 040 bytes.

## SOUND, page 1 (04-08)

EDIT opens SOUND (HANDOFF 5.5.4) for the focus TRACK (`ui_stage.screen = UI_SCREEN_SOUND`, filled by `live_sound`
in `app/npiq/live.c` from the pattern's sound block: its own patch with own 1, else the factory patch chosen). Bands
1–2 hold a figure, drawn whole into each band and clipped; bands 3–4 hold up to eight value rows in two columns of
four (label in grey, value in white). The words of the figure stand left of it, beside the focus bar.

- **FM, the algorithm.**
  - Layout: the four operators are boxes (18 × 14) placed as the patch's algorithm (docs/FM.md; `ui_alg_op`). A
    chain runs left to right in the carriers' row, with an arrow tip at the target. A modulator in the upper row
    drops to its target along a bus row.
  - Carriers drop to the output line.
  - Each box is the 0–99 ruler of its operator's level, filled from the bottom (12 px at 99), with the frequency
    ratio written under it (`3.00`).
  - Colours: the focus operator is in the TRACK colour; the others and the wires are GRID grey.
  - Feedback is a loop over operator 4, fb px tall (none at 0).
  - Words: `alg` and its number (1–8), `fb` and its number, and `band` while the band cap is on.
  - Rows: ratio, level, detune, vel of the focus operator; its atk, dec, sus, rel.
- **CLOUD, the filter.**
  - Hz ruler: 20 Hz to 20 kHz on a log scale, a tick an octave, `20`, `1k`, `20k` written (`ui_flt_x`: the cutoff is a
    note, so the scale is linear in notes).
  - dB ruler: 1 px a dB, `0` and `+24` written, −24 a tick.
  - The curve: flat to half an octave under the cutoff, then up to the peak at the cutoff (0 dB at reso 0, +26 dB at
    99), then down 12 dB an octave (`ui_flt_db10`). The cutoff is marked on the ruler. A dashed line marks where the
    filter envelope takes the cutoff (fenv semitones).
  - The oscillators: one small wave each (saw, or pulse at its width) on the left.
  - Rows: wave, width, osc, tune, key, level, reso, fenv.
- **Knobs (KNOB 1–4, and SEL + KNOB).**

  | TRACK | KNOB 1–4 | SEL + KNOB 1–4 |
  |---|---|---|
  | FM | alg, fb, op (the focus operator), level | coarse, fine, detune (ct), vel |
  | CLOUD | cutoff (Hz), reso, fenv (st), osc | wave, width (%), tune (ct), key (%) |

  While the TRACK plays a factory patch (own 0), `patch` is written under each column in GRID grey, as on PITCH.
- **KIT:** no patch. Band 2 says `none`; every other band and the knob row are empty. The TAPE has its own page
  (below).

## The TAPE on the screens (06-04)

The screens read the TAPE (docs/TAPE.md) from the UI side only: aligned words and the line, never a wait on the
render. `live_tape_scan` (`app/npiq/live.c`) reads the loop into 256 peak buckets (bucket b holds
`max |s| >> 7` over `[b len / 256, (b + 1) len / 256)`), 32 buckets a call, so a whole pass takes 8 UI cycles; it
starts over when the length, the first-pass count or the erase count changes, and an empty TAPE (len 0) keeps the
table at zero with no work. `live_tape_fill` copies the heads, the gesture and the settings into `ui_tape`, clamping
each position into the loop.

- **SOUND, page 1 (focus TAPE).** Knobs: `speed` (%), `rev` (fwd/rev), `dub` (%), `input` (%).
  - Bands 1–2, the transport. Two reels on a tape path, the head block between them, an arrow for the direction.
    Each reel has one marked spoke that turns with the read head: half a turn a second at 100 % (`UI_REEL_TURN`,
    44 117 half-rate samples a turn), so at 200 % and a 100 ms redraw a spoke moves 34°, never enough to look
    backwards. The tape pack moves from the supply reel to the take-up reel as the head goes through the loop.
    Under them: the speed ruler, 25–200 % at 1 px a %, `25`, `100`, `200` written, a marker under it; the dub and
    input bars, 1 px a %, with a tick at 50 %.
  - Bands 3–4, the loop. The whole loop's wave around a ZERO-LINE (each column a bucket's peak), cut into its
    8 numbered slices. The read head in white; the flow head dim while a glitch gesture holds the sounding head
    elsewhere; the write head in red while the TAPE writes (the only red on the page). A gesture's window is a
    bracket over the wave (two pieces when it wraps), with its mode words above (`freeze`, `repeat`, `rev`, `half`).
    An empty TAPE says `none`.
- **LANE 4 on the STAGE and TIME.** The loop's wave is drawn behind the steps, on the steps' axis: step s of a page
  sits at loop fraction s / L, L being TRACK 4's length (decision A). The wave is dithered (every other pixel), so
  the solid step dots stay distinct in grey (AC-18). The sounding head is a small triangle over the LANE at its true
  place; the flow head is shown on SOUND only. Slice starts are ticks at the band's foot in GRID grey. On TIME, a page
  past the length shows only the ZERO-LINE.
- **The status reel (band 5).** A reel pictogram in a fixed box: GRID grey when idle, white when armed, red while
  writing (`tape_rec` 0 / 2 / 1; the value 1 keeps 05-era `rec.png` unchanged). Its pixels are the same in all three
  states, only the colour changes.
- **The pictogram boxes (AC-24).** Band 5's ten pictograms each live in a fixed box (`ui_status_box`); no two boxes
  overlap. `ui_render --status-sweep` draws band 5 over 9 216 state combinations and fails if any lit pixel falls
  outside exactly one box, if any box is never lit, or if the reel's pixel set differs between its states.
- **One unit, one pixel (AC-22).** `ui_render --knob-step` turns each TAPE knob one unit on `sound-tape` and checks
  that its part of the figure moves 1 px and band 0 shows the value with its unit.
- **Redraw.** `tape_frame` (`app/npiq/app.c`) runs each UI cycle: the reel's colour marks band 5; a scan or a moved
  head marks the shown bands, at most every 100 ms on SOUND and 125 ms on a LANE.

## SOUND, page 2: the envelopes (04-08)

EDIT again opens page 2. Bands 1–2 hold the envelopes on one ms ruler.

- **The ruler:** its span is the smallest of 100 ms, 1 s, 10 s and 40 s that holds attack + decay + release
  (`ui_env_span`), written at its end, with a tick each quarter.
- **The envelope:** attack up to 99, decay to the sustain level, a fixed 24 px hold, then the release to 0.
- **FM:** the focus operator's envelope. Words: `op` and its number, `poly` or `mono`, `out` and the voice's level,
  and `band`.
  - Knobs: atk, dec, sus, rel.
  - SEL + KNOB 1–3: mode, voice (its level), band (on, off).
  - Rows: as page 1.
- **CLOUD:** the amplitude envelope in the TRACK colour over the filter envelope in GRID grey.
  - Knobs: the amplitude's atk, dec, sus, rel.
  - SEL + KNOB: the filter envelope's.
  - Rows: the amplitude's four (left column), the filter's four (right column).

The view model is `ui_sound` inside `ui_stage` (118 bytes; `ui_stage` 3 384 bytes on the host). Nothing else is added
to the screen's RAM: the canvas stays `NPIQ_RAM_CANVAS` = 23 040 bytes.

## SIGNAL, page 1: the residual (05-05)

FX opens SIGNAL (HANDOFF 5.5.4) for the focus TRACK (`ui_stage.screen = UI_SCREEN_SIGNAL`, filled by `live_signal`
in `app/npiq/live.c` from the blocks as the knobs show them).

- **The residual (bands 1–2):** the master bus worn minus clean, 192 columns, one per scope entry (a group of 4
  frames: 192 entries are 17 ms). Since 05-07 (D2) each entry is the group's frame with the largest |worn − clean|,
  so a short spike between two point samples still shows. Clean is tapped before WEAR, worn after the limiter (docs/CORE.md "Scope"), so the
  residual is what WEAR and the limiter did to the signal: the SIGNAL DEVIATION, measured. Each column is a vline
  from the ZERO-LINE (row 80) in the TRACK colour, up for positive; past the LENS it is clamped to the reach (36 px)
  and marked with a short TEXT line. The ZERO-LINE (GRID) is drawn last.
- **The LENS:** ±100 %, ±25 % or ±6 % of full scale, written at the top left. It follows the residual's peak
  (`ui_scope_lens_for`: the smallest that holds it) but changes at most once a second (`live_scope_lens`), so it
  never flickers.
- **Live updates:** the residual is taken at most every 125 ms. The copy is torn-safe: the scope index is read
  before and after; the copy is kept only if the render wrote at most 64 entries meanwhile (`live_scope_keep`),
  otherwise the last good residual stays (`sig_torn` counts the drops). The scope runs only while page 1 is shown.
- **The PUMP curve (band 3):** the PUMP word (0–255, the depth × envelope) one column a frame, newest at the right,
  in the TRACK colour below row 122; `off` when the PUMP depth is 0.
- **Rows (band 4):** wear, key, e.ret, r.ret.
- **Band turns:** the live bands take turns (residual, then curve) and only when none of bands 1–3 still waits, so
  band 0 (an edit) and band 5 (status) are never starved and a frame draws at most two bands.

## SIGNAL, page 2: the PUMP figure (05-05)

FX again opens page 2.

- **The plunger (bands 1–2):** a cylinder (dim text) with a piston, rod and handle in the TRACK colour; the stroke is
  the depth (`ui_pump_stroke`: 44 px at 100 %), with a ruler beside it.
- **The envelope:** attack, hold, release to 3τ (an e^(−k/2) table) on a ms ruler whose span holds them
  (`draw_time`'s spans), written at its end.
- **The curve (band 3)** as page 1. **Rows (band 4):** key, atk, rel / depth, hold.
- **Knobs:**

  | page | KNOB 1–4 | SEL + KNOB 1–4 |
  |---|---|---|
  | 1 | wear (%), pump (the TRACK's amount, %), echo (send %), reverb (send %) | time (1/32 … 1bar, then ms), fb (%), tone, return (%) |
  | 2 | depth (%), attack (ms), hold (ms), rel (ms) | key (kick … click, fm, cloud; wraps), decay, damp, return (%) |

  The edited column shows its value big (a name: its position + 1 big, the name small). All text is white.

The view model is `ui_signal` inside `ui_stage` (640 bytes; `ui_stage` 4 024 bytes on the host). The scope's rings
(`npiq_scope`, 1 036 bytes) are the app's. The canvas stays `NPIQ_RAM_CANVAS` = 23 040 bytes.

## Wear visual (05-06)

HANDOFF 5.5.2: the screen wears with the sound. The data wears; the measure never does (AC-15).
`ui_wear_band` (`ui/wear.c`) runs over bands 1–4 after `ui_stage_band` has drawn them. Its input is
`ui_stage.wear`, the master WEAR macro that ALGORITHM turns, and `ui_stage.wear_tick`. Bands 0 and 5 are never
passed.

| WEAR | Effect on the data |
|---|---|
| 0–32 % | none: the band is bit for bit the band as drawn |
| 33–65 % | **trail**: the data colour at ½ for the 3 px left of each data pixel, then at ¼ for the next 3. **Ghost**: the data redrawn 1 px to the right (2 px from 50 %) in the partner colour. Both are written on black only |
| 66–100 % | as above, plus **ripple**: each row is shifted by `ripple[(y + tick) mod 16]` (a sine-like table, amplitude 1 + (WEAR − 66) / 17 px, at most 3). Plus **palette rotation**: one step through KIT → FM → CLOUD → TAPE every 8 ticks (dim stays dim). From 83 %, **knock-out**: data pixels with x + y + tick odd go black |

- **Data** is a whitelist, the *data set*: the four TRACK colours and their 40 % dims (`ui_wear_data_index`,
  `ui/palette.h`). A pixel is data only if all of these hold:
  - its colour is in the data set;
  - it is at x ≥ 44 (`UI_WEAR_X0`, the labels' column is never worn);
  - it is in no text box.

  Every other pixel is measure and is never written. That covers GRID (the ZERO-LINE, rulers), TEXT, RED,
  `ui_dim(TEXT)`, any grey, and any colour added later. Data that the ripple moves onto a GRID pixel stays hidden
  under it, so the ZERO-LINE stays whole.
- **Text boxes.** `ui_text` records its opaque box, clipped to the band, in `ui_band.wrect` (at most `UI_WEAR_RECTS`, 20). One box more
  sets `wover`, and the pass leaves that band alone (counted by the app as `wear_skipped`). `ui_clear` resets both.
  The most boxes any scene puts in one band is 14 (SIGNAL page 2's rulers); `ui_render --sweep` fails if a scene
  leaves fewer than 4 spare.
- **Ghost partner.** The pairs are KIT ↔ FM and CLOUD ↔ TAPE, dims to dims (`ui_wear_partner`). They are not
  complementary hues, because FM cyan's complement is red, and red is reserved. No colour the pass writes is red or
  near red (tested: every writable colour has a hue at least 15° from red).
- **No feedback.** The pass works row by row from the band as drawn. It classifies the row into two 240-byte stack
  rows, and the data layer is shifted and rotated before anything is written. The trail shades and the ghost never
  feed another step: the shades are outside the data set (tested), and the ghost reads the layer.
- **Cost.** Rows with no data are skipped after the classifying pass. Integers only, no heap, no state.
- **CLEAN SCREEN** (`ui_stage.clean`): the pass never runs, so every band is the WEAR 0 band bit for bit
  (`stage-clean` has the same hash as `basic`). In the app it is a flag set by the simulator command `clean 0|1`.
  Its item in the SETUP menu (GLO) and its persistence come in phase 7.
- **Animation.** At WEAR ≥ 66 with CLEAN SCREEN off, the app steps `wear_tick` every 250 ms and redraws bands 1–4,
  still at most two bands a frame.

**No strobe (AC-19).** The meter lives in `app/npiq/strobe.c` and is pure.
- **Bands.** It keeps each band's mean relative luminance as last drawn, scaled 0..10 000 (`ui_lum_band`: sRGB to
  linear from 32- and 64-entry tables, weights 2126 / 7152 / 722).
- **Regions.** For each of the 15 runs of 2 or more adjacent bands, the region's value is the mean of its bands. One
  band alone is never a region.
- **Changes.** A region changes when its mean moves 1 000 (10 %) or more from its anchor; the anchor then moves to
  the new mean. A 9 % wobble counts nothing.
- **`flash_max`** is the most changes of any region in any 1 000 ms window.
- **The guard.** Before an *animated* redraw (the wear tick, the playheads, SIGNAL's live bands, PITCH's words,
  TIME page 2's marker), the app asks `strobe_may`. If a region holding the band already has 3 changes in the
  window, the band waits. The worst case is assumed: a full swing of one band moves any region holding it by more
  than 10 %. A hold lasts at most 1 s (`strobe_forced` counts the draws forced at 1 s). Edits and screen changes
  are never held.
- **A proxy.** The rule measures mean luminance, not the area that changed. On the dark screens the bands sit
  between 0 and 9 % luminance (wear_ui.txt), so the 10 % step is rarely in reach.

**Scenes:** `stage-wear50`, `stage-wear100` (basic at WEAR 50 / 100), `time-wear100` (time-kit), `pitch-wear100`
(pitch-fm), `signal-p1-wear100` (signal-p1-wear's data), all at tick 5, and `stage-clean`. All six are in
`tests/golden/ui`. `host/ui_render --sweep` renders a scene at WEAR 33 / 50 / 66 / 83 / 100 × tick 0..15 and checks
three things against the WEAR 0 render: the measure is identical, there is no new red, and CLEAN SCREEN equals
WEAR 0. `make test` runs it on all 30 scenes; `stage-wear100` must change at least 15 % of its data. `--bench N`
times the pass and the meter on a scene's busiest band.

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

## Legends, help and the overlay (07-05)

`ui_stage` has an overlay, which covers bands 1-4 while a LAYER button or HOME is held:

- `ovl`: `UI_OVL_NONE`, `UI_OVL_LEGEND` or `UI_OVL_HELP`;
- `blk`: 16 `ui_block`s, a const table;
- `hi`: one bit a block, drawn strong.

Bands 0 and 5 (status, knobs) are drawn as always.

- **Blocks.** 4 a band, 60 px wide. The control's name is on the upper row (`w1`, `op3`, `mono`, `last`, `select`;
  `w1-16` for a range) and what it does on the lower row (`freeze`, `rep16`, `load`, `copy`, `hit`, `mute`,
  `clear`, `step`, a TRACK, `a`, `b`, `plain`, `rico`). Each fits 58 px.
  - An empty block is black.
  - The frame is grid grey. The name is muted grey (`UI_C_MUTED` `#909090`) and the action is white.
  - A strong block has a white frame and a white name.
  - A help block names a place (`env`, `fx`, `select`), and its lower row says what is there (`env lfo edit` → the
    screen; `select` → `time`).
- **One gate.** `ui_stage_band` draws the overlay for bands 1-4 before any other branch and returns, so every redraw
  source draws the overlay while it is set: an edit, the playhead, the residual, the TAPE, the wear tick or the
  strobe guard.
  - It is never worn: at WEAR 100 the pixels are those at CLEAN.
  - It is never red.
- **Goldens.** `legend-arp`, `legend-save`, `legend-copy`, `legend-fx`, `legend-rec-keys`, `legend-rec-steps`,
  `legend-sel-keys`, `legend-sel-steps`. Then `help-stage`, `help-stage2`, and both pages of TIME, PITCH, SOUND and
  SIGNAL. What triggers each one, and the rules, are in docs/APP.md "Legends and help" and docs/CONTROLS.md.

## SETUP (07-06)

`UI_SCREEN_SETUP` (5), opened by GLO. `ui_stage.setup` holds what bands 1-4 show: a row's name (`name[4]`), its
value (`val[4]`: a string id, or `UI_SETUP_NUM` for the tempo), the tempo in tenths of a BPM (`num`) and the cursor's
band (`cursor`, 0-3). The app fills it from its row table and scrolls it (five rows, four bands).

- **A row a band.** The name at x 10 in the label font, the value right-aligned at x 230: a word, or the tempo in big
  digits with its tenth (`118.0`). Words are clipped to their half of the band, never wrapped, never overlapping.
- **The cursor's row** has a white frame (1 px, inset 2 px) and white text; the others are muted grey
  (`UI_C_MUTED`). The status band and the knob row are drawn as on every screen; KNOB 1's label is the cursor's row.
- **Never worn.** `ui_stage_band` returns from SETUP's branch before the wear pass, as for the overlay. No LANE.
- **Goldens.** `setup` (cursor on clean), `setup-cursor2` (cursor on clock) and `help-setup` (its help).

## The opening (07-06)

`ui/opening.[ch]`: at boot "bidu" turns 180 degrees into "npiq", then the m of "fm-1" turns into a w ("fw-1").
`ui_opening_band(b, t)` draws one band of the frame at time `t` (ms); `ui_opening_steps` gives the two words' steps.

- **The turn.** 12 steps of 15 degrees, from a Q14 cos / sin table (cos 0 = 16384, cos 180 = −16384 exactly). Each
  pixel of the word's box is mapped back into the source glyphs, in half-pixel units, nearest neighbour: step 12 is
  the source turned exactly, nothing scaled. "bidu" at 4× (124 × 48 px at x 58, y 56), "fm-1" below at y 170.
- **Timeline.** bidu turns from 200 ms, 80 ms a step; "npiq" is then drawn plainly (the only difference from bidu
  turned is the i's dot, 32 px). The m turns from 1 320 ms, 50 ms a step, then "fw-1" is drawn plainly. 2 200 ms in
  all. White on black, no other colour.
- **In the app** two bands a frame; the time is taken once a screen pass, so every band of a pass shows the same
  frame. Any button or key skips it; that press is masked until let go. The simulator runs it only after
  `opening 1` (docs/APP.md).
- **Goldens.** `opening-0`, `opening-bidu-half` (step 6), `opening-npiq`, `opening-fm-half`, `opening-end`.

## Lights (07-05)

The LEDs have three states and a dim layer that breathes:

| State | What it shows |
|---|---|
| off | nothing to do here |
| dim | the key or button does something (a step in the length, the KIT's keys in KEYS, a LAYER's keys, a screen's button), or the beat guides (1, 5, 9, 13) |
| mid | a step that is on, the KEYS playhead |
| bright | a step playing (the cursor), a held key, a lit button (PLAY, REC, SEQ, a LAYER held) |

- **The breath.** `plat_dim_ns`'s pulse follows `layers_breath`: a raised cosine from 800 ns to 3 200 ns and back,
  every 4 s, in 64 steps (`app/npiq/layers.c`, a const table; `test_ui` checks it against
  2 000 − 1 200 cos(2π i / 64)). It is set only when the step changes. All the dim LEDs breathe together, and mid
  and bright do not breathe.
- **Nothing blinks faster than 1 Hz.** A light changes only on an input, a beat or a save that starts or stops
  waiting. The exception is SAVE while a save waits for STOP: it blinks at 1 Hz (on 500 ms, off 500 ms; it was
  2 Hz).
- **Checks.**
  - `app/npiq/tests/leds.txt` logs one line a frame for 20 s (`ledlog 1`). It covers stopped and playing, STEPS and
    KEYS, each LAYER held, and a save waiting.
  - `tests/check_leds.py` checks:
    - the breath's span, steps and period;
    - one state a key;
    - no light changing three times in 900 ms without an input, a beat or a save's start or end;
    - SAVE's 500 ms.
  - `--negative` makes sure it fails on SAVE at 2 Hz and on a key blinking at 2 Hz with no input.

## The npiq font

The font is original work, GPL-3.0-only with the project. Its sources are ASCII art, generated into
`ui/font_npiq.h` with `make font`. `make test` fails if the header is stale.

- **Labels** (`ui/font/label.txt`): 7 × 12 cells, advance 8, x-height 8 (rows 2–9, centred so a turned glyph
  stays on the line). Covers a–z, 0–9, and `. , - + % / :`, space and ± (byte 0xB1, `UI_STR_PM`).
- **Big digits** (`ui/font/digits.txt`): drawn on 7 × 12 and doubled to 14 × 24 with 2 px strokes, advance 15.
  The longest value, `-999`, fits a 60 px knob column.
- **Rotation pairs:** q, p, u and w are declared as `rot180` of b, d, n and m, so each pair is the same bitmap
  turned 180 degrees and cannot drift apart. A test checks this. The m was redrawn with symmetric arches for it
  (plan 07-06 decision 4), so "fm-1" turned in place reads "fw-1".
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
| time2-kit | TIME page 2 (03-07): the kick's ball at the defaults (grav 10, bounce 60, count 8, decay 15), marker on bounce 3 |
| time2-fm | TIME page 2 on FM: inverted, rise +120 ct, count 5 resting after 4 bounces, no marker |
| pitch-fm | PITCH (04-07) on FM, just intonation owned, a rising bounce past the LENS (over-range) |
| pitch-cloud | PITCH on CLOUD: 12-TET, spread 30, DRIFT 15, both voices sounding |
| pitch2-cloud | PITCH page 2 on CLOUD: the DRIFT figure |
| pitch-kit | PITCH on the KIT: no pitch, one label |

`time-kit` and `time-fm` are built from the demo pattern through `live_time`, like `--scene demo`.
`tests/check_stage_png.py` checks them too: no red, text contrast, a label on every band, the LENS text in the
focus band only, and nothing but the ZERO-LINE on the pages past the length. `time2-kit` and `time2-fm` come from
`live_rico`; the checks add: bands 1, 2 and 4 only in the voice's colour, GRID grey, black and white text; every
text there white; the hit's bar the full 30 px; band 3 the focus LANE. `tests/test_live.c` checks the figure against
the physics in float (landings, arcs and ticks within 1 px over 2 000 random settings and the extremes) and band 3
against page 1's focus band, pixel for pixel.
The `pitch-*` scenes run the engine itself on the PITCH demo (`npiq_pattern_pitch_demo`, KEYS and WARM) until a
set moment, so the voices' dots are the render's own pitch words. `tests/test_ui.c` checks a dot's row against its
cents to 1 px, the clip and mark past ±50 cents, and that band 2 lights only the sounding voices' classes.

The PNG writer (`host/png.c`) writes only IHDR, IDAT and IEND, so its bytes depend on the pixels alone.
