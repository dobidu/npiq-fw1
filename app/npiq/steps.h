/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - STEPS mode: the keyboard writes the pattern (plan 03-04, HANDOFF 5.5.5, docs/APP.md "STEPS").
 *
 * The 16 white keys are the 16 steps of a page of the focus TRACK; OCT-/OCT+ turn the page; the black keys pick the
 * focus TRACK (OP1-OP4) and the step type (MONO, the unlabelled last key = RICOCHET). A white key toggles its step at
 * the release, unless an encoder turned while it was held: holding a step and turning SELECT/KNOB 1 writes its time
 * lock, KNOB 2 its chance. REC held + a white key clears the step's time lock.
 *
 * Nothing here writes the pattern but steps_apply, which the app calls between npiq_edit_begin and npiq_edit_publish
 * (the render may be reading the other buffer). Every edit waits in a bounded queue until then, in order: none is
 * lost while a publish is PENDING or STALE. No platform call, no allocation, no string: tests/test_steps.c runs it on
 * the host. */
#ifndef NPIQ_APP_STEPS_H
#define NPIQ_APP_STEPS_H

#include <stdint.h>
#include "../../core/seq/seq.h"

/* key k by colour, left to right: a copy of fm1-base's PLAT_WHITE_KEYS / PLAT_BLACK_KEYS (plat.h), so this file needs
 * no platform header; app.c checks at compile time that they are equal */
#define STEPS_WHITE_KEYS {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26}
#define STEPS_BLACK_KEYS {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25}

/* the black keys' printed legends, left to right in groups 3-2-3-2-1 (HANDOFF, panel): OP1 OP2 OP3 · OP4 OP5 ·
 * OP6 PIT GLO · MONO POLY · (none). The last one has no legend: here it is RICOCHET */
enum steps_black { STEPS_B_OP1, STEPS_B_OP2, STEPS_B_OP3, STEPS_B_OP4, STEPS_B_OP5, STEPS_B_OP6, STEPS_B_PIT,
                   STEPS_B_GLO, STEPS_B_MONO, STEPS_B_POLY, STEPS_B_RICO, STEPS_BLACK };

enum steps_mode { STEPS_MODE_KEYS, STEPS_MODE_STEPS };
enum steps_type { STEPS_TYPE_MONO, STEPS_TYPE_RICO };
enum steps_knob { STEPS_KNOB_LOCK, STEPS_KNOB_CHANCE };
enum steps_op_kind { STEPS_OP_TOGGLE, STEPS_OP_LOCK_ADD, STEPS_OP_LOCK_CLEAR, STEPS_OP_CHANCE_ADD, STEPS_OP_RECORD };

#define STEPS_QUEUE     32u       /* edits waiting for the handover; a 33rd is refused (counted), never overwrites */
#define STEPS_PAGE      16u
#define STEPS_NOTE      60u       /* TRACKS 1-3: the note and velocity a step gets (phase 4 adds the rest) */
#define STEPS_TAPE_NOTE 48u       /* TAPE (plan 06-02): a fresh step on key k of the page plays slice (k - 1) mod 8:
                                   * note 48 + step mod 8 (the TAPE reads the note mod 8) */
#define STEPS_VEL       100u
#define STEPS_LOCK_NONE (-32768)

typedef struct steps_op {
    uint8_t kind;          /* enum steps_op_kind */
    uint8_t track, step;
    uint8_t inst;          /* the KIT's focus instrument when queued (toggle: its bit; lock: its DRAG counts); record:
                            * the instrument played */
    uint8_t type;          /* enum steps_type (toggle) */
    uint8_t note;          /* record, TRACKS 1-3: the note played */
    uint8_t len, div;      /* record: the TRACK's length and divisor when the note was taken (the stamp's) */
    int16_t value;         /* lock: detents (1 ms each); chance: detents (1 % each) */
    int16_t pad;
    int32_t dev;           /* record: where the note was heard, samples from the step's grid (+ late) */
    int32_t half;          /* record: half a step in samples when it was taken */
} steps_op;

typedef struct steps_state {
    uint8_t mode;          /* enum steps_mode */
    uint8_t page;          /* the focus TRACK's edit page */
    uint8_t inst;          /* the KIT's focus instrument, 0..7 */
    uint8_t type;          /* enum steps_type: the entry type */
    int8_t held;           /* the held white key 0..15, -1 none */
    uint8_t held_used;     /* an encoder turned while it was held: no toggle at the release */
    uint8_t held_track, held_step;
    uint8_t fx_down;       /* FX held (plan 05-05): its LAYER, no key presses a step, picks a focus or a type */
    uint8_t scene_req;     /* SCENES (plan 07-01): OP5 / OP6 pressed: 1 A, 2 B (the last wins); 0 none. The app
                            * takes and clears it */
    uint8_t mute_req;      /* REC held + OP1-OP4: a bit per TRACK to toggle (pressed twice: toggled back); the app
                            * takes and clears it. Neither changes the focus, a step or the arming */
    uint32_t keys;         /* the keys as last seen (edges) */
    steps_op q[STEPS_QUEUE];
    uint8_t head, count;
    uint32_t refused;      /* edits refused: the queue was full */
    uint32_t full;         /* time locks refused by steps_apply: the TRACK had NPIQ_LOCKS_MAX (the app shows "full") */
    uint32_t rec_refused;  /* recorded notes refused by steps_apply: the TRACK's length or divisor changed since the
                            * note was taken, or its step is past the length */
    uint32_t recorded;     /* recorded notes applied */
} steps_state;

/* boot: STEPS, page 0, kick, MONO, nothing held (decision D-boot) */
void steps_init(steps_state *st);

/* the keys this frame (plat_keys: bit k = key k). Edges are taken releases first, then presses, each in key order.
 * In STEPS: OP1-OP4 set *focus (ending a hold; REC held: they ask for a mute toggle instead, mute_req), OP5 / OP6
 * pick SCENE A / B (scene_req; REC held: nothing), MONO / the last black key set the entry type, a white key holds its
 * step (the first one only; REC held: it queues a lock clear instead) and toggles it at its release. len[t] is TRACK
 * t's length as the app shows it. Returns 1 if anything the screen or the lights show changed. */
int steps_keys(steps_state *st, uint32_t keys, int rec_held, uint8_t *focus, const uint8_t len[NPIQ_TRACKS]);

/* end a hold with no toggle (focus, page, mode or instrument changes) */
void steps_cancel_hold(steps_state *st);

/* SEQ: STEPS <-> KEYS (ends a hold) */
void steps_toggle_mode(steps_state *st);

/* OCT-/OCT+: d pages, held within 0 .. ceil(len / 16) - 1 (no wrap); a change ends a hold. Returns 1 if it moved */
int steps_page(steps_state *st, int d, uint32_t len);

/* the page back inside a TRACK of length len (a focus change or a length cut): the last page if past the end */
void steps_fit(steps_state *st, uint32_t len);

/* the KIT's focus instrument, e detents (0..7, held; ends a hold) */
void steps_inst(steps_state *st, int e);

/* an encoder turned e detents while a white key is held. Any turn marks the hold used (no toggle at release). If the
 * held step is on in view (with the queued edits: steps_preview), knob LOCK / CHANCE queue the edit and it returns 1;
 * else 0, and the knob keeps its STAGE meaning. Not held: 0. */
int steps_turn(steps_state *st, const npiq_pattern *view, int knob, int e);

/* a held step that can take a lock: STEPS, a key held, its step on in p (the KIT: the focus instrument's bit) */
int steps_held_on(const steps_state *st, const npiq_pattern *p);

/* is step s of TRACK t on, as the LEDs show it: the KIT: instrument inst's bit; else on */
int steps_step_on(const npiq_pattern *p, uint32_t t, uint32_t s, uint32_t inst);

/* real-time recording (plan 03-05): queue a recorded note for TRACK t: step pos, instrument inst (KIT) or note (TRACKS
 * 1-3), heard dev samples from the step's grid, with the length, divisor and half step as played. 0: refused (the
 * queue full, counted in refused). Applied by steps_apply:
 *   - refused (rec_refused) if the TRACK's length or divisor is not len/div any more, or pos >= len;
 *   - the step on: the KIT adds inst's bit and keeps the others and the flags; TRACKS 1-3 set the note (an overdub
 *     replaces it); a step that was off starts clean (velocity 100, chance 100 %, no condition, MONO);
 *   - its time lock: the lock10 in the reach (as LOCK_ADD's, with half) for which clamp(drag + samples(lock10),
 *     +-half) is closest to dev (drag: the TRACK's + the instrument's DRAG, as the sequencer holds it); ties to the
 *     smaller |lock10|; 0 removes the lock (an on-grid note just snaps). One lock a step: the last hit wins. A 17th
 *     lock is refused (full); the step stays on.
 * steps_record_lock10 is that lock, for tests. */
int steps_record(steps_state *st, uint32_t t, uint32_t pos, uint32_t inst, uint32_t note, uint32_t len, uint32_t div,
                 int32_t dev, int32_t half);
int32_t steps_record_lock10(const npiq_pattern *p, uint32_t t, uint32_t inst, int32_t dev, int32_t half);

/* apply the queued edits to w, in order, and empty the queue. Called between npiq_edit_begin and npiq_edit_publish.
 * Toggle (step < length only):
 *   - its bit (KIT) / the step (others) off: on, with the entry type's flag; a step that was off starts clean
 *     (velocity 100, chance 100 %, no condition; TRACKS 1-3: note 60);
 *   - on, with the other type's flag: the flag changes, the step stays on;
 *   - on, the same type: off. A step left fully off (KIT: mask 0) loses its time lock (D-lockoff).
 * Lock (step on only): the effective lock + 1 ms a detent, held within [-half - drag, half - drag] (half a step at
 * the TRACK's div and bpm100; drag = the TRACK's DRAG, + the instrument's on the KIT, itself held within half a
 * step): the reach where the sequencer's sum stops (core/seq dev_of). 0 removes the lock. A 17th is refused, counted
 * in full. Lock clear: the time lock only. Chance (step on only): 0..100 %, 1 % a detent.
 * Returns how many edits it applied. */
uint32_t steps_apply(steps_state *st, npiq_pattern *w, uint32_t bpm100);

/* out = view with the queued edits applied (the queue stays): what the LEDs and the LANE show at once */
void steps_preview(const steps_state *st, const npiq_pattern *view, npiq_pattern *out, uint32_t bpm100);

/* the time lock of step s, tenths of ms, as stored (STEPS_LOCK_NONE: none) */
int32_t steps_lock10(const npiq_pattern *p, uint32_t t, uint32_t s);

/* the time lock the sequencer applies to step s (for instrument inst on the KIT): the planned DEVIATION less the
 * DRAG part, tenths of ms; 0 without a lock. What KNOB 1 shows while a step is held */
int32_t steps_effective_lock10(const npiq_pattern *p, uint32_t t, uint32_t inst, uint32_t s, uint32_t bpm100);

/* the key lights in STEPS for TRACK t of pattern p (playhead ph: the render's, NPIQ_PLAYHEAD_NONE stopped), as key
 * bitmasks (bit k = key k): white key i bright = the playhead's step on this page, else mid = its step on (the KIT:
 * the focus instrument plays it), else dim = a beat guide (i = 0, 4, 8, 12); keys past the length off. Black: OP1-OP4
 * bright for the focus TRACK, dim the others; MONO / RICO bright for the entry type, dim the other; the rest off.
 * KEYS: all off. */
void steps_leds(const steps_state *st, const npiq_pattern *p, uint32_t t, uint32_t ph, uint32_t *bright, uint32_t *mid,
                uint32_t *dim);

/* the same as 16-bit masks over the white keys (bit i = white key i), for the host checks */
uint32_t steps_white_mask(uint32_t keys);

#endif
