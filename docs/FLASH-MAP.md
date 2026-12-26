# Flash map: npiq's store

Where npiq keeps what it saves, inside fm1-base's persistence API (`plat_store_*` objects and `plat_file_*`
files: HANDOFF §11, "no flash writes outside the persistence API"). `tools/cost/check_store_map.py`
checks the map below. Nothing in this document has been written to any FM-1. The map is used from 02-04
on, and first written at M0.

**The map is frozen from the first public release.** Moving an object or a file later loses users' saves
(fm1-base README, "A bigger app slot"). Before that release it may change freely.

## The FM-1's flash (1 MiB), as this unit's dump shows it

| Range | What | Who writes it |
|---|---|---|
| `0x000000–0x003FFF` | boot area (bootloader and its configuration) | never (HANDOFF §4.10) |
| `0x004000–0x092FFF` | app slot (581 KB) | the install |
| `0x093000` | factory settings sector (magic `55AAAA55`) | M-VAVE's firmware; npiq never |
| `0x094000–0x096FFF` | erased on this unit | (fm1-base `PLAT_XDATA0`: not used by npiq) |
| **`0x097000–0x0DFFFF`** | **data area (`PLAT_DATA_LO..PLAT_DATA_HI`), erased on this unit** | **npiq's store and files** |
| `0x0E0000–0x0E4FFF` | update staging (the fm1-base updater's records) | the install / an update |
| `0x0E5000–0x0E8FFF` | erased on this unit (start of `PLAT_XDATA1`) | not used by npiq |
| `0x0E9000` | Bluetooth data | never |
| `0x0EA000–0x0FBFFF` | factory voices (10 sectors used) | never |
| `0x0FC000–0x0FEFFF` | erased on this unit (Felucca's globals, `PLAT_XDATA2`; the template's settings pair) | not used by npiq |
| `0x0FF000` | key_mac (erased on this unit; holds unit data on others) | never |

These ranges come from this unit's dump (flash 0xB36014; 01-02-EVIDENCE.md). Other units, including those
with Puya flash, may hold factory data elsewhere. The script therefore keeps two rule sets apart:
**platform rules** (plat.h, every FM-1) and **this unit's facts**, labelled `UNIT_0xB36014`.

## Project size estimate

A project must fit a `plat_file` copy's room (n − 32-byte head). A store object holds at most
`PLAT_STORE_MAX` = 3 840 B, which a project exceeds, so projects are files.

| Part | Count | Bytes each | Bytes |
|---|---|---|---|
| Header (magic, version, tempo, length, CRC fields) | 1 | 32 | 32 |
| TRACK settings (length 1–64, divisor, DRAG, JITTER amount and seed, mute, TUNING, swing) | 4 | 32 | 128 |
| KIT steps: 8 instruments × 64 steps | 512 | 10 | 5 120 |
| FM, CLOUD, TAPE steps: 3 × 64 | 192 | 10 | 1 920 |
| Param-locks (step, parameter, value) | 512 | 4 | 2 048 |
| Sounds: KIT 8 × 16, FM voice (DX7-size 128), CLOUD 32, TAPE 16, FX 64 | | | 368 |
| SCENES A and B (three DEVIATIONS × 4 TRACKS + mutes) | 2 | 32 | 64 |
| PITCH per TRACK (`npiq_track_pitch`: own, TUNING table and reference, DRIFT, glide, vibrato, spread; plan 04-07) | 4 | 16 | 64 |
| Sound per pitched TRACK (`npiq_fm_sound` 76 B, `npiq_cloud_sound` 52 B: own, factory, the whole patch; plan 04-08) | 1 + 1 | 76 / 52 | 128 |
| SIGNAL per TRACK (`npiq_track_signal`: level, pan, echo and reverb sends, PUMP; plan 05-01) | 4 | 8 | 32 |
| **Total** | | | **9 904** |

A step is 10 bytes: note, velocity, flags (on, RICOCHET), chance/condition, micro offset, length, and
RICOCHET's grav, bounce, count, decay. A 12 KiB file (three sectors a copy) leaves 12 256 B of room:
24 % above the estimate (9 904 B since 05-01). The pattern as built (`npiq_pattern`, 64 steps a TRACK, 16 locks a TRACK) is 2 792 B on
the target since plan 05-04 (2 544 + the four PITCH blocks + the two sound blocks + the four SIGNAL blocks + the
master block + the FX block + the PUMP block; 2 608 B after 04-07, 2 736 B after 04-08, 2 768 B after 05-01, 2 776 B after 05-02, 2 784 B after 05-03); `tests/sizeof_engine.c` fails the target build if it
ever passes 12 288 B. The working copy in RAM is `NPIQ_RAM_PROJECT` = 12 288 B (docs/BUDGETS.md).

Files need **`companion = true`** in npiq's `fm1.toml` (02-04): fm1-base compiles `plat_file_*` only
with it (`device/unity.c` includes `companion.c` under `FM1B_COMPANION`). The template has it on, so its
RAM is already in the template's measured figures (docs/BUDGETS.md). It also lets a computer read and
write projects over USB, which suits studio use.

User TUNINGs (8 × 12 offsets in hundredths of a cent as int16: 192 B, plus an 8-byte head; plan 07-02) are a store object.

## The map

Store objects take two 4 KiB sectors each (A/B), from the offset given. Files take two copies of `n` bytes,
at `a` and `b`. Eight project slots is a proposal; it can change before the first release.

```store-map
# kind  name          a         b         n
obj     OBJ_SETTINGS  0x97000
obj     OBJ_PANEL     0x99000
obj     OBJ_TUNING    0x9B000
file    PROJ0         0xA0000   0xA3000   0x3000
file    PROJ1         0xA6000   0xA9000   0x3000
file    PROJ2         0xAC000   0xAF000   0x3000
file    PROJ3         0xB2000   0xB5000   0x3000
file    PROJ4         0xB8000   0xBB000   0x3000
file    PROJ5         0xBE000   0xC1000   0x3000
file    PROJ6         0xC4000   0xC7000   0x3000
file    PROJ7         0xCA000   0xCD000   0x3000
```

| | Sectors | Range |
|---|---|---|
| Store objects | 6 | `0x97000–0x9CFFF` |
| Free | 3 | `0x9D000–0x9FFFF` |
| Projects (8 × 2 × 3) | 48 | `0xA0000–0xCFFFF` |
| Free | 16 | `0xD0000–0xDFFFF` |
| **Data area** | **73** | 54 used, 19 free (76 KiB) |

`OBJ_BLE` is absent: Bluetooth is out of scope in 1.0 (HANDOFF §6). `OBJ_PANEL` is the platform's own
panel calibration; it is listed only because every fm1-base app has it.

### Compared with the template's map

The template (`platform/fm1-base/template/app.h`) uses `{0xFC000, 0xDC000, 0xDE000}`: settings at
Felucca's pair 0xFC000 (`PLAT_XDATA2`), the panel calibration at 0xDC000 and Bluetooth at 0xDE000. npiq
keeps out of 0xFC000–0xFEFFF and puts everything in the data area. On this unit both choices land on
erased flash. Npiq's choice also stays clear of Felucca's globals on units that came from Felucca.

## What the app writes, and when (plan 07-02)

| What | Where | Bytes | Written |
|---|---|---|---|
| The current slot (`settings_t`: magic, slot, version) | `OBJ_SETTINGS` | 8 | 2 s after a load or a copy last changed the current slot, once stopped |
| The user TUNINGs (magic, version, size, 8 × 12 int16) | `OBJ_TUNING` | 200 | with a SAVE, if MTS changed them since the last |
| A project (docs/PROJECT-FORMAT.md) | `PROJ0`–`PROJ7`, the copy not current | 2 936 + fm1-base's 32-byte head | SAVE (the current slot) or SAVE + REC + white key (a copy), once stopped |

- **Nothing is written while the transport plays**, settings and TUNINGs included. SAVE while playing waits
  (the SAVE light blinks), and the write happens 500 ms after STOP, once no KEYS note sounds. There is at most
  one erase a frame. The slot is written 2 s after its last change.
- **A project save is one sector erase** of the copy not current. That stops the sound for 8–17 ms
  (`plat_data_erase`), so it happens only when stopped. Then fm1-base writes the data, reads it back, checks
  its CRC-32, and writes the copy's head last. A power cut at any point leaves the other copy current.
  `tests/test_project_flash.c` cuts after every erase window and every 16 bytes written, on both flash
  parts.
- **Undo never writes.** A load and a SCENE pick each count as one gesture.
- **The companion lists the 8 projects** as `proj1.npq`–`proj8.npq`, read only. A computer's write to a
  project is refused until a later plan.
- **The old 8-byte settings record** (02-04's: magic, then 4 zero bytes) reads as slot 0, version 0.

Nothing above has been written to any FM-1: the first write is M0's.

## What the first install at M0 writes

1. **The app slot**, `0x4000` up to the image's end: the installer (`fm1_install.py`, docs/M0-ROUNDTRIP.md).
2. **The update staging**, `0xE0000–0xE4FFF`: fm1-base's update loader records.
3. **The store, on a save only:** whatever the app saves, at the offsets above. fm1-base writes the panel
   calibration (`OBJ_PANEL`) only when OCT− and OCT+ are held at power-on (`device/panel.c`, `main_fm1.c`);
   npiq has no pool, so the store does nothing at boot (`device/storage.c` moves objects at boot only
   for a pool).

The return route rewrites every byte from the unit's own dump (`full-restore --image`, docs/M0-ROUNDTRIP.md),
so everything above is undone, the store included.
