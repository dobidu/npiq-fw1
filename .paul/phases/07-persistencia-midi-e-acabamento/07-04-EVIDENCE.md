# 07-04 EVIDENCE: external clock and USB audio into the TAPE

## Golden prediction (Task 1, committed before any code)

**Every audio golden and every UI golden stays byte-identical, decision 7 included.** The goldens checked are:
- fixture, kit, fm, cloud (beat and demo), pitch, sound, fx, mix, wear, pump, scene;
- tape_beat, tape_slices, tape_glitch;
- project_v1.bin;
- tests/golden/ui/*.

**Why decision 7 moves no golden.** NPIQ_TAPE_LEN goes from 131 072 to 126 976 half-rate samples (5.94 s → 5.76 s).
The length is read in only three ways:
- as the first pass's cap (`t->w < NPIQ_TAPE_LEN`, core/tape/tape.c:655);
- as the line size at attach;
- as live.c's clamps on the UI side (`len > NPIQ_TAPE_LEN` means empty).

It is never a mask or a modulus. The glitch window is clamped to the loop's `len`, not to NPIQ_TAPE_LEN, and its
17-bit field (131 071) stays at or above the new length (a static assert will pin this).

Every golden that records the TAPE loops TRACK 4 over one bar (`npiq_pattern_tape_demo`: length 16 at 1/16, the demo
tempo), about 2 s, and so does every host script (tape.txt checks `tape_len > 511`). No first pass reaches 5.76 s, so
no cap moves.

**What does move: names and numbers, no recorded data.**
- core/tape/tape.h (NPIQ_TAPE_LEN and its comment);
- core/budget.h (NPIQ_RAM_TAPE 262 144 → 253 952, and the comment);
- the docs that state the length: docs/TAPE.md, docs/BUDGETS.md, docs/CORE.md, docs/APP.md, docs/ALIASING.md;
- the bounds in the ui/stage.c comments.

The tests use the symbol NPIQ_TAPE_LEN (test_tape, test_live lens, test_sanitize, test_midi_tap), and mutate_tape
patches the text `NPIQ_TAPE_LEN`, so none of them needs a new number.

**The other core changes keep the bus path bit-exact:**
- **The start at a frame** is two npiq_render calls split at f (a block split the goldens already pass at blocks 1, 7,
  64, 128, 256, 1000 and random). A plain npiq_render is unchanged.
- **The TAPE's outside source**, with the source on `bus` (the default and every golden): the record pass calls the
  same npiq_tape_rec on the same mix, and the monitor adds nothing (its weight a = 0, so the branch is not taken).
  The output is the same bits.

**If a golden moves, that is a finding, not a regeneration:** stop, name it and the cause here.

## Golden prediction, the monitor change (at apply, before the code)

The monitor moved off the record's crossfade onto the block's presence (AC-8 finding below). No golden hands a block
to the core, so the monitor is never called in any of them: **every audio golden stays byte-identical**. Held:
`make test` (gcc, clang) passes with every golden unchanged.

## Task 1: the core

- **Start at a frame** (`npiq_render_start_at`, two `npiq_render` calls split at f): `tests/test_start.c`, every f of
  calls of 256, 64 and 7 frames, bit for bit the split calls and, from f on, the block-start render shifted by f.
- **Start at a tick** (`npiq_seq_restart_at`): each TRACK's step, phase and loop as a run from 0 holds at T (the grid
  within one sample). Found and fixed: a start at a tick while already playing left `start_tick` for the next PLAY;
  `take_transport` now clears it (test and mutant added).
- **The TAPE's source:** the usb line = the bus path's at 1 / 5 / 10 / 12 / 15 / 19 kHz (`test_alias_same_path`,
  06-01 R1 / R2 hold); a full-scale input keeps everything finite; the block is never read after its render.
- `sizeof(npiq_engine)` 24 572 of 24 576 on the target (+4).
- `tests/test_start.c` 1 605 checks; `tests/mutate_start.py` **31 of 31** caught; `tests/mutate_tape.py` 133 of 133
  (rerun after the monitor change: 133 of 133).
- RAM code: `npiq_render_start_at` and `npiq_seq_restart_at` are XIP and reach the render and `npiq_seq_restart` (RAM
  code) through `NPIQ_FAR` (the first device build failed the long jump; fixed).

**S1 (the source saved?):** no. The v1 project format is frozen, and a pad byte given a meaning is a major version.
Every boot and load starts on `bus` with the route off (docs/TAPE.md "Source").

## Task 2: the follower (`app/npiq/clockin.[ch]`, `tests/test_clockin.c`, 277 checks)

On the simulated sample clock (256-frame calls, ±1 ms call jitter; sender ±100 ppm, drifting, ±0.5 ms stamp jitter):

| | measured | AC |
|---|---|---|
| 64 bars at 124 BPM, internal pulse vs F8 stamp + D | worst 0.755 ms, mean 0.017 ms, drift 0.045 ms | ≤ 1 ms, mean ≤ 0.2 ms, no drift (AC-3) |
| tempo error at 40 / 120 / 300 BPM | 0.015 / 0.032 / 0.047 % | ≤ 0.1 % (AC-2) |
| step 120 → 132 BPM, 2 beats after | 0.025 % | ≤ 0.1 % |
| 30 s ramp | 0.060 % against the tempo one beat back (0.80 % against now) | see deviation 1 |
| locked: writes a bar, bpm100 range | 8.5, 12 382 .. 12 420 | (AC-3b) |
| ECHO delay target spread, locked, 64 bars | 0.307 % | ≤ 0.5 % (AC-3b) |
| FA-to-F8 gap 0, ½, 1 period | 0.07 / 0.14 / 0.12 ms | same phase (AC-4, M3) |
| cable drops / doubles | worst 0.71 ms | |
| step down 119 → 100 BPM | last 2 beats within 0.52 ms | |

`tests/mutate_clockin.py`: every mutant caught (61); the equivalent ones are listed in the script with reasons.

## Task 3: the app

- `app/npiq/tests/clockin.txt`: the transport table (FA, FB with SPP, FC, FA while playing, FB while playing, FC while
  stopped, STOP and PLAY with the clock), lost and relock, gone, the other port, the clamp: passes.
- `app/npiq/tests/usbtape.txt`: a pass of the computer's audio recorded (`tape_line_abs` 20), back to bus with the route
  off, the loop played: passes; build/app/usbtape.wav.
- `app/npiq/tests/usbroute.txt` + `tests/check_usb_route.py` (new, AC-8): the hand-over at the master, below.
- UI goldens: 5 new (stage-clk-usb, stage-clk-trs, stage-clk-lost, stage-clk-ext, sound2-tape-usb); the 36 old ones
  byte-identical.
- `make app-device` (built, not installed): SRAM free 12 464 B (8 192 kept spare); `.app_ram` 46 064 of 46 080.
- `make emu-smoke`: pass (a hint): the screen identical, the audio's correlation 1.0000.

## AC-8 finding: the monitor's hand-over (found at apply, changed)

The plan put TRACK 4's monitor on the record's crossfade. The platform, though, stops playing the computer after the
app in one block (route on) and starts again in one block (route off). Measured on the host simulator, a 1 kHz sine
at −12 dBFS: going to usb, the master dipped to a third over 64 frames; going back, two blocks (12 ms) of silence, then
the computer at once. AC-8 ("at the master the switch does not step either") failed both ways.

The change: the monitor follows the block itself, at full, whatever the source; the platform hands a block only to a
render whose computer's audio it does not play after the app, so the two paths swap in the same block. The record's
input keeps its 64-frame crossfade. After it:

| | bus | usb | bus again | largest 2nd difference |
|---|---|---|---|---|
| MASTER 4096 (dBFS RMS, L and R) | −15.05 | −15.05 | −15.05 | 167 (the steady sine's 167) |
| MASTER 2048 | −27.10 | −27.10 | −27.10 | 43 (43) |
| the old design, MASTER 4096 | −15.05 | −15.05 | −15.05 | **8 126, 7 dips** |

The level left (AC-8): equal with TRACK 4's strip at its default and WEAR off; TRACK 4's level, pan, sends, PUMP,
WEAR and the limiter apply to the monitor and not to the computer played after the app.

## RT review (/rt-safety-reviewer, Tasks 1 and 3)

No S1, no S2. RT-01 [S3] `play_req` has a second writer (the render's context, at a start's frame): one core, one-word
writes, and every stop sets `start_cancel` before it stops, so a stop is never undone (docs/CORE.md). Checked: the
start request's publish order (target, tick, barrier, `start_req`; read: `start_req`, barrier, cancel, target); the
internal-pulse ring (`pw` after the entries; the reader skips an overrun); the USB block lives one render (the BSP
clears `uac_in_now` after `app_render`; the core clears `ext`); the route goes off only after the record's ramp; XIP
from the render as 07-03's `midi_take` (an erase holds the sound, 07-02 RT-01). Black boxes: none new (fm1-base's
`render_block` read).

## Budget (STOP at apply, Carlos 2026-12-27, option (a1))

KIT + SEQ came to 3 069.1 against its line of 3 063 (`npiq_seq_restart_at`, 776 cycles in a start's block).
`NPIQ_CYC_SEQ` 240 → 248 (the 6 unallocated, 2 of the reserve: 407 → 405, floor 8.3 → 8.2 %). The line is 3 071.
TAPE 1 199.9 → 1 304.8 (over since 06-01). MIDI 359.5 of the reserve's 405. The cost tools: the FPU's second halfword
is no longer read as `call r0` (HEAD's report byte-identical with the fix).

## Deviations

1. **The tempo from a line fit, not the DLL.** A least-squares line through the last 48 F8 (slope = period): the DLL
   moved the period 0.1–0.2 % under ±0.5 ms jitter, failing AC-2 / AC-3b. A ramp lags by the window (0.06 % against
   the tempo one beat back, 0.80 % against now).
2. **The phase lock is P-only** (Kp 16) with a 0.05 % hysteresis on writes; the AC-3b numbers above hold.
3. **The follower keeps its own time line** (`clockin_call`) instead of changing midi.c's.
4. **A missing reference is placed by the line** (the internal clock ahead of an F8 by more than D, after a step
   down), counted `no_ref`.
5. **The core fix** for a stale `start_tick` (Task 1).
6. **The status band's clock box** widened to 30 px for `lost`.
7. **No FB / SPP out** on a start at an SPP (docs/MIDI.md "Not in 1.0").
8. **The monitor follows the block** (AC-8 finding above), not the record's crossfade.
9. **SPP over TRS is not followed** (found at apply): fm1-base's TRS parser (`device/midi_uart.c`) drops system common
   messages, so FB on the TRS jack starts from step 1. Over USB, SPP comes as a CIN 3 packet and is read
   (`tests/test_midi.c`). fm1-base's simulator also packs 0xF2 as CIN 15; a local fix to it was taken back (the
   submodule is pinned, HANDOFF §1), so `clockin.txt` sends no SPP; SPP then FB is checked in `tests/test_clockin.c`.
   Documented in docs/MIDI.md "Not in 1.0". A change to fm1-base (or a report upstream) is Carlos's decision.
