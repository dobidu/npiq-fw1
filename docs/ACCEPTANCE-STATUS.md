# Acceptance status after phase 7 (host)

Plan 07-07. For each acceptance criterion phase 7 touches (`ACCEPTANCE.md`), this page gives what the host proves and
what is left for the device. Rows marked **[M0]** were written before the M0 gate opened (2026-12-28); the device section below has what the
first session proved. Every check named here ran in 07-07's final run (`.paul/phases/07-persistencia-midi-e-acabamento/07-07-EVIDENCE.md`).

| AC | What the host proves | Check | Left for the device [M0] |
|----|----------------------|-------|--------------------------|
| AC-10 Clean audio thread | Each RT path from the render and the 10 kHz tick was reviewed: 07-01 to 07-04 for theirs, and 07-07 for those of 07-05 and 07-06 and the key-up retry. No S1 or S2 is open | `/rt-safety-reviewer` reports in the 07-0x EVIDENCE files; `make sanitize`; the 22 `tests/mutate_*.py` | The 30 min run without underrun (AC-9, phase 8) |
| AC-11 Safe save | The project and the TUNINGs round-trip through the simulated flash on both part variants. A write cut at any point recovers. Writes happen only when stopped and settled | `test_project`, `test_project_flash`, `save.txt`, `save_cut.txt` | The first real write on the FM-1's flash, and the erase stall on a long tail |
| AC-12 No menu on stage | Mute, SCENE A/B and morph, the three deviations, glitch and PUMP are all reachable from STAGE and its LAYERs | `scenes.txt`, `stage.txt`, `tape.txt`, `signal.txt`, `controls.txt` | Carlos's rehearsal on the panel |
| AC-15 Measure does not melt | Text, grid and ZERO-LINE pixels are identical at WEAR 0 and 100 %, including the 07-05 legend and help and the 07-06 SETUP | `test_wear_ui`, `test_ui` | — |
| AC-17 LAYER legend | At 300 ms each LAYER lists only the keys that act, and the lit LEDs match the list | `legend.txt`, `help.txt`, `leds.txt`, `test_ui` | Legibility and the breathing on the real panel |
| AC-19 No strobe | Under the band-area rule at any WEAR; CLEAN SCREEN (the SETUP row) gives zero wear | `wear_ui.txt`, `test_strobe`, `setup.txt` | — |
| AC-20 Microtiming in MIDI | Each packet goes out within one tick of its due time, through 64 bars with ±1 ms call jitter. Latency L = 2 blocks | `test_midi`, `test_midi_tap`, `midi.txt` | The ≤ 1 ms comparison against a DAW recording |
| AC-23 Red reserved | No red pixel without REC or a step lock, on every scene including SETUP and the opening | `test_ui`, `check_app_sim.py` | — |
| AC-24 Fixed pictograms | Status band pictograms sit at the same coordinates in every state, including the clock box (07-04) | `test_ui` | The same image on the device (AC-21) |
| AC-25 English | Every visible string is lowercase English from `ui/strings.h` | `make ui-rules`, `test_ui` | — |

## On the device (first session, 2026-12-28, plan 07-08)

M0 opened by Carlos that day (`docs/M0-CHECKLIST.md`). Outputs: `.paul/phases/07-persistencia-midi-e-acabamento/07-08-EVIDENCE.md`.

| Item | Result on the FM-1 |
|------|--------------------|
| AC-01 Install and way back | **PASS.** hello installed (`FM-1_479600`), booted, survived a power cycle; `full-restore` from the own dump: 148 sectors, head unchanged, read-back sha256 `c8d3d829…` = the factory dump |
| 02-05 Test tone, keys, encoders, LEDs, screen | **PASS** (npiq 07-07 build), with finding M0-UI-01: the knob value leaves the screen too fast |
| 03-08 M1 gate | **PASS by Carlos's ear** (DRAG, JITTER, RICOCHET audible, no dropout while moving them, swing convinces). **B1 to confirm:** 1 min of PLAY with no cut, not yet stated in words. The gate is not marked approved until then |
| Phase 7 block C | Stopped on findings M0-UI-02 (navigation), M0-UI-03 (SETUP clean would not turn on), M0-UI-04 (SAVE changed the tempo). Not tested: SETUP over a power cycle, USB-MIDI with Ableton (AC-20), USB/TRS clock, CPU cost, legend legibility. Fixes and the next script: plan 07-08, `docs/DEVICE-TEST-07-08.md` |

## Open items carried out of phase 7

- [M0]: real flash writes on both parts, USB-MIDI with Ableton, USB/TRS clock, the USB audio route, the legibility
  of the legends, SETUP and the opening, and when the opening starts on the device.
- Phase 8: the meaning of SEL + PRESETS (open since 07-05), the final RT and aliasing audits, AC-9, AC-16, AC-21 and
  AC-01.
