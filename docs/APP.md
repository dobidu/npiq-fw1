# The npiq app on fm1-base

`app/npiq` is the firmware: fm1-base's platform with npiq's `core/` (sound) and `ui/` (screen) wired in. It runs
in two places:
- **fm1-base's host simulator.** `make test` covers it.
- **The FM-1.** `make app-device` builds the package; **installing waits for M0** (docs/M0-CHECKLIST.md).

## How it is put together

| Piece | Where | Built as |
|---|---|---|
| the app: render, screen, input | `app/npiq/app.c` | inside fm1-base's unity build (device/unity.c, host/plat_host.c) |
| `core/` | `app/npiq/units/core_unit.c` #includes core/'s .c files | one -O2 unit (`o2`) |
| `ui/` and the STAGE fixtures | `app/npiq/units/ui_unit.c` #includes ui/'s .c files and `host/ui_fixtures.c` | one unit, -Os on the FM-1 (`os`) |
| the LANES and STEPS mode | `app/npiq/live.c`, `app/npiq/steps.c` (no platform call; host-tested by `tests/test_live.c`, `tests/test_steps.c`) | in the `ui/` unit |
| settings | `app/npiq/fm1.toml`, `app/npiq/app.h` | |

fm1-base takes `o2` units only from under the app's directory, so each wrapper unit includes the real sources.
Nothing is copied, and fm1-base is not changed.

### Settings that come from the budgets

| Setting | Value | Why |
|---|---|---|
| `ram_layout` | `"packed"` | docs/BUDGETS.md: the fixed layout is 11 KiB short with a 256 KiB TAPE |
| `FM1B_UAC_DEEP` | 1 (app.h) | the render may use 60 % of the block; USB audio keeps a half more in hand |
| `APP_CANVAS_PX` | 240 × 48 | one STAGE band (docs/UI.md) |
| `APP_STORE_MAP` | 0x97000, 0x99000, 0x9B000 | docs/FLASH-MAP.md; `check_store_map.py --app-h` compares them |
| `companion` | true | `plat_file_*` for the projects (phase 7) |
| `APP_SYSEX` | app.h | `app_sysex`: MTS SysEx from USB into the user TUNING tables (plan 04-09, docs/MIDI.md) |
| `ble` | false | JieLi's radio libraries are not GPL-compatible |
| `lcd_slow_newer` | true | the newer panel (flash 0xB36014) |
| `id_prefix` | `FM-1_4797` | provisional (docs/BUILDING.md) |

## Audio

`app_render` calls `npiq_render` (instrument mode, the demo beat; PLAY starts it) and does nothing else to the
samples. `app_panic` calls `npiq_panic` (docs/CORE.md, "Panic"). On the FM-1:
- **RAM code.** Every function on the audio path is marked `NPIQ_HOT` (`core/util/hot.h`). The wrapper unit
  defines it as fm1-base's `PLAT_RAM_CODE`, so the path runs from RAM, clear of XIP cache misses. On the host,
  and in `core/` itself, the macro is empty.
- **Far call.** `app_render` reaches the path through `PLAT_FAR`.
- **Inline helpers.** Small helpers that set-up code calls too (the RNG) are `NPIQ_INLINE`
  (`always_inline`), not RAM code. A RAM function called from flash code does not reach (the linker's
  "relocation truncated to fit").
- **The build's check.** `tools/ramcode.py` confirms that the RAM code calls only RAM code: 17 304 B in
  26 functions (03-03), of `NPIQ_RAM_RAMCODE` (24 576 then); 29 464 B in 89 functions with the FM (04-03), of
  32 768 (the line moved at the 04-03 checkpoint). Helpers that set-up code and the render both call
  (`npiq_kit_use`, `npiq_kit_reseed`, the clock's clamp) are inline, for the same reason. The FM pool's set-up is
  RAM code itself (it shares the audio path's helpers); the engine's set-up reaches it through `NPIQ_FAR`.
- **The CLOUD pool (04-06).** `NPIQ_CLOUD_RAM` in `app/npiq/units/core_unit.c` says where its code runs. 0, the
  build since the 04-06 checkpoint (XIP until M0), puts it in XIP, and the calls between it and RAM code go through
  `PLAT_FAR` (`NPIQ_CLOUD_FAR`, vouched for in `fm1.toml ram_code_allow`): 29 568 B of RAM code. 1 makes it RAM code:
  36 032 B, over the 32 768 line (docs/BUDGETS.md, "The CLOUD in the render").

In the simulator the audio is core/'s render. `tests/check_app_sim.py audio` taps PLAY, records 10 s and compares
them with `npiq_render --instrument`'s output. The simulator records 16 bits (`(int16_t)(s / 2^23 * 32767.0f)`)
and starts recording a few blocks after boot, so the check converts the same way and finds that block offset.

## Screen

`app_frame` reads the input, updates the STAGE's view model, and redraws at most **two** dirty bands per frame
(HANDOFF 5.5.8; `expect bands_max 2`). For each band:
1. `ui_stage_band` draws it into fm1-base's canvas `cv_px` (no buffer of npiq's own).
2. The app swaps each pixel's bytes in place, because fm1-base's `lcd_blit` sends memory as is and the panel
   reads big-endian.
3. `lcd_blit(0, 40·k, 240, 40)` sends it.

The LANES are drawn from the pattern (`app/npiq/live.c`): one dot per step played (per instrument on the KIT) at
the DEVIATION the sequencer applies (`npiq_seq_planned_dev`, the scheduler's own code; JITTER as the halo), and a
cursor on the step each TRACK last played (its `playhead` word). The page shown is the playhead's. The boot screen
is the demo pattern stopped, the same screen `host/ui_render --scene demo` draws. `tests/check_app_sim.py png` compares
the simulator's shot with it, pixel for pixel in RGB565. Platform messages (`app_say`) show in the knob band for
1.3 s, in lowercase.

## STEPS (plan 03-04)

The keyboard writes the pattern (docs/CONTROLS.md, "Keys"). `steps.c` is pure C: it holds the mode, the page, the
KIT's focus instrument, the entry type and the held key, turns key edges and encoder turns into edits, and keeps
them in a queue of 32 (`steps_op`, 8 B each). The app calls `steps_apply` at the handover, between
`npiq_edit_begin` and `npiq_edit_publish`, after its own `want` deltas; nothing else writes the pattern. While a
publish is PENDING or STALE the edits wait; none is lost, and a 33rd is refused and counted.

What the LEDs and the LANES show is `shown()`: the pattern the UI last wrote, plus the queued edits
(`steps_preview`, a copy into `shown_pat`, rebuilt only when either changes). `tests/test_steps.c` checks on 1 000
random edit sequences that the preview equals what `steps_apply` writes.

A step's time lock is held so that DRAG (TRACK + the focus instrument's on the KIT, itself held to half a step) +
lock reaches ±half a step exactly, in samples, as `core/seq` dev_of clamps it. KNOB 1 shows the lock the sequencer
applies (`steps_effective_lock10`, from `npiq_seq_planned_dev`), so after a div, BPM or DRAG change the screen
shows what plays.

**RAM added** (static, the app's): `steps_state` 280 B, `shown_pat` 2 528 B (one `npiq_pattern`), and a few
words: about 2.8 KiB. No allocation; `core/` and `sizeof(npiq_engine)` are unchanged.

## KEYS and real-time recording (plan 03-05)

`keys.c` is pure C, like `steps.c`: the octave, the armed flag, REC's tap/hold timing and the key edges. In KEYS the
frame's new presses become `npiq_note`s, pushed with `npiq_note_push` (a full queue drops the note: `notes_full`).
Since 04-03 a key on TRACKS 1–3 is remembered (its note and TRACK, `keys_state.sounding`) until its release, which
puts out a key-up (velocity 0) first in the frame; one that does not fit goes out at the next frame, and its key
plays no new note meanwhile. Leaving KEYS, `keys_release` puts out every one still held (`keyups`). SEL + ALGORITHM
with the focus on FM writes the factory patch with `npiq_fm_patch_select` (`fm_patch`); with the focus on CLOUD
(04-06), `npiq_cloud_patch_select` (`cloud_patch`). A key on CLOUD sounds on the CLOUD pool the same way.
Each frame, before the handover, the app reads every stamp (`npiq_note_taken`); armed and playing, each becomes a
`STEPS_OP_RECORD` edit in STEPS' queue, so it is applied, previewed and deferred exactly like a step entered by hand
(the preview property in `tests/test_steps.c` includes recorded notes). The lock uses the stamp's half step, so a
tempo change between note and handover cannot push it past the sequencer's reach.

Latency in the simulator: keys read every 1 ms, then the next block start (≤ 5.8 ms): ≤ 6.8 ms. A frame (STAGE
drawing) every 15.9 ms. The device's figure is 03-07 [M0]'s.

**RAM added** (static, the app's): `steps_op` grew from 8 B to 20 B for the recorded note's step, length, divisor,
DEVIATION and half step: `steps_state` 280 → 672 B; `keys_state` 32 B; the last recorded stamp 20 B (host checks) and
a counter: about 0.45 KiB. On the stack, `input()` holds 16 notes (128 B). core/'s queues are in `npiq_engine`
(docs/CORE.md).

## TIME, page 1 (plan 03-06)

ENV sets the view model's `screen` to TIME and marks every band dirty (two a frame, as always); HOME sets it back.
On TIME, `lane_build` calls `live_time` (docs/UI.md) for the focus TRACK, the KIT's focus instrument (`st.inst`, SEL +
ALGORITHM) and STEPS' page in STEPS; a change of the focus TRACK's playhead redraws all four bands (the other
TRACKS' playheads redraw nothing). ENV is lit while TIME is open.

KNOB 1–4 on TIME go to `time_knob`: on the KIT the focus instrument's DRAG, JITTER, chance and RICOCHET count, off
the KIT the TRACK's DRAG and JITTER (the STAGE's `knob`) and its chance and count. Their pending deltas are kept per
instrument (`want.idrag10[8]`, `ijitter[8]`, `ichance[8]`, `irico[8]`) and per TRACK (`tchance[4]`, `trico[4]`):
a focus change while a publish is PENDING leaves each delta on the instrument it was turned for. The handover
applies them after the TRACK settings (an instrument's DRAG is held against the KIT TRACK's new DRAG), before STEPS'
queue. A chance is shown as chance and stored as `drop` = 100 − chance (docs/SEQ.md). SELECT stays the focus TRACK's
DRAG; a held step keeps KNOB 1–2 as its lock and chance, as on the STAGE.

**RAM added**: `want` + 160 B (six arrays of `int`), `ui_stage` + 18 B; host only: two arrays of 8 for the hit and
DEVIATION snapshots.

## TIME, page 2 (plan 03-07)

ENV in TIME turns the page (`ui.tpage` 1 ↔ 2, every band dirty); HOME returns to the STAGE and forgets the page, so
the next ENV opens page 1. On page 2 `lane_build` calls `live_rico` (docs/UI.md): the figure of the focus voice's
ball (bands 1–2), page 1's focus band (band 3), the velocity bars (band 4). A change of the focus TRACK's playhead
redraws band 3 only.

KNOB 1–4 on page 2 go to `rico_knob`: grav, bounce, count and decay of the KIT's focus instrument, or of the TRACK.
Their pending deltas are kept per voice like page 1's (`want.igrav[8]`, `ibounce[8]`, `idecay[8]`, `tgrav[4]`,
`tbounce[4]`, `tdecay[4]`; the count is page 1's `irico` / `trico`) and the handover applies them in
`npiq_pattern_rico_set`'s ranges. Labels: grav, bounce, count, decay; a held step keeps KNOB 1–2 as its lock and
chance and blanks KNOB 3–4.

**The marker.** Each frame on page 2, `follow_render` reads the focus voice's `rico_k` once (core/'s last bounce:
0 the hit, k bounce k). Playing and not `NPIQ_RICO_K_NONE`, that ball is filled; stopped, none. A change marks bands
1–2 dirty only. Bounces closer than a frame (15.9 ms in the simulator) may be skipped; one ball's are never shown out
of order (one read a frame, and `rico_k` only moves forward within a ball). On page 1 and the STAGE nothing reads it.

**RAM added**: `want` + 144 B (six arrays of `int`), `ui_stage` 3 124 → 3 198 B (`page` and the 72 B `ui_rico`), `ui` about 8 B. Host only:
the bounce-gap measure (`gm`), the fixture voice and a counter.

**Host only.** `expect gaparm 0` makes `app_render` render one sample a call until the KIT focus instrument's next
hit and first bounce have sounded. This is exact, because the output does not depend on how a render is split: the
goldens check block size 1. `expect rico_fixture 0` makes the focus voice inverted with rise +120 ct at the next
handover. No control edits rise (PITCH, phase 4) or the direction (phase 7) yet, and `time2.txt` and
`make demo-rico` need such a ball. Neither exists on the device.

## PITCH (plan 04-07)

LFO opens PITCH (`UI_SCREEN_PITCH`, `ui.ppage` 1), LFO again turns its page; HOME and ENV leave it as from TIME. Each
frame on PITCH `follow_render` reads the focus TRACK's two pitch words and two DRIFT words once (core/'s
`pitch_word`, `pitch_drift`, written at the end of each render call); a change redraws the bands that show them
(page 1: bands 2–4; page 2: 1–4). When anything of bands 0–4 is dirty it builds the whole view once with
`live_pitch` (docs/UI.md) from the PITCH settings the knobs show (`cur_pitch`) and those words; `lane_build` does
nothing on PITCH.

KNOB 1–4 go to `pitch_knob`. A PITCH edit is not a delta: the whole block the knobs show is kept in
`want.pblk[2]` (FM, CLOUD) with `want.pset[2]`, so the first turn on a TRACK that plays its patch's pitch copies the
patch's values (`live_pitch_patch`, from the requested factory patch) and sets own 1; SEL + LFO keeps the block with
own 0. The handover writes it with `npiq_pattern_pitch_set` (core/ clamps) in the same publish as the STAGE's deltas;
while a publish is pending it waits in `want` like them. The render applies a changed block at its next call
(docs/CORE.md, "PITCH per TRACK").

On the device `live_pitch` reads the TUNING table through `NPIQ_FAR(npiq_tuning_get)`: the UI unit is XIP code and
`npiq_tuning_get` RAM code (`app/npiq/units/ui_unit.c` defines `NPIQ_FAR` as `PLAT_FAR`).

**RAM added**: `want` + 36 B (two 16-byte blocks, two flags), `ui` + 24 B (page, the words seen, the buttons lit),
`ui_stage` 3 198 → 3 266 B (`ui_pitch`, 68 B). The canvas is unchanged.

## SOUND (plan 04-08)

EDIT opens SOUND (`UI_SCREEN_SOUND`, `ui.spage` 1), EDIT again turns its page; HOME, ENV and LFO leave it. The view
is built whole once a frame, with `live_sound` (docs/UI.md), when anything in bands 0–4 is dirty. It is built from:
- the sound blocks the knobs show (`cur_fm_sound`, `cur_cloud_sound`: what waits in `want`, else the pattern's);
- the factory requests;
- the FM's focus operator (`ui.sop`);
- SEL as the knob row last showed it (`ui.ssel`: a press or release redraws the knob row with the LAYER's labels).

A playhead does not redraw SOUND (no LANE), and `lane_build` does nothing on it.

KNOB 1–4 go to `sound_knob`. As on PITCH, an edit is not a delta. The whole block the knobs show is kept in
`want.fsnd` / `want.csnd` with `want.sset[2]`:
- The first turn on a TRACK that plays a factory patch copies that patch (`fm_in_force`, `cloud_in_force`), records
  its index in `factory` and sets own 1.
- The FM's focus operator knob changes only `ui.sop`.
- **SEL + EDIT** keeps the block with own 0 and the current request as `factory`.
- **SEL + ALGORITHM** on FM or CLOUD sets the request and, in the same frame, the block with own 0 and the new
  factory index. Until the render takes the block, own 1 keeps the pattern's patch playing, so the switch happens in
  one call.

The handover writes the blocks with `npiq_pattern_fm_sound_set` / `npiq_pattern_cloud_sound_set` (core/ clamps).
While a publish is pending they wait in `want`. The render applies a changed block at its next call, and each voice
hears it from its next note (docs/CORE.md, "Sound per TRACK"). PITCH's `patch` values (`live_pitch_patch`) now come
from the patch in force: the block's own, else the requested factory patch.

**RAM added:**
- `want` + 130 B (the two blocks, two flags);
- `ui` + 3 B (page, focus operator, SEL seen);
- `ui_stage` 3 266 → 3 384 B (`ui_sound`, 118 B).

The canvas is unchanged. On the host only, the drawn bands are also hashed (`band_snap` / `bands_moved`, the
knob-moves-pixels check in `app/npiq/tests/sound.txt`).

## MTS SysEx (plan 04-09)

`app_sysex` (`APP_SYSEX`, main loop) hands every USB SysEx frame to `npiq_mts_parse` (docs/MIDI.md, docs/PITCH.md).

- **Return value.** MTS frames are the app's (1), whether taken or refused. Every other frame returns 0 and goes on to
  the platform.
- **The app's bank.** `tbank` is the source of truth: the parser writes it, and the PITCH screen draws band 1 from it,
  never from the render's copy.
- **Handover.** Once a frame, after the pattern handover, `tuning_handover` publishes the whole bank when it changed
  (`npiq_tuning_publish`).
- **Pending publish.** While a publish is pending, the bank waits and is counted in `bank_waits`. Later frames keep
  writing `tbank`, so the next publish carries all of them: a burst becomes one handover and loses nothing.
- **Redraw.** A taken frame that changes the table the PITCH screen shows (page 1, the focus TRACK's table) redraws
  band 1.

Probes (`app_expect`):

- `mts_taken`, `mts_length`, `mts_byte`, `mts_checksum`, `mts_program`, `mts_clamped`, `mts_mismatch`;
- `bank_publishes`, `bank_waits`, `bank_takes` (the render's), `bank_pending` (a publish not yet taken, or a bank not
  yet published);
- `bank_same` (the render's bank equals the app's, every byte);
- `tunT_C` (table T's offset for class C, hundredths of a cent, the app's bank);
- `pv_tunC` (the PITCH view's band 1, tenths).

Scripts:

- `tests/mts.txt` (in `make app-test`) covers every form, the refusals, other SysEx, the clamp, and a burst of 128
  single-note frames with the render held.
- `tests/mts_demo.txt` (in `make demo-app`) writes `mts_demo.wav`.

## SIGNAL (plan 05-05)

A tap on FX opens SIGNAL (`UI_SCREEN_SIGNAL`, `ui.gpage` 1), FX again turns its page; HOME, ENV, LFO and EDIT leave
it. FX's tap and hold are told apart as REC's (`fx_button`: released within 300 ms with no key meanwhile is a tap).
FX held is its LAYER: white key 1 calls `npiq_engine_pump_hit`; `ks.fx_down` and `st.fx_down` keep the keys from
playing or editing (key-ups still go out).

The knobs edit whole blocks kept in `want` (`gsig[4]` with a bit per TRACK, `mst`, `fx`, `pump`), read back through
`cur_sig`, `cur_master`, `cur_fx`, `cur_pump`; the handover writes them with `npiq_pattern_signal_set`,
`_master_set`, `_fx_set`, `_pump_set` (core/ clamps). ALGORITHM (`wear_turn`) edits the master WEAR macro on every
screen: the old per-TRACK `wear[]` placeholder is gone.

The scope (`static npiq_scope scope`, 1 036 B) is attached at init and on only while page 1 is shown
(`set_screen`). `signal_frame` runs once a frame on SIGNAL: the PUMP word joins the curve; if none of bands 1–3
waits, the live bands take turns: page 1 takes the residual at most every 125 ms (torn-safe, `live_scope_keep`;
`ui.scope_torn` counts drops), then the curve; the view is rebuilt with `live_signal` when band 0 or 4 waits.

Probes (`app_expect`, prefix `sig_`): `page`, `lens`, `pump`, `echo`, `reverb` (the focus TRACK's), `etime`,
`esync`, `efb`, `etone`, `eret`, `rdecay`, `rdamp`, `rret`, `key`, `depth`, `attack`, `hold`, `release` (as the knobs
show them), `pat_wear`, `pat_depth`, `pat_eret`, `pat_pump` (the pattern's), `hits` (core/'s PUMP hits), `asked`
(hits asked from FX's LAYER), `scope_on`, `scope_n`, `torn`, `kept`, `res_moves`, `res_snap` / `res_since`, `res_peak`,
`ring_peak`, `ring_res`, `curve_max`, `fxdown`, `label0`..`3`; and `lit_fx`. `wear` is now the master macro.

Scripts: `tests/signal.txt` (in `make app-test`, checked by `check_app_sim.py signal`) and `tests/signal_demo.txt`
(in `make demo-app`, writes `signal_demo.wav`).

**RAM added:** the scope 1 036 B; `want` + about 60 B; `ui` + about 40 B; `ui_stage` 3 384 → 4 024 B (`ui_signal`,
640 B). `.data+.bss` 116 660 → 118 844 B. The canvas is unchanged.

## Wear visual and the strobe guard (plan 05-06)

- **Each frame.** `wear_edit` copies the master WEAR macro (`cur_master()->wear`, as ALGORITHM shows it) and
  `ui.clean` into the view model. If the stage changes (0–32 / 33–65 / 66–100), or the value changes from 33 % up,
  or CLEAN SCREEN changes, bands 1–4 are dirty as an **edit**.
- **The tick.** `wear_anim` steps `ui.wear_tick` every 250 ms while WEAR ≥ 66 and CLEAN SCREEN is off, and dirties
  bands 1–4 as **animation**.
- **Classes of dirty band.** `app_frame` sorts them into two classes:
  - **edits**: set by the input, the handover, `wear_edit` or the platform messages; bands 0 and 5 always count
    here;
  - **animation** (`ui.anim`): set by `follow_render` (the playheads, SIGNAL's live bands, PITCH's words, TIME
    page 2's marker) and by `wear_anim`.

  A band that is also an edit is an edit.
- **Drawing order.** Edits are drawn first, in band order, then animated bands in band order, with at most two bands
  a frame. The strobe guard (`strobe_may`, docs/UI.md "Wear visual") may hold an animated band. A held band keeps
  its dirty bit; at 1 s it is drawn anyway and counted in `strobe_forced`.
- **The meter.** `draw_band` measures each drawn band's luminance (`ui_lum_band`, before the byte swap) into the
  meter, and `strobe_frame` counts the regions' changes once a frame.

**Simulator.** `app_host_cmd` (`APP_HOST_CMD`): `clean 0|1` sets CLEAN SCREEN. Probes:

| Probe | What it returns |
|---|---|
| `clean` | the CLEAN SCREEN flag |
| `wear_ui` | the model's WEAR |
| `wear_tick` | the animation tick |
| `wear_snap` / `wear_since` | a snapshot of the tick, and ticks since it |
| `flash_max` | the meter's most changes of a region in a second |
| `flash_reset` | a fresh meter from the screen as drawn |
| `strobe_held`, `strobe_forced` | holds, and draws forced at 1 s |
| `wear_skipped` | bands left unworn because they had more than 20 text boxes |
| `lum0`..`lum5` | each band's luminance, 0..10 000 |
| `dirty0` | band 0 waiting |

**Scripts.** `tests/wear_ui.txt` is in `make app-test` and checked by `check_app_sim.py wear_ui`.
`tests/wear_ui_demo.txt` is in `make demo-app` and writes `wear-ui-SCREEN-WEAR.png`.

**RAM added:** `ui` + about 600 B (the meter, 15 regions × 8 change times). `ui_stage` + 3 B. `ui_band` 16 → 180 B,
which lives on `draw_band`'s stack. `.data+.bss` 118 844 → 119 452 B. `.app_ram` is unchanged at 44 928 B.

## Projects (plan 07-02)

The project format is in docs/PROJECT-FORMAT.md, and where it lives in flash is in docs/FLASH-MAP.md. The keys
are in docs/CONTROLS.md (SAVE, SAVE held).

**Slots.** There are 8 slots, fm1-base A/B files PROJ0–PROJ7. The current slot is kept in `OBJ_SETTINGS`.

At boot the app:
1. reads the settings;
2. reads `OBJ_TUNING`;
3. scans the 8 slots: a file that is there but refused is **locked**;
4. decodes the current slot into the boot pattern, the SCENES, the morph and the tempo. An empty or refused slot
   boots the demo beat, as before 07-02.

A loaded project's factory patches are selected on the engine (`npiq_fm_patch_select` / `cloud`), so an own-0
sound plays the factory patch it was saved with.

**The save state machine.** It has two states, IDLE and PENDING(slot).

- A SAVE tap asks for the current slot. SAVE + REC + white key asks for a copy into that slot.
- A locked slot is refused (`locked`).
- While a save is PENDING:
  - another ask for the same slot shows `wait`;
  - an ask for another slot, or a load, is refused (`busy`).
- The write happens in `slots_frame`, after the handover. It waits until all of these hold:
  - the transport has been stopped (`playing` and `play_req` both 0) for 500 ms (`SETTLE_MS`), with no KEYS
    note sounding. An erase holds the sound for 8–17 ms, so the tails go first (RT-01 of the 07-02 RT review);
  - nothing is waiting for the handover (`want`, the STEPS queue, the SCENES);
  - no load or undo is pending.
- The write itself:
  1. `plat_file_begin`;
  2. `npiq_project_encode`, streamed into `plat_file_write` from the live pattern and SCENES (no buffer);
  3. `plat_file_commit` with the encoder's CRC-32. fm1-base reads the data back and checks it.
- If it worked, the slot is unlocked and becomes current.
- There is at most one erase a frame. After the project, a later frame writes `OBJ_TUNING` if MTS changed it.
- KNOB 1's column then shows the slot over `saved` or `fail`.
- A load or a copy that changes the current slot marks the settings. They are written once the slot has not
  changed for 2 s (`SLOT_HOLD_MS`), with the same quiet rule, so browsing the slots writes once. Nothing is
  written while playing.

**Load.** A load waits for the edit copy. If a publish is PENDING it waits a frame, and is never dropped. Then:
1. Every waiting edit is dropped: `want`, the STEPS queue, a held step, and the KEYS notes (they get their
   key-ups).
2. The state before the load is kept for the undo.
3. The file is decoded into the edit copy.
4. The pattern is published. In the same frame, after the publish, the tempo (`npiq_set_bpm`) and the factory
   patches follow (RT-02).

The load happens at once, playing or not. An empty slot loads the boot pattern.

**Undo.** There is one snapshot: a pattern, two SCENES, the morph, the tempo and the slot. It holds the state
before the last gesture. The pattern lives in `boot_pat`, which is free once `npiq_init_instrument` has copied it.
The rest is 96 B of `.bss`. The 8 KiB SRAM spare holds: free 9 520 B, was 9 824.

- A gesture's first change takes the snapshot from the edit copy, before the changes, and from the SCENES and
  morph as last published.
- A gesture starts when more than 1 s has passed since the last edit (`GESTURE_MS`).
- A load, an undo and a SCENE pick (OP5 / OP6) are each a gesture of their own.
- Undo swaps the snapshot and the state, so a second undo is a redo. It drops the waiting edits as a load does.
- Undo never writes the flash.
- Undoing a load also gives back the previous slot. The settings keep the loaded slot until the next save or load.

**The companion.** It lists `proj1.npq`–`proj8.npq`, read only (`app_file*`). `app_file_busy` is 1 while a
save waits or the transport plays.

**Probes and commands.**

| Probe | What it returns |
|---|---|
| `slot` | the current slot, 1–8 |
| `set_slot` | the slot as `OBJ_SETTINGS` holds it (0: none) |
| `saves`, `loads`, `undos` | counts |
| `save_rc` | the last save: 0 saved; −1 begin, −2 a write, −3 commit, −4 `OBJ_TUNING`, −5 the settings |
| `save_state`, `pending_slot` | 0 IDLE / 1 PENDING; its slot 1–8 (0 none) |
| `locked` | a bit per slot |
| `file_writes`, `slot_refused` | project writes begun; asks refused (locked, busy) |
| `undo_have`, `tun_unsaved`, `slot_down` | a snapshot kept; MTS changes not yet saved; SAVE's LAYER held |
| `bpm` | the tempo, hundredths of a BPM |
| `pat_hash`, `proj_hash` | FNV-1a of the published pattern, and of the pattern, SCENES, morph and tempo |
| `proj_snapK`, `proj_sameK` | (K 0–3) keep `proj_hash`, which survives `power`; then 1 if the project is that one |

| Command | What it does |
|---|---|
| `save_cut N` | the next save's power goes after N bytes of its project (no commit) |
| `save_fail 0\|1` | every project write fails. fm1-base's `flash_fail` fails the store objects only |
| `slot_newer K` | slot K holds a major-2 project, as a newer firmware would leave it |
| `bpm N` | the tempo; no control sets it before 07-05 |
| `tun_bad` | `OBJ_TUNING` written with another version |

`APP_HOST_REBOOT` zeroes the app's RAM on `reboot` and `power`, as a device's `.bss` is at power-on.

**Scripts.** `tests/save.txt` covers save, power, copy, undo and redo, gestures, the LAYER's keys, an empty slot,
playing, MTS, a locked slot, a failed write and a bad `OBJ_TUNING`. `tests/save_cut.txt` covers a cut after
0, 16, 1 000, 2 900 and 2 935 bytes, then a clean save. Both are in `make app-test`.

## MIDI (plan 07-03)

The map is in docs/MIDI.md. Where each part runs:

| Context | What |
|---|---|
| audio (`app_render`, XIP) | reads `plat_ticks24` at entry (on the host: the simulated millisecond), resets the tap, renders, then `midi_take`. A panel TAPE key (`midi_tape_req`, a counter word written by the main loop) is added as a frame-0 note on: the TAPE takes its key at the call's start. |
| tick (`app_tick_fast`, `APP_TICK_FAST`, 10 kHz, in the timer interrupt and inside the render, XIP) | at most 4 packets due a tick through `plat_midi_rt`. A packet it refuses waits for the next tick. Nobody listening (`midi_listen` 0): the due packets are discarded. |
| main loop, after `input()` (`midi_in_frame`) | `plat_midi_out_link` / `plat_midi_out_room(TO_USB)`. A new link, or nobody left listening, sends the all-off; a listener back forgets what was owed. Then the refused note offs again, then at most 32 messages: notes → `npiq_note_push` with `keys_id(&ks) \| NPIQ_MIDI_ID_EXT` (recorded through `stamps()` like keys); CCs → one pending value per mapped value, applied after the drain with the knobs' clamps; PC 0–7 → `load_ask`. |
| main loop, after the handover (`midi_cc_frame`) | a CC for each of the 32 mapped values that changed since last sent or taken in (`plat_midi_send`, TO_USB), leaving 8 slots of the queue free. |

STOP, `app_panic` and a slot load call `midi_all_off`. `keys_id` (keys.c) gives 31-bit ids that wrap, so bit 31 stays
MIDI in's mark. The host's `midi_deaf 1` acts as if nobody listened. Expects: `midi_*` (app.c `app_expect`).
`app/npiq/tests/midi.txt`.

## Clock in and the TAPE's USB source (plan 07-04)

The follower is `app/npiq/clockin.[ch]` (XIP, in `units/core_unit.c`); how it locks is in docs/MIDI.md "Clock in",
the source in docs/TAPE.md "Source". Where each part runs:

| Context | What |
|---|---|
| audio (`app_render`, XIP) | `clockin_call`: the render's own time line (anchor, 1/16 of each call's offset, relock past 2 ms), so a start's frame does not jitter with the call. `render_start`: the USB block (`plat_usb_audio_in`, valid this render only) when the route is on (`npiq_engine_tape_input`; none: counted `usb_in_null`), then `clockin_start_at` → `npiq_render_start_at` at the start's frame, else `npiq_render`. After it, each internal clock pulse of the tap goes to `clockin_pulse` (a ring of 8, `pw` published after the entry), and `clockin_call_end` counts the frames. |
| main loop, after `midi_in_frame` (`clock_frame`) | MIDI in's F8 / FA / FB / FC / SPP went to `clockin_rt` / `clockin_spp` there, with the port (TRS or USB). Then the todo: STOP → `npiq_transport(0)`. `usb_frame`. `clockin_frame`: the pulses read, lost and gone, the phase lock; a bpm to write → `npiq_set_bpm`, the project's `bpm100` set to the measured tempo (a save stores it, S5). |
| main loop, after `tape_frame` (`status_clock_frame`) | the status band's clock word: int, usb, trs, ext (the panel's STOP set it aside), lost; underlined when internal or locked. |

**Start.** Pulse 0 (the first F8 after FA / FB) asks for a start at its fitted time + D (3 blocks): the main loop
writes the target and the tick, a barrier, then `start_req` + 1. The render takes it once (`start_seen`), at the
nearest frame; a frame already passed starts at frame 0 (counted). FC, FA / FB and the panel's STOP set
`start_cancel = start_req` first, so a start not yet taken is never taken.

**PLAY with the clock.** STOP always stops: playing with the clock, it also sets the clock aside (`ext`) until the
next FA / FB; F8s are still measured. PLAY is refused while F8s come in (`clk_play_ignored`).

**The USB source** (SOUND page 2 KNOB 1 with the focus on TAPE, `usb_src_want`, not saved: S1). `usb_frame`, once a
frame. On: the BSP's route first (`plat_usb_audio_route(1)`, `usb_route_on`), then the core's source. Off in two
steps (audit M6): the source to bus (its 64-frame ramp), then the route off once two blocks have rendered and the
ramp is done (`tape.src_a` 0, `src_left` 0), the render reading `usb_route_on` 0 from its next call. TRACK 4
monitors the block whenever one is given, so the computer's audio hands over between the platform's playback after
the app and TRACK 4 in one block (`usbroute.txt`, checked by `tests/check_usb_route.py`).

Expects: `clk_*`, `status_clock`, `status_locked`, `usb_src`, `usb_route`, `usb_in_null`, and `tape_src_switches`,
`tape_ext_missing`, `tape_line_abs`. Scripts: `app/npiq/tests/clockin.txt`, `app/npiq/tests/usbtape.txt` (writes
build/app/usbtape.wav), `app/npiq/tests/usbroute.txt` (build/app/usbroute.wav).

## Legends and help (plan 07-05)

`app/npiq/layers.c` holds one table per LAYER state: ARP, SAVE, SAVE + REC (the copy), FX, REC in KEYS, REC in
STEPS, SEL in KEYS, SEL in STEPS. Each table has 16 blocks (`ui_block`, `ui/stage.h`). A block names a control
(`w1`, `op3`, `mono`, `last` for the unlabelled black key, `select`), says what it does (`freeze`, `rep16`, `load`,
`copy`, `hit`, `mute`, `clear`, `step`, a TRACK's name for a focus), and gives the keys it covers and a named action
(`enum layer_act`). The table is the only source of two things: the legend that bands 1-4 show, and the keys lit
under REC and SEL. It describes what `app.c`, `steps.c` and `keys.c` do; it does not drive them. The tables are const
and live in flash (XIP, `units/ui_unit.c`).

- **Who holds.** One LAYER at a time: the first LAYER button that goes down and is not ignored. A button that ARP or
  SAVE makes the app ignore never holds. REC and SEL do not exclude each other in the code, so the first one down
  keeps the legend.
- **The legend.** From the first frame at or after 300 ms held (`HOLD_MS` = `KEYS_REC_TAP_MS`), with or without a
  key pressed meanwhile, `ui.m.ovl` is `UI_OVL_LEGEND` and `ui.m.blk` points at the state's table.
  - `ui.m.hi` marks the blocks drawn strong (`layers_hi`): held keys (ARP, FX), the current slot, the focus TRACK, the
    muted TRACKS, the entry type.
  - The legend follows the sub-state from frame to frame: REC down under SAVE shows the copy.
  - A knob or encoder turned while the LAYER holds ends the legend until the button is let go, because SEL is also
    the knobs' modifier on SOUND, PITCH and SIGNAL and its rows are drawn in bands 1-4.
- **The gate.** `ui_stage_band` draws the blocks for bands 1-4 whenever the overlay is set, whatever marked the band
  dirty: an edit, a playhead, the residual, the TAPE, the wear tick or the strobe guard. Any change of `ovl`, `blk`
  or `hi` marks bands 1-4 dirty. When the overlay goes, bands 1-4 are drawn again from the current model, so the
  screen shows the state as it is now, not a copy from before the hold. Two bands are still drawn per UI cycle, at
  most. The overlay is text only: it is never worn and never red.
- **The lights.** ARP, SAVE and FX already lit exactly their keys. Under REC and SEL, once the legend shows or a key
  is used, the key lights are the table's keys:
  - a key keeps its STEPS or KEYS level (bright or mid) if it has one;
  - a listed key without a level is dim;
  - an unlisted key is off.

  A REC tap shorter than 300 ms changes no light. A step's key past the TRACK's length is not listed, because it
  does nothing.
- **HOME.**
  - A tap (let go within 300 ms) does what HOME did before (the STAGE's page, or back to the STAGE), now at the
    release.
  - Held 300 ms, it shows the help (`layers_help(screen, page)`). Its four rows are: what bands 1-4 of the screen and
    page show; HOME, ENV, LFO and EDIT and where each goes; FX, SEQ, SAVE and REC; SELECT, PRESETS, ALGORITHM (the
    focus TRACK's TIME, PITCH and SIGNAL DEVIATIONS) and MASTER (volume).
  - HOME pressed while a LAYER holds is ignored until it is let go.
  - While HOME is held, every other button and key pressed is ignored until it is let go, even after HOME is let go.
  - The knobs and encoders keep working.

Checked by `legend.txt`, `help.txt` and the self-check `tests/gen_layers_check.py`, which `make app-test` runs:

- The self-check covers each of the 8 states. It presses each of the 27 keys alone, then asks two things. For a key
  outside the table: nothing changed (the project's hash, focus, type, page, slot, saves, glitch word, PUMP hits,
  notes, mutes, morph). For a key inside it: the block's named action happened. It also checks that the lit keys are
  exactly the listed ones.
- The goldens are `legend-*` and `help-*` (`tests/golden/ui`). The simulator's shots match `ui_render`'s `app-legend-arp`,
  `app-legend-save` and `app-help-stage` pixel for pixel.
- `tests/mutate_layers.py` checks the checks.

## SETUP and the opening (plan 07-06)

**SETUP.** GLO opens it from any screen (`UI_SCREEN_SETUP`, 5). Five rows, one a band, the fifth scrolled to:

| Row | Values | What it does |
|---|---|---|
| `clean` | `off` / `on` | CLEAN SCREEN (plan 05-06): the wear visual off. The host's `clean 0|1` sets the same bit |
| `tempo` | 20.0–300.0 | the tempo, as STAGE page 2 KNOB 2: 1 BPM a detent, 0.1 with SEL |
| `clock` | `auto` / `int` | `int`: incoming F8 / FA / FB / FC / SPP are ignored (counted); the status band shows `int`; PLAY always works |
| `midi` | `on` / `off` | `off`: the owed note-offs (and Stop, if running) leave first, then nothing new goes out (notes, clock, CC); MIDI in still plays. Back `on`: the clock and notes go out from the next block (no FA mid-pattern) |
| `about` | the version | read only (a turn is counted, changes nothing) |

- **Keys.** SELECT moves the cursor (it wraps); KNOB 1 or OCT+ changes the row at once. OCT− or GLO goes back to
  the screen and the page SETUP came from (`ui.su_from`). HOME held: SETUP's help; a LAYER held: its legend.
  Everything else acts as on the STAGE (PLAY, the keys, the encoders' DEVIATIONS).
- **The settings.** `settings_t` stays 8 bytes and `SET_VERSION` 1: the three toggles are bits of `rsv[0]`
  (`SET_CLEAN` 1, `SET_CLK_INT` 2, `SET_MIDI_OFF` 4); 0 is the behaviour before 07-06, so an older record reads as
  it did. At load the unknown bits and `rsv[1]` are cleared (audit M1).
- **The write.** Leaving SETUP with a change asks the settings write that the slot uses (`sv.set_dirty`): it is
  taken stopped and settled (RT-01), at once (no browsing wait). A failed write keeps the bits in RAM and sets
  `SU_FAILED`; the next leave, or the next slot change, writes again (audit S5).
- **The tempo** (`tempo_set(v, panel)`): the panel's path (KNOB 2, SETUP's row) is refused while an outside clock
  leads (`clock_leads`: clock `auto` and a source other than internal), and the KNOB 2 label then reads `ext`. A
  turn opens an undo gesture before the change (`slots_gesture`), so SAVE held undoes it with the edits of that
  second. The value reaches the render through `npiq_set_bpm` at its next block, as the host's `bpm N` does; the
  two recordings are equal sample for sample (`tempo.txt`, `tempo_cmd.txt`, `check_app_sim.py same`).

**The opening.** On the device it runs at every boot (`ui/opening.c`, docs/UI.md "The opening"): about 2.2 s. The
first main-loop frame is its time 0. Two bands a frame; the time is latched at each screen pass (audit M4). Any
button or key skips it, and that press (or one held since boot) is masked until let go, so it does nothing else.
The audio, the MIDI and the clock run meanwhile as after it; only the screen waits. When it ends or is skipped, the
six bands are drawn again.

**Simulator.** The opening is off unless a script says `opening 1` (kept by `power`; `opening 0` turns it off), so
every script before 07-06 boots as it did. `set_raw N` writes a settings record with `rsv[0]` N (a later firmware's
bits) for the next boot. Probes: `setup_row`, `setup_top`, `setup_val` (the cursor row: a toggle 0/1, the tempo in
hundredths), `settings_bits`, `set_bits` (the stored record's, −1 none), `su_flags`, `su_ro`, `tempo_refused`,
`clk_int_drops`, `midi_off`, `k2_label` (1 tempo, 2 ext), `page_now`, `lit_glo`, `msent_snap` / `msent_since`;
`opening`, `opening_ms`, `open_t`, `open_band`, `open_skips`.

## KEYS key-ups wait (plan 07-07)

A KEYS note goes into core/'s live queue (`npiq_note_push`, 16 entries). When the queue is full, a note-on is dropped
(`notes_full`), which hangs nothing.

A key-up used to be dropped too, leaving its FM or CLOUD note held (RT-03, found in 07-02). It is now kept in
`up_wait`: FM and CLOUD, one bit per note, 32 B. `keys_up_retry` pushes it again at the head of every frame, before
the keys, and stops at the first refusal.

Every key-up path goes through `keys_push`: the keys, leaving KEYS, and a load's or an undo's `edits_drop`. A note-on
that the queue takes clears its note's wait; this is the retrigger rule MIDI in already uses (`mid.off_wait`). The
retried key-up carries a fresh panel id. core/ releases a live note by its note (`live_own`), so the id does not
matter for the release.

The simulator's `midi_qblock 1` refuses the panel's pushes as well as MIDI in's. `keysup.txt` covers the paths above,
and `keys_up_wait` reads the set.

A failed settings write (D1 of 07-06) now says `fail` in the knob band, as a failed TUNINGs write does. It is written
again at the next leave of SETUP (`setup.txt`).

## The panel after the first device session (plan 07-08)

The first install on the FM-1 (2026-12-28) found five traps the host could not show. Their fixes, all in the main
loop (nothing on the audio path):

- **M0-UI-05, a torn band.** fm1-base's `lcd_blit` starts a DMA from the canvas and returns; the next band drawn into
  the same canvas meanwhile reached the panel inside the band before it (two tempo lines at the bottom: LANE 4's
  transfer still running while the status band was drawn). `canvas_take()` waits for the last transfer (`lcd_sync`,
  as fm1-base's `gfx.c` does) before `draw_band`, the opening and the splash write the canvas. The host counts a
  band blitted without it (`canvas_raced`, expected 0). fm1-emu copies a DMA's bytes when it starts, so it never
  shows this tear.
- **M0-UI-01, the knob value.** `EDIT_HOLD_MS` 800 → 1500 ms, `SAY_MS` 1300 → 2000 ms (HANDOFF 0.9.2).
- **M0-UI-03, SETUP's toggles.** KNOB 1 sets a toggle row by its direction (clockwise: `clean` on, `clock` `int`,
  `midi` on), so a turn spread over frames no longer flips the row on and back off; OCT+ still flips once a press;
  a turn into the state the row already has changes nothing and writes nothing.
- **M0-UI-04, SAVE's undo.** Let go before 300 ms: save. Between 300 ms and `SAVE_UNDO_MS` (1000): nothing. From 1 s
  held with no key, KNOB 1's column says the slot over `undo`, kept up while held; the release undoes. A key or REC
  meanwhile cancels and takes the word back.
- **M0-UI-02, navigation.** HOME and FX act at the release when let go within `NAV_TAP_MS` (600 ms) with nothing
  used (a key, another button for FX, a knob or encoder turn): before, a press of 300–600 ms went nowhere. Held
  longer they are a peek (help, legend) and keep the screen. Every page starts at 1 at boot (was 0, read as 1).

**The navigation walk** (`tests/gen_nav_check.py`, run by `make app-test`): a model of the documented navigation
drives 400 seeded steps (taps, slow taps, peeks, FX with a turn, GLO and OCT- in SETUP, knob, focus and WEAR turns);
after each step the app's screen and page must be the model's, and `stale` must be 0: every band on the panel equals
a fresh paint of the state, so a redraw the app forgot fails the walk. `make emu-nav` (a hint) plays 23 steps on the
real binary in fm1-emu and compares each screen with the simulator's, as RGB565: 23 of 23 identical on 2026-12-28.

## Measuring build (plan 08-01)

The app measures itself on the FM-1. It reports the numbers over USB-MIDI, and its states can be set from the
computer. The host tests are `app/npiq/tests/perf.txt` and `perf_log.txt`, checked by `tests/check_perf_log.py`.
`tests/mutate_perf.py` runs the mutation tests (18 of 18 caught).

### The probe

`app_render` times itself with the 24 MHz TIMER4 (`midi_now`):

- the time runs from the start of the render to the end of its last step;
- one tick is 15 cycles at 360 MHz;
- the counter wraps every 178.9 s, and an unsigned difference is exact across the wrap.

The core cycle counter is not used. `fm1_perf.h` says that starting it may also arm fault exceptions, and whether
that is safe while the app runs is not known. The measured time is wall time: the 10 kHz tick, the USB interrupts
nested in the render and the XIP cache misses are all inside it. That is the real cost against the deadline.

For each 256-frame block:

- t = ticks / 16, which is sixteenths of a tick a frame, clamped to 4 194 303;
- t is added to the window's sum (unless that would pass 2^31: then `sat` is set and the window stops);
- the max is kept;
- one of 8 bins is counted: bin = (t × 843) >> 20, which makes 7 equal bins up to the deadline (8 704 sixteenths =
  8 160 cycles at 360 MHz), and bin 7 for anything past it. The 4 896-cycle ceiling falls in bin 4.

A call that is not 256 frames is counted in `odd` and not timed. The counters are written only by the render. The
main loop reads them between two reads of a sequence word, and asks for a reset with a request word that the
render honours at its next call. The probe costs 38 instructions a block (objdump; the limit was 40).

### The readout

fm1-base's log ask (`F0 7D 4C 47 F7`, `APP_LOG`) is answered with 11 lines, each 40 ASCII characters at most:

```
npiq perf 1 build <fm1-base build, hex>
state <user|w1|w2|w3|w4|demo|midi> khz <plat_cpu_khz>
render n <blocks> mean <cycles a frame> max <cycles a frame>
bins0 <per mille of bins 0..3>
bins4 <per mille of bins 4..7>
nested <10 kHz ticks inside a render> odd <calls not of 256> sat <0|1>
audio cpu <plat_cpu_pct> xruns <plat_xruns>
ui bands <most bands one UI frame drew> over <frames over 2> pass <longest main-loop pass, us>
stack main <bytes never touched> irq <bytes>      (-1 without crash_history)
midi sent <packets> late <packets sent over 1 ms after their time>
np taken <NP frames> refused <NP frames>
```

Notes on the figures:

- Cycles a frame are worked out with the measured clock (`plat_cpu_khz`, or 360 MHz before it is known).
- `nested` is a lower bound: a tick between the render's first step and the flag is not counted.
- `fm1.toml` sets `crash_history = true` (Carlos, checkpoint D1-a), so the stacks are painted at start and a crash
  is kept in the platform's own sector. That sector is read with `fm1_remote.py crashes`, never with `--clear`.

### NP commands: `F0 7D 4E 50 cmd [level] F7`

| cmd | Effect |
|-----|--------|
| `R` | Zero the counters: the render's at its next call; the UI's, MIDI's and the bands' at once |
| `W n` | The worst case at level n (1..4), described below |
| `D` | The demo again. Ends a measuring state |
| `M` | The AC-20 pattern: the demo beat at 120 BPM, a DRAG on each sounding TRACK (+5.0, −3.0, +8.0 ms), JITTER 40 with its seed fixed, no TAPE. Starts from the first step |

Anything else, or a level outside 1..4 or with a byte too many, is refused and counted (`refused`).

The worst case's levels each add to the one below:

- **W1:** the KIT, 16 steps at 1/32, every instrument at velocity 127, RICOCHET at its most, JITTER 100 live.
- **W2:** + FM, on algorithm 7 with feedback 7, DRIFT and vibrato at their most.
- **W3:** + CLOUD, pulse with both oscillators.
- **W4:** + the TAPE recording and playing slices, WEAR 100, echo feedback 120 %, reverb 100, PUMP 100, and the
  SIGNAL screen.

All levels run at 300 BPM and play at once.

A measuring state lives in RAM only:

- it is built in the edit copy and published as a load would be;
- SAVE and the copy are refused with `busy` while W or M is in force;
- a load, D or a restart ends it.

### Device tools: `tools/device/`

- **`npiq_perf.py`**
  - read / reset / worst N / demo / midi / log SECS: a CSV under `$HOME/npiq-private/perf/`;
  - sends LG and NP frames only.
- **`midi_expect.py`**
  - writes M's note-ons from the host render (`make midi-expect` → `build/device/midi_expect.csv`).
- **`midi_timing.py`**
  - capture live, or compare a CSV or an Ableton `.mid`, against that list;
  - pairs notes by order within (channel, note); a lost or extra note fails;
  - takes out the offset and the drift; PASS when the max is within 1 ms.

`make test-tools` runs their self-tests. The session is in `docs/DEVICE-TEST-08-01.md`.

## What render and UI share

The two patterns, through the handover (docs/CORE.md, "Pattern handover"), and single words: the transport and
panic requests one way; `ack`, `live`, `playing`, the playheads and the counters the other. The view model is
the UI's alone. A control's turn goes into the writable pattern; while a publish is pending it waits in the app
and goes in with the next one.

## Build and run

```sh
make app-test      # host simulator: builds it, runs app/npiq/tests/{stage,audio,controls,steps,keys,time,time2}.txt, checks the results
make demo-steps    # the STEPS session for listening and looking (plan 03-04): build/app/steps/
make demo-keys     # real-time recording for listening and looking (plan 03-05): build/app/keys/
make demo-time     # the TIME screen for listening and looking (plan 03-06): build/app/time/
make demo-rico     # TIME page 2, the RICOCHET figure, for listening and looking (plan 03-07): build/app/rico/
make app-device    # the .fwsc in app/npiq/build/ (gitignored): NOT installed before M0
app/npiq/build/host/npiq_host SCRIPT.txt OUTDIR    # any simulator script (platform/fm1-base/host/plat_host.c lists the commands)
```

The device build prints fm1-base's checks: RAM code, inlined 64-bit multiplies, soft doubles, register access,
image and SRAM size. `stack_check` is not on yet: in the pinned fm1-base it needs an `ir` pass, which npiq does
not have. The stack depth will be measured on the device instead (02-05 [M0]).

## `app_expect` (host only)

PITCH (plan 04-07) adds `ppage`, `pitch_own` / `table` / `ref` / `depth` / `glide` / `spread` / `rate` / `vrate` /
`vib` / `delay` / `pending` (what the knobs show), `pat_own` / `pat_table` / `pat_depth` (the pattern's block),
`pw_on0..1`, `pw_note0..1`, `pw_dev0..1`, `pw_drift0..1` (the render's words), `pitch_applies`, `pv_*` (the view),
`lit_lfo` and `lit_env`. `app/npiq/tests/pitch.txt` uses them.

| Name | Value |
|---|---|
| `drag`, `jitter`, `length`, `div`, `pitch`, `wear` | the focus TRACK's values |
| `focus` | 0..3 |
| `edit` | the knob column showing a value, −1 none |
| `bands_max` | most bands drawn in one frame |
| `play` | the render's transport (`playing`) |
| `cursor0`..`cursor3` | the LANE's cursor column, −1 none |
| `kit_dev`, `kit_dev0`..`kit_dev7` | the last KIT hit's DEVIATION in samples; each instrument's |
| `kit_hits`, `events` | KIT hits; events of every TRACK |
| `publishes`, `dropped` | pattern publishes; events the sequencer dropped |
| `dirty` | bands waiting to be drawn |
| `mode`, `page`, `inst`, `etype` | STEPS: 0 KEYS / 1 STEPS; the edit page; the KIT's focus instrument 0..7; 0 MONO / 1 RICOCHET |
| `held`, `heldon` | the held white key (−1 none); 1 while a step that is on is held (the red state) |
| `queued`, `refused`, `full` | edits waiting for the handover; refused (queue full); time locks refused (17th) |
| `step_onN`, `lockN`, `effN`, `chanceN`, `ricoN` | step N of the focus TRACK as shown: on (KIT: the focus instrument's bit); stored time lock in tenths of ms (−32768 none); the lock applied; chance %; RICOCHET flag |
| `nlocks` | the focus TRACK's locks |
| `ledbright`, `ledmid`, `leddim` | the white keys' lights, bit i = white key i |
| `keymap` | 1 if steps.h's key tables equal plat.h's `PLAT_WHITE_KEYS` / `PLAT_BLACK_KEYS` |
| `keysmode`, `octave`, `armed` | KEYS: 1 in KEYS; the octave −2..+2; recording armed |
| `notes_pushed`, `notes_full`, `live_hits` | notes pushed; pushes refused (queue full); core/'s live KIT hits |
| `stamps`, `lost`, `recorded`, `rec_refused` | stamps read; stamps core/ dropped; recorded notes applied; refused (the TRACK changed) |
| `rec_pos`, `rec_dev`, `rec_kit`, `rec_lock`, `rec_want`, `rec_err` | the last note recorded: its step; DEVIATION in samples; the step's KIT bits and time lock as shown; the lock its stamp asks for; \|its instrument's last hit DEVIATION − `rec_dev`\| |
| `frames` | `app_frame` calls |
| `screen` | 0 STAGE, 1 TIME (plan 03-06) |
| `fm_patch`, `fm_notes`, `keyups`, `fm_held` | plan 04-03: the FM patch the render took; FM note-ons it put out; the keys' key-ups; FM voices holding a note |
| `cloud_patch`, `cloud_notes`, `cloud_held` | plan 04-06: the same for the CLOUD TRACK |
| `idrag`, `ijitter`, `ichance`, `irico` | the KIT's focus instrument as the knobs left it: DRAG (ms), JITTER %, chance %, RICOCHET count |
| `tchance`, `trico` | the focus TRACK's chance % and RICOCHET count |
| `band_focus`, `band_dim0`..`band_dim3` | TIME's focus band (−1 on the STAGE); 1 for a band wholly past the TRACK's length |
| `kit_hits0`..`kit_hits7` | core/'s `inst_hits`: hits per KIT instrument (bounces included) |
| `want_waits` | handovers that found knob deltas waiting on a PENDING publish |
| `hitsnap`, `hitsince0`..`7` | `expect hitsnap 0` takes a snapshot of `inst_hits` (always 0); then the hits since it |
| `devsnap`, `devmax0`..`7` | `expect devsnap 0` clears; then each instrument's largest \|DEVIATION\| seen since, samples, sampled every ms |
| `tpage` | 0 on the STAGE, else TIME's page, 1 or 2 (plan 03-07) |
| `igrav`, `ibounce`, `idecay` | the KIT's focus instrument's ball as the knobs left it: grav, bounce %, decay % |
| `tgrav`, `tbounce`, `tdecay` | the focus TRACK's |
| `rico_mark` | page 2's filled ball: −1 none, 0 the hit, k bounce k (−1 off page 2) |
| `fig_n`, `fig_gap1`, `fig_gap1s` | the focus voice's ball by `npiq_rico_gaps` on the pattern as shown: bounces; first gap in tenths of ms; in samples, as the sequencer rounds it |
| `gaparm`, `bounce_gap1`, `gap_err` | `expect gaparm 0` arms the measure; then the KIT focus instrument's first bounce gap as played, samples (−1 not yet); \|`bounce_gap1` − `fig_gap1s`\| |
| `marksnap`, `marksince` | `expect marksnap 0` takes a snapshot; then the marker's redraws since |
| `rico_fixture` | `expect rico_fixture 0`: the focus voice inverted, rise +120 ct, at the next handover (host fixture) |
