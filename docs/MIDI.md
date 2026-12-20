# MIDI — what npiq FW-1 takes over MIDI

This page lists the MIDI the instrument understands. So far that is only MIDI Tuning Standard (MTS) SysEx, which
writes the user TUNING tables. Notes, clock and CC come in later phases. Their mapping will be listed here.

## MTS SysEx (plan 04-09)

**Where it comes from.** Only USB. The platform passes SysEx frames from the computer to the app (`APP_SYSEX`,
`app_sysex`, at most 640 bytes between F0 and F7). SysEx on the TRS MIDI input and over Bluetooth does not reach the
app.

**What it changes.** The eight user tables, TUNING 8–15 (shown as user1 … user8). The factory tables 0–7 never change.

A TRACK hears a user table through its PITCH block. The block's TUNING selects the table and its reference note
rotates it (docs/PITCH.md).

### Messages taken

The device ID is not checked: any value 0x00–0x7F is accepted.

| Message | Form | Goes to |
|---------|------|---------|
| Scale/octave, 1 byte | `F0 7E/7F id 08 08 ff gg hh ss×12 F7` | user1 (table 8) |
| Scale/octave, 2 byte | `F0 7E/7F id 08 09 ff gg hh (msb lsb)×12 F7` | user1 (table 8) |
| Bulk tuning dump | `F0 7E id 08 01 tt name×16 (xx yy zz)×128 cs F7` | tuning program tt 0–7 → user1–user8 |
| Single note change | `F0 7F id 08 02 tt ll (kk xx yy zz)×ll F7` | program tt 0–7 → user1–user8 |
| Single note change, banked | `F0 7E/7F id 08 07 bb tt ll (kk xx yy zz)×ll F7` | bank 0 only; program tt 0–7 → user1–user8 |

### How a message becomes a table

1. **One offset per pitch class.** A table holds one offset per pitch class (C … B), not one per note.
   - Single note: the entries apply in order, so the last entry for a class wins.
   - Bulk dump: each class takes its note in the octave from C4 to B4 (notes 60–71). When another octave of a class
     differs from that note by more than 1 cent, the instrument counts it; the dump is still taken.
   - Classes the message does not set keep their current value. `7F 7F 7F` means "no change" for that note.
2. **Relative to C.** C's value is subtracted from every class, because the table's degree 0 is 0 by definition. A
   message that moves only C therefore moves the other eleven classes the opposite way: the same tuning, relative to
   C.
3. **Clamp.** Each offset is clamped to ±200.00 cents, and clamped values are counted.
4. **Reference C.** A table is written as if its reference were C. To hear the scale exactly as sent, set the TRACK's
   reference to C. Another reference rotates the table: with E as reference, E plays the table's C offset, F its C♯
   offset, and so on.

Precision is 0.01 cent. Every conversion uses integer arithmetic and rounds half away from zero:

- 1 byte: ss 0x40 = 0, 0x00 = −64, 0x7F = +63 cents.
- 2 byte: 0x2000 = 0, 0x0000 = −100.00, 0x3FFF = +99.99 cents.
- Frequency words: (xx + yyzz / 16384) semitones, measured from the note's own 12-TET pitch.

The scale/octave channel mask (`ff gg hh`) is ignored: a table belongs to no channel.

### What is not taken

A frame with an MTS header that is not taken is refused, and nothing is written. Refusals are counted by reason:

- **length:** the frame is not the exact length its form requires;
- **checksum:** for a bulk dump, the checksum is the XOR of every byte from `7E` through the last data byte, & 0x7F;
  a frame whose checksum differs is refused;
- **program:** tuning programs 8–127, or a banked change for a bank other than 0.

A frame with a data byte ≥ 0x80 is dropped by the platform before it reaches the app.

Every other SysEx is passed on to the platform and is not the app's concern:

- other manufacturers' frames;
- other universal sub-IDs (identity request);
- MTS dump requests (`08 00`);
- the platform's own update and companion framing;
- the M-VAVE soft key frame `F0 22 24 35 7D F7`.

### When it sounds

- The app keeps its own copy of the tables, and MTS writes into that copy.
- Once per screen frame, the app hands the whole bank to the audio engine if it changed. The engine takes it at the
  start of its next render call.
- A burst of messages coalesces into one handover, and none is lost.
- A sounding note keeps its pitch; each voice uses the new table from its next note.
- If the PITCH screen is showing the table that changed, it redraws.

### Not yet

- **Persistence.** User tables live in RAM. A power cycle returns them to 12-TET. Saving them with a project is
  phase 7.
- **Dumps out and dump requests.** Not answered.
