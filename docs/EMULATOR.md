# The emulator (fm1-emu): a hint, not a gate

[fm1-emu](https://github.com/joakimeriksson/fm1-emu) (Joakim Eriksson, MIT) emulates the whole FM-1: the
AC791N's pi32v2 cores, flash, screen, keys, encoders, MIDI in and audio. It boots update packages
(`.fwsc`), so it runs what `make app-device` builds, the binary that would go to the device. Its native
runner, `fm1-live`, has a headless mode that runs a package for a fixed time with scripted keys and writes
every LCD frame and the audio.

npiq uses it to look at the device build before M0 (plan 04-05). **Nothing depends on it:** no acceptance
criterion, golden, budget line or other make target. It does not open M0 and does not replace any check in
[M0-CHECKLIST.md](M0-CHECKLIST.md).

## Where it lives

Outside this repository, like the Unbricker: `~/npiq-private/tools/fm1-emu` (or `$FM1EMU_DIR`), pinned to
commit `6aa022580b3f264b58ff60a73896436c0775c5e8` (tag v0.6.0, a lightweight tag, so the pin is the sha)
with its `Cargo.lock` fingerprinted in [tools/emu/fm1emu.sh](../tools/emu/fm1emu.sh). The script refuses
any other HEAD, a different `Cargo.lock` or local changes. Licence row in [LICENSES/README.md](../LICENSES/README.md).

```sh
tools/emu/fm1emu.sh fetch     # clone at the pin, cargo fetch --locked (the only step with network)
tools/emu/fm1emu.sh build     # cargo build --release --locked --offline -p fm1-live, in a namespace with no network
make app-device               # the package (built, NOT installed)
make emu-smoke                # the run below
```

The build needs Rust (cargo 1.99 here) and, because `fm1-live` links its live window and sound, the ALSA,
X11, xkbcommon and Wayland development packages; the headless run uses none of them.

## When to run it

Before closing any plan that changes `app/` or `platform/` (Carlos, 2026-12-19): `make app-device`, then
`make emu-smoke`, result in that plan's evidence. A failure is a finding for that plan's checkpoint, not a
blocked build; nothing else gates on it.

## What make emu-smoke does

1. Runs `fm1-live --fwsc app/npiq/build/npiq.fwsc --shot 13000 --record frames --lcd-only --flash flash.bin`
   under `unshare -rn` (no network) and `timeout`, in `build/emu/npiq/`, with the key script
   `2000:PLAY, 2150:PLAY^, 12150:PLAY, 12300:PLAY^` (times in ms of firmware time). `run.txt` there records
   the npiq HEAD, the package's and the binary's sha256, the command, the environment and the wall time.
2. Renders the STAGE with `ui_render --scene demo` and the demo beat with `npiq_render --instrument`.
3. [tools/emu/check_emu_run.py](../tools/emu/check_emu_run.py) prints: the first non-blank frame; the frame
   at 1 900 ms (before PLAY) against the STAGE, pixel by pixel; the playing frame at 11 500 ms; the audio's
   RMS and peak over the 10 s after PLAY and its correlation with the host render at the best lag.

It fails (exit 1) only when npiq does not boot, the screen is blank (fewer than 2 colours or under 1 % of
pixels off the commonest colour) or the audio after PLAY is silent (RMS under −60 dBFS); exit 2 when
fm1-live or the package is missing, exit 3 on a timeout. It never fetches or builds the emulator.

## What it showed (2026-12-19)

- npiq boots: first frame at 160 ms of firmware time.
- The STAGE before PLAY is **pixel-identical** to `ui_render`'s (0 of 57 600 pixels differ): the band
  renderer, the byte-swapped `lcd_blit` and the font come through the real binary unchanged.
- After PLAY the sound is the host render: correlation 1.0000, within 1 LSB once scaled by the master
  gain (0.771, −2.25 dB: the emulated volume pot through `master_q12`), 44.5 ms after the scripted press.
- With `FM1_STRICT=1` (misaligned RAM access faults, timed LCD, per-instruction cycles) the same: no fault,
  same screen and sound; the LCD is on the wire 7 % of the run.
- Speed: 13 s of firmware in 2.6 s of wall time (×5), ×0.7 with `FM1_STRICT=1`.

Details, commands and hashes: `.paul/phases/04-fm-cloud-e-desvio-de-tom/04-05-EVIDENCE.md`.

## make emu-nav (plan 07-08)

`tools/emu/emu_nav.py` drives 23 button steps (taps of every screen button, pages, GLO and OCTDN in SETUP, slow
taps of HOME and FX) on the package after its opening, and the same steps in the host simulator with a shot after
each; each emulator frame 550 ms after a press is compared with the shot as RGB565 (the two round the expansion to
8 bits differently). 2026-12-28: 23 of 23 identical. A hint like emu-smoke: it says the binary navigates as the
host does; it cannot show a band torn by the canvas written during its DMA (M0-UI-05: the emulator reads a DMA's
bytes when it starts), nor the panel's timing.

## What it cannot tell

- **Cycles.** The emulator's cycle model, flash cache and XIP latency are reverse-engineered and not
  documented as validated. Its speed and "% in ISRs" are its own numbers; `make cost` and the M0
  calibration stay the only cycle sources (CLOUD tables read from XIP, RT-03, stay an M0 question).
- **Clock.** It reports 240 MHz (1 920 under `FM1_STRICT`); the device runs at 360 MHz. No timing seen
  here transfers.
- **Flash.** Erase and program timing, and the real part's behaviour; npiq made 0 flash writes in these runs.
- **The panel.** Real colours, contrast and viewing angle, LED levels, key feel, velocity and pressure.
- **Other states.** The script reaches the STAGE and PLAY only; the other UI scenes are not compared.

## Never used here

`--usb` (registers a virtual MIDI device on this machine), `--remote` (a socket with no password), the
live window (opens the sound card and every MIDI input), `--fw` and `tools/fetch_firmwares.mjs`
(third-party firmware). Nothing in this path talks to a USB device; the FM-1 is never touched.
