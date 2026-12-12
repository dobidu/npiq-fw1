# m-bootloader: does it remove the need for a recovery device? (research 2026-12-12)

A desk study of GitHub sources only (m-bootloader README, SPEC and issues; m-flasher; felucca-bsp;
fm1-esp32-unbrick). No forums were read, and nothing was run on a device.

## Findings

- **What it adds.**
  - Holding REC at power-on enters ROM download mode before the flash mount. PLAY opens a recovery menu.
  - Every app file is CRC-checked before handoff. A bad CRC, a missing app or an app that returns opens the
    menu by itself.
  - Sources: SPEC.md, issue #37.
- **What it covers.**
  - A bad or half-written app.
  - An interrupted app install.
  - An app that hangs at boot. For this one you recover by hand: the watchdog is off, so hold REC.
- **What it does not cover.**
  - **A broken bootloader install.** It is a single, non-atomic 16 KiB write to 0x0–0x3FFF. Power loss during
    it is untested (SPEC §13).
  - **Anything that later rewrites the boot area.** The stock M-VAVE updater does, and that silently removes REC.
  - **Bugs in the bootloader itself.** 1.2 showed BAD CONFIG with the 016 config.
  - For all three, the only way out is the ROM USB_KEY (a Pico or ESP32 dongle).
- **Facts that update HANDOFF.**
  - **Clock:** only 1.2 dropped to 320 MHz. Current versions run 360/180/60 MHz, like V15 (issue #38,
    SPEC §11.5).
  - **New flash:** 0xB36014 is confirmed working on 2.4 and 3.0 (issues #37, #41).
  - **Return to V15** (Felucca family) still refuses with a non-stock boot area. M-Flasher can return to stock.
- **USB_KEY.** The ROM key is checked before flash is read, so it is very likely always reachable. This rests
  on practice (fm1-esp32-unbrick recovered a half-written unit), not on a documented guarantee. For Carlos's
  unit, the Pico only enters download mode, because the Transporter refuses to write 0xB36014. Restoring goes
  through the Unbricker or M-Flasher.

## Bottom line

A custom bootloader removes the need for a dongle in the usual developer bricks. It does not remove it for the
bootloader install itself, nor for anything that touches the boot area. It is a strong case for installing
m-bootloader at M0 (HANDOFF item 10), but not for dropping the Pico.

## Open questions

- REC timing on 0xB36014 hardware (only two user reports).
- Power loss during install.
- The friend's version and flash chip.
