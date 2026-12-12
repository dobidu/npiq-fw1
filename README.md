# npiq FW-1

**The grid is only the reference. The instrument is how far you move away from it.**

npiq FW-1 is an independent, GPL-3.0 firmware for the **M-VAVE FM-1** (JieLi AC791N). It is a four-TRACK instrument
where every important parameter is a controlled **DEVIATION** from an ideal **GRID**: in time, in pitch and in
signal. The screen draws that DEVIATION directly. A quantized beat is a straight row of dots on a line; a drunk
beat is a constellation.

<p align="center"><img src="tests/golden/ui/drag20.png" width="360" alt="The STAGE screen: four LANES, the snare dragged 20 ms late below the ZERO-LINE"></p>

> [!WARNING]
> **Pre-alpha. Nothing here has been installed on an FM-1 yet.**
> All the work so far runs on a computer: the sound engine renders to WAV, and the screen renders to PNG.
> Writing to the device is held behind a safety gate (**M0**) until the install-and-return path has been proven
> with a full backup. Do not flash anything from this repository onto your FM-1. See [Safety](#safety).

## The idea

| Axis | DEVIATION | Controls |
|---|---|---|
| **TIME** | where a note lands against the step | DRAG (fixed per TRACK), JITTER (seeded random per note), RICOCHET (bouncing-ball repeats) |
| **PITCH** | how far a note sits from 12-TET | TUNING (cents per pitch class), DRIFT (slow random walk), glide |
| **SIGNAL** | how far the sound sits from clean | WEAR (bits, rate, saturation, wow/flutter, noise), PUMP (ducking) |

There are four TRACKS: **KIT** (drums), **FM**, **CLOUD** (granular pads) and **TAPE** (a RAM loop that re-records
the bus, with varispeed, reverse and slices). There are two SCENES (A/B) with a morph between them, and USB-MIDI
out that keeps each note's microtiming, so a DAW records the beat already displaced.

### Vocabulary

These words have one meaning each, in the code, on the screen (lowercase) and in the documents.

| Term | Meaning |
|---|---|
| GRID | the ideal reference: exact step, 12-TET, clean signal |
| DEVIATION | a measurable distance from the GRID, always with a unit (ms, cents, or 0–100 % of WEAR) |
| DRAG | fixed time offset per TRACK, positive = late |
| JITTER | random time offset per note, with a seed (fixed seed = repeatable human; free seed = alive) |
| RICOCHET | note repeats spaced like a bouncing body, with decaying intensity |
| DRIFT | slow continuous pitch wander per voice |
| TUNING | microtuning: 12 cent offsets per pitch class and a reference note |
| WEAR | the signal degradation chain |
| PUMP | ducking of the other TRACKS keyed by one TRACK |
| TAPE | a RAM buffer that re-records the bus and plays it back |
| TRACK | one of the four parts: KIT, FM, CLOUD, TAPE |
| SCENE | the full state of the three DEVIATIONS and the mutes (A/B, with morph) |
| STAGE | the main screen: four LANES, one per TRACK |
| LANE | one TRACK on screen: horizontal axis = time, centre line = GRID |
| ZERO-LINE | a LANE's centre line; a dot on it has no DEVIATION |
| LENS | the vertical scale of the LANE in focus (±10, ±25, ±50 ms, ±½ step), always shown |
| LAYER | the functions keys take while a button is held |

## Status

| Phase | What | State |
|---|---|---|
| 1 | Recon and safety: base chosen (fm1-base), recovery route, cable backups | done; device tests wait for M0 |
| 2 | Host-first skeleton: `core/` engine, test harness, CPU/RAM budgets, flash map, screen renderer, the app on fm1-base | in progress |
| 3 | Clock, sequencer and KIT | — |
| 4 | FM, CLOUD and pitch DEVIATION | — |
| 5 | Signal DEVIATION (WEAR, PUMP, echo, reverb) | — |
| 6 | TAPE and glitch | — |
| 7 | Persistence, MIDI and finish | — |
| 8 | Hardening and 1.0 | — |

[CHANGELOG.md](CHANGELOG.md) lists what each finished step delivered.

## Build and test (host)

You need Linux x86-64 (Ubuntu 24.04 is tested, WSL2 works), `gcc`, `clang`, `python3` ≥ 3.12 and `make`. No
`sudo`, no container.

```sh
git clone https://github.com/dobidu/npiq-fw1.git
cd npiq-fw1
git submodule update --init --recursive
make test        # core/ and ui/ with gcc AND clang; audio and screen goldens; budget, flash-map and font checks;
                 # the npiq app in fm1-base's host simulator (audio, screen, controls)
make sanitize    # the same tests under ASan + UBSan
make ui-views    # the STAGE scenes at 3x in build/ui/
```

To compile for the FM-1's CPU (`make target`, `make cost`), install the JieLi toolchain as described in
[docs/BUILDING.md](docs/BUILDING.md). Building is safe; **installing is not allowed before M0**.

## Repository layout

| Path | What |
|---|---|
| `core/` | the sound engine, pure C99: no SDK, no allocation, no I/O. The same code runs on the host and the FM-1 |
| `ui/` | screen drawing, pure C99, one 240 × 40 band at a time; the npiq font |
| `host/` | host tools: WAV renderer, PNG renderer, fixtures |
| `tests/` | unit and property tests, golden files (audio and PNG), symbol and pixel checks |
| `tools/` | cost estimator, budget and flash-map checks, font generator, cable backup scripts |
| `platform/fm1-base` | the platform layer (git submodule, pinned, read-only here) |
| `app/npiq` | the firmware: fm1-base with `core/` and `ui/` wired in ([docs/APP.md](docs/APP.md)) |
| `app/hello` | the test firmware for the M0 round trip |
| `docs/` | technical documentation (index in [docs/README.md](docs/README.md)) |
| `HANDOFF.md`, `ACCEPTANCE.md` | design source of truth and acceptance criteria (in Portuguese) |
| `.paul/` | planning records: plans, audits, evidence, summaries (in Portuguese) |

## Safety

The FM-1 has a single flash bank and no recovery button in its factory bootloader. A firmware that does not boot
can leave it unreachable without a hardware dongle. This project therefore:

- writes nothing to any device before the **M0** gate. M0 needs a verified full backup, a tested way back to the
  factory firmware, and the owner's explicit approval ([docs/M0-CHECKLIST.md](docs/M0-CHECKLIST.md));
- never touches the boot area (`0x0–0x3FFF`), and writes flash only through the platform's persistence API, at
  the places in [docs/FLASH-MAP.md](docs/FLASH-MAP.md);
- treats flash dumps as private. They hold per-unit factory data: never commit them, never share them, never
  restore one unit's dump to another.

[docs/RECOVERY.md](docs/RECOVERY.md) explains how to back up an FM-1 with only a USB cable.

## Documentation

- [docs/README.md](docs/README.md): index of the technical documents
- [CONTRIBUTING.md](CONTRIBUTING.md): rules for code, tests, goldens and commits
- [SECURITY.md](SECURITY.md): reporting vulnerabilities and device-safety problems

## Licence

npiq FW-1 is licensed under **GPL-3.0-only** ([LICENSE](LICENSE)). Dependencies are admitted only under compatible
licences (MIT, Apache-2.0, CC0, OFL, MPL-2.0), listed with their pinned commits in
[LICENSES/README.md](LICENSES/README.md). The npiq font is original work under the project's licence.

## Credits

- [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal (MPL-2.0): the platform layer.
- [felucca-bsp](https://github.com/hugelton/felucca-bsp) (MPL-2.0): the board support package.
- The FM-1 recovery community, for the tools in [docs/RECOVERY.md](docs/RECOVERY.md):
  [MvaveFM1Unbricker](https://github.com/Quixotic7/MvaveFM1Unbricker), FM-1 Transporter and
  [fm1-esp32-unbrick](https://github.com/dagnazty/fm1-esp32-unbrick).

npiq FW-1 is not affiliated with or endorsed by M-VAVE / Cuvave.
