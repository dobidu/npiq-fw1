# M0 opening act: the AC-01 round trip **[M0]**

> **Do not run any of this before Carlos opens the M0 gate** (`docs/M0-CHECKLIST.md`,
> Decision table). Until then this is a plan on paper. Every step that writes to the
> FM-1 is marked **WRITE**.
>
> **Done once, 2026-12-28:** M0 opened by Carlos, every step passed, AC-01 PASS
> (`.paul/phases/07-persistencia-midi-e-acabamento/07-08-EVIDENCE.md`). Steps 4–6 stay the way back to
> the factory firmware from any npiq build.

Chosen by Carlos on 2026-12-12 (CONTEXT.md Q2): once, with Carlos present, install the
test firmware `app/hello`, check that it boots, return to the factory firmware from the
unit's own dump, and check V15. This proves the install path and the way back before
any npiq code reaches the unit. It closes AC-01 (ACCEPTANCE.md).

## What writes where

| Step | Tool | Writes | Never writes |
|---|---|---|---|
| Install hello | `fm1_install.py` (fm1-base) over USB-MIDI. Stock V15 reads the package and starts the **package's own** fm1-base update loader | the app area `0x4000`–`0x92FFF`; update records `0xE0000`–`0xFBFFF` (it clears old records there) | the boot head `0x0`–`0x3FFF` (`bsp/loader/ldr_core.c`: `LDR_APP_LO 0x4000`; `ldr_range.h`) |
| hello running | its settings store | `0xFC000` (globals), `0xDC000`, `0xDE000` (template objects) — **expected; not seen on 2026-12-28** (below) | — |
| Return | `fm1_unbrick.py full-restore --image <own dump>` in ROM mode | every 4 KiB sector that differs from the dump: firmware, the settings store, records, voices if touched | the boot head when it already matches (checked by `--plan-only`); Bluetooth data `0xE9000` and `key_mac` `0xFF000` (kept as on the unit) |

The record scan covers `0xE0000`–`0xFBFFF`, which holds the factory voices
(`0xEA000`–`0xFBFFF`). If it clears one of their sectors, the return puts it back from
the dump. That is one more reason the return uses the dump and not the public package.

**Seen on the unit (2026-12-28, plan 07-08).** A sector diff of the own dump against the hello state:
148 sectors differ, head 0, firmware 143, data 5: `0x93000` and `0xE5000`–`0xE8FFF`. Bluetooth `0xE9000`,
the factory voices `0xEA000`–`0xFBFFF`, globals `0xFC000` and `key_mac` `0xFF000` were all the same: hello
did not touch `0xFC000` and the update cleared no voice sector. The Unbricker's plan said the same.

The Unbricker also keeps its own backup before each write, in its own folder
(`tools\MvaveFM1Unbricker\backups\`), apart from `npiq-private\backups\`. Those are private too.

## Before the day

- [ ] Carlos has opened M0 in `docs/M0-CHECKLIST.md` (all 9 rows met or accepted).
- [ ] The Pico key has passed its read-only test (row #8). It is the way back if USB
      recovery ever fails.
- [ ] FM-1 fully charged; data cable on the port that worked for the backup.
- [ ] Staged in `$HOME\npiq-private\m0\` (done 2026-12-12, check the hashes):

      | File | sha256 |
      |---|---|
      | `hello.fwsc` (01-01 build, `FM-1_479600`) | `de23ce9027d37f9d2150a4c41da23acb118c97643a753f042f4144e2ff75b09c` |
      | `fm1_install.py` (fm1-base `146c05cb`) | `1db8bfd87578576537bf940d2d614e7d89da36f6d49c02cfed7a017caa06bccb` |
      | `fm1ports.py` (same) | `fb964595be38f9c05407398166c46d12ca9358d226837f6c4a016251c3bdf669` |

      `mido` and `python-rtmidi` are in the venv.

## The day

All commands run in a PowerShell window. `$py` is `$HOME\npiq-private\venv\Scripts\python.exe`.

### 1. Fresh backup (read only)

The FM-1 may have new presets since the factory dump. Take a new backup so the return
brings back exactly what is on the unit today:

```powershell
powershell -ExecutionPolicy Bypass -File $HOME\npiq-private\scripts\backup_windows.ps1 -Secondary E:\fm1-backups
```

(admin PowerShell). It must end `Backup OK`. Compare it with the factory dump:

```powershell
& $py $HOME\npiq-private\scripts\backup_unit.py compare <factory dump> <new dump>
```

`RESULT: consistent` is required (boot, firmware, Bluetooth, `key_mac` equal). From
here on, **"own dump" means this new one.** Switch the FM-1 off and on.

### 2. Install hello — WRITE

FM-1 on its normal screen, no other program using its MIDI port (M-VAVE app, browser,
DAW). Normal PowerShell:

```powershell
cd $HOME\npiq-private\m0
Get-FileHash hello.fwsc -Algorithm SHA256        # must be de23ce90…
& $py fm1_install.py --info                       # read only: must say FM-1_015
& $py fm1_install.py hello.fwsc                   # asks for confirmation
```

Expected: the install runs, the FM-1 restarts, and the installer checks the new identity
`FM-1_479600` (exit 0). Exit codes: 3 not found, 4 connection lost, 5 timeout, 6 wrong
model/identity.

**If it is cut off:** leave the FM-1 on. Running the same command again finishes the
write (the FM-1 stays in update mode). If the FM-1 shows nothing and is not found, go to
"If something goes wrong".

### 3. Check hello

- The screen shows the template; keys light; sound plays; MASTER works.
- `& $py fm1_install.py --info` reports `FM-1_479600`.
- Switch off and on once: it boots again.

### 4. Plan the return (read only)

Admin PowerShell. Soft key, wait for Windows to settle, then `--plan-only`:

```powershell
cd $HOME\npiq-private\tools\MvaveFM1Unbricker
& $py fm1_unbrick.py softkey            # type UBOOT; identity FM-1_479600 is accepted
Start-Sleep 20                          # cancel any "format disk" prompt
& $py fm1_unbrick.py full-restore --image <own dump> --plan-only
```

Required in the output:
- `boot head on the unit now: the stock V15 bootloader` (sha256 verified);
- `N sectors differ: head 0, firmware …, data …` (148 on 2026-12-28: firmware 143, data 5);
- `PLAN ONLY: nothing written`;
- no `kept as on the unit: … (the image's copy differs)` line: the image's Bluetooth data and `key_mac`
  equal the unit's.

`--plan-only` returns before the confirmation block, so `head      unchanged` and `kept      …` are
**not** printed here; they appear at step 5 (corrected 2026-12-28, plan 07-08).

Anything else: **stop**, switch off and on, and paste the output.
Then **switch the FM-1 off and on**: one Unbricker command per ROM-boot session
(upstream issue #9).

### 5. Return to factory — WRITE

```powershell
& $py fm1_unbrick.py softkey
Start-Sleep 20
& $py fm1_unbrick.py full-restore --image <own dump>
```

It backs up the flash twice first (the hello state, kept in its session folder), shows
the same plan, asks for confirmation, writes sector by sector, and reads the whole flash
back. Required in the confirmation block, before typing `FULL`: `head      unchanged` and
`kept      this unit's Bluetooth data 0xE9000..0xE9FFF and key_mac 0xFF000..0xFFFFF`. Required at
the end: `read-back … equals the expected image byte for byte` and `head: unchanged`. Then: unplug USB, switch off, wait 5 s, switch on.

### 6. Check V15 (read only)

- The FM-1 starts its factory firmware; presets and sounds are as before.
- `& $py fm1_unbrick.py softkey` and type anything other than UBOOT: identity `FM-1_015`.
- Last proof: another cable backup (step 1) and `backup_unit.py compare <own dump> <it>`.
  It must say `consistent`, and firmware and settings should be `same`. V15 may have
  rewritten its settings store at boot; that is reported, not a failure.

Paste the outputs of steps 2, 4, 5 and 6 into the conversation; Claude records AC-01.

## If something goes wrong

| Symptom | Action |
|---|---|
| A USB read drops (`WinError 31`) | Nothing written by a read. Power-cycle, run the same step again (`docs/RECOVERY.md`) |
| hello does not start (dark screen) | Leave it on: the fm1-base boot guard (`device/main_fm1.c`) counts failed boots across watchdog resets. After two it starts a safe mode with USB on (the soft key works there: steps 4–5); after four it enters ROM boot by itself (steps 4–5 without the soft key). Or switch off, hold **REC** and switch on: update mode (ROM boot) |
| No `WL82 UBOOT1.00` disk at all | `docs/RECOVERY.md` › Troubleshooting (update-mode hold, three restarts), then the Pico key |
| `full-restore` stops mid-write | The FM-1 stays in ROM boot. Run the same command again; it writes only what still differs |
| `--plan-only` shows `head` sectors | **Stop.** Do not write. Paste the output |
