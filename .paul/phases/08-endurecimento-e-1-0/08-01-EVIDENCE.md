# 08-01 Evidence — the measuring build

## Checkpoint D1 (2026-12-28)

Carlos: **d1-a**. `crash_history = true` in `app/npiq/fm1.toml`, so the stacks are painted (`plat_stack_left`). The
platform writes a crash record in its own sector (0xE2000–0xE3FFF) only at a crash. It is read with
`fm1_remote.py crashes`, never with `--clear`.

## Task 1 — the probe, the readout, the NP commands, the measuring states

### Deviation from AC-1: TIMER4, not the core cycle counter

`platform/fm1-base/bsp/chip/fm1_perf.h` says that starting the cycle counter (DBG_CON bits 0–2) "may also arm fault
exceptions", and that whether this is safe while the app runs "is not known". The probe therefore times each render
with the 24 MHz TIMER4, which the MIDI path already reads (`plat_ticks24`: `FM1_T4_CNT`).

- TIMER4 is 32-bit with a full period (PRD 0xFFFFFFFF) and wraps every 178.9 s, so unsigned differences are exact.
- One tick is 15 cycles at 360 MHz. A 256-frame block is about 87 000 ticks.
- `fm1_perf_stalls_enable` is never called. No debug register is written.
- What is measured is the same quantity: the wall time of the render, which includes the interrupts nested in it
  and the XIP cache misses.

### Where the code sits

- `app_render` is in XIP `.text` (`0x020022a6`), as before. `perf_block` is inlined there.
  - `.app_ram` is unchanged: 46 064 B of 46 080.
- `perf` (56 B) is in `.bss`. With the other counters and `crash_history`, SRAM free is 12 272 B (was 12 368; 8 192
  kept spare).
- The image is 290 676 B (was 285 428).

### Probe cost (audit S2): 38 instructions a block

Counted in the target objdump of `app_render` (the final build, with the review's barriers; these change no code).

- **At the start: 2.** Setting `perf_in_render` to 1. The timer read the probe starts from was already there: it
  is `clockin_call`'s tick.
- **At the end, on the common path: 36.**
  - clearing `perf_in_render`;
  - the timer read;
  - `seq` +1 twice;
  - the reset compare;
  - `n == 256`;
  - the saturation compare;
  - the sum, the block count, the max and the bin (one multiply, one shift, one clamp).

A reset adds a clear loop of 8 words, and only on the block that honours it. Limit: 40.

### /rt-safety-reviewer (2026-12-28)

| ID | Sev | Where | Finding | Fix |
|----|-----|-------|---------|-----|
| RT-01 | S3 | `perf_block` / `perf_snap` | The non-volatile fields could be reordered across the volatile `seq` accesses by the compiler. A torn readout was possible, never wrong audio | `NPIQ_BARRIER()` after the odd increment and before the even one (writer); after the first read and before the second (reader). **Fixed** |
| RT-02 | S3 | `perf_midi_late` | Written by the tick ISR and zeroed and read by the main loop; it was not volatile | Made volatile. **Fixed** |
| RT-03 | S3 | `app_render` | `perf_in_render` is set after `clockin_call`. A tick between them is not counted as nested; the time is still measured | Accepted; the nested count is a lower bound (docs/APP.md) |

Also checked, with no finding:

- the audio side's single-writer counters, and the main loop's reset request (one writer each);
- the tick's due read after `midi_peek`'s barrier;
- the host-only `printf` (`PLAT_HOST`);
- divisions only in the main loop, 32-bit (the per-mille path avoids 64-bit);
- `perf_handover`, `perf_frame` and `save_ask`, all main loop;
- the W/M patterns, built in the edit copy and published as a load.

No allocation, lock, I/O or flash access is added on the audio path.

Black boxes: `plat_ticks24` (a register read, `fm1_time.h`, read); `plat_cpu_pct`, `plat_xruns` and
`plat_stack_left` (main loop only).

**Verdict: approved with S3.** S1 0, S2 0, S3 3: 2 fixed, 1 accepted.

### /embedded-systems (2026-12-28)

- **Timer:** wrap and resolution as above.
- **Nesting:** the 10 kHz tick and USB interrupts that land inside a render are in its time. That is the real cost
  against the audio deadline. The readout gives the nested tick count (`nested`) so 08-02 can subtract about the
  tick's cost.
- **Platform time outside `app_render`:** the DMA interrupt's entry and exit, and `audio_commit`'s copy. These are
  not in the probe. `plat_cpu_pct` and `xruns` give the platform's own view (NPIQ_CYC_PLATFORM).
- **XIP:** cache misses are in the measurement and depend on the build's layout. The calibration factor is per
  build (08-02 says so).
- **Stack painting:** done once by the platform at start. `plat_stack_left` scans in the main loop, only when the
  readout is asked for.
- **A W level that overruns:** if the render takes more than its half buffer, the main loop starves, the watchdog
  may restart the unit, and `crash_history` records it. DEVICE-TEST climbs the levels, so the levels below are
  already read.
- **The bins assume 360 MHz** (8 704 sixteenths of a tick = 8 160 cycles). The readout gives `khz`; at 396 MHz the
  cycles a frame are still exact (`perf_cyc` uses the clock), and only the bin edges shift.

### Host tests

| Check | Result |
|-------|--------|
| `app/npiq/tests/perf.txt` | pass: NP refusals (6 forms), the bin edges 1243/1244 and 8704/8708, max, odd, saturation at the 513th clamped block, reset, W1–W4 states, SAVE and copy refused, D, M, a load ending it, AC-16 counter 0 under W4 |
| `perf_log.txt` + `tests/check_perf_log.py` | 5 readouts, 55 lines, every line ≤ 40 ASCII characters in the documented form |
| `tests/mutate_perf.py` | 18 of 18 caught |

## Task 2 — device tools, docs, the device script

| Item | Result |
|------|--------|
| `tools/device/npiq_perf.py` | read / reset / worst N / demo / midi / log. The log resets the counters after each row (audit S1), so each row is its own window. A send outside `WHITELIST` (LG, NP) refuses to run. Selftest parses the simulator's 5 readouts (29 fields each) |
| `tools/device/midi_expect.py` | M's note-ons from the render's due ticks: 748 in 16 bars at 120 BPM (`make midi-expect`). The list asked by NP SysEx is byte-identical to the one asked by the simulator's command (`make test-tools`, `cmp`) |
| `tools/device/midi_timing.py` | Pairs notes by order within (channel, note). A count that differs is a FAIL with no timing figure (audit M3). It fits out the offset and drift and reports max, p99 and the capture's resolution. Selftest: exact with 20 ppm drift passes; one note 2 ms late fails; a lost note fails as a count; later loops are ignored |
| docs | APP.md "Measuring build (plan 08-01)"; BUDGETS.md "Measuring on the FM-1" with the model's figures for idle and W1..W4 (audit M2); MIDI.md "AC-20 on the FM-1"; CHANGELOG phase 8; `docs/DEVICE-TEST-08-01.md` |

**M's start.** M stops the transport first and starts again from step one, so the device's notes line up with the
host's list.

**AC-20 capture limit, for 08-02.** The PC's MIDI timestamps on Windows may be coarser than 1 ms. `midi_timing.py`
prints the capture's resolution, and the device script falls back to an Ableton recording.

## Package and tools (staged for the device session)

| File | sha256 |
|------|--------|
| `app/npiq/build/npiq.fwsc` (08-01, 616 895 B) | `2d3342042247efb8b0e1a3c2a48fb3b3fead2f8b68ab8636334ffa7c27b97915` |
| `tools/device/npiq_perf.py` (as first staged) | `50af2ed02d4c489e8462ccd65afac0f83153e554ef551c98248e147ba01c6c37`; superseded, see "First device session" |
| `tools/device/midi_timing.py` | `d95bad0844845be1e895475a021dbe1e305a3119c8ddb7a28146d64b0776c4db` |
| `tools/device/midi_expect.py` | `321daaef192ba6859b9dd5e2ebb62d03b83bac5dc0525534ca310603858db0f8` |
| `build/device/midi_expect.csv` (748 note-ons) | `b4d4cb3184f592fc03743711cea83ca62d31ced3638b7158e4b627badc9d6722` |

The fm1-base build id is `a600341a`, as the device reported it.

## Task 3 — verification (2026-12-28)

| Check | Result |
|-------|--------|
| `make HCC=gcc test`, `make HCC=clang test`, `sanitize`, `cost`, `ui-rules`, `app-test`, `test-tools` | rc 0 |
| `make app-device` | rc 0. `.app_ram` 46 064 B of 46 080 (unchanged). Image 290 788 B. SRAM free 12 272 B (8 192 spare kept) |
| Warnings | `cc_mask_fits` (pre-existing). `supply_t` unused in `platform/fm1-base/device/main_fm1.c:1467`: new with this build's options (pinned platform, not touched) |
| `git diff -- core platform` | empty |

Mutation scripts, all mutants caught in each, before the run was stopped for the pause:

| Script | Caught |
|--------|--------|
| clockin | 61/61 |
| close7 | 11/11 |
| cloud | 20/20 |
| engine_cloud | 17/17 |
| engine_fm | 18/18 |
| engine_pitch | 20/20 |
| engine_sound | 18/18 |
| fm | 26/26 |
| fx | 43/43 |
| layers | 38/38 |
| perf | 18/18 |

**Still to run:** `mutate_live_tape.py` (stopped by SIGINT) and the scripts after it. After the stop, the package was
rebuilt and its hash is identical (`2d334204…`), so `app.c` came back exactly as it was.

## First device session (2026-12-28, Windows; Carlos)

The 08-01 package was installed (WRITE, confirmed by Carlos). `npiq_perf.py read` worked.

| State | Render mean / max (cycles a frame) | of 8 160 | Audio cpu | xruns | Nested a block | MIDI sent / late | Stack main / irq left |
|-------|----------------------|----------|-----------|-------|----------------|------------------|-----------------------|
| After the install, stopped (Carlos's saved slot loaded) | 448 / 467 | 5.5 % / 5.7 % | 6 % | 0 | 3.2 | 178 / 0 | 22 236 / 6 788 B |
| Demo, playing | 277 / 298 | 3.4 % / 3.7 % | 3 % | 0 | 1.9 | 5 760 / 0 | 22 236 / 6 788 B |

In both readings:

- all blocks were in bin 0;
- `odd` 0, `sat` 0;
- `khz` 360 000;
- no crash recorded.

**The figures agree with each other.** A render of 448 cycles a frame lasts about 0.32 ms, and that time holds about
3.2 ticks at 10 kHz, which is what `nested` shows. `plat_cpu_pct` halves with the render.

**Stopped cost more than the demo playing.** The likely reason: the slot loaded at boot has WEAR and FX on, and they
run while stopped. The demo is the factory project. 08-02 to confirm.

**`ui bands 0` over 60 s, even with the demo playing.** The counting code looks right. To check whether the screen was
redrawing during the window.

**W1: the tool hung.** After `worst 1` was sent, the next `reset` and `read` never came back, and Ctrl+C could not
stop the process. The FM-1 stayed responsive on the panel. Likely cause: W1's MIDI out (300 BPM, 1/32, every
instrument, RICOCHET at its most) floods the PC's input. Either the backlog drain in `readout` never ended, or the
WinMM SysEx send blocked in native code.

Fix in `npiq_perf.py`, not yet tested on the device:

- the drain is bounded to 0.5 s;
- the 2 s limit is checked on every message;
- each send runs in a thread and the tool exits after 3 s;
- `read` prints only npiq's lines (`--all` shows fm1-base's too).

**Open, for the next session:**

- whether W1's MIDI flood is itself the problem. A measuring state may need the MIDI out off, which is a plan
  decision for Carlos;
- the W levels, the 30 minutes, AC-20, crashes, and the way back to 07-08.

The device session stopped there for the pause.
