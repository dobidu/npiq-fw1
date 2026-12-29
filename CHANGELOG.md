# Changelog

Every notable change. The project follows [Semantic Versioning](https://semver.org/) from its first release.
Until then, entries are by plan (see `.paul/phases/`).

## [Unreleased]

### Phase 8 — hardening and 1.0

- **08-01** The measuring build (docs/APP.md "Measuring build"):
  - **The render times itself** with the 24 MHz timer: mean, max, 8 bins up to the deadline, and a count of the
    ticks nested in it.
  - **A readout over USB-MIDI** (fm1-base's log ask) gives these, together with the audio CPU, xruns, stacks, the UI's
    longest pass, its bands a frame, and MIDI packets sent late.
  - **NP SysEx commands** set the worst case's four levels, the demo, and the AC-20 MIDI pattern. A measuring state
    is never saved.
  - **Crash history on** (`crash_history = true`).
  - **Device tools** in `tools/device/`: `npiq_perf.py`, `midi_expect.py` and `midi_timing.py`. The session is in
    `docs/DEVICE-TEST-08-01.md`.

### Phase 7 — persistence, MIDI and finish (host, before M0)

- **07-08** The first device session and its panel fixes (docs/APP.md "The panel after the first device session"):
  - **On the FM-1 (2026-12-28).** M0 opened by Carlos; AC-01 passed (install, then the way back to the factory flash,
    byte for byte); npiq installed; 02-05 passed; M1 passed by ear, one item (B1) to confirm.
  - **No torn band** (M0-UI-05): the app waits for the last LCD transfer before it draws the next band into the
    canvas. Two tempo lines at the bottom of the screen were the status band drawn into a band still being sent.
  - **SETUP toggles follow the knob's direction** (M0-UI-03): `clean` could not be turned on, because a turn spread
    over frames flipped it on and back off.
  - **SAVE undoes only from 1 s held**, with `undo` on the screen before the release; 300 ms to 1 s does nothing
    (M0-UI-04: a slow tap undid the tempo).
  - **Knob values stay 1500 ms** on screen, messages 2000 ms (M0-UI-01; HANDOFF 0.9.2).
  - **HOME and FX navigate when let go within 600 ms** (M0-UI-02: a press of 300–600 ms went nowhere); held longer
    they keep the 07-05 peek at the help or the legend.
  - **Navigation tests.** A 400-step model walk in `make app-test` checks the screen, the page and that no band on
    the panel is stale after every step. `make emu-nav` plays 23 steps on the real binary in fm1-emu: 23 of 23
    screens identical to the host (a hint). New: `save_hold.txt`, `knob_hold.txt`, `tests/mutate_m0ui.py`.
  - **Docs.** M0-ROUNDTRIP step 4 now lists what `--plan-only` prints; private Windows paths are written `$HOME`.

- **07-07** The phase 7 close (docs/APP.md "KEYS key-ups wait", docs/ACCEPTANCE-STATUS.md):
  - **No hanging KEYS note.** When the live queue is full, a key-up is now kept and pushed again every frame until
    the queue takes it. This fixes RT-03, found in 07-02.
  - **A failed settings write says `fail`**, as a failed TUNINGs write does. It is retried at the next leave of
    SETUP.
  - **No flash erase while a MIDI in note is held** while stopped. This was RT-01 [S2] of the phase review: the
    erase could cut a held note. A note-on taken by MIDI in also ends any KEYS key-up still waiting on that note.
  - **Phase review.** The RT review of the 07-05 and 07-06 paths gave "approved with S3"; RT-03 and RT-04 are
    open for phase 8.
  - **Mutation scripts.** Four scripts with stale patterns were brought up to date, and all 22 now catch every
    mutant.
  - **`make demo-phase7`** and the phase's acceptance table.
- **07-06** SETUP, the tempo control, the opening (docs/APP.md "SETUP and the opening", docs/UI.md "SETUP"):
  - **SETUP on GLO.** Rows `clean`, `tempo`, `clock` (auto / int), `midi` (on / off), `about`. SELECT moves the
    cursor, KNOB 1 or OCT+ changes the row, OCT− or GLO goes back where you were. Kept across power-off in the
    settings record (same 8 bytes, same version: older records read as before), written once stopped.
  - **Tempo** on the STAGE's page 2, KNOB 2: 1 BPM a detent, 0.1 with SEL; undoable; refused (label `ext`) while an
    outside MIDI clock leads.
  - **clock int** ignores an outside clock; **midi off** sends the owed note-offs and Stop, then nothing.
  - **The opening.** "bidu" turns into "npiq", then fm-1's m turns into a w: about 2.2 s at boot, any key skips it.
  - **Font.** w is now m turned 180 degrees (m redrawn with symmetric arches); every screen's `fm` moved a few
    pixels. GLO's help block replaces MASTER's.
  - 8 new screen goldens; moved goldens logged in four groups (tests/golden/README.md). Tests:
    `app/npiq/tests/setup.txt`, `opening.txt`, `tempo.txt` / `tempo_cmd.txt`, `tests/mutate_setup.py`.
- **07-05** LAYER legends, HOME help, breathing lights (docs/APP.md "Legends and help", docs/UI.md "Lights"):
  - **Legends.** Hold ARP, SAVE (SAVE + REC: the copy), FX, REC or SEL for 300 ms. Bands 1-4 then show which keys do
    what in that LAYER, the ones in use drawn strong, until the button is let go. Every redraw draws them; they are
    never worn or red. A knob or encoder turned while the button is held ends the legend for that hold.
  - **Help.** Hold HOME for 300 ms. Bands 1-4 say what this screen and page shows and where each button goes. A HOME
    tap still turns the page or returns to the STAGE, now at its release.
    - HOME is ignored while a LAYER holds.
    - Buttons and keys pressed while HOME is held are ignored until let go. The knobs keep working.
  - **REC and SEL light the keys they act on, and only those.** A step past the TRACK's length is not lit.
  - **Lights.** The dim layer breathes: 800 to 3 200 ns and back, every 4 s. SAVE waiting for STOP blinks at 1 Hz
    (was 2 Hz). Nothing else changes faster than 1 Hz without an input or a beat.
  - 18 new screen goldens; every old one, every audio golden and every cost line identical.
  - Tests: `app/npiq/tests/legend.txt`, `help.txt`, `leds.txt`, `tests/gen_layers_check.py` (8 states × 27 keys),
    `tests/check_leds.py` (with its negative checks), `tests/mutate_layers.py` (38 of 38 caught).
- **07-04** External clock and the TAPE's USB source (docs/MIDI.md "Clock in", docs/TAPE.md "Source"):
  - **Clock in** (USB or TRS, the first port to send rules): F8 sets the tempo, FA starts at step 0, FB starts at
    the last SPP, FC stops. The sequencer follows the sender's tempo and phase: a line fitted to the last 48 F8s
    gives the tempo, a phase lock (±4 % while acquiring, ±0.5 % locked) holds the internal clock 3 blocks behind
    the sender's grid. A start lands on its frame inside a render call (`npiq_render_start_at`).
    - On the host's sample clock, 64 bars at 124 BPM with ±1 ms of jitter: worst 0.76 ms off the grid, mean 0.02 ms.
    - F8s gone while playing: the last tempo is held and the status band shows lost; they come back and the
      follower relocks. STOP always stops; PLAY is refused while F8s come in.
    - The status band shows int, usb, trs, ext or lost. A save stores the measured tempo.
  - **The TAPE's USB source** (SOUND page 2 KNOB 1, focus TAPE: bus or usb): the computer's audio, mono, recorded
    through the same half-rate path as the bus, with a 64-frame crossfade both ways; heard on TRACK 4 while routed,
    handed over to and from the computer's own playback in one block, with no dip (measured). Not saved.
  - TAPE 256 → 248 KiB (5.76 s) for the USB block. `NPIQ_CYC_SEQ` + 8 (6 unallocated, 2 of the reserve; Carlos).
  - A core fix: a start at a tick while playing no longer leaves that tick for the next PLAY.
  - Every audio golden byte-identical; 5 new screen goldens. Tests: `tests/test_start.c`, `tests/test_clockin.c`,
    `app/npiq/tests/clockin.txt`, `app/npiq/tests/usbtape.txt`, `tests/mutate_start.py`, `tests/mutate_clockin.py`.
- **07-03** MIDI over USB (docs/MIDI.md):
  - **Out**: every note the TRACKS play goes out on channels 1–4, at the sample it played plus a fixed 11.6 ms. DRAG,
    JITTER and RICOCHET timing are in the MIDI as they are in the sound.
    - KIT instruments go out on GM drum notes; a TAPE slice k on note 36 + k.
    - Start, 24 clocks a beat, and Stop after the last note off.
    - A CC goes out for each mapped value the panel changes.
  - **In** (USB, TRS):
    - Notes on channels 1–4 play their TRACK as the keys do, and are recorded when armed. They are never sent back.
    - The CC map edits the nearest SCENE: DRAG, JITTER, cents, mute, each KIT instrument's DRAG and JITTER, WEAR,
      morph, all notes off.
    - PC 0–7 loads slot 1–8.
    - Clock in is counted and ignored (followed from 07-04).
  - The render's MIDI tap leaves every audio golden byte-identical, at every block size.
  - Tests: `tests/test_midi_tap.c`, `tests/test_midi.c`, `app/npiq/tests/midi.txt`, `tests/mutate_midi.py`.
- **07-02** Projects in 8 slots, SAVE, undo (docs/PROJECT-FORMAT.md, docs/APP.md "Projects", docs/CONTROLS.md):
  - **Project format v1.0**: the pattern, SCENES A/B, the morph and the tempo, in tagged sections. A loaded
    pattern is made safe by `npiq_pattern_sanitize` before use. The layout is pinned (334 sizes and offsets, the
    target build checks them), and a frozen v1 file (`tests/golden/project_v1.bin`) must still load. Any later
    layout change is a new major version.
  - **Slots**: fm1-base A/B files PROJ0–PROJ7. The current slot boots, and the user TUNINGs are kept in
    `OBJ_TUNING`.
    - SAVE tapped saves into the current slot.
    - SAVE + white key k loads slot k; SAVE + REC + white key k copies the project into slot k.
    - SAVE held and let go with no key undoes the last gesture; again redoes it.
    - Nothing is written while playing: a save waits for STOP. A slot from a newer firmware is locked.
  - **Power cuts**: with a cut after every erase window and every 16 bytes written, on both flash parts (Puya
    P25Q80, UC25HQ80), the slot always reads back as the old project or the new one, never a mix. Checked by
    `tests/test_project_flash.c` on fm1-base's own file code.
  - Nothing is written to any FM-1 (M0). Every audio golden is byte-identical. `tests/mutate_project.py`.
- **07-01** SCENES A/B with morph (docs/SEQ.md "SCENES", docs/CONTROLS.md):
  - **SCENE**: each TRACK's and each KIT instrument's DRAG and JITTER, the PITCH DEVIATION's cents, WEAR and the
    mutes. **Morph** 0–100 % on the STAGE's page 2 (HOME on the STAGE, KNOB 1): every number the rounded lerp,
    mutes switching at 50 %. **OP5 / OP6** in STEPS pick A / B whole. Controls edit the nearest SCENE.
  - **Mute**: REC held + OP1–OP4, in KEYS and STEPS, never arms, never moves the focus or a step. It goes silent
    over the mix ramp, keeps sequencing and keying the PUMP, and a muted TAPE keeps recording. The status band shows
    the letter and the mutes; a muted LANE is dotted.
  - **PRESETS sounds**: ±50 cents on FM and CLOUD, held notes following at the next control tick; on KIT and TAPE it
    does nothing.
  - Every golden before 07-01 is byte-identical. New: scene_beat (16 s, the morph A → B → A a bar at a time) and two
    UI scenes. `NPIQ_RAM_RAMCODE` 45 568 → 46 080 (Carlos, 2026-12-26). `tests/mutate_scene.py` 35/35.

### Phase 6 — TAPE and glitch (host, before M1)

Phase 6 closed on the host on 2026-12-26 (06-01 to 06-06). The [M0] steps stay open: key pressure and real RAM
on the device.

- **06-06** Punch in and out without a step (R4, 06-05 decision 4a; docs/TAPE.md "Arm, erase, panic"):
  - **Punch fade**: an arm mid-loop fades the write in over 32 half-rate samples, s = old + pw × (in × input +
    old × (dub − 1)). A disarm keeps writing for a 32-sample tail while pw falls to 0. At pw = 1 the write is
    unchanged, bit for bit.
  - **The record decimator runs whenever the TAPE plays**, so an arm finds it primed.
  - **Measured**: R4 goes from 0.0576 to 0.00520 at the punch-in (a sine of its own: 0.00507) and 0.00128 at the
    punch-out; `make alias-phase6` now gates both rows.
  - **Goldens**: tape_beat, tape_slices and tape_glitch move only at the disarm's 32-sample tail; every other golden
    is bit for bit.
  - **Cost**: TAPE 1 199.9 (+52.7, static bound).
  - **Tests and mutants**: test_punch, checked against a model of the write within 1 LSB, plus 9 new mutants.
  - **Not fixed**: a stop or a panic while armed still cuts the write with no fade (reported).
- **06-05** Phase 6 close (docs/ALIASING.md "Phase 6 close", 06-05-EVIDENCE.md):
  - **Aliasing**: `make alias-phase6` adds two cases. P2 (half speed under a slow TAPE, 12.5–25 %) is over the
    threshold as classified: T2's Hermite images, at the same level at any speed, moved down by v × k. J1 (173 slice,
    window, gesture and loop jumps, also under DUB and slice_near) is all under 06-01's restart bound. The closing
    table holds T1–T5, P2 and J1, and R4, found outside the grid: a punch-in mid-loop prints an unfaded step.
  - **RT review** of the whole TAPE path from `npiq_render` / `bus_chunk` and of the UI's read side (AC-10 for
    phase 6). The report is in 06-05-EVIDENCE.md.
  - **Mutants**: `tests/mutate_live_tape.py` (16) on `live_tape_scan` / `live_tape_fill`; test_live gains two checks
    (a full scan ends where it began; a write head at len is drawn at 0).
  - **Demo**: `make demo-phase6` (demo-tape's WAVs, `--tape-glitch-slow` for P2, the four TAPE screens ×3, a README).
    `words.tsv` gains freeze, repeat and half. `host/tape_tone` gains the `glitch` and `jump` modes.
- **06-04** The TAPE on the screens (docs/UI.md "The TAPE on the screens"):
  - **SOUND page 1, focus TAPE**: two reels on a speed ruler (25–200 % at 1 px a %), dub and input bars, the
    direction arrow; one marked spoke turns half a turn a second at 100 %. Bands 3–4: the whole loop's wave with its
    8 numbered slices, the read head, the flow head during a gesture, the write head in red while writing, the glitch
    window and its mode words (`freeze`, `repeat`, `rev`, `half`).
  - **LANE 4**: the loop's wave dithered behind the steps on the steps' axis, the sounding head as a triangle, slice
    ticks; pages past the length empty.
  - **Status reel** in band 5: grey idle, white armed, red writing; the same pixels in each state.
  - **Reading**: `live_tape_scan` (256 peak buckets, 32 a UI cycle, restarts on a new loop) and `live_tape_fill`
    (volatile word reads, clamped positions). Nothing new on the audio side.
  - **Checks**: four UI goldens (`sound-tape`, `sound-tape-glitch`, `stage-tape`, `time-tape`; the 30 older scenes
    bit for bit), `ui_render --status-sweep` (AC-24, the pictogram boxes) and `--knob-step` (AC-22),
    `test_tape_scan` / `test_tape_fill`, the app-sim `tape` check (red only on the write head and the two pictograms
    while writing). Every audio golden unchanged.
- **06-03** The glitch LAYER (docs/TAPE.md "Glitch"):
  - **ARP held + white keys 1–8**: freeze (a 46 ms window), repeat 1/4 → 1/64 at the tempo (no quantize), reverse,
    half speed; reverse and half stack; the last mode key pressed wins. Intensity fixed at 127 until M0.
  - **A second read head**: the flow head keeps the loop's time silently; the release crossfades back to it. Wraps
    use the 06-01 crossfade. Stop, erase or panic ends a gesture; an empty TAPE skips and counts the press. An armed
    TAPE keeps recording during a gesture (7a).
  - **Rules** (06-03-AUDIT G1–G6): one gain per head; loop starts and slices move the flow head only; windows and
    zone on the sounding head; per-sample speed; one aligned word from the UI (`npiq_glitch_push`).
  - **Controls** (docs/CONTROLS.md): the ARP row; one LAYER at a time (ARP, FX, REC, SEL).
  - **Golden** `tape_glitch` (`host/render --instrument --tape-glitch`). Every older golden unchanged.
  - **Cost** (docs/BUDGETS.md "TAPE glitch"): TAPE 1 022.4 → 1 147.2 cycles/frame ×2 (reported); KIT + SEQ
    unchanged.
- **06-02** TAPE slices (docs/TAPE.md "Slices"):
  - **TRACK 4's events chop the loop**: note n jumps the head to slice n mod 8 of 8 (forward: its start, reversed: its
    last sample) with the 06-01 crossfade, and the TAPE plays on from there; velocity is the slice's gain (a 32-sample
    slew to vel / 127; a loop start brings it back to 1). DRAG, JITTER, chance, locks and RICOCHET act on the steps as
    on every TRACK.
  - **Landing rules** (06-02-AUDIT A1–A7): the first half-rate sample at or after the event, any block split the same;
    the last event on a sample wins; one landing in a crossfade waits for it (`slice_late`); a forward start under
    the write head lands ahead of it (`slice_near`); empty, stopped or erasing: skipped and counted.
  - **Controls** (docs/CONTROLS.md): KEYS with focus TAPE, white key w plays slice w mod 8 (REC records it); a fresh
    STEPS step on TAPE gets note 48 + (step mod 8).
  - **Golden** `tape_slices` (`host/render --instrument --tape-slices`: a recorded loop, then a 16-step chop with
    DRAG, JITTER, chance and a RICOCHET bounce, forward then reversed). Every older golden unchanged.
  - **Cost** (docs/BUDGETS.md "TAPE slices"): TAPE 851.5 → 1 022.4 cycles/frame ×2 (reported); KIT + SEQ unchanged.
- **06-01** The TAPE engine (docs/TAPE.md):
  - **TRACK 4** records the worn master (after WEAR, before the limiter; its own playback included) into a 256 KiB
    line at Fs/2 (5.94 s), overdubs with dub 0–100 % and input 0–100 %, and plays back at 25–200 % (a 20 ms glide)
    or reversed, through a four-point Hermite and the half-band interpolator. The loop is TRACK 4's pattern length:
    the first armed pass sets it. Head gap, crossfaded restarts, the seam's weight, erase with a fade.
  - **Controls** (docs/CONTROLS.md): REC with focus TAPE arms it; KNOB 1–4 on SOUND page 1: speed, rev, dub,
    input; SEL + EDIT on SOUND erases it. A panic disarms it.
  - **Mix and PUMP** take 4 TRACKS; an empty TAPE leaves the bus bit for bit (every older golden unchanged). New
    golden `tape_beat` (`host/render --instrument --tape-demo`).
  - **Aliasing** (docs/ALIASING.md "Phase 6", `make alias-tape`): the decimator passes; 10 cases over the
    threshold (clamp, Hermite images, half-band transition, varispeed fold), proposals T1–T5. T1 applied at the
    checkpoint: the forward read head starts at the integer 3 (`NPIQ_TAPE_HEAD`), so the read at 100 % is flat
    (was −13 dB at 10 kHz); an overdub drifts 22 µs earlier a pass.
  - **Cost** (docs/BUDGETS.md "The TAPE"): 851.5 cycles/frame ×2 against `NPIQ_CYC_TAPE` 100 (reported); the
    whole render 9 347.3. `npiq_seq_stop`, `npiq_kit_silence`, `npiq_pump_panic` moved to XIP for RAM code room.

### Phase 5 — SIGNAL deviation (host, before M1)

- **05-07** The phase 5 close:
  - **Limiter peak hold** (docs/MIX.md): each attack holds the gain 5 ms (221 frames); the gain is never 0
    (`NPIQ_LIM_DMAX`). Aliasing 0 → 12 of 16 cases meet the 04-04 threshold; no golden moves.
  - **Echo loop ADAA1** (docs/FX.md): the loop's soft clip is first-order ADAA, its half sample given back on the
    head. Aliasing better in 42 of 48 numbers; the repeats darken faster at the top (−2.7 dB more a pass at 5 kHz).
    `fx_beat` golden regenerated.
  - **D2** (docs/CORE.md "Scope", docs/UI.md): each scope entry is its group's frame with the largest
    |worn − clean|. Two SIGNAL scenes regenerated.
  - **The phase 5 aliasing audit** (docs/ALIASING.md "Phase 5", `make alias-phase5`) and the WEAR saturation
    options measured (`tools/alias/wear_options.py`): (c) as built 4, (a) ADAA2 7, (b) 2× oversampling 10 of 16;
    (c) kept (Carlos, 2026-12-23).
  - **RAM code line** `NPIQ_RAM_RAMCODE` 45 056 → 45 568 (`NPIQ_RAM_FREE` 6 144 → 5 632): `.app_ram` 45 324 B.
  - **`make demo-close`**: the limiter and the echo before / after, WEAR at 100 % (the firmware and the options'
    models), the SIGNAL screen at WEAR 40 before / after.
- **05-06** The wear visual (docs/UI.md "Wear visual", docs/APP.md):
  - **The pass** (`ui/wear.c`): bands 1–4's data wears with the master WEAR macro. From 33 % a trail and a ghost in
    the partner colour (KIT ↔ FM, CLOUD ↔ TAPE). From 66 % a ripple and palette rotation, animated every 250 ms.
    From 83 % a knock-out.
  - **The measure never melts (AC-15).** The data set is a whitelist of the TRACK colours and their dims. Text boxes
    (recorded by `ui_text`), GRID, TEXT, RED and greys are never written. `ui_render --sweep` checks all 30 scenes at
    every WEAR stage and tick.
  - **CLEAN SCREEN**: an app flag (simulator `clean 0|1`; the SETUP item comes in phase 7). With it on, the screen
    is the WEAR 0 screen bit for bit.
  - **No strobe (AC-19).** A luminance meter over every run of ≥ 2 bands (`app/npiq/strobe.c`) and a guard that
    holds animated redraws (never edits) before a 4th 10 % change in a second. Edits take a frame's two slots
    before animation.
  - **Scenes** `stage-wear50`, `stage-wear100`, `time-wear100`, `pitch-wear100`, `signal-p1-wear100` and
    `stage-clean` appended to `tests/golden/ui`; the 24 old scenes are unchanged.
- **05-05** The SIGNAL screen (docs/UI.md, docs/CONTROLS.md):
  - **Scope tap** in core/ (`npiq_scope`, app-owned; docs/CORE.md "Scope"): every 4th frame of the bus, mono, into
    two 256-entry int16 rings, clean before WEAR and worn after the limiter; the phase carried across calls; on only
    while the screen shows it. The engine grows by one pointer (24 456 B on the target).
  - **Page 1**: the residual (worn − clean) on a LENS of ±100 / ±25 / ±6 % held a second, taken torn-safe at most
    8 times a second; the PUMP curve; knobs WEAR, the TRACK's PUMP amount, echo and reverb sends; SEL: echo time
    (note values, then ms), feedback, tone, return.
  - **Page 2**: the PUMP plunger and envelope; knobs depth, attack, hold, release; SEL: key, reverb decay, damp,
    return.
  - **FX** taps open SIGNAL and turn its page; **FX held** is its LAYER: white key 1 fires a manual PUMP hit, no key
    plays or edits. **ALGORITHM** is the master WEAR macro on every screen.
  - **Checks.** Every audio golden and the 18 old UI scenes are unchanged; six SIGNAL scenes added. `test_scope`,
    `mutate_scope.py` (25 of 25), `signal.txt`, `signal_demo.txt`.

- **05-04** PUMP: key-driven ducking per TRACK (docs/PUMP.md):
  - **PUMP block** (`npiq_pump_signal`, 8 B; the pattern grows to 2 792 B): key (a KIT instrument, any FM note-on or
    any CLOUD note-on), depth, attack (0.5–50 ms), hold (0–200 ms), release (20 ms–2 s to 1/e).
    `npiq_pattern_pump_set` clamps and counts. Each TRACK's amount is its SIGNAL block's `pump` byte, read at last.
  - **Envelope**: attack from where it is (a retrigger never jumps), hold, exponential release floored at 1e-6,
    a 32-sample fall on panic. Depth and amounts ramp over 64 samples. Attack and release by generated tables
    (`tools/pump/gen_pump_tables.py`): no exp2 on the audio path.
  - **Routing**: each TRACK ducked just before its mix call (its sends with it); the FX returns never; the key's own
    TRACK never. One envelope for all, the key events in a 256-bit mask on the render's stack.
  - **Manual hit** (`npiq_engine_pump_hit`) and the STAGE's word (`npiq_engine_pump_word`, depth × env).
  - **Checks.** Every old golden and the 18 UI scenes are unchanged. New golden: pump_beat a77518bb.
    `tests/test_pump.c` (277 checks, a sample-by-sample reference model, every split bit for bit); PUMP mutants
    35 of 35 caught; the earlier mutant scripts still catch every mutant.
  - **Measured**: PUMP 453.1 cycles a frame (× 2) against 30, recorded for M0 (Carlos, 05-04 checkpoint); `.app_ram`
    44 872 B against 45 056 once the once-a-call block functions (`pump_take`, set, targets, hit) moved to XIP
    (Carlos, 05-04 checkpoint; it was 45 516); the folded sidebands of a −12 dBFS sine are below −87 dBFS at the shortest attack (reported).
  - **Demo.** `make demo-pump` writes `build/demo-pump/pump_demo.wav`: off, an eighth, a quarter at 90 %, the snare as
    the key, manual hits.

- **05-03** The tape echo and the reverb on the send buses (docs/FX.md):
  - **FX block** (`npiq_fx_signal`, 8 B; the pattern grows to 2 784 B): echo time (20–1 000 ms) or sync (12 note
    values), feedback 0–120 %, tone, return; reverb decay (T60 0.3–8 s), damp, return. `npiq_pattern_fx_set` clamps
    and counts. A zeroed block never runs either effect, whatever the sends.
  - **Lines outside the engine**: the caller attaches static int16 buffers once (`npiq_engine_fx_attach`): echo
    22 528 samples (44 KiB), reverb 6 784 (13.25 KiB). No buffer: that effect stays off.
  - **Half rate**: both effects at Fs/2 through polyphase IIR half-band converters (−71 dB from 12.35 kHz); the
    round trip's delay is taken off the echo's time (landing within 0.08 samples).
  - **Echo**: a tape loop with varispeed glide, 0.5 Hz wow (±0.2 %), a tone lowpass, a DC blocker and a soft clip in
    the loop: over 100 % it self-oscillates, bounded (peak 0.909 over 60 s at 120 %).
  - **Reverb**: a four-line FDN (prime lengths, Hadamard), two input diffusers, per-line damp, orthogonal stereo
    outputs; T60 within 3 % of the asked value from 0.3 to 8 s.
  - **Control** on a 32-frame tick of the FX's own frame count; an effect runs while its return is up or its line
    rings, else it is skipped; panic fades the returns, then clears the lines 64 B a tick; stop keeps the tails.
  - **Checks.** Every old golden and the 18 UI scenes are unchanged. New golden: fx_beat c14492f1. `tests/test_echo.c`,
    `tests/test_reverb.c` (108 + 19 checks); FX mutants 35 of 35 caught; the earlier mutant scripts still catch every
    mutant.
  - **Measured** (to the 05-03 checkpoint): ECHO 378.4 cycles a frame (× 2) against 120, REVERB 580.7 against 140
    (the converters are half of it); `.app_ram` 43 124 B against 40 960; the round trip's aliasing passes (6 of 6);
    the echo loop's soft clip aliases at Fs/2 (reported).
  - **Demo.** `make demo-fx` writes `build/demo-fx/fx_demo.wav`: dub with feedback rising to self-oscillation, a time
    glide, the echo cut and the reverb's tail.
- **05-02** WEAR on the master bus (docs/WEAR.md):
  - **Master block** (`npiq_master_signal`, 8 B; the pattern grows to 2 776 B): the WEAR macro (0–100 %) and six
    per-stage overrides, each 0–100 % or FOLLOW. `npiq_pattern_master_set` clamps and counts. Default: off.
  - **Chain** between the mix bus and the limiter: saturation (cubic soft clip, first-order ADAA, make-up), rate
    (sample-and-hold to 2 kHz), bits (to 4), wow/flutter (128-frame int16 ring), noise/crackle (own seeded LCG),
    compressor (stereo-linked peak, −24 dBFS, 10:1, +12 dB). The macro walks the chain in order over overlapping
    stretches.
  - **Control** on a 32-frame tick of WEAR's own frame count: block-size independent, ramps without zipper, a stage
    skipped once off, WEAR skipped with one compare. NaN / Inf sanitised at the entry while on.
  - **Checks.** Every old golden and the 18 UI scenes are unchanged. New golden: wear_beat 605a4d60. `tests/test_wear.c`
    (2 012 checks); WEAR mutants 27 of 27 caught; the earlier mutant scripts still catch every mutant.
  - **Measured** (to the 05-02 checkpoint): WEAR 1 135.0 cycles a frame (× 2) against 230; `.app_ram` 37 680 B against
    36 864; saturation aliasing fails the 04-04 threshold in 12 of 16 cases (ADAA1 and the plain curve alike, ADAA1
    0–19 dB better).
  - **Demo.** `make demo-wear` writes `build/demo-wear/wear_demo.wav`: the macro swept 0 → 100 % over 20 s, then each
    stage alone at 100 % for 3 s.
- **05-01** The mix bus and the master limiter (docs/MIX.md):
  - **SIGNAL block per TRACK** (`npiq_track_signal`, 8 B; the pattern grows to 2 768 B): level in half-dB
    (−63.5 … +6 dB, or off), pan, echo and reverb sends, PUMP reserved. `npiq_pattern_signal_set` clamps and counts.
  - **Mix.**
    - Constant-power pan with a unity centre, from const tables.
    - A changed block is taken at a call's start and ramps over 64 samples, across chunks and calls.
    - Sends are post-level and pre-pan, into two mono buses; the buses are cleared once when the last send goes off.
  - **Master limiter** on the dry bus, before MASTER:
    - −1 dBFS, stereo-linked peak, instant attack, 80 ms release;
    - no sample above the threshold in float;
    - bit for bit below it.
  - **Checks.**
    - Every old golden and the 18 UI scenes are unchanged. New golden: mix_beat 2010241f.
    - Mix and limiter mutants: 25 of 25 caught. The earlier mutant scripts still catch every mutant.
  - **Measured, and decided at the checkpoint (Carlos, 2026-12-20).**
    - Limiter aliasing (`make alias-limiter`): all 16 cases fail the 04-04 threshold, though each is 12 … 40 dB better than
      the hard clip it replaces. Accepted for now; a 5 ms peak hold goes to a later plan.
    - Cost: MIX 205.4 and LIMITER 154.4 cycles a frame against 60 each. Recorded for M0; no line moves.
    - `.app_ram` 33 316 B. `NPIQ_RAM_RAMCODE` 32 768 → 36 864 (`NPIQ_RAM_FREE` 18 432 → 14 336).
  - **Demos.** `make demo-mix` writes `build/demo-mix/mix_demo.wav` (defaults, then levelled and panned, then pushed
    into the limiter) and `mix_demo_clip.wav` (the same without the limiter).

### Phase 4 — FM, CLOUD and PITCH deviation (host, before M1)

- **04-09** Phase 4 close: the aliasing audit and MTS SysEx.
  - **Aliasing audit** (`make alias-audit`, docs/ALIASING.md): the FM, the CLOUD, the KIT and the clamped extremes,
    measured against a threshold fixed before measuring. Each source has a verdict and a proposal with its cost.
    `host/kit_tone` and the KIT's predicted-partials model are new. Measuring changed nothing in `core/`.
  - **MTS SysEx over USB** (docs/MIDI.md): scale/octave 1- and 2-byte, bulk dump, and single note change (plain and
    banked) write the user TUNING tables 8–15.
    - Scale/octave goes to user1; tuning programs 0–7 go to user1–user8; anything else is refused and counted.
    - C's offset is subtracted from every class, each offset is clamped to ±200 cents, and accuracy is 0.01 cent.
    - Checksum, length and program are checked; a refused frame writes nothing.
  - **The engine's tuning bank.** The engine holds its own bank. The app publishes its bank whole, coalesced: a
    burst is one handover and nothing is lost. The render takes it at a call's start, and each voice hears it from
    its next note. The PITCH screen redraws when the table it shows changes.
  - **Checks.**
    - Every golden and the 18 UI scenes are unchanged.
    - MTS mutants: 20 of 20 caught. The earlier mutant scripts still catch every mutant.
    - `.app_ram` 31 548 B of 32 768; `sizeof(npiq_engine)` 20 988 B on the target.
  - **Comment and doc fixes.** The BELL's comment gave the wrong ratios (×4.5 / ×8.61 is right). docs/KIT.md's
    "18.6 kHz" is a reflected sideband, not an alias.
- **04-08** The sound per TRACK and the SOUND screen:
  - the pattern holds a sound block for the FM and the CLOUD (own, the factory index, the whole patch): own 0 plays
    the factory patch chosen, own 1 the pattern's own patch; the engine applies a changed block once at the next call,
    with the PITCH block over it; an edit is heard from each voice's next note; own 1 wins over a factory request,
    which plays again at own 0;
  - the SOUND screen (EDIT): FM page 1 the algorithm (operators, wires, levels, ratios, the feedback loop), page 2
    the focus operator's envelope; CLOUD page 1 the filter (Hz and dB rulers, the resonance peak, the envelope's
    reach) and the oscillators, page 2 the two envelopes; value rows under each figure; KNOB 1–4 and SEL + KNOB 1–4
    edit the block (the first turn copies the factory patch); SEL + EDIT and SEL + ALGORITHM go back to a factory
    patch;
  - new golden `sound_beat`; own 1 with factory copies is `fm_beat` / `cloud_beat` bit for bit; five new UI scenes;
    every earlier golden and the 13 UI scenes unchanged;
  - `make cost`: the engine's FM code 143.5 and CLOUD code 89.5, accepted at the checkpoint as `FM_GLUE_MAX` and
    `CLOUD_GLUE_MAX`;
    RAM code 31 324 B of 32 768; the pattern 2 736 B.
- **04-07** PITCH per TRACK and the PITCH screen:
  - each pattern TRACK has a PITCH block (TUNING table and reference, DRIFT, glide, vibrato, the CLOUD's unison
    spread; own 0 plays the patch's pitch); the engine applies a changed block at the next call, over the patch;
  - the RICOCHET rise sounds on FM and CLOUD (cents carried in each note event, the pitch held to MIDI 0..127);
  - the render writes each pitched voice's pitch words for the UI once a call;
  - the PITCH screen (LFO): page 1, four LANES over the 12 pitch classes (TUNING, each voice's whole DEVIATION,
    DRIFT, glide + vibrato + rise; LENS ±50 cents with an over-range mark); page 2, the DRIFT figure; KNOB 1–4 edit
    the block (TUNING, DRIFT, glide, unison; page 2 DRIFT rate and the vibrato), SEL + KNOB 1 the reference, SEL +
    LFO back to the patch's pitch;
  - new golden `pitch_beat`, four new UI scenes; every earlier golden and the 9 UI scenes unchanged;
  - `make cost`: FM pool 848.6 and the engine's CLOUD code 87.9, accepted at the checkpoint as the new waiver and
    `CLOUD_GLUE_MAX`; RAM code 31 052 B of 32 768.
- **04-06** The CLOUD TRACK in the engine and the app:
  - TRACK 2 plays the CLOUD pool (V = N = 2): the sequencer's notes with the FM's one-step gate, live notes from
    KEYS with key-ups; the FM and the CLOUD share one note routing (`route_*`, one event type `npiq_vev`);
  - factory patches off (the default, silent), warm, glass, dark, breath; SEL + ALGORITHM with the focus on CLOUD
    picks one; `host/render.c --cloud-patch`;
  - stop releases the sequencer's CLOUD notes, panic fades the pool; the pool is seeded once, at init;
  - `tests/test_engine_cloud.c` checks every CLOUD event against the sequencer's own; new golden `cloud_beat`; every
    earlier golden unchanged;
  - `make cost`: the CLOUD part (pool 930.3 of the 948.0 waiver, engine code 84.0) and the whole render at x2
    (5 061.3 against 4 496, printed); KIT + SEQ 3 061.3 of 3 063, the FM's engine code 138.9;
  - the app builds for the device (not installed) with the CLOUD pool in XIP (29 568 B of RAM code); as RAM code it
    would be 36 032 B (to the checkpoint);
  - `tests/mutate_engine_cloud.py`: 17 of 17 mutants caught; `mutate_engine_fm.py` re-pointed, 18 of 18.
- **04-04** The CLOUD voice (`core/voice/cloud.{h,c}`, no engine plays it yet):
  - 1 or 2 band-limited saw or pulse oscillators in unison, spread in cents around TUNING's pitch, each with its
    own DRIFT walk; free-running phases (a patch flag resets them);
  - one TPT state-variable low-pass a voice (cutoff, resonance up to Q 20, keytrack, filter envelope), the prewarp
    by `npiq_tan_pi` in `core/util/dspmath.h`;
  - amplitude and filter envelopes on the 32-sample tick, the FM's velocity curve, glide per voice;
  - a pool of up to 2 voices (V = N = 2, provisional until M0): a voice in release is stolen first, a 32-sample crossfade on every steal;
  - two band-limiting methods measured (`make alias-cloud`): mip-mapped saw tables pass the aliasing threshold
    (SAR ≥ 74.5 dB), PolyBLEP does not and was removed at the checkpoint;
  - `make cost` checks the CLOUD pool against its waiver (930.3 of 948.0 at x2; the line 170 decided at M0);
  - factory patches OFF, WARM, GLASS, DARK, BREATH; `make demo-cloud`; new golden `cloud_demo`; the other goldens
    unchanged;
  - `tests/mutate_cloud.py`: 20 of 20 mutants caught.
- **04-03** The FM TRACK in the engine and the app:
  - TRACK 1 plays the FM pool (2 voices, provisional until M0): the sequencer's notes with a one-step gate (DRAG,
    JITTER and RICOCHET included; a mono patch glides over back-to-back steps), live notes from KEYS with key-ups,
    notes the keys hold never cut by the sequencer's gates;
  - factory patches (`core/voice/fm_patches.c`): off (the default, silent), bass, bell, lead, keys; SEL + ALGORITHM
    with the focus on FM picks one;
  - stop releases the sequencer's FM notes, panic fades the pool with the KIT;
  - `tests/test_engine_fm.c` checks every FM event against the sequencer's own; new golden `fm_beat`; the KIT and
    core goldens unchanged;
  - `make cost`: the FM part composed from the engine's constants (pool 846.8 at x2, the 04-02 waiver; the engine's
    FM code 142.3), the KIT + SEQ path at 3 060.9 of 3 063;
  - the FM's audio path is RAM code on the FM-1: the app builds for the device (not installed), 29 464 B of RAM code
    against the 24 576 line (to the checkpoint);
  - `tests/mutate_engine_fm.py`: 18 of 18 mutants caught.
- **04-02** The FM voice (`core/voice/fm.{h,c}`, no engine plays it yet):
  - 4 sine operators in 8 algorithms, feedback on operator 4, an envelope per operator on the 32-sample tick with
    sample-exact onset, pitch from the pitch core (TUNING, DRIFT, glide, vibrato);
  - a pool of up to 6 voices:
    - poly with oldest-note stealing, and mono-legato with last-note priority over 8 held notes;
    - a 32-sample crossfade on every restart;
    - output bit-identical at any block size;
  - a 1 024-point sine table, more accurate and cheaper than the polynomial;
  - an optional band cap per patch keeps every note's FM under 0.45 Fs (Carson's rule through the graph), costing
    only at the note (`make alias-fm` measures it);
  - cost model: 150 cycles/frame a voice (`make cost`); the voice count is decided at the checkpoint;
  - cost round (Task 4): 119.9 cycles/frame a voice, and an event's cut 462 cycles a voice (was 1 633):
    - the pitch modulation runs once a tick (`npiq_pmod_hold`, new in the pitch core);
    - the operators render one at a time and the carriers add straight into the output;
    - the velocity gain comes from a table;
    - the mono stack is searched and shifted one after the other;
    - the sound is within 6e-5 of its peak of before;
  - `npiq_fm_patch_init`: the default patch, band cap on;
  - `make demo-fm`: algorithms, bass, bell, lead, chords, feedback and the band cap in `build/fm/`, each file's
    probe checked within 1 cent; goldens unchanged.
- **04-01** The pitch core (`core/pitch/`, no engine plays it yet):
  - TUNING: 16 tables of 12 offsets in cents per pitch class plus a reference note:
    - factory tables: 12-TET, 5-limit just, Pythagorean and quarter-comma meantone;
    - four authorial slots, equal to 12-TET until defined;
    - eight user slots, clamped to ±200 cents;
  - a note maps to turns per sample within 0.006 cent of exact; the reference note keeps its 12-TET pitch;
  - per-voice DRIFT (a seeded two-pole random walk, never past its depth), linear glide up to 10 s, and vibrato with
    a delay and a 200 ms fade-in:
    - one control tick every 32 samples, the same at any block size;
    - 18.0 cycles/frame a voice (model);
  - `make demo-pitch`: scales, chords, DRIFT, glide and vibrato through a test sine in `build/pitch/`, each scale
    note checked within 1 cent; goldens unchanged.

### Phase 3 — clock, sequencer and KIT

- **03-07** TIME page 2, the RICOCHET figure (host and simulator):
  - ENV in TIME turns the page, 1 ↔ 2; HOME returns to the STAGE and the next ENV opens page 1;
  - page 2 draws the focus voice's ball, computed by the sequencer's own rule:
    - bands 1–2 hold the figure: landings at their time on a ruler in ms (ticks every 10 ms … 5 s, at most 10;
      the total at the right), arcs as high as (gap / largest gap)², radius-2 balls;
    - the ball that last sounded is filled (the marker, read once a frame);
    - `inv` and the rise are shown at the left;
    - band 3 is page 1's focus LANE;
    - band 4 has a bar per sound for the velocity left;
  - KNOB 1–4 on page 2: grav, bounce, count and decay of the KIT's focus instrument, or of the TRACK, kept per voice
    while a publish is pending. The first bounce plays exactly where the figure puts it (to the sample, in the
    simulator);
  - `core/`:
    - the gap rule has one copy, shared by the sequencer and the UI (`npiq_rico_gaps`, `npiq_rico_keep16`);
    - the engine reports each voice's last bounce (`rico_k`);
    - goldens unchanged; sequencer cost 226.0 of 240;
  - new references `time2-kit`, `time2-fm`; `make demo-rico`.
- **03-06** The TIME screen, page 1 (host and simulator):
  - ENV opens TIME for the focus TRACK, HOME brings the STAGE back as it was; ENV lit while TIME is open;
  - on the KIT the four bands are kick, snare, hats and the rest (clap, toms, click); on FM, CLOUD and TAPE they are
    the TRACK's four 16-step pages, a page past the length empty; the focus band is the focus instrument's group (the
    playhead's page, or STEPS' page in STEPS);
  - KNOB 1–4 on TIME: DRAG, JITTER, chance and RICOCHET count of the KIT's focus instrument, or of the TRACK;
  - `core/`: per-instrument JITTER (added to the TRACK's, held at 100) and chance, and a chance per FM / CLOUD / TAPE
    TRACK, rolled with their own hash after the step's chance and condition; a skipped hit throws and cuts no
    RICOCHET ball; live notes skip it; per-instrument hit counters. Goldens unchanged;
  - the STAGE draws the same rule: halo from TRACK + instrument JITTER, the dot's state from step × instrument chance;
  - budget (Carlos): the sequencer's line 220 → 240 from the reserve (427 → 407, 8.3 %), after the merge's bounce
    write was found bounded too low;
  - new references `time-kit`, `time-fm`; `make demo-time`.
- **03-05** KEYS and real-time recording (host and simulator):
  - KEYS plays the focus TRACK through a live-note queue in `core/` (16 notes, UI → render): the render takes it at
    the next block start, before the sequencer's events; a KIT note at offset 0, at most 8 a block and one per KIT
    voice; a ball's bounces stop when its voice is retriggered;
  - every note taken comes back as a stamp: the nearest step and its DEVIATION in samples, exact
    (`npiq_seq_where`, with the clock's new `npiq_clock_samples_ahead` / `_since`);
  - the KIT on white keys 1–8, TRACKS 1–3 as notes from F3 with OCT−/OCT+ −2..+2; SEL + OP1–OP4 the focus TRACK;
    velocity 100 for now;
  - a REC tap (< 300 ms, no key) arms recording, the red rec pictogram; a hold stays the LAYER;
  - armed and playing, each stamp becomes a recorded step: on, with the time lock that puts it where it was heard
    (overdubs keep the KIT's other instruments; a 17th lock refused; refused if the TRACK changed meanwhile);
    200 recorded notes replay on the engine within 3 samples;
  - budget (Carlos): 8 live notes a block paid from the reserve, 490 → 427 lines (8.7 %), KIT 2 640 → 2 703;
  - `make demo-keys`; key-to-sound in the simulator ≤ 6.8 ms.
- **03-04** STEPS: the keyboard writes the pattern (host and simulator):
  - SEQ toggles KEYS / STEPS (boots in STEPS); the 16 white keys are the steps of a page, OCT−/OCT+ the pages,
    OP1–OP4 the focus TRACK, MONO / the last black key the step type (plain or RICOCHET); SEL + ALGORITHM the
    KIT's focus instrument;
  - a key toggles at its release; held, SELECT / KNOB 1 write that step's time lock (DRAG + lock reaches exactly
    half a step, as the sequencer clamps it) and KNOB 2 its chance; REC held + a key clears the lock; a 17th lock
    is refused ("full");
  - every edit waits in a queue of 32 and is applied at the handover, none lost; the LEDs and the LANE show it at
    once;
  - key lights: the playhead's step bright, steps that are on mid, beat guides dim;
  - red only while a step that is on is held (KNOB 1–2's columns and the padlock);
  - `core/` unchanged; `tests/test_steps.c` proves on the sequencer's events and the engine's audio that a lock
    moves its step alone.
- **03-03** The app plays:
  - the engine's instrument mode: sequencer → KIT → output, in chunks of 256, the same in every block size;
  - the pattern handover (RT-01): two patterns, the render takes a published one at a block start, no lock;
  - PLAY starts and stops the demo beat; the controls edit the pattern the render plays (DRAG, JITTER, length,
    div), no turn lost while a publish is pending;
  - the STAGE's LANES drawn from the pattern, one dot per KIT instrument at the DEVIATION the sequencer applies,
    and a cursor on each TRACK's playing step;
  - an RT-safe panic (`npiq_panic`): the platform's `app_panic` no longer re-initialises under the render;
  - the KIT rendered voice by voice, each cut only at its own hits (same sound, bit for bit);
  - `make cost` estimates the whole instrument render per block (`tools/cost/render_cost.py`): 1 484 cycles a
    frame; CPU lines moved: KIT 2 640 (+ 180), FM 230, CLOUD 170 (docs/BUDGETS.md).
- **03-02** The KIT and RICOCHET:
  - the KIT (`core/voice/kit`): 8 synthesized mono instruments (kick, snare, closed and open hat, clap, low and
    high tom, click), no samples, with tune, decay, level, pan and color, a 32-sample crossfade on retrigger
    and choke, and a fixed headroom (peak ≤ 0.9);
  - RICOCHET (AC-06): a hit throws a ball whose bounces follow gravity and restitution in exact integers, with
    decay and rise, one ball per voice, cut by the next hit; timing checked on audio within ±1 sample;
  - golden `kit_beat.sha256`, the same on gcc and clang and in every block size; `make demo-kit` writes the
    sounds for listening;
  - CPU lines rebalanced: KIT 2 460, sequencer 220, later parts cut to fit (docs/BUDGETS.md).
- **03-01** The clock and the sequencer (`core/clock`, `core/seq`):
  - an exact integer clock at 384 ticks per beat;
  - events at exact samples with half-step lookahead;
  - DRAG per TRACK and per KIT instrument, seeded JITTER (fixed or live), polymeter, probability, A:B conditions, fill, 16 param-locks;
  - DRAG checked on audio with 0 samples of error;
  - about 35 cycles a frame (static model).

### Phase 2 — host-first skeleton

- **02-04** The npiq app on fm1-base (`app/npiq`):
  - core/ renders the audio, with the audio path as RAM code on the FM-1;
  - ui/ draws the STAGE two bands per frame into the platform's canvas;
  - the control map drives the view model;
  - in the host simulator, the audio is bit-exact with core/'s render and the screen is pixel-identical with ui/'s;
  - the device package builds and passes fm1-base's checks; it is not installed.
- **02-03** Screen renderer in `ui/`:
  - draws one 240 × 40 RGB565 band at a time, in pure C99 with integer arithmetic;
  - the npiq bitmap font: labels with an 8 px x-height, 24 px digits, and b/q, d/p, n/u as exact 180° turns;
  - a static STAGE rendered to five reference PNGs;
  - AC-13, AC-14 and AC-18 checked from the pixels.
- **02-02** CPU and RAM budgets:
  - the CPU ceiling is 60 % of the block at 360 MHz (4 896 cycles per frame), split per TRACK and effect in
    `core/budget.h`;
  - RAM uses the `packed` layout;
  - `make cost` estimates cycles per frame from the target's disassembly;
  - the flash store map is checked by a script.
- **02-01** `core/` skeleton in C99:
  - a test probe and the output stage;
  - a WAV renderer;
  - a protected golden file;
  - block-size independence;
  - symbol checks for the audio path;
  - a target build with the JieLi toolchain.

### Phase 1 — recon and safety

- fm1-base chosen as the platform, pinned as a submodule.
- Cable-only backup and recovery procedure, with backup scripts.
- The M0 gate, its checklist and the round-trip plan.
- `app/hello` test firmware, built but not installed.
