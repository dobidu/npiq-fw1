# MIDI — what npiq FW-1 takes over MIDI

This page lists the MIDI the instrument sends and understands: notes, CC, program change and clock over USB (plan
07-03), and MIDI Tuning Standard (MTS) SysEx, which writes the user TUNING tables (plan 04-09). This is the map to
freeze for 1.0 (the 07-03 checkpoint).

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

- **Persistence.** Since plan 07-02 the user tables are saved with SAVE (`OBJ_TUNING`).
- **Dumps out and dump requests.** Not answered.

## Notes, CC, program change and clock (plan 07-03)

### Channels and ports

| Channel | TRACK | In | Out |
|---|---|---|---|
| 1 | KIT | notes, CC | notes, CC |
| 2 | FM | notes, CC | notes, CC |
| 3 | CLOUD | notes, CC | notes, CC |
| 4 | TAPE | notes, CC | notes |
| any | — | WEAR (CC 14), morph (CC 15), program change | — (WEAR and morph go out on channel 1) |

**In** comes from USB and the TRS jack. Bluetooth MIDI is not in 1.0: anything on it is counted and dropped.
**Out** goes to USB only. There is no MIDI thru and no channel choice.

### Notes

| TRACK | Notes |
|---|---|
| KIT | kick 36, snare 38, closed hat 42, open hat 46, clap 39, low tom 45, high tom 50, click 37 |
| FM, CLOUD | the note played. A RICOCHET rise goes out rounded to the nearest semitone (half away from zero). The TRACK's cents (the PITCH DEVIATION) and the TUNING are not sent. |
| TAPE | slice k (0–7) = note 36 + k |

**Out.** Every note the TRACKS play goes out: the sequence's notes (with their DRAG, JITTER and RICOCHET), and the
notes played on the panel's keys.
- A KIT or TAPE note has no length in the instrument, so its note off follows **10 ms** after the note on.
- An FM or CLOUD note's off is sent when the instrument releases it.
- A note on for a note that is still sounding sends that note's off first, at the same time.
- A note off for a note that is not sounding is not sent.
- Velocity: the note's own (1–127).
- Notes that came in by MIDI are **never sent back**.

**In.** A note on channels 1–4 plays its TRACK exactly as a key would, also while stopped. While REC is armed and the
transport plays, it is recorded as a step, as a key is (docs/CONTROLS.md "KEYS").
- KIT: only the eight notes above. A note off does nothing.
- TAPE: notes 36–43 play slices 0–7. A note off does nothing.
- FM, CLOUD: any note. A note off releases the notes MIDI in holds; a note on with velocity 0 is a note off.
- Channels 5–16 and unmapped KIT or TAPE notes are ignored (counted).
- If the instrument's live-note queue is full, a note on is dropped (counted). A note off is kept and tried again at
  each screen frame until the queue takes it.

### When notes go out

The render stamps each note at the sample where it played. MIDI out sends it at that sample's time plus a fixed
latency **L = 2 audio blocks (11.6 ms)**, so every note keeps its place against the others to within the 0.1 ms the
sending tick runs at: DRAG, JITTER and RICOCHET timing are in the MIDI as they are in the sound.
- The time line is fixed at PLAY. It moves only if an audio block starts more than 2 ms off it, and each move is
  counted.
- L is the host figure. Its value on the device, and the comparison with a DAW, are M0's (AC-20).
- If nobody listens on USB, the notes due are discarded and nothing stays owed.
- A new USB connection releases everything that is owed.

### Clock out

- **Start (FA)** at PLAY, before the first note, at the same time as the first clock.
- **Clock (F8)**: 24 a beat, while playing, each at the sample its tick falls on (+ L).
- **Stop (FC)** at STOP, after the note offs for every note still sounding.
- No Continue, no Song Position Pointer.
- STOP, a panic and a project load all send a note off for every note still sounding.

### CC

The CCs edit the SCENE the panel edits, the nearest one (docs/SEQ.md "SCENES"). They are clamped as the knobs are,
and they count as edits for the undo. Centred values: 64 = 0, 0 = the most negative, 127 = the most positive.

| CC | Channel | What | Range |
|---|---|---|---|
| 20 | the TRACK's (1–4) | DRAG | centred, ± the reach (half a step at the TRACK's div) |
| 21 | the TRACK's | JITTER | 0–127 → 0–100 % |
| 22 | 2, 3 (FM, CLOUD) | PITCH DEVIATION cents | centred, ±50 cents |
| 23 | the TRACK's | mute | ≥ 64 muted |
| 102–109 | 1 (KIT) | DRAG of each KIT instrument (kick … click, the KIT notes' order) | centred, held so the KIT's DRAG + its own stays within the reach |
| 110–117 | 1 (KIT) | JITTER of each KIT instrument | 0–127 → 0–100 % |
| 14 | any | WEAR | 0–127 → 0–100 % |
| 15 | any | morph | 0–127 → 0–100 % (A → B) |
| 123 | the TRACK's | release the notes MIDI in holds on that TRACK | — |

- When several CCs for one value arrive in the same screen frame, only the last one is applied.
- Any other CC is ignored (counted).
- **CC out.** When the panel changes one of these values, its CC goes out (USB) once a screen frame, with the value
  as the knob left it.
- A value changed by a CC that came in is not sent back. Neither is anything that CC moved: the morph moves every
  SCENE value.
- A project load changes the values without sending them.

### Program change

PC 0–7 loads project slot 1–8, as SAVE + a white key does (docs/CONTROLS.md SAVE). It follows the same rules: it is
refused while a save waits for STOP, and a slot from a newer firmware is locked. PC 8–127 is ignored (counted).

### What is ignored

- **Clock in** before plan 07-04: F8, FA, FB and FC were counted and ignored. Now they drive the sequencer: see
  "Clock in" below.
- Pitch bend, aftertouch, and every message not listed here: counted, ignored.
- SysEx: only MTS (above).

### Inside (for the firmware)

- **The render's tap.** `core/engine.c` writes each played note and clock pulse, with its frame in the call, to a
  list the app owns (docs/CORE.md "MIDI tap"). It only reads what the render already computed: the sound is bit
  for bit the same with it.
- **app/npiq/midi.c.**
  - `midi_take` (audio context, after each render call) turns the list into USB-MIDI packets with a due time on the
    24 MHz clock: anchor + frames × 544 + L.
  - The packets wait in a 64-entry ring (single producer, single consumer). `app_tick_fast` (10 kHz) sends the ones
    due through `plat_midi_rt`, at most 4 a tick. A refused one is tried again at the next tick.
  - The ring always keeps room for every note off owed and for Stop. When it is full, note ons and clock pulses are
    dropped first, and counted.
  - The render's list holds 24 entries a call (8 kept for note offs): a denser block drops its extra note ons from
    MIDI out only (counted; the sound is not touched).
- **Main loop.** MIDI in takes at most 32 messages a frame. CC out leaves 8 slots of the USB queue free.
- **Tests.** `tests/test_midi_tap.c` and `tests/test_midi.c` check timing with an injected clock.
  `app/npiq/tests/midi.txt` checks the app end to end in the simulator, and `build/app/midi_out.txt` lists what it
  sent. `tests/mutate_midi.py` runs the mutation tests.

## AC-20 on the FM-1: notes within 1 ms (plan 08-01)

The host render places each outgoing note at its sample. The 10 kHz tick sends it at that time, with no more than
0.1 ms of queuing. On the FM-1 this is checked against the host. `M` (`F0 7D 4E 50 4D F7`) plays a fixed pattern:

- the demo beat at 120 BPM;
- a DRAG on each sounding TRACK;
- JITTER with its seed fixed.

`tools/device/midi_expect.py` takes, from the simulator, the time each note-on should leave, in ms from the Start
(FA). `tools/device/midi_timing.py` captures the FM-1's notes on the computer (or reads Ableton's recording as a
`.mid`) and compares them:

1. It pairs the notes in order within each channel and note. A count that differs is a FAIL, with the notes listed.
2. It takes out one offset and one linear drift: the two crystals.
3. PASS when every note is within 1 ms. It also prints the capture's own resolution; a figure below it means
   nothing.

The app also counts, on the device, packets sent more than 1 ms after their time (`late` in the readout,
docs/APP.md "Measuring build").

## Clock in (plan 07-04)

An outside sequencer, over USB or the TRS jack, sets npiq's tempo and starts and stops it. Code:
`app/npiq/clockin.[ch]`; host tests: `tests/test_clockin.c` (timing on a simulated sample clock),
`app/npiq/tests/clockin.txt` (the app's states), `tests/mutate_clockin.py`.

### What it does

| Message | Stopped | Playing (following) |
|---|---|---|
| F8 (clock) | the tempo is measured and written; nothing starts | tempo and phase follow |
| FA (Start) | the next F8 is pulse 0: npiq starts at that F8's time + D, from step 1 | stop, then the same as stopped (a restart) |
| FB (Continue) | the next F8 starts npiq at the last SPP (from step 1 with none) | ignored, counted |
| FC (Stop) | ignored, counted | stop (notes off and Stop out, as the panel's STOP) |
| F2 (SPP) | kept for the next FB only; FA clears it | ignored, counted |

- **Pulse 0** is the first F8 after FA or FB (MIDI 1.0), not FA itself. FA with no F8 after it starts nothing.
- **D** is the delay from that F8 to npiq's first step: 3 blocks (17.4 ms). The start lands on a frame inside a
  render call (`npiq_render_start_at`, docs/CORE.md), not at a block edge. A start whose frame has passed starts at
  once (counted). D is a placeholder until M0 measures the FM-1's latency.
- **The panel (decision 4).** PLAY does nothing while F8 arrives (counted). STOP always stops: the clock is then set
  aside (`ext` on the status band) until the next FA or FB.
- **Ports.** The first port that sends F8 rules until it is lost; another port's F8 are counted and dropped.
- **Range.** 20 to 300 BPM. A clock outside it is clamped to the bound (counted).

### Tempo

Each F8's stamp (`plat_midi_in_t24`, fm1.toml `midi_stamp = true`: the time it landed, within 0.05 ms) goes into a
window of the last 48 F8 (2 beats). A straight line fitted by least squares to their stamps against their numbers
gives the period (its slope) and each F8's filtered time (its value there), with the cable's jitter averaged out:
with ±0.5 ms of jitter the period is within about 0.015 % at 120 BPM, and 2 beats after a tempo step the window holds
only the new tempo. A missing F8 is numbered past (the line says where it was); a doubled one is dropped. A pulse 0
or a relock more than 2 ms off the line (the sender restarted its grid) restarts the window, the period kept. The
tempo is `bpm100 = 1 500 000 000 / (period >> 2)` (period in 24 MHz ticks per F8; one 32-bit division, no 64-bit).

A delay-locked loop (F. Adriaensen, "Using a DLL to filter time", LAC 2005) was tried first: at the bandwidth that
settles in 2 beats its period moved by 0.1–0.2 % under ±0.5 ms of jitter, over AC-2's 0.1 % (07-04-EVIDENCE.md).

### Phase

The render reports each of its own clock pulses with its time on a line of its own: frames × 544 ticks, anchored to
the render calls' start times and moved by 1/16 of each call's offset, so a call's start jitter does not reach the
phase. The error of internal pulse k is its time minus (F8 k's filtered time + D). The tempo written is the measured
one × (1 + error / (8 × period)), clamped:

| Regime | When | Clamp | Deadband |
|---|---|---|---|
| acquiring | the first 48 pulses after a start or a relock; and once locked, an error over 2 ms | ±4 % | none |
| locked | after that | ±0.5 % | 0.25 ms |

The tempo is written only when it moves by 0.05 % or more (any change of its hundredths while acquiring); the phase
lock takes care of the rest. The ECHO's synced delay follows the clock's tempo: locked,
its target moves at most 0.5 % (AC-3b).

### Lost and relock (decision 3)

No F8 for 3 periods while following: **lost**. npiq keeps playing at the last tempo and the status band shows
`lost`. The next F8 relocks without a jump: it is numbered as the internal pulse nearest its time + D, and the loop
acquires again. Stopped, a clock that stops sending F8 is simply gone: the status band goes back to `int`.

### The status band

| State | Shows | Underlined |
|---|---|---|
| internal clock | `int` | yes |
| external, acquiring (or F8 while stopped) | `usb` / `trs` | no |
| external, locked | `usb` / `trs` | yes |
| external, lost | `lost` | no |
| external, set aside by the panel's STOP | `ext` | no |

### Saving while following (audit S5)

The tempo shown and saved with a project is the measured one, never the nudged tempo that the phase lock writes.

### Counters (host `expect`)

`clk_f8`, `clk_starts`, `clk_writes`, `clk_losts`, `clk_relocks`, `clk_gone`, `clk_other_port`, `clk_fb_ignored`,
`clk_fc_ignored`, `clk_spp_ignored`, `clk_play_ignored`, `clk_clamped`, `clk_late`, `clk_no_ref`, `clk_gaps`,
`clk_line_relocks`; state: `clk_state`, `clk_src`, `status_clock`, `status_locked`, `clk_bpm`, `clk_written`.

### Not in 1.0

- MIDI out while following sends npiq's own Start, clock and Stop; a start at an SPP sends no FB and no SPP.
- npiq does not send SPP.
- **SPP over TRS**: fm1-base's TRS parser (`device/midi_uart.c`) drops system common messages, F2 included, so an
  SPP sent to the TRS jack never reaches npiq and FB there starts from step 1. Over USB a computer sends SPP as a
  CIN 3 packet, which npiq reads (`tests/test_midi.c`). fm1-base is pinned (HANDOFF §1): a change there is Carlos's
  decision. Its host simulator also packs 0xF2 as CIN 15, so `app/npiq/tests/clockin.txt` sends no SPP; SPP then FB is
  checked in `tests/test_clockin.c`.
