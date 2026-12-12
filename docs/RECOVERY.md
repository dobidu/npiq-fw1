# Recovery and backup

How to make, check and keep a full backup of an FM-1's flash **using only a USB
cable**, without writing anything to the device. This procedure belongs to
phase 1 (before the M0 gate). Carlos runs it; Claude prepares it and never runs it
against real hardware.

> **A flash dump is private.** The factory settings sector (`0x93000`), the
> Bluetooth area (`0xE9000`–`0xE9FFF`) and, on units that have it, `key_mac`
> (`0xFF000`–`0xFFFFF`) hold this unit's own factory data.
> Never commit a dump to git, never put it in a synced or public folder, and never
> restore it to another FM-1.

## What this procedure never does

- No `restore`, no `full-restore`, no `repair-settings`. No erase or write of any kind.
- Nothing at `0x0`–`0x3FFF` (the boot head) is ever touched.
- The only thing sent to the FM-1 is the JieLi loader (`wl82loader.bin`), uploaded
  into the chip's **RAM** so that it can read the flash. Switching the FM-1 off and
  on discards it.

`tools/recovery/backup_unit.py` enforces this. It starts the Unbricker for
`backup` and `extract` only, builds the command line itself, and refuses every
option that overrides a safety check.

## Tools

| Tool | Pin | Where |
|---|---|---|
| MvaveFM1Unbricker (MIT) | commit `331f848c96842bd7e3d4ab4bcdc05604fe64f9a2`, `fm1_unbrick.py` sha256 `263df427…443ec7` | outside this repository, e.g. `~/npiq-private/tools/MvaveFM1Unbricker` |
| jl-uboot-tool (MIT) | commit `adb3f18…` (fetched by `fm1_unbrick.py setup`) | inside the Unbricker folder |
| `backup_unit.py` | this repository | `tools/recovery/` |
| Official package | `FM-1.fwsc` from https://www.m-vave.com/product?id=fm-1 | private folder |

**M-VAVE now serves V16 only** (since 2026-10-20). The genuine V15 file is still in the
Internet Archive: `https://web.archive.org/web/20261009203224id_/https://yms-file-store.oss-cn-hongkong.aliyuncs.com/software/firmware/FM-1.fwsc`
(checked 2026-12-12: same sha256 as below; `backup_unit.py package` exit 0, firmware region
`6edf3c37…` = official V15). A full dump of a V15 unit also works as a V15 source
(`--image … --verify-v15`).

Official package hashes: V15 `db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a`,
V16 `d017fb65e70aca97ee29d944470c3515a74581df5c0576bf70de917c7b2b61d5`. Any other
hash: stop.

## 0. Prepare (once)

**Windows** (recommended: the path the Unbricker documents best). Use an
**administrator PowerShell**, Python 3.9+ (`py`) and Git for Windows.

```powershell
# Git for Windows converts line endings by default (core.autocrlf=true); the pinned
# sha256 of fm1_unbrick.py is over the original LF bytes, so turn that off for these clones.
$env:GIT_CONFIG_COUNT="1"; $env:GIT_CONFIG_KEY_0="core.autocrlf"; $env:GIT_CONFIG_VALUE_0="false"
git clone https://github.com/Quixotic7/MvaveFM1Unbricker $HOME\npiq-private\tools\MvaveFM1Unbricker
cd $HOME\npiq-private\tools\MvaveFM1Unbricker
git checkout 331f848c96842bd7e3d4ab4bcdc05604fe64f9a2
py -m venv $HOME\npiq-private\venv      # keeps the tools' packages out of the system Python
$py = "$HOME\npiq-private\venv\Scripts\python.exe"
& $py fm1_unbrick.py setup              # jl-uboot-tool at its pinned commit + its pip requirements
& $py -m pip install python-rtmidi      # for softkey
```

If pip fails with `Permission denied` inside `AppData\Local\pip\cache`, an earlier
administrator run left files there: set `$env:PIP_NO_CACHE_DIR="1"` and repeat.
`setup` and `python-rtmidi` need no administrator rights; only step 3 does.

Done on Carlos's PC on 2026-12-12 (venv `C:\Users\carlo\npiq-private\venv`, Python 3.14.3,
python-rtmidi 1.5.8; `backup_unit.py check` exit 0).

**Linux / WSL2** (alternative). On WSL2 the FM-1 must be attached with
usbipd-win, twice: once as a MIDI device (for `softkey`) and once as the
`WL82 UBOOT1.00` disk (for `backup`). Every device command needs `sudo` and
`sudo modprobe sg`.

Check the pin, then the package (on Windows, write `py` where these examples say `python3`):

```sh
python3 tools/recovery/backup_unit.py check   --unbricker ~/npiq-private/tools/MvaveFM1Unbricker
python3 tools/recovery/backup_unit.py package --unbricker ~/npiq-private/tools/MvaveFM1Unbricker ~/npiq-private/FM-1.fwsc
```

Pick **two destinations on two different devices**, outside any git repository and
any synced folder (OneDrive, Dropbox, Google Drive, iCloud), for example
`D:\npiq-private\backups` (internal disk) and `E:\fm1-backups` (USB stick). The
wrapper refuses anything else (`--same-device-ok` exists, but it is recorded as a risk).

## 1. Which firmware is on the unit (V15 or V16)?

With the FM-1 on, showing its normal screen, and connected by USB:

```sh
py fm1_unbrick.py softkey
```

It prints `Identity    FM-1_015 = …` (V15) or `FM-1_016` (V16), then asks you to type
`UBOOT`. **Type anything else to cancel.** Nothing has been sent yet. Note the identity.
(Run without a terminal, e.g. with input from a pipe, it stops by itself with
"no terminal to confirm on" before sending anything.)

Carlos's unit, 2026-12-12: `FM-1_015 = M-VAVE stock firmware V15`.

## 2–3, one click (Windows)

`tools/recovery/backup_windows.ps1` does steps 2 and 3 in one go and logs everything
to `<Base>\scripts\backup-run.log`. Copy it next to `backup_unit.py` (the wrapper is
looked up in the script's own folder), then, in an **administrator** PowerShell:

```powershell
powershell -ExecutionPolicy Bypass -File $HOME\npiq-private\scripts\backup_windows.ps1 -Secondary E:\fm1-backups
```

It passes `-Package` (default `$HOME\npiq-private\FM-1.fwsc`) when that file exists. Then go on with step 4.
On Carlos's PC both files are already in `C:\Users\carlo\npiq-private\scripts\`.

## 2. Enter ROM boot mode

Run `softkey` again and type `UBOOT`. The screen goes dark and the computer sees a
USB disk `WL82 UBOOT1.00`. If Windows offers to format a disk, click **Cancel**.

## 3. Back up

```sh
python3 tools/recovery/backup_unit.py backup \
    --unbricker ~/npiq-private/tools/MvaveFM1Unbricker \
    --primary  D:/npiq-private/backups \
    --secondary E:/fm1-backups \
    --package  ~/npiq-private/FM-1.fwsc
```

The Unbricker reads the whole 1 MiB twice and compares the two reads. The wrapper
then checks:
- the size;
- the sha256 against `backup.json`;
- the flash ID `0xB36014` and the chip key `0x980F`.

After the checks it copies the session to the secondary, writes `SHA256SUMS` in both
copies and reads both back. Only then does it write an `OK` file into each copy. A
session that fails at any point is renamed `…-FAILED`, and the wrapper exits non-zero.

**If a read fails with `Transfer failed: [WinError 31]`** (or 121 / 55): the USB link
dropped. Nothing was written; the session is marked `…-FAILED`. Switch the FM-1 off and
on, move it to another port (rear panel; a USB 2.0 port or one on a different controller
if there is one) **and** use another short data cable, then run the same command again.
This happened on Carlos's PC on the first try (2026-12-12, AMD chipset USB 3 port);
upstream issue #15 reports the same on the same unit type, fixed the same way. Run one
Unbricker command per ROM-boot session and power-cycle between them (upstream issue #9).

**If the two reads differ:** the USB link is unreliable. Nothing was written. Use
another data cable or port, plug in directly (no hub), and try again.

## 4. Back to normal

Switch the FM-1 off, wait 5 s, and switch it on. It starts its factory firmware.

## 5. Report

Paste the wrapper's final block (`Backup OK …`) into the conversation. It holds the
identity, the flash ID, the chip key, the sha256 and the package sector comparison.
Never paste the dump itself.

## Comparing two dumps

```sh
python3 tools/recovery/backup_unit.py compare A.bin B.bin
```

The command reads files only. It reports, region by region, whether the two dumps
match. The boot head, the firmware, the Bluetooth data and `key_mac` must match;
the settings regions may differ when the unit was used between the two dumps.

## Hardware key (read-only)

A second, independent way to **read** the flash: a Raspberry Pi Pico running the
FM-1 Transporter acts as a USB host for the FM-1. It does not depend on the
factory firmware working, so it still reaches ROM boot mode on a unit whose
firmware is broken. With this unit's flash (`0xB36014`) it is **read-only for us**:
restoring is always done with the Unbricker (cable).

### What you need

| Item | Pin / check |
|---|---|
| Raspberry Pi Pico (RP2040). Not a Pico 2 (RP2350): it needs extra 15 kΩ pull-downs (erratum E9) | upstream status for Pico: "builds, untested" |
| `fm1_transporter_pico.uf2` from release `v0.1.0` of https://github.com/kurogedelic/FM-1-transporter | 167 424 bytes, sha256 `91822ed2875d953d88f5c35a4ef3cbec85744fc9e9c7d90a9599310a97a0f890`. Any other hash: stop |
| `tools/fm1t.py` from the same repository at commit `14fd4dfe08b5afb403693142b07fcb21a95092ba`, plus `pip install pyserial` | `git rev-parse HEAD` |
| `wl82loader.bin` (from the Unbricker's `jl-uboot-tool/data/loaderblobs/usb/`, after `fm1_unbrick.py setup`) | 24 064 bytes, sha256 `d41da6126760c9d66660bcc0cac8d27d221806c5e369a8036921efe68dca5376` |
| A USB-C male pigtail (or a cable you can cut) and a multimeter | see below |
| The FM-1, **fully charged**: it runs on its battery the whole time | |

Check the hashes before anything else:

```powershell
Get-FileHash fm1_transporter_pico.uf2, wl82loader.bin -Algorithm SHA256   # Windows
```
```sh
sha256sum fm1_transporter_pico.uf2 wl82loader.bin                           # Linux
```

### Wiring: three wires, VBUS not connected

| Pico pin | FM-1 USB-C | Typical pigtail colour |
|---|---|---|
| **GP0** (pin 1) | D+ | green |
| **GP1** (pin 2) | D− | white |
| **GND** (pin 3) | GND | black |
| nothing | VBUS (5 V) | red: **tape it off** |

- **Check the colours with the multimeter** (continuity from each wire to the plug)
  before wiring. Cable colours are not a standard. Swapped D+/D− damages nothing;
  the FM-1 is simply not seen.
- No resistors are needed on the RP2040 Pico.
- **Do not use the MicroPython "plan B" wiring as published** (VBUS connected, no
  resistors). It is not part of this procedure.

### Put the Transporter on the Pico

This writes the **Pico**, not the FM-1. Hold BOOTSEL, plug the Pico into the
computer, and copy the UF2 onto the `RPI-RP2` drive. The Pico restarts and shows two
serial ports; `fm1t.py` uses the one that answers `PONG`.

### Order of connection

1. Pico plugged into the computer (Transporter running).
2. FM-1 **off**.
3. Connect the three wires to the FM-1.
4. Switch the FM-1 on when the tool asks for it (or now, if it runs its factory firmware:
   `fm1t.py` then sends the soft key by itself).

### One click (Windows)

`tools/recovery/pico_readonly.ps1` runs the steps below in order and stops on the stop
rule by itself. It needs no administrator rights. On Carlos's PC everything is already
in place in `C:\Users\carlo\npiq-private`:

- `tools\FM-1-transporter` at the pinned commit (`fm1t.py` sha256 `89f7cf4e…`);
- `pico\fm1_transporter_pico.uf2` (`91822ed2…`) and `pico\wl82loader.bin` (`d41da612…`);
- `pyserial` 3.5 in the venv;
- the script itself in `scripts\`.

With the Pico flashed and wired and the FM-1 on:

```powershell
powershell -ExecutionPolicy Bypass -File $HOME\npiq-private\scripts\pico_readonly.ps1
```

It checks the `fm1t.py` and loader hashes, then finds the Transporter's serial port
(USB VID 2E8A) with `status`. Next it runs `info` and requires `key=980F` and
`id=B36014`, then runs `dump` into `backups\pico-<time>\` with `--compare`. Last, it
runs `backup_unit.py compare` against the newest verified cable backup. Everything is
logged to `scripts\pico-run.log`. Not yet run against hardware.

### Commands: only `status`, `info` and `dump`

On Windows give the data port explicitly (`--port COM7`); on Linux `--port /dev/ttyACM1`.
The default port search only works on macOS. If one port does not answer, try the other.

```sh
python3 fm1t.py --port COM7 --loader wl82loader.bin status
python3 fm1t.py --port COM7 --loader wl82loader.bin info
```

`info` must show `key=980F` and `id=B36014`. It then prints
`expected WL82 key 980F and flash 856014: NO`. **That `NO` is expected**: the
Transporter was written for the older flash.

**Stop rule.** If `info` fails, or shows a key other than `980F`: do **not** run
`dump`. Switch the FM-1 off, unplug, and paste the output.

If `status` shows `v15=0` (V16 or no working firmware), the soft key is not
available. Then run `fm1t.py --port … rekey`, switch the FM-1 off, wait 5 s and switch
it on: the Transporter sends the hardware key during boot. `rekey` restarts the
Pico only.

```sh
python3 fm1t.py --port COM7 --loader wl82loader.bin dump D:/npiq-private/pico/fm1-pico.bin
python3 tools/recovery/backup_unit.py compare D:/npiq-private/backups/<session>/<full_backup> \
                                              D:/npiq-private/pico/fm1-pico.bin
```

`<full_backup>` is the file named by `full_backup` in that session's `backup.json`.

`dump` reads 1 MiB and checks a CRC32 over the transfer; on a CRC mismatch it stops
without saving. The destination follows the same rules as the cable backup: private,
outside git and synced folders.

`compare` must show **boot, firmware, Bluetooth data (`0xE9000`) and `key_mac`
(`0xFF000`) identical**. Only the settings regions may differ, if the unit was used
between the two dumps. A difference in a factory region means a bad read: stop and
paste the output.

Then switch the FM-1 off, wait 5 s, and switch it on.

### Never, with the Transporter

- `write`, `selftest-write`, `ramrun`, `runapp`. `selftest-write` erases and rewrites
  a sector even though the bytes stay the same.
- The Transporter's **web app**: it can write.
- The Pico firmware itself only refuses writes outside `0x4000`–`0x92FFF`; it does
  **not** check the flash ID. The `0x856014` check lives in `fm1t.py write`. Do not rely
  on it: just never run a write command.

## Returning to the official firmware

This is not part of phase 1 and is an **[M0]** step.

**Preferred: the unit's own dump.** Carlos's factory firmware differs from the public V15
package in all 143 firmware sectors (the same factory image as another `0xB36014` unit,
upstream issue #15), so only the own dump gives back the exact factory bytes:

```sh
fm1_unbrick.py full-restore --image <own full-flash-before.bin> --plan-only   # must say "head unchanged"
fm1_unbrick.py full-restore --image <own full-flash-before.bin>
```

It writes every sector that differs from the dump, settings areas included, keeps the
Bluetooth data and `key_mac`, and leaves the boot head alone when it already matches.
Rehearsed in mock on 2026-12-12 over a simulated install: 152 sectors, head unchanged,
read-back equal to the dump byte for byte. `full-restore` can write the boot head, so the
`--plan-only` check comes first, and running it needs Carlos's explicit approval.

**Fallback: the public package** (a working V15, not the factory bytes):

1. `restore FM-1.fwsc --verify-v15` writes only the firmware region `0x4000`–`0x92FFF`.
2. `repair-settings --factory <own dump> --package FM-1.fwsc` puts stock V15's settings store
   `0x93000`–`0xE8FFF` back from the dump and erases the Felucca-family globals
   `0xFC000`–`0xFEFFF`. Needed because an fm1-base app leaves data inside V15's settings store
   (template objects at `0xDC000`/`0xDE000`, updater at `0xE0000`–`0xE4FFF`), which V15 would
   otherwise read as its own settings.

Neither touches the boot head, the Bluetooth data, the factory voices (`0xE9000`–`0xFBFFF`) or
`key_mac`. (A V16 unit would need `full-restore`, which writes the boot head, and that needs
Carlos's explicit approval.)

Flash map (from `fm1_unbrick.py`):

| Range | Use |
|---|---|
| `0x00000`–`0x03FFF` | boot head: never written |
| `0x04000`–`0x92FFF` | firmware |
| `0x93000`–`0xE8FFF` | stock V15 settings store ("VM"); factory data only in sector `0x93000` |
| `0xE9000`–`0xE9FFF` | this unit's Bluetooth data |
| `0xEA000`–`0xFBFFF` | factory voices / preset resources |
| `0xFC000`–`0xFEFFF` | Felucca-family globals; erased at the factory |
| `0xFF000`–`0xFFFFF` | `key_mac`: this unit's factory data where present (erased on Carlos's unit, 2026-12-12 dump) |
