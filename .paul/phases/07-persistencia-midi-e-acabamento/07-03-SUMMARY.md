---
phase: 07-persistencia-midi-e-acabamento
plan: 03
subsystem: core (MIDI tap in the render), app/npiq (midi.c out scheduler and in parser; app.c MIDI in, CC, PC, tick), tests, tools/cost
tags: [midi, usb-midi, microtiming, clock, cc-map, program-change, spsc, isr, c99, mutation]
requires:
  - phase: 07-persistencia-midi-e-acabamento
    provides: 07-01's SCENES and morph (the CC targets), 07-02's load_ask (program change)
  - phase: 02-plataforma
    provides: fm1-base plat_midi_in / plat_midi_send / plat_midi_rt / plat_midi_out_room / plat_midi_out_link / plat_ticks24, APP_TICK_FAST
provides:
  - core npiq_midi_tap: the render stamps every note it plays and every clock pulse with its frame (6 B entries), sound bit-identical
  - app/npiq/midi.[ch]: linear time line (re-lock > 2 ms), SPSC ring of 64 with the offs' reservation, off-before-on for a sounding note, 10 ms KIT/TAPE offs, all-off / forget, the parser and the CC map
  - app: app_tick_fast (4 packets a tick), MIDI in on channels 1-4 (play and record as keys, never echoed), CC map both ways, PC 0-7 -> slots, FA/F8/FC, AC-9 rules
  - docs/MIDI.md: the map frozen for 1.0
affects: [07-04 (clock in: counted only today; USB audio in to the TAPE), 07-05 (tempo control; RT-03 key-ups), M0 (AC-20 with a DAW on the device, L's final value, plat_midi_rt's cost)]
key-files:
  created: [app/npiq/midi.c, app/npiq/midi.h, app/npiq/tests/midi.txt, tests/test_midi_tap.c, tests/test_midi.c, tests/mutate_midi.py, tools/cost/midi_cost.py]
  modified: [core/engine.c, core/engine.h, core/npiq.h, app/npiq/app.c, app/npiq/app.h, app/npiq/keys.[ch], app/npiq/units/core_unit.c,
             tests/sizeof_engine.c, tools/cost/render_cost.py, Makefile, docs/MIDI.md, docs/APP.md, docs/CORE.md, docs/BUDGETS.md, CHANGELOG.md]
key-decisions:
  - "Decisions 1-7 all (a) (Carlos, 2026-12-26): channels 1-4 = TRACKS, GM KIT notes, L = 2 blocks via plat_midi_rt, MIDI in not echoed, clock in to 07-04, notes in play and record as keys, PC 0-7 -> slots, fixed CC map"
  - "SRAM 96 B under the 8 192 spare: option (a) (Carlos): tap frame 16 bits, 24 entries; SRAM free 8 208 B; (b) ring 32 and (c) pool_spare 7 680 not taken"
  - "app_tick_fast is XIP like fm1-base's midirt_app (ble = false, plat_midi_rt XIP itself)"
  - "Checkpoint approved (Carlos, 'aprovado'): EVIDENCE, midi_out.txt, docs/MIDI.md as the 1.0 map"
patterns-established:
  - "Render-side stamps, app-side scheduling: the core only records what it played; time lines, rings and ports live in the app"
  - "SPSC between the render's post-pass and a timer ISR: entries written, barrier, index published; one writer per word"
  - "A full ring drops note ons only: room for every owed off and the Stop is reserved"
  - "A state change written by the main loop reaches the audio side as a request counter (req/seen), never a shared flag"
duration: ~1 day
started: 2026-12-26T19:55:00-03:00
completed: 2026-12-27T00:30:00-03:00
description: "USB MIDI: every note the TRACKS play goes out at its render sample + 11.6 ms (DRAG, JITTER, RICOCHET kept), with clock and Start/Stop; notes in play and record as keys; a fixed CC map edits the nearest SCENE both ways; PC loads slots; every audio golden byte-identical"
type: Summary
about: "npiq FW-1"
---

# Phase 7 Plan 03: MIDI USB — Summary

**The instrument now speaks MIDI on the host. Each note goes out at the sample it sounded plus a fixed 11.6 ms, so
the DEVIATION reaches the DAW as played. Notes in play the TRACKS like the keys; a CC map edits the SCENES; program
change loads slots. The render's sound did not move by one bit.**

## Performance

| Metric | Value |
|--------|-------|
| Duration | ~1 day (plan, decisions, audit, apply) |
| Tasks | 2 auto + 1 checkpoint, all done |
| Commits | 54d420f (plan), da96b5d (decisions), 4f2a387 (audit), 81a9689 (prediction), bcc2524 (Task 1), 6050ed5 (Task 2), d916343 (state) |

## Acceptance Criteria Results

| Criterion | Status | Notes |
|-----------|--------|-------|
| AC-1: Tap is exact and silent | Pass | Every audio golden byte-identical with and without a tap, 3 demos × 7 block splits; frame-by-frame reference incl. RICOCHET semitones; on/off balanced. |
| AC-2: Out within 1 ms (AC-20 host) | Pass | 64 bars, call starts ±1 ms: 15 700 packets, each out ≤ 0.099 ms after due, due order, 0 re-locks. |
| AC-2b: Line does not carry jitter | Pass | One linear line; re-lock only > 2 ms (counted) and at PLAY; index published after a barrier. |
| AC-2c: Same note twice, offs never lost | Pass | Off before on at the same instant; orphan offs dropped (counted); full ring drops only ons. |
| AC-3: No hanging note | Pass | STOP, panic, slot load: every owed off then FC; midi_out.txt balanced 136/136, 89/89, 33/33. |
| AC-4: Notes in | Pass | midi.txt: KIT, FM, CLOUD (TRS, vel 0 off), TAPE slices; recorded when armed; never echoed; ch 5–16 counted. |
| AC-5: CC map both ways | Pass | All mapped CCs land in the nearest SCENE with knob clamps, undoable; no echo (incl. what the morph moved); panel edit → one CC; in(out(v)) = v. |
| AC-6: PC loads a slot | Pass | PC 2 → slot 3 while playing; PC 16 ignored; refused while a save waits. |
| AC-7: Clock and transport out | Pass | FA before the first note, 24 F8 a beat at 40–300 BPM and across changes, FC after last off; clock in counted only. |
| AC-8: Nothing else moves | Pass | gcc, clang, sanitize, target, cost, ui-rules, app-test, app-device (built only), emu-smoke; every audio/UI golden equal; no budget line moved. |
| AC-9: Ports, links, floods | Pass | Nobody listening: drained, nothing owed; new link forgets; BLE counted; 32 messages a frame; refused MIDI-in off retried (`midi_qblock`). |

## Accomplishments

- **Microtiming survives the cable.** Stamps come from the render, the time line is linear, and the 10 kHz tick
  sends within 0.1 ms. AC-20's host part is proved.
- **No hanging notes by construction.** Ring room is reserved for every owed off and the Stop.
- **The map is frozen in docs/MIDI.md for 1.0.**

## Numbers

| | Value |
|---|---|
| Cost (static, vs NPIQ_CYC_RESERVE 407) | tap 147.8 + app 211.7 = 359.5 cycles/frame ×2 |
| KIT + SEQ | 3 062.6 of 3 063 |
| Tick | 241 cycles worst (4 packets), 0.67 µs, 0.7 % CPU at 10 kHz |
| Engine | 24 568 of 24 576 B (+4) |
| `.app_ram` | 45 852 of 46 080 B |
| SRAM free | 8 208 B (spare 8 192) |
| Image | 269 244 B |
| Mutation | mutate_midi.py 56 of 56 |

## Deviations from Plan

| Type | Count | Impact |
|------|-------|--------|
| Auto-fixed | 5 | Essential |
| Budget decision | 1 | Carlos, option (a) |
| Scope additions | 2 | Small (host commands `midi_deaf`, `midi_qblock`; `keys_id`) |
| Deferred | 4 | See below |

### Auto-fixed

1. **Cost tool refused the tap's loop:** own model `midi_part`; pulse computed once, pools only when an event is due
   (247.8 → 147.8).
2. **XIP tap → RAM `npiq_clock_samples_since` relocation:** through `NPIQ_FAR`.
3. **RT review RT-01..03:** barrier before publishing the tap; the short-off scan became a FIFO with the owed
   counter; single writers documented.
4. **Offs without ons after "nobody listening":** `midi_forget` when a listener returns.
5. **CC echo of what the morph moved:** after a MIDI CC everything is resynced unsent.

### Budget decision

SRAM 7 856 B free at first build (−336 under spare). Short-off FIFO 32 → 16 and pend array for CCs: 8 096 (−96).
Carlos chose (a): 16-bit tap frame, 24 entries → 8 208 B. A block with more than 16 note ons drops the extras from
MIDI out only (counted, sound untouched).

### Deferred

- Audit D1 Song Position Pointer / Continue (no song mode in 1.0); D3 BLE / USB-host MIDI out (out of scope).
- **[M0]** AC-20 on the device with a DAW, L's final value (audit D2), `plat_midi_rt`'s real cost in the tick.
- **07-04**: clock in (F8/FA/FB/FC counted only today).
- Host re-lock every ~5 s: the simulator renders at 44 100 Hz against 24 MHz / 544; none on the device.

## Skill Audit

| Expected | Invoked | Notes |
|----------|---------|-------|
| /dsp-implementer | ✓ | Before the core tap (no DSP; core rules, golden prediction 81a9689) |
| /rt-safety-reviewer | ✓ | After Task 1 (RT-01..03 fixed) and on the whole path after Task 2: approved |
| /embedded-systems | ✓ | Tick placement and ISR bounds |

All required skills were invoked ✓

## Next Phase Readiness

**Ready:** 07-04 can take clock in through the same parser (counters already in place) and lock the sequencer to it.

**Concerns:**
- SRAM free 8 208 B: 16 B above the spare. 07-04 needs RAM (USB audio in) and must find it or bring a decision.
- MIDI cost 359.5 of the 407 reserve.
- `.app_ram` 228 B left; engine 8 B left.

**Blockers:** None

---
*Phase: 07-persistencia-midi-e-acabamento, Plan: 03*
*Completed: 2026-12-27*
