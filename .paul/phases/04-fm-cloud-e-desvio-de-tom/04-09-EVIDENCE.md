# 04-09 EVIDENCE

## Task 1: aliasing audit (`/aliasing-auditor`, 2026-12-20)

**Order.** The threshold and the grid were written into docs/ALIASING.md and committed (0fca22f) before any new
measurement. The only earlier run was the 04-02 / 04-04 reports, to check that they still reproduce.

**`core/` untouched.** `git diff --stat core/` is empty. The KIT's guarded `NPIQ_KIT_FS` was not added, because
kit.c's rate-bound constants do not all derive from `FS`:
- `burst_n = 450` samples;
- `FADE_N` 32;
- white noise per sample.

Per AC-1 the KIT was measured by predicted partials, and the report says so. No golden can have moved.

**Reruns.** `make alias-fm alias-cloud`, run from `git stash` (the tree before Task 1) and then with Task 1's
changes: `fm_alias.txt`, `fm_alias_capped.txt` and `cloud_alias.txt` are byte-identical (`cmp`). The new
`name=value` options of `host/fm_tone.c` and `host/cloud_tone.c` leave the old command lines' output unchanged.

**Command.** `make alias-audit` gives rc 0, with no warnings. It writes:
- `build/gcc/fm_audit.txt`;
- `build/gcc/cloud_audit.txt`;
- `build/gcc/kit_audit.txt`.

All three are copied verbatim into docs/ALIASING.md's appendix. Not finite: 0 in FM, 0 in CLOUD, and every KIT
render is finite.

**Summary** (the full verdicts and proposals are in docs/ALIASING.md, "Verdicts and proposals"):

| Source | Result | Recommendation |
|---|---|---|
| FM grid, cap on | 22 of 64 below (17 with feedback 7; 5 at feedback 0 by 1–14 dB, Carson's edge). Factory LEAD and KEYS pass; BASS and BELL are window floor / line width, not alias. | accept (A1, A2) |
| FM grid, cap off | 42 of 64 below (known since 04-02; the cap is on by default) | accept (A3) |
| FM extremes | Pitch held at MIDI 127.00 with DRIFT 100 + vibrato 100 + rise +1200. Max step 0.2843 ≤ 0.45. Finite. Cap on meets except feedback 7. | accept (A4) |
| CLOUD grid, filter open | 16 of 16 pass (1 and 2 oscillators) | — |
| CLOUD grid, reso 99 | 20 of 48 below, worst AMAX −63.6 dB, always at the cutoff (the table residual × the Q = 20 peak). Factory patches all pass. | accept (B1) |
| CLOUD extremes | Note 127: −66.2 dB (table 0 interpolation). Two oscillators reach MIDI 128.41 (DRIFT and spread past the note's clamp, by design). Max step 0.3084 ≤ 0.45. Finite. | accept (B2, B3) |
| KIT drums, snare | Meet the numbers by a wide margin (worst PAR 92.2 dB) | — |
| KIT clap | noise only, not a source | — |
| KIT click | Meets by default. At +2400 cents: −63.5 dB (the parabola's 5th harmonic). | accept (C2) |
| KIT hats | Below at every setting (PAR −1.7 dB by default: the FM sidebands fold). A2k −103 / −84 dBFS. 4× oversampling ≈ +2 360 cycles at ×2: no budget. | accept (C1), as by ear in 03-02 |

**Findings beside the numbers** (documentation only, for a later plan; no `core/` change in Task 1):
- The BELL's comment in `core/voice/fm_patches.c` gives ratios ×3.5 / ×7.23. The code computes ×4.5 / ×8.61.
- 04-02-EVIDENCE.md's aliasing table has its headers shifted one column from the numbers.
- docs/KIT.md says the hats' spectrum "peaks near 18.6 kHz" as aliasing. That component is |fc − 3 fm|, an FM
  sideband reflected at 0 Hz, not an alias. The real aliases fold to 6.7, 14.7 and 17.5 kHz (docs/ALIASING.md).

**Files.**
- New: `docs/ALIASING.md`, `host/kit_tone.c`, `tools/alias/alias_common.py`, `tools/alias/kit_aliasing.py`.
- Changed:
  - `host/fm_tone.c` and `host/cloud_tone.c`: options;
  - `tools/alias/fm_aliasing.py` and `tools/alias/cloud_aliasing.py`: `--audit`;
  - the Makefile: `alias-audit` and `$(B)/kit_tone`.

**Qualify.** AC-1:
- grid FM ✓, CLOUD ✓, KIT ✓, extremes ✓;
- step clamp and NaN / Inf checked ✓;
- a verdict per source and a proposal with cost or "accept" ✓;
- no `core/` change ✓;
- the KIT rule followed (predicted partials, stated) ✓;
- method, tables and command lines in docs/ALIASING.md ✓.

The FM / CLOUD figures for notes ≤ 96 equal 04-02 / 04-04 (byte-identical reruns) ✓. PASS.

## Task 2 — MTS parser and the engine's tuning bank (core/)

**Built.**
- `core/pitch/mts.{h,c}`: `npiq_mts_parse` (scale/octave 1- and 2-byte, bulk dump, single note plain and banked),
  `npiq_mts_freq_hundredths`, `npiq_mts_scale2_hundredths`. Integer only, no libm, no struct copies; UI-side (not
  `NPIQ_HOT`; included in the app's `core_unit.c` as XIP code).
- `core/engine.{h,c}`, `core/npiq.h`: `bank` (the render's; both pools point at it from init), `bank_in` (the UI's),
  `bank_req` / `bank_ack` / `bank_takes`; `npiq_tuning_publish` (−1 while pending), `npiq_tuning_pending`;
  `bank_take` at the render call's start, right after the pattern handover, before the pools begin.
- `tests/test_mts.c` (in `check-one` and `sanitize-one`), `tests/mutate_mts.py`, `docs/PITCH.md` (MTS SysEx, the
  engine's tuning bank, cost rows), `docs/CORE.md` (handover step 1, "Tuning bank", the words the UI reads).

**Tests (`tests/test_mts.c`, 121 checks, gcc and clang).**

| Test | What it checks |
|------|----------------|
| test_conversions | The literal cases (0x0000 → −10000, 0x2000 → 0, 0x3FFF → 9999; 7F 7F 7E on note 127 → 9999; the ±127-semitone extremes); every 14-bit fraction at 15 notes × 26 xx, and every 2-byte value, against a double oracle rounded half away from zero: 0 differ |
| test_scale_octave | 1-byte (ss 0x00 → −6400, 0x7F → +6300), target user1 (table 8), other tables untouched, C subtracted (C at +5), 2-byte with C at −100 |
| test_bulk | tt 3 → table 11, C subtracted (within 0.01 cent), octave_mismatch counted when an octave is 2 cents off, bad checksum writes nothing, program 8 writes nothing, 7F 7F 7F keeps the class |
| test_single_note | in order (last of a class wins), no-change skipped, C change moves the rest, banked bank 0 → table 15, bank 1 and tt 9 refused, the clamp (+300 → +200, counted), 127 entries in one frame |
| test_not_mine | the soft key `22 24 35 7D`, an identity request, real-time 08 01, non-real-time 08 02, dump request 08 00, empty and NULL → 0; a byte ≥ 0x80 → BYTE; one byte too many on scale/octave, single note and banked → LENGTH; device 0 accepted; nothing written |
| test_truncation | every prefix of each of the 5 forms, each in a malloc of exactly its size (an over-read fails under ASan): none taken, none wrote |
| test_random | 10 000 seeded frames, half with an MTS header and often the right length: a write only when taken (rv 1, OK), rv 0 always kind NONE, every table within ±200 cents with degree 0 at 0; > 100 frames taken |
| test_handover | publish → pending; a second publish refused, bank_in kept; nothing taken before a render; taken whole at the next call; once (100 more calls: bank_takes 1); a bank_in scribbled with no request pending is never read; 2 000 random interleavings of publish and render (1–300 frames): the render's bank is always the last accepted publish, whole; panic, stop, start, factory patch changes keep it; both pools point at `E.bank`; init → 12-TET |
| test_heard | A just scale sent by 1-byte MTS into table 8, played by FM (KEYS) and CLOUD (WARM) through a PITCH block on table 8. Every octave's increments within 0.0024 cents (ref 0; E and A), 0.0004 / 0.0022 (ref 4: rotated, and degree 0 at 12-TET). **AC-08 from the sound**: the FM TRACK alone with a sine own patch, the fundamental from the engine's output by zero crossings (04-02's method): worst 0.0354 cents (ref 0), 0.0241 (ref 4), every octave 16–100 |

`make test` and `make sanitize` pass (every golden unchanged on gcc and clang: core d065e8d6, kit 8f882216, fm_beat
0e87274d, cloud_beat 4ce52326, cloud 03313963, pitch_beat 66e60cb9, sound_beat f9cbb208, fm aeb52a04, cloud
981c5389, ui 18 scenes). `make target` passes: `check_core_symbols` ok on 17 objects (mts.o included: no libc, no
memcpy). `sizeof(npiq_engine)` 21 096 (host) / 20 988 (target), of 24 576.

**Mutants (`tests/mutate_mts.py`): 20 of 20 caught.**

checksum skipped; C not subtracted; scale/octave to user2; single note program off by one; fraction scale /2048;
rounding toward zero; 2-byte centre off by one; bulk program 8–15 accepted; byte check skipped; no change applied;
long single-note frame accepted (missed at first: a test for a too-long single-note frame was added); bulk class
from octave C3; banked bank ignored; bank never taken; bank taken every call; bank copy partial; publish while
pending; FM pool on no bank; CLOUD pool on no bank; never acknowledged.

Not a mutant: "ack before copy". Swapping the two stores changes nothing a single-threaded host test can see; only
an interrupt between them could. It is covered by the barriers and by the RT review below.

**Cost (`make cost`, model).** `bank_take` sits in `npiq_render`, so the render composition counts it on its
costliest path: 110 instructions, **118 cycles a call** (the compare, plus the 48-word copy taken). The KIT + SEQ
figure goes from 3 060.5 to 3 061.5 cycles/frame ×2 (+0.5 per frame at a 256-frame block). The engine FM code stays
143.5 and the engine CLOUD code 89.5: the bank take is not in their paths. No recorded figure moved, and none needs
Carlos's approval. `tools/cost/render_cost.py` did not need a change: it walks `npiq_render` and finds the new
callee on its own.

**RT review (/rt-safety-reviewer).** Entry point: `npiq_render`, in the audio interrupt (bare metal, one core).
New code on that path: `bank_take`.

- **Section A (prohibited).** No allocation, no lock, no wait, no I/O, no system call, no exception. The copy is a
  fixed 48-word loop (`BANK_WORDS`, static assert that the bank is a whole number of words), volatile stores and no
  memcpy. Bounded: 118 cycles at worst.
- **Section B (contracts).** `n == 0` returns before the take, so a zero-length call never changes the bank. Probe
  mode never runs it and has no pools.
- **Section C (communication).**
  - SPSC request/acknowledgement. `bank_req` is written only by the UI and `bank_ack` / `bank_takes` only by the
    render; each is one aligned 32-bit word (a single store on pi32v2).
  - UI side: read `bank_req` and `bank_ack`; return −1 if they differ; barrier; write `bank_in`; barrier;
    `bank_req = q + 1`.
  - Render side: read `bank_req`; compare with `bank_ack`; barrier; copy; count; barrier; `bank_ack = q`.
  - The render never reads `bank_in` without a pending request, and the UI never writes it while one is pending.
    So no half-written bank can be copied, and a publish during a render waits for the next call.
  - The pools read `bank` only at note-on, inside the render, so there are no readers on another thread.
  - Overflow policy: the app's bank is the source of truth and is published whole, coalesced (Task 3), so a refused
    publish loses nothing.
  - `NPIQ_BARRIER` is a compiler barrier. That is enough on one in-order core with no cache between the UI and the
    interrupt: the same reasoning as RT-01 for the pattern handover.
- **Section D (numerical).** No float in the take, and no large reset in the callback (48 words, only on a publish).
- **The MTS parser** runs only on the UI side (`app_sysex`, Task 3) and writes only the bank it is given; it is not
  `NPIQ_HOT`.

Findings: S1 0, S2 0, S3 0. Black boxes: none (all source in tree). **Verdict: approved.**

**Deviations.**
1. AC-2 says short or long frames and bytes ≥ 0x80 return "not mine" (0). Task 2's text says a frame "refused for a
   stated reason" returns 1. I followed Task 2, because the app needs refusal counts per reason (AC-4 probes).
   - A frame with an MTS header (`7E/7F id 08 sub` with sub 01 / 02 / 07 / 08 / 09 in its proper real-time or
     non-real-time form) returns 1 with `refused` set (LENGTH, BYTE, CHECKSUM, PROGRAM) and writes nothing.
   - Everything else returns 0.
   - Either way nothing is written.
   - `app_sysex` returns the parser's value, and the platform treats 1 as "the app's" (it stops there). So the app
     claims only frames with an MTS header. Everything else goes on to the platform, the companion's `00 59` framing
     and the soft key included.
   - The platform drops frames with a byte ≥ 0x80 before `app_sysex` (`plat_host.c`, as the device does), so `BYTE`
     is reachable only from a direct call.
2. Engine tests are in `tests/test_mts.c`, not `tests/test_engine.c`. They need the parser and the AC-08 helpers
   together.
3. `tools/cost/render_cost.py` is unchanged (see Cost).

**Qualify.**
- AC-2:
  - forms ✓, one rule (C subtracted, clamp) ✓, D-target ✓, checksum ✓, C4 octave + no change + octave_mismatch ✓;
  - single note in order ✓, conversions literal + oracle ✓, non-MTS → 0 ✓ (see deviation 1);
  - truncation under ASan ✓, 10 000 random ✓, device ID not filtered ✓;
  - the USB-only statement and `.app_ram` growth are checked in Task 3.
- AC-3: goldens ✓, pools on the engine's bank ✓, publish/take ✓, interleaving ✓, ref 0 / 4 ✓, AC-08 on a user table
  (FM by sound; FM and CLOUD by increments) ✓, RT review ✓, panic / stop / patch change ✓.
- PASS, pending the rerun of the earlier mutant scripts (below).

**Rerun of the earlier mutant scripts** (after the engine change):

| Script | Caught |
|---|---|
| `mutate_fm.py` | 26 of 26 |
| `mutate_cloud.py` | 20 of 20 |
| `mutate_engine_fm.py` | 18 of 18 |
| `mutate_engine_pitch.py` | 20 of 20 |
| `mutate_engine_sound.py` | 18 of 18 |
| `mutate_engine_cloud.py` | 17 of 17 |

`mutate_engine_cloud.py` first reported one pattern as no longer present ("CLOUD seeded apart from the engine"): the
`npiq_cloud_init` call now takes `&e->bank`. Re-pointed at the new call, it is caught by the golden.

## Task 3 — MTS in the app, the open items, docs, emu-smoke

**Built.**
- `app/npiq/app.h`: `APP_SYSEX` and `app_sysex`.
- `app/npiq/app.c`:
  - `tbank`, the app's bank and the source of truth;
  - `app_sysex`, which parses into `tbank` (MTS frames return 1, taken or refused, and everything else 0) and
    redraws band 1 when the PITCH screen shows the table that changed;
  - `tuning_handover`, which publishes the whole bank when it changed, once a frame, after the pattern handover, in
    `app_frame` and in `app_input_only`, and counts a wait when a publish is pending;
  - `live_pitch`, which now draws from `tbank` instead of the render's bank;
  - probes `mts_*`, `bank_*`, `tunT_C`, `pv_tunC`.
- `app/npiq/tests/mts.txt` (in `make app-test`, 68 checks) and `mts_demo.txt` (in `make demo-app`, writes
  `mts_demo.wav`, 32.5 s).
- Docs: `docs/MIDI.md` (new), `docs/APP.md`, `docs/BUDGETS.md` ("The tuning bank and MTS"), `CHANGELOG.md`, and the
  two Task 1 findings (the BELL comment in `core/voice/fm_patches.c`, the 18.6 kHz label in `docs/KIT.md`).

**mts.txt.**
- **Forms.** 1-byte just scale (E −1400, A −1600), with band 1 redrawn (`bands_moved` > 0) and `pv_tun4` −140. Then
  2-byte with C subtracted, bulk into table 11, and single note into table 9.
- **Refusals.** Checksum 1, program 2, length 1. A byte ≥ 0x80 is dropped by the platform (`mts_byte` 0). The soft
  key, an identity request and a dump request do not reach the MTS counters. The bank is unchanged after all of them.
- **The burst.** With the render held, 128 single-note frames go into table 10 with `wait 20` every 16. Result:
  `bank_publishes` 5, `bank_waits` > 0, `bank_pending` > 0, `bank_same` 0. After release: 6 publishes, 6 takes,
  `bank_same` 1, and every class equals the generator's replay of the parser rule.
- **The clamp.** +300 cents gives 20000, `mts_clamped` 1.

**Runs (2026-12-20).**

| Run | Result |
|---|---|
| `make test` | rc 0, simulator scripts ok including `mts` |
| `make sanitize` | rc 0 |
| `make target` | rc 0 |
| `make cost` | rc 0 |
| `make app-device` | rc 0, built and never installed |
| `make ui-rules` | rc 0 |
| `make demo-app` | rc 0 |
| `check_budget_doc` | 35 rows match |
| goldens | all unchanged after the comment fix |

`make app-device`:
```
ok    app RAM code (.app_ram): 31548 B, 105 functions, 105 with the RAM code they call (.ram_text 34956 B in all)
ok    image 210184 B; SRAM 121000 B of 475136: RAM code 34956 B, .data+.bss 54468 B, pool 31572 B; free 354136 B
objdump: bank_take .ram_text 0xfc; npiq_mts_parse .text 0x402; app_sysex .text 0xac; npiq_tuning_publish .text 0xf4
```
`.app_ram` grew 224 B, from 31 324 to 31 548, leaving 1 220 B of 32 768. `mts.c` is not RAM code (AC-2).

`unshare -rn make emu-smoke` (a hint, not a gate):
```
package sha256: 6f3fa177d9ba884fade502251df6d7d8010efa3137503f257d055fe143e376cc
fm1-live: 6aa022580b3f264b58ff60a73896436c0775c5e8
exit: 0; wall 2.82 s for 13000 ms of firmware time
boot: first non-blank frame at 160 ms
screen at 1900 ms vs ref_demo.png: identical (0 of 57600 pixels differ)
audio vs host_instrument.wav: correlation 1.0000 at lag 1965 samples (44.5 ms)
emu-smoke: pass
```

**Deviations.**
1. `APP_SYSEX` is a macro in `app/npiq/app.h`, not a key in `fm1.toml`. That is how fm1-base takes the app's
   optional hooks (`include/plat.h`).
2. `tests/check_app_sim.py` is unchanged: `mts.txt` checks itself through `expect` lines.
3. The burst is 128 frames into one program's table, with the render held so the pending path runs. The coalescing
   is checked by counts (5 → 6 publishes) and by `bank_same`.

**Phase 4's open items, routed (AC-5).** Each is from STATE "Deferred Issues".

| Item | Route |
|---|---|
| KIT hat FM aliasing (~18.6 kHz): accepted by ear, audit required in phase 4/5 | **Closed here.** Audited (docs/ALIASING.md C1): below the threshold everywhere, the "18.6 kHz" is a reflected sideband; proposal "accept" (4× oversampling ≈ +2 360 cycles at ×2). Carlos decides at the checkpoint |
| Aliasing at the clamped extremes (note 127 + DRIFT / vibrato), from the 04-07 audit | **Closed here.** Measured (A3, B2, B3): pitch held, step ≤ 0.45 Fs, finite; proposal "accept". Checkpoint |
| Editing the 12 offsets of the user TUNINGs | **Partly closed here:** MTS writes them from a computer. On-device editing (a PITCH page) → a later plan; storing them → phase 7 |
| Pitch words for MIDI out | phase 7 |
| A parameter change in the middle of a note (a filter on a held note) | a later plan |
| The KIT's SOUND page | a later plan |
| Undo of own 0 discarding edits | phase 7 |
| CLOUD level, velocity and phase reset not editable on SOUND | a later plan |
| RAM code: the CLOUD in XIP until M0 (now 31 548 of 32 768, 1 220 B left) | [M0] |
| The whole render ×2, 5 074.7 against 4 496 (113 %) | [M0] |
| The CLOUD's worst case 931.6 ×2 (waiver 948.0) against 170; V = N = 2 provisional | [M0] |
| RT-03 (04-04): the CLOUD tables read from XIP, cache misses outside the cost model | [M0] |
| The FM line (230) with no voice count that fits; V = 2 provisional | [M0] |
| New: MTS tables not persisted; MTS dumps and dump requests not answered | phase 7 |
| New: the 04-02-EVIDENCE aliasing table's headers shifted by one column | Not changed: a historical record. The correct table is in docs/ALIASING.md, which supersedes it |

**Qualify.**
- AC-4: `APP_SYSEX` ✓; the app's bank as source and the coalesced publish ✓; the 128-frame burst ✓; refusal probes ✓;
  the PITCH redraw ✓; `mts.txt` ✓; `mts_demo.wav` ✓; USB only, stated in docs/MIDI.md ✓.
- AC-5:
  - regressions ✓; goldens and 18 scenes ✓; mutants ✓; cost shown (deviation: the take is in the render's own
    code) ✓; sizeof ✓; RAM code ✓ (1 220 B left);
  - every item routed ✓;
  - the transition is written at UNIFY.
- PASS.

## Task 4 — checkpoint (Carlos, 2026-12-20)

Presented: the aliasing verdicts (docs/ALIASING.md, A1–A4, B1–B3, C1–C3, all "accept"), `mts_demo.wav` and the
`mts-demo-*.png` shots, D-target, the routed items, the cost placement (`bank_take` in the render's own code: KIT + SEQ
3 061.5 of 3 063) and RAM code (1 220 B left).

**Carlos: "yes, proceed".** Every aliasing verdict accepted (recorded in docs/ALIASING.md, "Decision"); `mts_demo.wav`
and the routing approved; D-target confirmed (again); no budget line or waiver moved. The two items marked "decided at
the checkpoint" in STATE (hat aliasing, clamped extremes) are closed.
