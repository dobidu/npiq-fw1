---
phase: 04-fm-cloud-e-desvio-de-tom
plan: 05
type: Evidence
about: "npiq FW-1"
---

# 04-05 Evidence: fm1-emu recon

## Task 1: pin, review, build

**Pin.** `git ls-remote` showed `refs/tags/v0.6.0` = `6aa022580b3f264b58ff60a73896436c0775c5e8` with no peeled
`^{}` entry (a lightweight tag). Cloned to `~/npiq-private/tools/fm1-emu`, checked out at that sha.
`Cargo.lock` sha256 `6801cd6fb5561c58886657f3de101ab544efb3aaf816f98b1431ce8ac872e4a3` (309 packages).
LICENSE: MIT, "Copyright (c) 2026 Joakim Eriksson"; workspace `license = "MIT"`. Checkout 46 MB.

**Review before building** (paths relative to the checkout, at the pin):

| What | Where | Finding |
|---|---|---|
| build scripts | `crates/fm1-core/build.rs` | sets `cfg(native_jit)` from target arch/OS; nothing else |
| | `crates/fm1-emu/build.rs` (also `crates/fm1-live/build.rs` via `include!`) | runs `git rev-parse` / `git status` / `git log` in the checkout for the version string; no network, no writes |
| workspace members | `Cargo.toml` | fm1-isa, fm1-core, fm1-soc, fm1-emu, fm1-live, fm1-map, fm1-web; fm1-plugin excluded |
| fm1-live deps | `crates/fm1-live/Cargo.toml` | minifb 0.28 (window), cpal 0.15.3 (sound card, via alsa 0.9.1 / alsa-sys), midir 0.10.4 (MIDI), tungstenite 0.24 (WebSocket), serde_json, fm1-map |
| proc-macro crates in Cargo.lock | | serde_derive, thiserror-impl, num-derive, num_enum_derive, enumflags2_derive, futures-macro, zerocopy/zerofrom/zerovec/yoke derives, zvariant_derive, wasm-bindgen-macro: the usual set; compile-time only |
| mode dispatch | `crates/fm1-live/src/main.rs:1746` | `--shot MS` returns into `shot()` before any window, sound, MIDI or remote code |
| `shot()` | `main.rs:1051–1247` | builds the machine from the `.fwsc` and `--flash`; reads `FM1_BENCH_KEYS`; writes `work/lcd.ppm` (cwd), `--record DIR` frames + `audio.raw`, the flash file; `usb_*` calls act on the *emulated* SoC's USB and only do something with `--usb` (`main.rs:492` `soc.usb_plug()` only if `o.usb`) |
| sound card | `main.rs:825 start_audio` | called only on the live path (`main.rs:1792`) |
| MIDI | `main.rs:1489 midi_inputs` | opens every MIDI input: live path only and not `--headless` (`main.rs:1825`); virtual MIDI ports (`main.rs:1356`) only for `--usb` live |
| network | `remote.rs:24` TcpListener; `main.rs:1828` | only with `--remote PORT` (default 127.0.0.1; `--host` can widen it; no password) |
| processes | `main.rs:1659 restart`, `main.rs:1718` | re-exec of itself (window "open another", double-click on Windows/macOS); not on `--shot` |
| files in fm1-soc / fm1-core | `fm1-soc/src/lcd.rs:177`, `fwsc.rs:861`, `machine.rs:4143` | an LCD trace file and test-only package reads; everything else is env-var flags (`FM1_*`) |
| unsafe | `fm1-core` JIT (`cfg(native_jit)`) | emits and runs native x86-64 code for the emulated blocks: expected for a JIT; `FM1_NO_JIT` falls back to the interpreter, byte-identical per its help |

Verdict: on the `--shot` path no device crate (cpal, midir, minifb) and no network crate (tungstenite) is
reached; none of `--usb`, `--remote`, `--host`, `--fw` or the window is used here. Nothing reaches outside the
emulator except the files named on the command line and `work/` in the working directory. Plan continues.

**Build.** `tools/emu/fm1emu.sh fetch` (the only network step) then `tools/emu/fm1emu.sh build`:
`unshare -rn cargo build --release --locked --offline -p fm1-live`, 23.8 s, ok.
`fm1-live` sha256 `c3977d1d6e1708590f373cc4d27817ad1ecca37b07c582b20e89d5b49e468a9a`,
`--version`: `fm1-live 0.6.0 (6aa022580, 2026-12-09)`.
`unshare -rn cargo test --release --locked --offline -p fm1-isa -p fm1-core`: 97 + 10 passed, 0 failed.
The script refuses a wrong HEAD, a different Cargo.lock and local changes (`check_tree`).

## Task 2: the runs

Packages rebuilt from HEAD `cd280b5` just before the runs (`make app-device`; `build.py app/hello`); both
builds reproduced the earlier files byte for byte:
hello.fwsc `de23ce9027d37f9d2150a4c41da23acb118c97643a753f042f4144e2ff75b09c`,
npiq.fwsc `b6da3626f69d3bf06fe4685dd580181ff94d4b89fee0a5c82fb8e9d07456a584`. Neither installed.

### hello (control, AC-2)

```
date: 2026-12-19T14:09:10-03:00
npiq HEAD: cd280b520c40b2768622b4941963b10dff69c292
package: /home/bidu/npiq-fw1/app/hello/build/hello.fwsc
package sha256: de23ce9027d37f9d2150a4c41da23acb118c97643a753f042f4144e2ff75b09c
fm1-live: 6aa022580b3f264b58ff60a73896436c0775c5e8, sha256 c3977d1d6e1708590f373cc4d27817ad1ecca37b07c582b20e89d5b49e468a9a
command: unshare -rn timeout 600 fm1-live --fwsc PACKAGE --shot 5000 --record frames --lcd-only --flash flash.bin
env: FM1_BENCH_KEYS=<unset> FM1_STRICT=<unset>
timeout: 600 s
exit: 0
wall: 1.205264224 s for 5000 ms of firmware time
irq levels at the end: [], ie true, skipped 134195360 cycles
last 40 ms: 6% of instructions in ISRs = 15.0 M ISR instructions per second (clock 240 MHz)
LED on-fractions: 0:0.003 1:0.003 2:0.003 3:0.003 4:0.003 5:0.003 6:0.003 7:0.003 8:0.003 9:0.003 10:0.003 11:0.003 13:0.003 21:0.061 25:0.061 28:0.061
work/lcd.ppm: No such file or directory (os error 2)
recorded 313 frames -> frames/ + frames/audio.raw
flash: 0 erases / programs
```

Frames: 313 (first all one colour, 63 colours from mid-run on); audio 5.00 s, peak 4 432 / 32 768
(hello's beep after the default PLAY press). `work/lcd.ppm` missing in this run: fm1-live writes it under
`work/` of its working directory, which the script now creates (later runs have it). Boots: AC-2 passes.

### npiq (AC-3)

Key script `2000:PLAY,2150:PLAY^,12150:PLAY,12300:PLAY^` (key names from `fm1-live --help`; PLAY is npiq's
start/stop, docs/CONTROLS.md).

```
date: 2026-12-19T14:13:23-03:00
npiq HEAD: cd280b520c40b2768622b4941963b10dff69c292 (dirty)
package: /home/bidu/npiq-fw1/app/npiq/build/npiq.fwsc
package sha256: b6da3626f69d3bf06fe4685dd580181ff94d4b89fee0a5c82fb8e9d07456a584
fm1-live: 6aa022580b3f264b58ff60a73896436c0775c5e8, sha256 c3977d1d6e1708590f373cc4d27817ad1ecca37b07c582b20e89d5b49e468a9a
command: unshare -rn timeout 600 fm1-live --fwsc PACKAGE --shot 13000 --record frames --lcd-only --flash flash.bin
env: FM1_BENCH_KEYS=2000:PLAY,2150:PLAY^,12150:PLAY,12300:PLAY^ FM1_STRICT=<unset>
timeout: 600 s
exit: 0
wall: 3.133020355 s for 13000 ms of firmware time
irq levels at the end: [3], ie true, skipped 179341571 cycles
last 40 ms: 4% of instructions in ISRs = 10.3 M ISR instructions per second (clock 240 MHz)
LED on-fractions: 0:0.001 1:0.001 2:0.001 3:0.001 4:0.001 5:0.001 6:0.001 7:0.001 8:0.001 9:0.001 10:0.001 11:0.092 12:0.001 13:0.001 14:0.009 15:0.092 17:0.001 19:0.001 21:0.007 22:0.001 28:0.007 34:0.090 35:0.009 39:0.001
work/lcd.ppm at 13000 ms; LEDs lit: [11, 15, 34], glowing: [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 13, 14, 17, 19, 21, 22, 28, 35, 39]; audio peak over the last 0.5 s: 1
recorded 813 frames -> frames/ + frames/audio.raw
flash: 0 erases / programs

boot: first non-blank frame at 160 ms
screen at 1900 ms vs ref_demo.png: identical (0 of 57600 pixels differ)
screen at 11500 ms (playing): 7 colours, 210 pixels changed since 1900 ms
audio: 44118 Hz stereo s16le (fm1-live --record), 13.00 s recorded; after PLAY (2000 ms, 10.00 s): RMS -33.3 dBFS, peak 0.1404
audio vs host_instrument.wav (44118 Hz, RMS -31.0 dBFS): correlation 1.0000 at lag 1965 samples (44.5 ms)
emu-smoke: pass (a hint, not an acceptance criterion)
```

The `run.txt` above is from `make emu-smoke`'s run of the same package and script (the first hand run gave
identical figures except the lag and wall time: wall 2.57 s).

- **Boot:** first non-blank frame at 160 ms.
- **Screen:** the frame at 1 900 ms is pixel-identical to `ui_render --scene demo` (0 of 57 600). No size,
  orientation or byte-order conversion was needed (the emulator decodes the LCD as the panel does, and
  npiq's swapped `lcd_blit` comes out right). While playing (11 500 ms): 7 colours, 210 pixels changed
  (the live dots and the playhead). The other UI scenes are not compared.
- **Audio:** 44 118 Hz stereo s16le (fm1-live's `--record` format, from its help). The emulated output is
  the host render scaled by 0.7715 (−2.25 dB) and rounded: residual at most 1 LSB (RMS 0.71 LSB) over the
  whole 10 s, both channels. The gain is `master_q12` from the emulated volume pot (`app_render`), not
  measured further. The 44.5 ms lag is from the scripted press to the first step (block and frame
  quantisation of the key read); not a latency claim for the device.
- **Speed:** 13 s of firmware in 2.6–3.1 s of wall time (×4–5); last 40 ms: 4 % of instructions in ISRs at
  the emulator's 240 MHz. 0 flash erases/programs.

### npiq with FM1_STRICT=1

```
date: 2026-12-19T14:10:26-03:00
npiq HEAD: cd280b520c40b2768622b4941963b10dff69c292
package: /home/bidu/npiq-fw1/app/npiq/build/npiq.fwsc
package sha256: b6da3626f69d3bf06fe4685dd580181ff94d4b89fee0a5c82fb8e9d07456a584
fm1-live: 6aa022580b3f264b58ff60a73896436c0775c5e8, sha256 c3977d1d6e1708590f373cc4d27817ad1ecca37b07c582b20e89d5b49e468a9a
command: unshare -rn timeout 600 fm1-live --fwsc PACKAGE --shot 13000 --record frames --lcd-only --flash flash.bin
env: FM1_BENCH_KEYS=2000:PLAY,2150:PLAY^,12150:PLAY,12300:PLAY^ FM1_STRICT=1
timeout: 600 s
exit: 0
wall: 17.935781638 s for 13000 ms of firmware time
irq levels at the end: [], ie true, skipped 1397594815 cycles
last 40 ms: 7% of instructions in ISRs = 9.1 M ISR instructions per second (clock 1920 MHz)
LCD: on the wire 7% of the run (928 ms of 13000 ms)
LED on-fractions: 0:0.001 1:0.001 2:0.001 3:0.001 4:0.001 5:0.001 6:0.001 7:0.001 8:0.001 9:0.001 10:0.001 11:0.091 12:0.001 13:0.001 14:0.007 15:0.090 17:0.001 19:0.001 21:0.007 22:0.001 28:0.007 34:0.092 35:0.007 39:0.001
work/lcd.ppm at 13000 ms; LEDs lit: [11, 15, 34], glowing: [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 13, 14, 17, 19, 21, 22, 28, 35, 39]; audio peak over the last 0.5 s: 1
recorded 813 frames -> frames/ + frames/audio.raw
flash: 0 erases / programs

boot: first non-blank frame at 336 ms
screen at 1900 ms vs ref_demo.png: identical (0 of 57600 pixels differ)
screen at 11500 ms (playing): 7 colours, 210 pixels changed since 1900 ms
audio: 44118 Hz stereo s16le (fm1-live --record), 13.00 s recorded; after PLAY (2000 ms, 10.00 s): RMS -33.3 dBFS, peak 0.1404
audio vs host_instrument.wav (44118 Hz, RMS -31.0 dBFS): correlation 1.0000 at lag 1709 samples (38.7 ms)
emu-smoke: pass (a hint, not an acceptance criterion)
```

Strict mode (misaligned 16/32-bit RAM accesses fault, LCD timed at the SPI clock, measured cycles per
instruction): no fault, same screen, same sound; boot at 336 ms (timed LCD); LCD on the wire 7 % of the run;
×0.72 real time. It reports 1 920 MHz; that is the emulator's own figure and says nothing about the device.

## Task 2: check_emu_run.py and make emu-smoke

Thresholds are AC-4's, written in the plan at the audit, before any npiq run; the script copies them.
Negative checks (scratchpad copies of the npiq run): audio zeroed → "FAIL: silent after PLAY", exit 1;
all-black frames → "FAIL: no boot, blank screen before PLAY, blank screen while playing", exit 1; missing
run directory → exit 2. `make emu-smoke` with `FM1EMU_DIR=/nonexistent` → "fm1-live not built: run
tools/emu/fm1emu.sh fetch, then tools/emu/fm1emu.sh build", make exit 2. `make emu-smoke` → pass.

Not called by any other target (`grep -n emu-smoke Makefile`: .PHONY and its own rule only).

## Regression

`make test` 0 (every golden ok, gcc and clang), `make target` 0, `make cost` 0: KIT+SEQ 3 060.9, FM engine
code 142.3, CLOUD pool 930.3 (waiver 948.0), unchanged. `git diff --stat core/ app/ platform/ ui/`: empty.
Nothing touched the FM-1; no USB device opened.

## Deviations

- D1: the first npiq run (by hand) came before `check_emu_run.py` existed; the thresholds were already
  fixed in the plan (AC-4, audit), and the script took them unchanged.
- D2: hello was rebuilt with `platform/fm1-base/tools/build.py app/hello` (there is no make target for it).
- D3: an early `make emu-smoke` draft used `$(B)` with no `HCC` and left empty `build/core/` and
  `build/ui/` directories (gitignored, empty). Not removed: the safety check refused the glob `rmdir`;
  harmless, `rmdir build/ui build/core/*/ build/core` by hand if wanted.
