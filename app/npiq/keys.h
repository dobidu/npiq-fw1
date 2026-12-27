/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - KEYS mode and real-time recording (plan 03-05, HANDOFF 5.5.5, docs/APP.md "KEYS").
 *
 * In KEYS the keys play the focus TRACK through core/'s live-note queue: on the KIT, white keys 1-8 are the 8
 * instruments (SEL + ALGORITHM's order), the other keys nothing; on TRACKS 1-3 every key is a note, F3 (53) at
 * octave 0, OCT-/OCT+ -2..+2 octaves. Velocity 100 until the device plan (D-vel). On TRACKS 1-3 a key's release is
 * a key-up (velocity 0) for the note and TRACK it started, whatever the octave or focus is by then (plan 04-03: the
 * FM TRACK holds its notes until then). SEL held + OP1-OP4 picks the focus
 * TRACK (no note). A tap on REC (released within KEYS_REC_TAP_MS, no key pressed meanwhile) arms or disarms
 * recording; a longer hold, or one with a key, is the REC LAYER. While REC is down the keys play nothing.
 *
 * Recording: while armed, each stamp the render hands back for a note taken while playing becomes a steps_record
 * edit (steps.h): the nearest step, on, with the time lock that puts it where it was heard.
 *
 * No platform call, no allocation, no string: tests/test_keys.c runs it on the host. */
#ifndef NPIQ_APP_KEYS_H
#define NPIQ_APP_KEYS_H

#include <stdint.h>
#include "../../core/npiq.h"
#include "steps.h"

#define KEYS_REC_TAP_MS 300u
#define KEYS_NOTE_BASE  53u       /* F3: key 0 at octave 0 */
#define KEYS_OCT_MIN    (-2)
#define KEYS_OCT_MAX    2
#define KEYS_VEL        100u
#define KEYS_KIT_KEYS   8u        /* white keys 1-8 */
#define KEYS_TAPE_BASE  48u       /* TAPE (plan 06-02): white key k (1-16) plays slice (k - 1) mod 8, note 48 + it */

typedef struct keys_state {
    int8_t octave;           /* -2..+2 */
    uint8_t armed;           /* recording armed */
    uint8_t rec_down, rec_used;
    uint8_t fx_down;         /* FX held (plan 05-05): its LAYER, no key plays */
    uint32_t rec_t0;         /* when REC went down, ms */
    uint32_t keys;           /* the keys as last seen (edges) */
    uint32_t next_id;        /* the id of the next note pushed */
    uint32_t sounding;       /* keys whose note-on went out on TRACKS 1-3 and whose key-up has not */
    uint8_t note_of[32], trk_of[32];   /* each sounding key's note and TRACK */
    uint32_t pushed, stamps, recorded_ops, not_recorded;   /* counters (app_expect) */
    uint32_t released;       /* key-ups put out */
    uint8_t mute_req;        /* SCENES (plan 07-01): REC held + OP1-OP4, a bit per TRACK to toggle; the app takes and
                              * clears it */
} keys_state;

void keys_init(keys_state *k);

/* REC each frame: down (0/1), now in ms, the keys held. Returns 1 when this call toggled recording (a tap). */
int keys_rec(keys_state *k, int rec_down, uint32_t now_ms, uint32_t keys);

/* the keys each frame, in KEYS mode, into out (at most max; returns how many): first a key-up for each sounding key
 * no longer held (always, REC and SEL down included; one that does not fit goes out at the next call), then the new
 * presses, in key order, as notes for the focus TRACK. With sel_held, OP1-OP4 set *focus instead (no note). While REC
 * is down: no new note (the LAYER); OP1-OP4 then ask for a mute toggle (mute_req, plan 07-01). Every call updates the edges, so the first frame after a mode change plays nothing
 * still held. */
uint32_t keys_press(keys_state *k, uint32_t keys, int sel_held, uint8_t *focus, npiq_note *out, uint32_t max);

/* a key-up for every sounding key (leaving KEYS: nothing is left held), at most max; returns how many */
/* the next note id (31 bits, wraps; plan 07-03): the keys' and MIDI in's (which adds NPIQ_MIDI_ID_EXT) */
uint32_t keys_id(keys_state *k);
uint32_t keys_release(keys_state *k, npiq_note *out, uint32_t max);

/* forget the keys held (switching to STEPS and back: nothing held then sounds) */
void keys_sync(keys_state *k, uint32_t keys);

/* OCT-/OCT+ in KEYS: the octave, clamped; returns 1 if it changed */
int keys_octave(keys_state *k, int d);

/* a stamp from npiq_note_taken: armed and taken while playing -> steps_record (returns 1 if queued) */
int keys_stamp(keys_state *k, steps_state *st, const npiq_note_stamp *s);

/* the key lights in KEYS, key bitmasks: a held key bright; the focus TRACK's playhead step (mod 16) mid on its white
 * key while playing (ph != NPIQ_PLAYHEAD_NONE); on the KIT white keys 1-8 dim; the rest off */
void keys_leds(const keys_state *k, uint32_t held, uint32_t focus, uint32_t ph, uint32_t *bright, uint32_t *mid,
               uint32_t *dim);

#endif
