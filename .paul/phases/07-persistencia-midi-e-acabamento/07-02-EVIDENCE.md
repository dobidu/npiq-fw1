# 07-02 Evidence: save / load of versioned projects

## Golden prediction (before the suite runs on the core changes)

The core changes of Task 1 are UI side only:
- `core/seq/sanitize.c` (new): `npiq_pattern_sanitize`, `npiq_scene_sanitize`. Called by the app's project load only.
- `core/voice/kit.c`: `npiq_kit_set_clamp` (new, not on the audio path; the hit's own clamp is unchanged).
- `core/seq/seq.c`: `npiq_pattern_lock_clear` zeroes the slot it frees (bytes past `nlocks`, never read by the render).

Prediction: **every audio golden byte-identical** (fixture, kit/fm/cloud/pitch/sound/mix/wear/fx/pump/scene beats,
tape_*, cloud_demo), **every UI golden byte-identical**, under gcc and clang. Cost lines and `.app_ram` unchanged
(none of the three is NPIQ_HOT).

Deviation: written after the code was drafted, before any golden or the suite was run on it, and committed alone.

## The index and count list (audit M3)

Each field below is used by the render, the voices or the UI as an index into an array or as a loop count. The
bound is the one `npiq_pattern_sanitize` enforces, taken from the setters in `core/seq/seq.c` and
`core/seq/sanitize.c`. Every one is inside its array after sanitize.

| Field | Bound after sanitize | Read as |
|---|---|---|
| `trk[t].length` | 1..64 (`NPIQ_STEPS_MAX`) | step loop count, playhead modulo |
| `trk[t].div` | 0..`NPIQ_DIVS`−1 | `npiq_div_ticks[div]`, `npiq_seq_half_step` |
| `trk[t].nlocks` | 0..16 (`NPIQ_LOCKS_MAX`); repeats and bad ones dropped, the rest compacted | lock loop count |
| `trk[t].lock[i].step` | < 64 | compared with the step index |
| `trk[t].lock[i].param` | < `NPIQ_LOCK_PARAMS` | the lock's switch, the VEL lock's 1..127 |
| `trk[t].step[s].note` | 0..127 | note → pitch tables (FM, CLOUD), TAPE slice `(note − 48) & 7` |
| `trk[t].step[s].vel` | 1..127 | gain table |
| `trk[t].step[s].kit` | any byte (8 bits, 8 instruments) | instrument loop over the bits |
| `trk[t].step[s].cond_a/b` | cond_a ≤ cond_b | the condition's modulo (b ≥ 1 when a ≥ 1) |
| `trk[t].rico.count`, `kit_rico[i].count` | 1..16 (`NPIQ_RICO_COUNT_MAX`) | `npiq_rico_gaps` output array (16) |
| `trk[t].rico.dir` | 0..1 | the ball's direction |
| `slot.pitch.table` | < `NPIQ_TUNINGS` (16) | `npiq_tuning_get` (also falls back to 0) |
| `slot.pitch.ref` | < 12 | degree index (also mod 12) |
| `slot.tape.speed` | −75..100 | the TAPE's varispeed step |
| `fm_sound.factory` | < `NPIQ_FM_FACTORY` | `npiq_fm_factory[]` (the engine takes the request only if in range) |
| `cloud_sound.factory` | < `NPIQ_CLOUD_FACTORY` | `npiq_cloud_factory[]` |
| `fm_sound.patch.alg` (own 1) | < `NPIQ_FM_ALGS` (8) | the algorithm table |
| CLOUD patch oscillators, wave, filter mode (own 1) | the setter's clamps | the voice's switch and tables |
| `kit[i]` (tune, decay, level, pan, color) | `npiq_kit_set_clamp` (the hit's own clamp kept) | the KIT voice's tables |
| `master.stage[k]` | 0..100 or `NPIQ_WEAR_FOLLOW` | WEAR's stage loop (6) |
| `fx.echo_sync` | 0..12 | `fx_sync_ticks[sync − 1]` |
| `pump.key` | 0..9 | the PUMP's key source |
| `signal[t].mute` | 0..1 | the mix's gain switch |

Check: `tests/test_sanitize.c` `test_render` renders random sanitized patterns: noise bytes, then sanitize,
then random SCENES applied. Each pattern renders 256 blocks of random sizes, with the TAPE armed at block 8.
`make sanitize` builds it with ASan and UBSan and runs 1 000 patterns: no out-of-bounds access, no undefined
behaviour, no INT32_MIN in the output. At least half the patterns sound, so the run is not trivially silent.

## Results (APPLY, 2026-12-26)

All results are from the host. Nothing was written to any FM-1.

### Task 1: format, sanitize, flash model

| Check | Result |
|---|---|
| `test_sanitize` (gcc, clang) | 47 checks pass. Valid fixtures: 0 changes, byte-identical. 2 000 random patterns: in range and idempotent. 2 000 random SCENES. |
| `make sanitize` (ASan + UBSan) | 1 000 random sanitized patterns, 256 blocks each: clean |
| `test_project` (gcc, clang) | 649 checks pass. Details below the table. |
| `test_project_flash` | 37 checks pass. Details below the table. |
| `tests/mutate_project.py` | **76 of 76 killed** (first run 69/77, details below) |
| Other mutate scripts | the CORE lists gain `sanitize.c`; scene, tape and mix build (the others share the list) |

`test_project` covers:
- round trip of the demos and 200 random valid projects;
- every truncation refused as SHORT, with the state untouched;
- magic, newer, major 0, layout word, head size and pattern size;
- unknown sections, a missing or short SCENE, morph and tempo clamps;
- equal bytes after different lock histories;
- a frozen v1 file.

`test_project_flash` runs fm1-base's `device/companion.c` unchanged, over `tests/flash_nor.c`:
- both JEDEC IDs taken, another one refused;
- app CRC equal to `cp_crc`;
- a power cycle on both parts;
- a cut after every micro-operation on the Puya P25Q80 (205 per save) and the UC25HQ80 (190 per save), with and
  without torn bytes. The result is always the old project whole or the new one whole: 0 bad.

The first mutation run killed 69 of 77. The 8 survivors:
- 7 test gaps, now covered:
  - exact SHORT on truncations, read from a zero-padded copy;
  - a short pattern section framed right;
  - a short SCENE A made of B's bytes;
  - encode's morph clamp read from the raw byte;
  - a tempo above 65 535;
  - CLOUD own > 1;
  - KIT tune counted;
  - in-range check of own patches.
- 1 equivalent: `own > 1` was already held and counted by `npiq_pattern_pitch_set`. The redundant block was removed
  from sanitize.c.

- Layout word **0x1993CD7B** (334 values), pinned. The target build checks the list too (`tests/sizeof_engine.c`).
- `tests/golden/project_v1.bin` is 2 936 bytes, CRC 85A3F92E, sha256 `5793037324d0…bef83`.

### Task 2: the app

| Check | Result |
|---|---|
| `app/npiq/tests/save.txt` | passes. Details below the table. |
| `app/npiq/tests/save_cut.txt` | the save is cut after 0, 16, 1 000, 2 900 and 2 935 bytes, then `power`: P1 whole each time. A save with no cut then works. |
| `make HCC=gcc test`, `make HCC=clang test` | pass. Every audio golden is byte-identical and the UI goldens are unchanged, so the prediction held. |
| `make target` | passes. `sanitize.o`, `kit.o`, `seq.o` reference no libc. Engine 24 564 B (unchanged), pattern 2 792 B. |
| `make cost`, `make ui-rules`, `check_store_map.py` | pass. Nothing new is mapped. |
| `make app-device` (build only) | `.app_ram` 45 784 B (unchanged). Image 262 440 B. SRAM free **9 520 B** (was 9 824; 8 192 kept spare). |
| `make emu-smoke` (`unshare -rn`, a hint only) | screen identical to `ref_demo.png`; audio correlation 1.0000 with the host |

`save.txt` covers:
- save and power: pattern, SCENES, morph 40, tempo 133.00, SCENE B cents;
- copy into slot 3, with the slot written 2 s later;
- undo and redo of one gesture (edits under 1 s apart), and of two gestures;
- white keys 9–16 under the LAYER doing nothing;
- an empty slot loading the demo, and an undo of that load restoring slot 3;
- while playing: a pending save, a load refused as busy, a copy refused, an MTS change kept;
- STOP: the save 500 ms later, then the TUNINGs;
- power: the TUNINGs back;
- a load while playing, with the slot written once stopped and 2 s on;
- a locked slot (major 2) never loaded or saved over;
- `save_fail` (rc −2, P1 kept) and `flash_fail` (rc −4);
- a bad `OBJ_TUNING` → 12-TET.

Screens for the checkpoint: `build/app/save-saved.png`, `build/app/save-layer.png`, `build/app/save-wait.png`.

### SRAM: the first build missed the 8 KiB spare

The plan counted 2 888 B of `.bss` for the undo against 9 824 B free. It did not count fm1-base's 8 192 B spare,
and the first device build failed: free 6 752 B. The fix moves no budget line. The undo's pattern reuses
`boot_pat`, which is dead after `npiq_init_instrument` copies it (core/engine.c:179–180). Free is now 9 520 B.

### RT review (/rt-safety-reviewer, by an agent)

- **Q1–Q6 clean**:
  - nothing new is reachable from `app_render`;
  - loads and undos reach the engine only through `npiq_edit_begin` / `npiq_edit_publish` and single-word
    requests;
  - nothing new is `NPIQ_HOT`;
  - core/ stays without libc.
- **RT-01 [S2] fixed**: an erase while stopped could cut tails, or KEYS notes played while stopped.
  - Now the app waits until it has been stopped for 500 ms with no KEYS note sounding.
  - It does one erase a frame: project, then TUNINGs, then settings.
  - The slot is written only after 2 s with no change, so browsing slots does not erase on every load.
  - A residual cut of a long reverb tail, 8–17 ms, is possible on the device: measure at M0.
- **RT-02 [S3] fixed**: the tempo and the factory patches are now asked for after the load's publish.
- **RT-03 [S3] kept**: key-ups are dropped when the live queue is full. This was there before 07-02, and a load or
  an undo now reaches it too. Noted for 07-05.

### Deviations

- The golden prediction was written after drafting, before running (already noted above).
- The new UI shows up as simulator screenshots, not new `ui_render` golden scenes. No UI golden moved.
- `flash_fail` fails only fm1-base's store objects. The app adds `save_fail` for the project file write.
- There is no tempo control before 07-05, so the scripts set it with the host command `bpm N`.
- `npiq_project_check` was added: decode's checks, with nothing written. It is used for locked slots.
- The quiet rule and the slot hold (RT-01) are not in the plan. They come from the RT review and are documented in
  docs/APP.md and docs/FLASH-MAP.md.
