# 07-06 EVIDENCE: SETUP on GLO, the tempo control, the settings, the opening

Commits: 0d96911 (Task 1), 7e9dbee (Task 2), Task 3 (below). Nothing installed; `make app-device` builds only.
`git diff core/ platform/` is empty.

## AC-1: GLO is SETUP

`app/npiq/tests/setup.txt`:

- GLO opens SETUP (`screen 5`), the cursor on clean, GLO lit (`lit_glo 1`), `bands_max 2`; shot `setup.png` equals
  ui_render's `app-setup` (the app's boot state) pixel for pixel.
- SELECT: 2 → clock (shot `setup-cursor2.png`), 4 → about with the list scrolled (`setup_top 1`), +1 wraps to clean,
  −1 wraps back to about.
- OCT− back to the STAGE page 1, GLO unlit; from TIME page 2 and STAGE page 2, back to the same page (`page_now 2`).
- HOME held on SETUP: its help (`legend 2`), back to SETUP at the release; ARP held: its legend.
- `test_ui` (2 674 checks, 0 failed) runs every screen check over SETUP: never red, WEAR 100 = CLEAN pixels, text
  within its half of the band. Goldens `setup`, `setup-cursor2`, `help-setup`.

## AC-2: CLEAN SCREEN stays

- The row turns CLEAN on: `clean 1`, `settings_bits 1`; written at the leave (`set_bits 1` after the settle), WEAR
  100 drawn clean. Shot through the row = shot through `clean 1` (`setup-clean-row.png` = `setup-clean-cmd.png`).
- `power`: the bit back (`settings_bits 1`, `clean 1`).
- A record with `rsv[0]` 255 and `rsv[1]` 0xA5 (`set_raw 255`) reads as 7 (unknown bits cleared, M1); `set_raw 0`
  reads as before 07-06.
- RT-01: a change left while playing is not written (`set_bits 0` after 1 s), and is written 500 ms after STOP.
- S5: with `flash_fail 1` the leave fails (`su_flags 3`, the bit kept in RAM); the next leave writes it.
- `settings_t` 8 bytes, `SET_VERSION` 1 (`check_store_map.py`: the map unchanged).

## AC-3: the tempo is playable

- STAGE page 2 KNOB 2: +2 detents 124 → 126 BPM; SEL + 5 detents → 126.50, the morph untouched (S4); clamped at
  300 and 20.
- SETUP's row: −1 / OCT+ step 1 BPM; `setup_val` shows hundredths.
- Undo: two turns 200 ms apart are one gesture; SAVE held undoes to 120, again redoes to 126 (S1).
- SAVE, `power`: 126 back.
- Under F8 (USB clock): the knob refused (`tempo_refused 1`), the label `ext` (`k2_label 2`), the measured tempo
  kept; the host's `bpm 13000` still taken. After the clock stops, `tempo` again.
- `tempo.txt` (the knob) and `tempo_cmd.txt` (`bpm 12650`): the recordings equal sample for sample over 268 032
  frames from the first sound; a third at 126.00 BPM differs (`check_app_sim.py same`). Every audio golden
  identical (`make test`).

## AC-4: clock int, midi off

- clock int: 48 F8 counted and ignored (`clk_int_drops 48`, `clk_src 0`), the status band `int`; FA ignored; PLAY
  starts and stops; FC ignored while playing. Kept by `power`.
- clock int while an outside clock leads and plays (M2): F8 and FC ignored, the transport runs on
  (`play 1`, `clk_state 3`, the loss path); back to auto, the next F8 is followed (`clk_src 1`).
- midi off while playing: `midi_owed 0` and the ring empty within 100 ms (offs and Stop out first); then nothing
  for 1 s, no CC for an ALGORITHM turn (`cc_since 0`), MIDI in still plays (`midi_in_notes 1`). Back on: packets
  again.

## AC-5: the opening

- `opening.txt` (`opening 1`, `power`): the shots at whole screen passes equal tests/golden/ui/opening-0,
  -bidu-half, -npiq, -fm-half and -end; `open_t` the pass's latched time (M4); `bands_max 2`; the STAGE afterwards =
  ui_render `demo`.
- A HOME press skips it (`open_skips 1`) and turns no page; a key skips it and toggles no step (`proj_same0 1`);
  GLO held at power-on skips it and does not open SETUP.
- `test_ui test_opening`: steps monotone and clamped; frame 0 plain; the last step = rot180 exactly; the hold
  differs from it only in the i's dot (32 px); fw-1 = fm-1's m turned; black and white only; no frame change larger
  than a band; the words inside their regions (S2).
- emu-smoke (hint): the first main-loop frame about 0.7 s after power-on, the opening over at about 2.9 s; at 3.4 s
  the screen equals `demo` (0 px differ), PLAY's audio correlates 1.0000 with the host render.

## AC-6: the glyphs

w = rot180 m (`ui/font/label.txt`); turned pairs exact (`test_ui`). Golden groups (tests/golden/README.md):

1. w/m: 59 of 59 scenes, only m / w cells (Task 1).
2. STAGE page 2: `stage2-morph`, KNOB 2's column only (115 px).
3. help-*: 10 scenes, band 4 x 180–239 only (366 px each): GLO setup in MASTER's place.
4. leds: no expect moved.

## AC-7: nothing else moves

- `make test` (gcc, clang), `sanitize`, `ui-rules`, `cost` (unchanged), `app-test` (every old script, the LAYERS'
  self-check 697), `app-device`: pass.
- `.app_ram` 46 064 (unchanged). SRAM free 12 384 (8 192 spare holds). **`.bss` span +48 B over the plan's 32 B
  line** (symbols +29 B): docs/BUDGETS.md "Plan 07-06"; Carlos 2026-12-28 (a): the line is 48 B.
- `tests/mutate_setup.py`: **31 of 31 caught** (the plan's list and the audit's additions; "clock int: FC stops the transport" first missed: the script then lacked the case of an outside clock leading, now in setup.txt).
