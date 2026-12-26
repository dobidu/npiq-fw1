# Project format

A **project** is what one of npiq's 8 slots holds: the pattern, SCENES A and B, the morph and the tempo. The
TAPE's audio is never saved, because it lives in RAM and is volatile (HANDOFF §5.1). Its settings and slices are
part of the pattern, so they are saved. The user TUNINGs are not in a project: they are global, kept in the store
object `OBJ_TUNING`, and written with every SAVE.

Code: `app/npiq/project.[ch]`, with the layout pinned in `app/npiq/project_layout.h`. Tests: `tests/test_project.c`,
`tests/test_project_flash.c` and `tests/test_sanitize.c`. Where the slots sit in the flash: docs/FLASH-MAP.md.

## Version 1.0

All numbers are little-endian, on the FM-1 and on the hosts it is tested on.

| Offset | Bytes | Field |
|---|---|---|
| 0 | 4 | magic `NPQP` (0x5051504E) |
| 4 | 2 | major version: 1 |
| 6 | 2 | minor version: 0 |
| 8 | 2 | section count |
| 10 | 2 | head bytes: 16 (sections start here) |
| 12 | 4 | layout word (below) |

Then the sections, in order. Each is an 8-byte head followed by `length` bytes:

| Bytes | Field |
|---|---|
| 2 | tag |
| 2 | flags (0) |
| 4 | length |

| Tag | Section | Length | Content |
|---|---|---|---|
| 1 | pattern | `sizeof(npiq_pattern)` = 2 792 | the struct's bytes |
| 2 | SCENE A | `sizeof(npiq_scene)` = 44 | the struct's bytes |
| 3 | SCENE B | 44 | the struct's bytes |
| 4 | morph | 8 | morph 0..100 (1 byte), 3 reserved (0), tempo in hundredths of a BPM (4 bytes) |

A v1.0 file is 2 936 bytes. A slot's copy holds 12 256 (`0x3000` minus fm1-base's 32-byte file head), so there is
room to grow. fm1-base's file layer adds its own head to each copy: size, CRC-32 of the data, and a sequence number.
It writes that head last, after reading the data back.

## Reading a file

1. **The whole file is checked first.** Nothing of the state is written until every check passes.
2. **These are refused**, each with its own named error, leaving the state untouched:
   - a wrong magic;
   - a **newer** major version;
   - major 0;
   - another layout word;
   - a head size out of range;
   - any section running past the end;
   - no pattern section, or one of another size.
3. **Sections are taken leniently:**
   - an unknown tag is skipped, so files from newer minor versions load;
   - if a tag repeats, the first one counts;
   - a missing or wrongly sized SCENE is taken from the pattern, as at boot;
   - a missing morph section gives morph 0 and keeps the tempo.
4. **What is taken is then made safe:**
   - the pattern goes through `npiq_pattern_sanitize`;
   - each SCENE goes through `npiq_scene_sanitize`;
   - the morph is held at 0..100 and the tempo at 20.00..300.00 BPM.

## Trusting a file

A file can pass its CRC and still hold anything: a buggy writer, a future version, or bytes put there by hand. So a
loaded pattern is never trusted as it is. `npiq_pattern_sanitize` (`core/seq/sanitize.c`) brings every field into
the range its setter keeps:
- every index into a table, such as the TUNING table, a factory patch, `div` or the PUMP key, lands inside that
  table;
- every count, such as `nlocks`, `length` or the RICOCHET count, lands inside its array.

`tests/test_sanitize.c` renders 1 000 random sanitized patterns, 256 blocks each, under ASan and UBSan in
`make sanitize`, and finds no out-of-bounds access and no NaN.

These fields are used as an index or a count where the render reads them:

| Field | Bound | Where it is used |
|---|---|---|
| `trk[].length` | 1..64 | the step loop (`schedule_track`) |
| `trk[].div` | `< NPIQ_DIVS` | `npiq_div_ticks[div]` |
| `trk[].nlocks`, `lock[].step`, `lock[].param` | ≤ 16, < 64, < `NPIQ_LOCK_PARAMS` | `locks_of` |
| `step[].kit` | any byte (8 instruments) | the KIT's instrument loop (`kit_drag10[i]` and the rest) |
| `step[].note` | 0..127 | note to pitch, the voices |
| `rico.count` (TRACKS and KIT) | 1..16 | the ball's gaps array |
| `slot.pitch.table`, `.ref` | < 16, < 12 | the TUNING bank |
| `fm_sound.factory`, `cloud_sound.factory` | < their factory counts | `npiq_fm_factory[]`, `npiq_cloud_factory[]` |
| FM and CLOUD patch `alg`, `osc`, `wave`, `table` (own 1) | the patch clamps | the voices |
| `master.stage[]` | 0..100 or FOLLOW | WEAR's stages |
| `fx.echo_sync` | 0..12 | `fx_sync_ticks[sync - 1]` |
| `pump.key` | 0..9 | the PUMP's key |

Two kinds of block are not clamped to their setter's minimums when `own` is 0, because their own fields are unused
until the screen writes the whole block through the setter. A zeroed block, as at boot, must stay byte for byte:
- a PITCH block with own 0 keeps each field between 0 and its maximum, and its table and reference inside their
  arrays;
- a sound block with own 0 keeps its patch exactly as it is (the factory patch plays).

## The rule for changing the format

**The format is frozen at the first public release** (docs/FLASH-MAP.md). After that, a saved project must keep
loading.

- **Adding a section** is a minor version: old readers skip it.
- **Any change to `npiq_pattern`, its blocks or `npiq_scene`** (a field added, moved, resized or given a new
  meaning) is a **major** version. Its release either brings a decoder for the old major, or refuses the old files
  and says so in the CHANGELOG.

Three checks make the rule hard to break by accident:

1. **The build stops at any layout change.** `app/npiq/project_layout.h` lists the size and offset of every field
   (334 values) with the value each had when the major was set. Every build checks them at compile time, the
   target's included, so a layout change stops the build until the list is regenerated.
2. **A test catches a regenerated list.** The values hash into the **layout word** (0x1993CD7B for major 1), which
   `tests/test_project.c` pins. A regenerated list without a new major fails that test.
3. **The old file must still load.** `tests/golden/project_v1.bin` (2 936 bytes, `.sha256` beside it) is a v1 file
   written once: the demo beat, SCENE B from the scene demo, morph 25. It must decode to that state, and this build
   must encode that state to the same bytes.

The same test checks that every listed struct is filled by its members, with no hidden padding. Together with the
lock slot that `npiq_pattern_lock_clear` zeroes, this means equal state always encodes to equal bytes.

## A slot that cannot be read

A slot whose file is there but refused is **locked**: loading it shows the error and keeps the state, and SAVE never
writes over it. This covers a file from a newer firmware after a downgrade, and a broken file. Only a file of this
version, or of an older one, is overwritten.
