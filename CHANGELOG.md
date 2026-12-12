# Changelog

Every notable change. The project follows [Semantic Versioning](https://semver.org/) from its first release.
Until then, entries are by plan (see `.paul/phases/`).

## [Unreleased]

### Phase 3 — clock, sequencer and KIT

- **03-01** The clock and the sequencer (`core/clock`, `core/seq`):
  - an exact integer clock at 384 ticks per beat;
  - events at exact samples with half-step lookahead;
  - DRAG per TRACK and per KIT instrument, seeded JITTER (fixed or live), polymeter, probability, A:B conditions, fill, 16 param-locks;
  - DRAG checked on audio with 0 samples of error;
  - about 35 cycles a frame (static model).

### Phase 2 — host-first skeleton

- **02-04** The npiq app on fm1-base (`app/npiq`):
  - core/ renders the audio, with the audio path as RAM code on the FM-1;
  - ui/ draws the STAGE two bands per frame into the platform's canvas;
  - the control map drives the view model;
  - in the host simulator, the audio is bit-exact with core/'s render and the screen is pixel-identical with ui/'s;
  - the device package builds and passes fm1-base's checks; it is not installed.
- **02-03** Screen renderer in `ui/`:
  - draws one 240 × 40 RGB565 band at a time, in pure C99 with integer arithmetic;
  - the npiq bitmap font: labels with an 8 px x-height, 24 px digits, and b/q, d/p, n/u as exact 180° turns;
  - a static STAGE rendered to five reference PNGs;
  - AC-13, AC-14 and AC-18 checked from the pixels.
- **02-02** CPU and RAM budgets:
  - the CPU ceiling is 60 % of the block at 360 MHz (4 896 cycles per frame), split per TRACK and effect in
    `core/budget.h`;
  - RAM uses the `packed` layout;
  - `make cost` estimates cycles per frame from the target's disassembly;
  - the flash store map is checked by a script.
- **02-01** `core/` skeleton in C99:
  - a test probe and the output stage;
  - a WAV renderer;
  - a protected golden file;
  - block-size independence;
  - symbol checks for the audio path;
  - a target build with the JieLi toolchain.

### Phase 1 — recon and safety

- fm1-base chosen as the platform, pinned as a submodule.
- Cable-only backup and recovery procedure, with backup scripts.
- The M0 gate, its checklist and the round-trip plan.
- `app/hello` test firmware, built but not installed.
