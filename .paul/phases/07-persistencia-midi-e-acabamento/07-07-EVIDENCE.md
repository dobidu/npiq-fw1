# 07-07 Evidence — phase 7 close (host)

Plan: `07-07-PLAN.md`. Audit: `07-07-AUDIT.md`. Date: 2026-12-28.
Nothing was installed. `make app-device` builds only. `git diff core/ platform/` is empty.

## Task 1 — RT-03 and D1 (commit 3b52692)

**RT-03: KEYS key-ups wait.**
- A KEYS key-up that core's full live queue refuses is kept in `up_wait[2][4]`: FM and CLOUD, one bit per note.
- `keys_up_retry` runs at the head of the KEYS/STEPS block every frame, before `keys_press`, and stops at the first
  refusal. At most 256 bit tests are made.
- Every key-up path goes through `keys_push`: the keys, leaving KEYS, and `edits_drop`.
- A note-on that the queue takes clears its note's bit.
- The script's `midi_qblock` now also gates the panel's pushes (`MIDI_PUSH` → `LIVE_PUSH`, audit M1).

`keysup.txt` covers these cases; each passes:

| Case | Result |
|------|--------|
| Two held keys released while the queue refuses | `keys_up_wait 2` and `fm_held 2`, then `0` / `0` once the queue takes again |
| Leaving KEYS | 1 waits, then 0 |
| Retrigger | Same key pressed again: the wait is cleared and the new note holds; its release leaves nothing held |
| A load through `edits_drop` | 1 waits, then 0 |
| CLOUD | 1 waits, then 0 |

`keys.txt`, `fm.txt`, `cloud.txt` and `midi.txt` give the same results as before.

**D1: a failed settings write is said.**
- With `flash_fail 1`, leaving SETUP gives `save_rc -5`, `edit_unit 155` (UI_S_FAIL) and `su_flags 3`.
- With `flash_fail 0`, the next leave writes (`set_bits 1`).
- A new `edit_unit` probe reads the knob band's word (audit M3).

**Size.**
- The `.data` + `.bss` span grew **+32 B**. SRAM free is **12 352** (was 12 384), with 8 192 kept spare.
- `.app_ram` is **46 064**, unchanged.
- The image is 285 108 B after Task 1, and 285 172 B after the RT-01 fix.
- The 32 B are exactly the plan's line: `up_wait`.

## Task 2 — RT review (/rt-safety-reviewer, agent on a HEAD snapshot)

**Scope:**
- `app_render`: the midi-off branch and `midi_take`;
- `app_tick_fast`;
- clock int;
- from the main loop: the LEDs, the legend and help, SETUP, `tempo_set`, the settings write, the opening;
- the key-up retry.

**Findings:**

**RT-01 [S2]:** the erase gate in `slots_frame` (`playing_now() || ks.sounding`) did not see a note held by MIDI in,
or a key-up waiting. Stopped, leaving SETUP with a pad held on a MIDI keyboard would erase with the note sounding, a
dropout of 8–17 ms.
- **Fixed in the app:** `notes_owed()` (any of `mid.held`, `mid.off_wait`, `up_wait`) now blocks the erase.
- Test: `setup.txt`'s RT-01 block. With a MIDI note held, the write does not happen in 1.5 s; after the note off it
  does.
- Mutant "erase gate blind to owed notes": caught.

**RT-02 [S3]:** a KEYS key-up still waiting would release a note that MIDI in then took on the same note.
- **Fixed:** a note-on that MIDI in takes clears that note's `up_wait` bit.
- No script reaches it: the retry runs before `midi_in_frame` in the same frame, so the case needs the render to drain
  the queue between the two. It is a defensive line with no mutant, recorded here.

**RT-03 [S3], kept for phase 8:** turning clock int on does not cancel a start already published by an external FA
before the render takes it.

**RT-04 [S3], kept for phase 8:** clearing midi off while playing sends no FA before the F8s. This is a protocol
issue, not a real-time hazard.

**Clean, with evidence:**
- `midi_take` and the tap loops are bounded, with barriers on the ring and `midi_off_rt` a single volatile byte.
- `app_tick_fast` sends at most 4 packets a tick.
- `clk_int_drops` is counted in the main loop.
- `tempo_set` writes one volatile word.
- The LED breath is a table lookup.
- The opening is drawn in the main loop, two bands a frame.
- The retry stays in the main loop and keeps the queue a single-producer, single-consumer ring.

**Black boxes:** `plat_store_save` and the erase window, `plat_midi_rt`, `plat_ticks24`, the lights and dim,
`band_out`, `plat_far_ptr`, and `npiq_render` itself (out of scope).

**Verdict:** approved with S3. The S2 is fixed; S3 RT-03 and RT-04 stay open for phase 8.

## Task 2 — mutants

The first run was all 22 scripts, one after another, on commit 3b52692. Four scripts carried stale patterns from
before this plan; these were errors of the scripts, not passes:

| Script | Stale since | Problem |
|--------|-------------|---------|
| `mutate_mix` | 07-03 (MIDI tap after `bus_chunk`) and 07-04 (USB source before the limiter) | 2 patterns |
| `mutate_scope` | 07-04 (the TAPE's record block) | 2 patterns |
| `mutate_wear` | 07-04 | 1 pattern |
| `mutate_layers` | 07-06 | the unmutated build failed: its UI list lacked `ui/opening.c` |

All four were updated to today's code, with the mutants unchanged; `mutate_scope` gained `ui/opening.c` too.

After the fixes, the six scripts that touch the changed code ran again:

| Script | Caught |
|--------|--------|
| `mutate_close7` | 11/11 (the RT-01 gate added) |
| `mutate_layers` | 38/38 |
| `mutate_setup` | 31/31 |
| `mutate_mix` | 33/33 |
| `mutate_scope` | 32/32 |
| `mutate_wear` | 27/27 |

The other 16 scripts caught every mutant in the first run:

| Script | Caught |
|--------|--------|
| clockin | 61 |
| cloud | 20 |
| engine_cloud | 17 |
| engine_fm | 18 |
| engine_pitch | 20 |
| engine_sound | 18 |
| fm | 26 |
| fx | 43 |
| live_tape | 16 |
| midi | 56 |
| mts | 20 |
| project | 76 |
| pump | 35 |
| scene | 35 |
| start | 31 |
| tape | 133 |

**Total: 22 scripts, 797 mutants, all caught.**

## Task 2 — checks

The final tree passed every check, each with rc 0:

- `make HCC=gcc test`
- `make HCC=clang test`
- `make sanitize`
- `make cost`: the same lines as HEAD, with the FM and CLOUD lines over and their waivers from before
- `make ui-rules`
- `make app-test`: every script, including keysup and setup's D1 and RT-01 blocks
- `make app-device`: `.app_ram` 46 064, SRAM free 12 352, image 285 172
- `make emu-smoke`: pass, correlation 1.0000; a hint only
- `make demo-phase7`

`git diff core/ platform/` is empty, and no golden changed.

## Task 3 — demo

`build/demo-phase7/` holds:

- `demo7.wav`: SCENES morph sweep, a mute, a save and a load back. demo7.txt's own expects pass: `saves 1`,
  `morph 40` after the load, `dropped 0`.
- `usbtape.wav`
- `tempo_knob.wav`
- seven x3 PNGs: the legend, the help, SETUP, three frames of the opening, and the USB clock band.
- `README.txt`

## AC

| AC | Result | Where |
|----|--------|-------|
| AC-1 | pass | keysup.txt |
| AC-2 | pass | setup.txt D1 |
| AC-3 | pass | approved with S3; the S2 fixed |
| AC-4 | pass | 22 scripts, all caught; every check rc 0 |
| AC-5 | pass | docs/ACCEPTANCE-STATUS.md |
| AC-6 | pass | build/demo-phase7; checkpoint approved (Carlos, "vamos seguir") |
