# Recovery and backup

How to make, check and keep a full backup of an FM-1's flash **using only a USB
cable**, without writing anything to the device. This procedure belongs to
phase 1 (before the M0 gate). Carlos runs it; Claude prepares it and never runs it
against real hardware.

> **A flash dump is private.** Its last 4 KiB (`0xFF000`–`0xFFFFF`) and the
> Bluetooth area (`0xE9000`–`0xE9FFF`) hold this unit's own factory data.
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

Official package hashes: V15 `db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a`,
V16 `d017fb65e70aca97ee29d944470c3515a74581df5c0576bf70de917c7b2b61d5`. Any other
hash: stop.

## 0. Prepare (once)

**Windows** (recommended: the path the Unbricker documents best). Use an
**administrator PowerShell**, Python 3.9+ (`py`) and Git for Windows.

```powershell
git clone https://github.com/Quixotic7/MvaveFM1Unbricker $HOME\npiq-private\tools\MvaveFM1Unbricker
cd $HOME\npiq-private\tools\MvaveFM1Unbricker
git checkout 331f848c96842bd7e3d4ab4bcdc05604fe64f9a2
py fm1_unbrick.py setup                 # jl-uboot-tool at its pinned commit + its pip requirements
py -m pip install python-rtmidi         # for softkey
```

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

Added by plan 01-03.

## Returning to the official firmware

This is not part of phase 1 and is an **[M0]** step. On V15,
`restore FM-1.fwsc --verify-v15` writes only the firmware region. On V16,
going back needs `full-restore`, which writes the boot head, and that needs Carlos's explicit approval.
