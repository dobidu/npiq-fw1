# Platform

npiq FW-1 runs on **fm1-base**, an open platform layer for the M-VAVE FM-1
(JieLi AC791N), with **felucca-bsp** as its board support package.

| | |
|---|---|
| Repository | https://github.com/charlesvestal/fm1-base |
| Where | `platform/fm1-base` (git submodule; `bsp/` is its nested submodule) |
| Pinned commit | fm1-base `146c05cbfff401566e0d139177ea7a2c774a7b0a` (2026-12-11, on `origin/main`) |
| | felucca-bsp `eb01a61b0a0fb0a356aadd34838ae6f215f1654b` |
| Licence | MPL-2.0, file by file (see `../LICENSES/README.md`) |

## Why this base

- Supports both flash variants (P25Q80 `0x856014`, UC25HQ80 `0xB36014`) and the
  newer screen panel (`lcd_slow_newer`).
- Host simulator (WAV and PNG output, scripted tests) and a browser emulator.
- Actively maintained, with a published app/platform boundary.

## The boundary

The app talks to the platform only through `platform/fm1-base/include/plat.h`:

| Hook | When |
|---|---|
| `app_init` | once, at start |
| `app_render` | in the I2S half-buffer DMA interrupt, one block of 256 frames (`APP_BLOCK`) |
| `app_frame` | in the main loop: UI, input, screen |
| `app_tick` | periodic timer |
| `app_config` | build-time configuration |

`plat.h` is still marked beta upstream. Any change to it is a reviewed update
of the pin, not a silent merge.

## Rules

- **Never edit files under `platform/fm1-base`.** App code lives in `app/`.
  A fix the platform needs goes upstream as a pull request, or is recorded here
  as a local patch with its reason.
- **Updating the pin** is a deliberate change: read the upstream log since the
  current commit, rebuild, rerun host tests, and record the new commit here and
  in `../LICENSES/README.md`.
- **Device tools in fm1-base are not used before the M0 gate.** They include
  `fm1_install.py`, `fm1_backup.py`, `fm1ports.py`, `fm1_remote.py`,
  `fm1_mirror.py`, `fm1_files.py`, `fm1_debug.py`, `tests/run_tests.sh` and the web
  installer. Before M0, only the build and the host simulator run.
- **Never link JieLi's binary radio libraries** (`ble`/`wifi` on JieLi's stack):
  that is incompatible with GPL-3.0-only.

## Upstream risk

The pinned commit is reachable from `origin/main`. If upstream ever rewrites
history and the commit disappears, a fresh clone fails. The fix is to mirror
fm1-base under the project's control and repoint `.gitmodules`.
