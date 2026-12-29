# Controls

The FM-1's panel as npiq FW-1 uses it (HANDOFF 5.5.5). Names are fm1-base's (`plat.h`: `B_*`, `EN_*`), as the
simulator scripts use them. The **Now** column says what works in the current build (plan 03-06). Everything
else arrives with the phase named.

## Encoders

| Control | Meaning | Now |
|---|---|---|
| SELECT (top left) | **TIME** DEVIATION of the focus TRACK: DRAG, 1 ms per detent | yes: the pattern's DRAG, heard from the next hit, held to ±half a step; KNOB 1's column shows the value. With a step held in STEPS: its time lock (below) |
| PRESETS (bottom left) | **PITCH** DEVIATION of the focus TRACK (cents) | yes (plan 07-01): FM and CLOUD, ±50 cents, 1 a detent: every note of the TRACK, held ones from the next control tick (about 0.7 ms), whatever the PITCH block's own is. On KIT and TAPE it does nothing |
| ALGORITHM (bottom right) | **SIGNAL** DEVIATION: the master WEAR macro (%) | yes (plan 05-05): 0–100, 1 % a detent, on every screen; one value whatever the focus (WEAR is on the master since plan 05-02); heard from the next block, the six stages following it. Seen too (plan 05-06): the data of bands 1–4 wears with it on every screen (trail and ghost from 33 %, ripple, palette and knock-out from 66 / 83 %; docs/UI.md "Wear visual"), the measure never |
| SEL held + SELECT | choose the focus TRACK (the printed meaning) | yes |
| SEL held + PRESETS / ALGORITHM | pattern / sound (the printed meaning) | PRESETS: phase 7. ALGORITHM: yes. With the focus on the KIT, the focus instrument for step entry and for TIME's knobs (kick … click); on TIME the focus band follows its group. With the focus on FM (plan 04-03), the FM TRACK's factory patch: off, bass, bell, lead, keys (wraps; taken at the next audio block, sounding notes go on). With the focus on CLOUD (plan 04-06), the CLOUD TRACK's factory patch: off, warm, glass, dark, breath (the same way). KNOB 1's column shows its number and name. Since plan 04-08 a factory choice also drops the TRACK's own patch (sound block own 0, the factory index recorded); both land in one handover, so the sound switches once |
| MASTER | volume, after the limiter | yes: the platform passes it to the render |
| KNOB 1–4 on the STAGE | DRAG, JITTER, length, div of the focus TRACK | yes: they edit the pattern the render plays (JITTER 0–100 %, length 1–64, div 1/32 1/16T 1/16 1/8T 1/8 1/4); big digits, back to the label 1500 ms after the last turn (plan 07-08, M0-UI-01: 800 ms could not be read on the panel) |
| KNOB 1 on the STAGE, page 2 | **morph** from SCENE A (0) to B (100) | yes (plan 07-01): 1 % a detent, big digits, a bar under the label; KNOB 3–4 nothing. HOME on the STAGE turns its page (below). docs/SEQ.md "SCENES" |
| KNOB 2 on the STAGE, page 2 | **tempo** | yes (plan 07-06): 1 BPM a detent, 0.1 with SEL held (SEL + KNOB 2 does nothing else), 20–300 BPM; the column shows whole BPM in big digits (SETUP's tempo row shows the tenths). One undo gesture, saved with the project. Refused while an outside MIDI clock leads the tempo: the label reads `ext` meanwhile (counted). The host's `bpm` command sets the same value the same way, and is not refused |
| KNOB 1 / SELECT on SETUP | change the row / move the cursor | yes (plan 07-06): below, GLO |
| KNOB 1–4 on TIME, focus KIT | DRAG, JITTER, chance, RICOCHET count of the KIT's focus instrument | yes (plan 03-06): DRAG 1 ms a detent, held so the KIT TRACK's DRAG + the instrument's stays within half a step; JITTER 0–100 %, added to the TRACK's (the sum held at 100); chance 0–100 %, rolled after the step's own chance and condition; count 1–16, shown with no unit. Each instrument keeps its own values |
| KNOB 1–4 on TIME, focus FM / CLOUD / TAPE | DRAG, JITTER, chance, RICOCHET count of the TRACK | yes: DRAG and JITTER as on the STAGE; chance 0–100 % for every note of the TRACK; count 1–16 |
| KNOB 1–4 on PITCH, page 1 (focus FM / CLOUD) | TUNING, DRIFT, glide, unison of the focus TRACK | yes (plan 04-07): TUNING steps through the 16 tables (12-TET, just, pyth, mean, auth1–4, user1–8; wraps); DRIFT 0–100 cents, 1 a detent; glide 0–10 s (5 ms a detent below 100 ms, 20 below 1 s, then 100); unison 0–100 cents, the CLOUD's spread (`-` on FM, no effect). The first turn copies the patch's values into the TRACK's PITCH block (own); while the TRACK plays its patch's pitch each column shows the patch's value, marked `patch`. Heard from each voice's next note (TUNING, unison) or at once (DRIFT, glide, vibrato) |
| SEL held + KNOB 1 on PITCH | the TUNING's reference pitch class (C … B), wraps | yes (plan 04-07) |
| KNOB 1–4 on PITCH, page 2 | DRIFT rate, vibrato depth, vibrato rate, vibrato delay | yes (plan 04-07): DRIFT rate 0.05–10 Hz (0.05 a detent below 1 Hz, 0.1 below 5, then 0.5); vibrato depth 0–100 cents; vibrato rate 0.1–12 Hz (0.1 a detent below 3 Hz, then 0.5); vibrato delay 0–5 s (10 ms a detent below 500 ms, then 50) |
| KNOB 1–4 on PITCH, focus KIT / TAPE | nothing (no pitch) | yes |
| KNOB 1–4 on SOUND, page 1, FM | algorithm (1–8), feedback (0–7), the focus operator (1–4: which one the screen and the other knobs show, not a sound setting), its level (0–99) | yes (plan 04-08): one unit a detent. The first turn of a sound setting copies the factory patch in force into the TRACK's sound block (own 1); while the TRACK plays a factory patch each column shows its value, marked `patch` |
| SEL held + KNOB 1–4 on SOUND, page 1, FM | the focus operator's coarse (0–31: 0 = ×0.5), fine (0–99 %), detune (−50..+50 cents), velocity sensitivity (0–7) | yes (plan 04-08); the knob row shows these labels while SEL is held |
| KNOB 1–4 on SOUND, page 2, FM | the focus operator's attack, decay, sustain, release | yes (plan 04-08): times 0–10 s with the glide's steps (5 ms a detent below 100 ms, 20 below 1 s, then 100); sustain 0–99 |
| SEL held + KNOB 1–3 on SOUND, page 2, FM | play mode (clockwise mono, anticlockwise poly), the voice's level (0–99), band cap (clockwise on, anticlockwise off) | yes (plan 04-08). A mode change stops the FM's sounding notes, as a factory change does |
| KNOB 1–4 on SOUND, page 1, CLOUD | cutoff (a note a detent, shown in Hz), resonance (0–99), filter envelope (−96..+96 semitones), oscillators (1–2) | yes (plan 04-08) |
| SEL held + KNOB 1–4 on SOUND, page 1, CLOUD | wave (clockwise pulse, anticlockwise saw), pulse width (5–95 %), tune (−1 200..+1 200 cents, 1 a detent), key follow (0–100 %) | yes (plan 04-08) |
| KNOB 1–4 on SOUND, page 2, CLOUD | the amplitude envelope's attack, decay, sustain, release; with SEL held, the filter envelope's | yes (plan 04-08), the FM's steps |
| KNOB 1–4 on SOUND, focus KIT | nothing (no patch) | yes |
| KNOB 1–4 on SOUND, page 1, focus TAPE | speed (25–200 %), rev (fwd / rev: clockwise rev, anticlockwise fwd), dub (0–100 %), input (0–100 %) | yes (plan 06-01): 1 a detent, taken at the next handover; a speed change glides over 20 ms; the SEL LAYER: nothing. docs/TAPE.md |
| KNOB 1 on SOUND, page 2, focus TAPE | source: bus / usb (clockwise usb, anticlockwise bus) | yes (plan 07-04): `usb` records the computer's USB audio (mono, L + R) instead of the worn bus, and plays it through TRACK 4 (its mix, PUMP and sends) while selected; a 64-frame crossfade both ways. Not saved: every boot and load starts on `bus`. KNOB 2–4 and the SEL LAYER on page 2: nothing. docs/TAPE.md "Source" |
| KNOB 1–4 on SIGNAL, page 1 | WEAR (the master macro, as ALGORITHM), the focus TRACK's PUMP amount, echo send, reverb send | yes (plan 05-05): 0–100 %, 1 a detent; taken at the next handover |
| SEL held + KNOB 1–4 on SIGNAL, page 1 | echo time, feedback, tone, return | yes (plan 05-05): time steps through 1/32 1/16t 1/16 1/16d 1/8t 1/8 1/8d 1/4t 1/4 1/4d 1/2 1bar, then 0–255 on the ms ruler (the ends hold); feedback 0–120 %; tone, return 0–100 |
| KNOB 1–4 on SIGNAL, page 2 | PUMP depth, attack, hold, release | yes (plan 05-05): 0–100 a detent (attack, hold and release are table steps, shown in ms) |
| SEL held + KNOB 1–4 on SIGNAL, page 2 | PUMP key, reverb decay, damp, return | yes (plan 05-05): key kick … click, fm, cloud (wraps); the others 0–100 |
| KNOB 1–4 on TIME page 2 | grav, bounce, count, decay of the focus voice's RICOCHET ball (the KIT's focus instrument, or the TRACK) | yes (plan 03-07): grav 1–100, 1 a detent, shown with no unit (the ruler carries the ms: the first gap is 2 000 / grav ms); bounce 1–95 %; count 1–16, the same value as page 1's KNOB 4; decay 0–100 %. The figure follows at once; each voice keeps its own values. rise and inverted are shown, not edited (PITCH, phase 4; phase 7) |
| a white key held (STEPS) + SELECT or KNOB 1 | the step's **time lock**, 1 ms per detent | yes: that step alone moves (every instrument on it, on the KIT); DRAG + lock is held to ±half a step, so the knob stops where the sound stops; 0 removes the lock; a 17th lock on a TRACK is refused ("full" for 1500 ms) |
| a white key held (STEPS) + KNOB 2 | the step's **chance**, 1 % per detent, 0–100 | yes: the dot's fill follows (full, half, hollow) |
| a white key held (STEPS) + KNOB 3–4 | nothing (blank labels) | yes; the same on TIME, both pages (a held step keeps KNOB 1–2 as its lock and chance) |

**SCENES** (plan 07-01). DRAG and JITTER (SELECT, KNOB 1–2 on the STAGE and on TIME, for the TRACK or the KIT's
focus instrument), PRESETS' cents and ALGORITHM's WEAR write the **nearest SCENE**: A while the morph is under 50 %,
B from 50 %. The big digits show that SCENE's own value; what sounds is the morph's mix of A and B (docs/SEQ.md
"SCENES"). At the ends (OP5, OP6, or the morph at 0 or 100) a turn moves what sounds one unit a detent, as before.

The encoders have no end stops, so there is no jump and no soft takeover. One detent is one unit (1 ms, 1 cent,
1 %). Acceleration comes later (phase 7).

## Buttons

| Button | Meaning | Now |
|---|---|---|
| HOME | STAGE; hold for help | yes (plan 03-06): back to the STAGE, page 1, from any other screen. On the STAGE, HOME turns its page, 1 ↔ 2 (plan 07-01: page 2 is the morph on KNOB 1). **Held 300 ms: help** (plan 07-05): bands 1-4 say what the screen's bands show, where HOME, ENV, LFO, EDIT, FX, SEQ, SAVE and REC go, and what SELECT, PRESETS, ALGORITHM and MASTER do, until the release. The tap acts at its release: **let go within 600 ms** (plan 07-08, M0-UI-02: a press of 300–600 ms went nowhere on the panel) it goes to the STAGE or turns its page, even if the help flashed up; held longer it is a peek and turns no page. A knob or encoder turned while HOME is held keeps the screen. HOME pressed while a LAYER holds is ignored; while HOME is held, other buttons and keys are ignored until let go, and the knobs and encoders keep working (docs/APP.md "Legends and help") |
| ENV | TIME of the focus TRACK | yes: opens page 1 (plan 03-06); ENV again turns the page, 1 ↔ 2: page 2 is the RICOCHET figure (plan 03-07). Lit while TIME is open; HOME, then ENV, opens page 1 again |
| LFO | PITCH of the focus TRACK | yes (plan 04-07): opens page 1 (the 12 pitch classes); LFO again turns the page, 1 ↔ 2 (page 2: the DRIFT figure); lit while PITCH is open; HOME back to the STAGE, ENV to TIME. **SEL + LFO** on PITCH: the focus TRACK back to its patch's pitch (own 0) |
| EDIT | SOUND of the focus TRACK | yes (plan 04-08): opens page 1 (FM: the algorithm; CLOUD: the filter and the oscillators); EDIT again turns the page, 1 ↔ 2 (page 2: the envelopes); lit while SOUND is open; HOME back to the STAGE, ENV to TIME, LFO to PITCH. **SEL + EDIT** on SOUND: the focus TRACK back to its factory patch (own 0); with focus TAPE it **erases the TAPE** (plan 06-01: it fades out, then empties; the next armed pass is a first pass). On KIT and TAPE the screen says `none` (TAPE: its four settings in the knob row) |
| FX | SIGNAL of the focus TRACK | yes (plan 05-05): a **tap** (let go within 600 ms with no key, button or turn meanwhile; plan 07-08, M0-UI-02: was 300 ms) opens page 1 (the residual and the PUMP curve); FX again turns the page, 1 ↔ 2 (page 2: the PUMP figure); lit while SIGNAL is open; HOME back to the STAGE, ENV / LFO / EDIT to their screens |
| GLO | SETUP | yes (plan 07-06, docs/APP.md "SETUP and the opening"): opens SETUP from any screen, lit while open; GLO again (or OCT−) goes back to the screen and page it came from. Rows: `clean` (on: the wear visual off, plan 05-06), `tempo` (as STAGE page 2 KNOB 2, tenths shown), `clock` (`auto`: an outside MIDI clock is followed, plan 07-04; `int`: F8 / FA / FB / FC / SPP ignored, counted), `midi` (`off`: nothing new goes out, the owed note-offs and Stop leave first; MIDI in still plays), `about` (the version, read only). SELECT moves the cursor (it wraps; the fifth row scrolls the list); KNOB 1 sets a toggle row by its direction (clockwise: `clean` on, `clock` `int`, `midi` on; counter-clockwise: the other; plan 07-08, M0-UI-03: a turn over several frames flipped `clean` on and back off), the tempo by 1 BPM a detent; OCT+ flips a toggle row once a press. A turn into the state the row already has changes nothing and writes nothing. A change is kept at the leave, written once stopped and settled (as the project's slot); a failed write is tried again at the next leave. HOME held on SETUP: its help; the LAYERS as on any screen |
| PLAY | start / stop the pattern | yes: from step 0; a stop lets the sounds ring out. **Following a MIDI clock** (plan 07-04, docs/MIDI.md "Clock in"): PLAY does nothing while F8 arrives (counted); STOP always stops and sets the clock aside until its next FA or FB (`ext` on the status band) |
| SEQ | toggles KEYS / STEPS | yes: lit in STEPS; the app boots in STEPS (the demo beat, TRACK 4's steps off: 06-02 M6) |
| REC | real-time recording | yes (plan 03-05): a **tap** (released within 300 ms, no key pressed meanwhile) arms or disarms, in either mode; armed: the red rec pictogram, REC lit. Recording writes only from KEYS while playing. **With focus TAPE** (plan 06-01) the tap arms or disarms the TAPE instead (never the notes): armed and playing, it records the worn bus from TRACK 4's next loop start; REC's light and the pictogram show the TAPE's arm while TAPE has the focus. A panic disarms it |
| SAVE | save; held = undo | yes (plan 07-02, docs/APP.md "Projects"): a **tap** (released within 300 ms, no key meanwhile) saves the project (pattern, SCENES A/B, morph, tempo; the TAPE's audio never) into the current slot, with the user TUNINGs; KNOB 1's column shows the slot over `saved` or `fail`. While playing the save waits (`wait`, SAVE blinks) and STOP writes it. Let go between 300 ms and 1 s with no key: nothing (plan 07-08, M0-UI-04: a slow tap undid the tempo). Held **1 s or more** with no key: KNOB 1's column says the slot over `undo` before the release, and the release does the **undo** of the last gesture (a key or REC meanwhile cancels it and takes the word back) (edits within 1 s of each other; a load and a SCENE pick are each one); again: redo. Nothing undone is written |
| SAVE held | LAYER: slots | yes (plan 07-02): white keys 1–8 are the slots, lit dim, the current one strong. **SAVE + white key k**: load slot k (at once, playing or not; an empty slot loads the boot pattern; `slot` over its number). **SAVE + REC + white key k**: save the project into slot k, which becomes current (a copy). Under the LAYER no key plays, presses a step, picks a focus or a type, and REC arms nothing. While a save waits, a load or another copy is refused (`busy`). A slot whose file is from a newer firmware or broken is `locked`: never loaded, never saved over. One LAYER at a time, as ARP's. **Legend** (plan 07-05): held 300 ms, bands 1-4 show `w1`..`w8` `load` (the current slot strong), or `copy` with REC |
| OCT− / OCT+ | octave, page in STEPS, back / confirm in SETUP | yes: in KEYS the octave of TRACKS 1–3, −2..+2 (KNOB 3's column shows it, unit "oct"); in STEPS the 16-step pages of the focus TRACK, up to its length, no wrap. On SETUP (plan 07-06): OCT− back, OCT+ changes the row (as one KNOB 1 detent); neither moves the octave or the page there |
| ARP held | LAYER: glitch gestures on TAPE | yes (plan 06-03): a hold of 300 ms or more, or ARP with a key, on every screen. White keys 1–8: 1 freeze, 2–6 repeat 1/4, 1/8, 1/16, 1/32, 1/64 (the last pressed still held of 1–6 wins), 7 reverse, 8 half speed (7 and 8 stack). Black keys do nothing. The 8 keys are lit dim, the held ones strong, ARP lit. No key plays, presses a step, picks a focus or a type; key-ups still go out. The release, keys held or not, returns to the flow. A tap does nothing. One LAYER at a time: ARP pressed while FX, REC or SEL is held is ignored until released, and so are FX and REC pressed while ARP holds. Intensity fixed at 127 until M0 (the key's pressure then). docs/TAPE.md "Glitch". **Legend** (plan 07-05): held 300 ms, bands 1-4 show `w1 freeze`, `w2 rep4` .. `w6 rep64`, `w7 rev`, `w8 half`, the held ones strong |
| REC held | LAYER: erase / silence | a hold of 300 ms or more, or REC with a key, does not arm. REC held + a white key (STEPS): clears that step's time lock, the step stays on; nothing is red. In KEYS the keys play nothing while REC is down. **REC held + OP1–OP4** (KEYS and STEPS, plan 07-01): mutes or unmutes that TRACK in the nearest SCENE. Nothing else changes: not the focus, not a step, not the arming. A muted TRACK goes silent over the mix's 5.8 ms ramp, keeps sequencing (its LANE dotted), keeps keying the PUMP, and a muted TAPE keeps recording. The status band's squares show the mutes in force. REC + OP5 / OP6: nothing. **Legend** (plan 07-05): held 300 ms, bands 1-4 show what acts: in KEYS `op1`..`op4 mute`; in STEPS `w1-16 clear` (only the steps inside the length lit), `op1`..`op4 mute`, `mono plain`, `last rico`. The key lights are then exactly those keys (a REC tap changes none) |
| FX held | LAYER: SIGNAL gestures | yes (plan 05-05): FX with a key, another button or a turn opens nothing at the release, and neither does a hold of 600 ms or more (plan 07-08; was 300 ms). FX held + white key 1: a manual PUMP hit (the key lit alone meanwhile), on every screen. No key plays, presses a step, picks a focus or a type while FX is down; key-ups still go out. **Legend** (plan 07-05): held 300 ms, `w1 hit` |
| SEL held | LAYER: focus and mute on the black keys, printed meaning on the encoders | focus on SELECT; SEL + OP1–OP4 (KEYS) picks the focus TRACK, no note. **Legend** (plan 07-05): held 300 ms, in KEYS `op1 kit` .. `op4 tape` (the focus strong); in STEPS the STEPS keys as they are (`w1-16 step`, `op5 a`, `op6 b`, the focus, `mono plain`, `last rico`); band 4 `select track`, `algo sound`. The key lights are then exactly those keys. A knob or encoder turned while SEL is held ends the legend until SEL is let go (its rows on SOUND, PITCH, SIGNAL are in bands 1-4) |

## Keys

**KEYS** mode (plan 03-05, `app/npiq/keys.c`) plays the focus TRACK through core/'s live-note queue
(docs/CORE.md, "Live notes"). Velocity is 100 until the device plan (pressure and velocity sensing, 03-07 [M0]).

| Focus | Keys |
|---|---|
| KIT | white keys 1–8: kick, snare, closed hat, open hat, clap, low tom, high tom, click (SEL + ALGORITHM's order). The other keys play nothing |
| TRACKS 1–3 | every key a note: key 1 is F3 (53) at octave 0, a semitone a key, OCT−/OCT+ ±12 (−2..+2). Stamped. FM (TRACK 1) sounds while the key is held (plan 04-03): its release is a key-up for the note and TRACK it started, whatever the octave or focus is by then, and goes out even with REC or SEL down. Leaving KEYS (SEQ) releases every note still held. CLOUD (TRACK 2) the same way since plan 04-06 |
| TAPE | slices (plan 06-02, docs/TAPE.md "Slices"): white key k (1–16) plays slice (k − 1) mod 8 of the loop (note 48 + it), as STEPS' step k. It plays at the next block start, at velocity 100, and plays on until the next slice or loop start. Black keys play nothing; OCT−/OCT+ are ignored; a release does nothing. Stamped: armed and playing, a slice becomes a TRACK 4 step with its note. **But** a REC tap with focus TAPE arms the TAPE, never the notes, so the notes must be armed on another focus first, and REC's light then shows the TAPE's arm (06-02-AUDIT M5; kept, Carlos at the 06-02 checkpoint). TRACK 4 boots with
no steps (M6 (a)), so a loop recorded plays unchopped until steps or keys chop it. An empty TAPE, a first pass or a stopped transport: nothing (counted) |

A note sounds at the start of the next audio block after the frame that read the key (the render takes the queue
there, before the sequencer's events; a KIT note at offset 0 of the block). A full queue (16) drops the note and
counts it; nothing waits. A key held across a SEQ change plays nothing.

**Real-time recording.** Armed (REC tap) and playing, every note the render took comes back as a stamp: the step it
was nearest to and its DEVIATION in samples, as the sequencer counts them. The app turns it into an edit
(`steps_record`), applied at the next handover: the step on (KIT: the instrument's bit added, the others kept; TRACKS
1–3: the note set, an overdub replaces it), and the time lock that puts the step where the note was heard (the
nearest the sequencer can play, ties to the smaller lock; on the grid, no lock). One lock a step: the last hit wins.
A 17th lock is refused (`full`), the step stays on. If the TRACK's length or divisor changed between the note and the
handover, the edit is refused (`rec_refused`). Stopped, or not armed, nothing is written.

**Latency** (simulator, measured): the keys are read every millisecond (`app_input_only`; a frame every 15.9 ms,
630 frames in 10 040 ms); a note then waits for the next block start, at most 256 frames (5.8 ms). Key to sound
≤ 6.8 ms in the simulator. On the FM-1 the main loop's period sets the first term: measured in 03-07 [M0].

**Key lights in KEYS**: a held key bright; the focus TRACK's playhead step (mod 16) mid on its white key while
playing; on the KIT white keys 1–8 dim; the rest off. REC is lit while armed.

**STEPS** mode (plan 03-04, `app/npiq/steps.c`) is step recording: the keyboard writes the pattern.

| Key | Meaning |
|---|---|
| white key 1–16 | the step of the page. It toggles **at the release**, for the focus TRACK (on the KIT, the focus instrument's bit), unless an encoder turned while it was held: a hold is a lock gesture |
| white key held | the held step: SELECT / KNOB 1 its time lock, KNOB 2 its chance (above). Only the first key held counts; a TRACK, page, mode or instrument change ends the hold with no toggle |
| OP1–OP4 | the focus TRACK (REC held: that TRACK's mute, above) |
| OP5 / OP6 | **SCENE A / B** (plan 07-01): the morph to 0 / 100 %, so A or B sounds whole; the status band shows the letter |
| MONO / the last black key (no legend) | the step type: plain, or **RICOCHET**. A step of the other type converts (stays on); the same type turns it off |
| PIT, GLO, POLY | nothing yet |

Rules: a step past the TRACK's length is ignored. A step that goes fully off loses its time lock (a TRACK has 16).
TRACKS 1–3 steps get note 60, velocity 100: sequenced and drawn, silent until phase 4. A fresh TAPE step on key k
gets note 48 + (k − 1) mod 8, so it plays slice (k − 1) mod 8 (plan 06-02); a step already on keeps its note. Keys pressed in one frame
are taken releases first, then presses, in key order. Every press is kept, in order, until the handover takes it
(32 at most; the LEDs and the LANE show it at once).

**Key lights in STEPS** (three levels): bright = the playhead's step on this page; mid (`plat_lights_mid`) = a step
that is on (KIT: the focus instrument plays it); dim (glow) = a beat guide on steps 1, 5, 9, 13; off past the
length. Black keys: the focus TRACK's OP and the entry type bright, the other three OPs and the other type dim.
HANDOFF 5.5.5 has the full map.

## Checked by

`app/npiq/tests/setup.txt`, `tempo.txt` / `tempo_cmd.txt` and `opening.txt` (plan 07-06, `tests/mutate_setup.py`), `app/npiq/tests/legend.txt`, `help.txt` and the LAYERS' self-check (`tests/gen_layers_check.py`, plan 07-05), `app/npiq/tests/controls.txt`, `steps.txt`, `keys.txt`, `time.txt` and `time2.txt`, run by `make test` (`make app-test`), with
`tests/check_app_sim.py controls`, `steps`, `keys`, `time` and `time2` checking the screenshots and the lights; the STEPS model alone
in `tests/test_steps.c`, KEYS and recording in `tests/test_keys.c` (200 recorded notes replayed on the engine
within 3 samples of where they were heard).
