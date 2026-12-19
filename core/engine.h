/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the engine's state. Exposed so the caller can place it in static memory (no allocation
 * anywhere in core/); its fields are core/'s business, not the caller's: the UI goes through npiq.h. */
#ifndef NPIQ_ENGINE_H
#define NPIQ_ENGINE_H

#include <stdint.h>
#include "voice/probe.h"
#include "voice/kit.h"
#include "seq/seq.h"
#include "voice/fm.h"
#include "voice/fm_patches.h"

/* Live notes (docs/CORE.md, "Live notes"): the UI queues them, the render takes them at a call start and plays them at
 * its offset 0, at most NPIQ_NOTE_PER_CALL a call and one per KIT voice (a later one waits for the next call, and so
 * does every note queued after it: take order = push order). Each taken note gets a stamp back. */
#define NPIQ_NOTE_QUEUE    16u
#define NPIQ_NOTE_PER_CALL 8u
typedef char npiq_note_queue_pow2[(NPIQ_NOTE_QUEUE & (NPIQ_NOTE_QUEUE - 1u)) == 0u ? 1 : -1];

#define NPIQ_RICO_K_NONE 0xFFu   /* rico_k: nothing sounded on the voice since the transport started */

typedef struct npiq_note {
    uint8_t track, inst, note, vel;   /* inst: KIT instrument 0..7 (0 on the other TRACKS); vel 1..127 */
    uint32_t id;                      /* the UI's own, given back in the stamp */
} npiq_note;

/* where a taken note fell: the TRACK's nearest step and the DEVIATION from its grid (npiq_seq_where), with what the
 * UI needs to make a lock of it without guessing (the length, divisor and half a step as played) */
typedef struct npiq_note_stamp {
    uint32_t id;
    uint8_t track, inst, note, playing;   /* playing 0: taken while stopped (pos and dev mean nothing) */
    uint8_t pos, len, div, pad;
    int32_t dev;                          /* samples, + late, -half <= dev <= +half */
    int32_t half;
} npiq_note_stamp;

/* the instrument render works in chunks of at most this many frames (any call size is split) */
#define NPIQ_ENGINE_CHUNK 256u

/* The most events one chunk can carry (docs/CORE.md, "Event bound"):
 * - steps: the shortest step (1/32 at 300 BPM, 48 ticks = 1102.9 samples) is longer than a chunk, and a step's
 *   events lie within +-half a step of its grid (DRAG, JITTER and locks are clamped there), so the events of one
 *   TRACK in a chunk come from at most 2 steps: 2 x 8 on the KIT, 2 on each other TRACK;
 * - bounces: a ball's gaps are >= NPIQ_RICO_MIN_GAP samples in Q7, >= NPIQ_RICO_MIN_GAP - 1 once rounded, and a
 *   voice has one ball (a hit ends it): (CHUNK - 1) / (MIN_GAP - 1) + 1 per voice, NPIQ_VOICES voices. */
#define NPIQ_ENGINE_STEPS_PER_CHUNK   2u
#define NPIQ_ENGINE_BOUNCES_PER_CHUNK ((NPIQ_ENGINE_CHUNK - 1u) / (NPIQ_RICO_MIN_GAP - 1u) + 1u)
#define NPIQ_ENGINE_EV_MAX (NPIQ_ENGINE_STEPS_PER_CHUNK * (NPIQ_KIT_INSTR + NPIQ_TRACKS - 1u) + \
                            NPIQ_VOICES * NPIQ_ENGINE_BOUNCES_PER_CHUNK + NPIQ_NOTE_PER_CALL)  /* 22 + 33 + 8 = 63 */
/* of which on the KIT (each a trigger and at most one cut of the KIT's render; make cost's bound): its steps and the
 * balls of its 8 voices */
#define NPIQ_ENGINE_KIT_EV_MAX (NPIQ_ENGINE_STEPS_PER_CHUNK * NPIQ_KIT_INSTR + \
                                NPIQ_KIT_INSTR * NPIQ_ENGINE_BOUNCES_PER_CHUNK + NPIQ_NOTE_PER_CALL)   /* 48 */
/* one KIT voice's events in a chunk: its 2 steps, its ball's 3 bounces and one live note (make cost's bound on each
 * voice's run; the open hat's also holds the closed hat's as chokes: twice this) */
#define NPIQ_ENGINE_VOICE_EV_MAX (NPIQ_ENGINE_STEPS_PER_CHUNK + NPIQ_ENGINE_BOUNCES_PER_CHUNK + 1u)         /* 6 */

/* the shortest step in samples >= a chunk: 48 ticks at NPIQ_BPM100_MAX (Fs x 60 x 100 / (bpm100 x 384) per tick) */
typedef char npiq_engine_step_fits[(48ull * 24000000ull * 6000ull) / (544ull * NPIQ_BPM100_MAX * 384ull)
                                   >= NPIQ_ENGINE_CHUNK ? 1 : -1];

enum npiq_mode { NPIQ_MODE_PROBE, NPIQ_MODE_INSTRUMENT };

/* The FM TRACK (plan 04-03, docs/CORE.md "FM TRACK"). Voices in the pool: 2, provisional until the M0 calibration
 * (Carlos, 2026-12-18; the FM costs more than its line, NPIQ_CYC_FM). */
#define NPIQ_TRACK_FM 1u
#define NPIQ_ENGINE_FM_VOICES 2u
/* A note's gate off waits in a table of this many (one entry a sounding sequenced note). Proof that 3 suffice: a
 * step's note sounds from at least its grid - half a step to at most its grid + half a step + its gate (one step,
 * rounded up by under 2 samples), so it is pending in a window of about two steps; grid points are about a step
 * apart, so at most 3 steps' notes overlap any instant. One spare; a full table releases the newest note at once
 * (fm_offs_forced). */
#define NPIQ_ENGINE_FM_PENDING 4u
/* FM events a chunk from the sequencer: its 2 steps and its ball's bounces (as NPIQ_ENGINE_VOICE_EV_MAX) */
#define NPIQ_ENGINE_FM_SEQ_MAX (NPIQ_ENGINE_STEPS_PER_CHUNK + NPIQ_ENGINE_BOUNCES_PER_CHUNK)
/* live FM notes (on and off) a call: what is left of NPIQ_FM_EV_MAX after the sequencer's events and the pending
 * offs, so one npiq_fm_render call a chunk always holds every event at its own sample (no carry, nothing late); a
 * live note past it waits for the next call, as a KIT note on a busy voice does */
#define NPIQ_ENGINE_FM_LIVE_MAX (NPIQ_FM_EV_MAX - NPIQ_ENGINE_FM_SEQ_MAX - NPIQ_ENGINE_FM_PENDING)
typedef char npiq_engine_fm_live_fits[NPIQ_ENGINE_FM_LIVE_MAX >= 1u &&
                                      NPIQ_ENGINE_FM_LIVE_MAX <= NPIQ_FM_EV_MAX ? 1 : -1];
typedef char npiq_engine_fm_chunk_fits[NPIQ_ENGINE_CHUNK <= 65535u ? 1 : -1];   /* npiq_fm_event.offset */

/* the playhead word of a TRACK while stopped (or before its first step) */
#define NPIQ_PLAYHEAD_NONE 0xFFu

typedef struct npiq_engine {
    npiq_probe probe;
    uint32_t mode;                 /* enum npiq_mode, set at init */
    uint32_t seed;                 /* the KIT's noise seed, reapplied at each start */
    npiq_seq seq;
    npiq_kit kit;
    npiq_pattern pat[2];           /* pat[live] is the render's; the other is the UI's (docs/CORE.md) */
    npiq_event ev[NPIQ_ENGINE_EV_MAX];
    float mix[2u * NPIQ_ENGINE_CHUNK];   /* a chunk's KIT sound; zeroed as it is put out */
    /* the FM TRACK (plan 04-03): the render's own */
    npiq_fm fm;
    float fm_out[NPIQ_ENGINE_CHUNK];        /* a chunk of the FM pool's (mono) sound, added into mix */
    npiq_fm_event fm_ev[NPIQ_FM_EV_MAX];    /* a chunk's FM events, in offset order */
    npiq_fm_event fm_live[NPIQ_ENGINE_FM_LIVE_MAX];   /* this call's live FM notes, at the first chunk's offset 0 */
    uint32_t fm_nlive;
    uint32_t fm_nev;                        /* the last chunk's count in fm_ev (tests read the list) */
    uint32_t off_left[NPIQ_ENGINE_FM_PENDING];   /* samples until each pending gate off (from the chunk's start) */
    uint8_t off_note[NPIQ_ENGINE_FM_PENDING];
    uint32_t n_off;
    uint32_t live_own[4];                   /* the FM notes a key holds (bit = note): a key-up releases only these.
                                             * The sequencer holds a note while its gate is pending (off_note) */
    uint32_t fm_patch;                      /* the factory patch the pool plays */

    /* written by the UI only, read by the render at a block start */
    volatile uint32_t published;   /* publishes so far */
    volatile uint32_t play_req;    /* the wanted transport state: 0 stopped, 1 playing (a level, not an edge) */
    volatile uint32_t panic_req;   /* panics asked for so far (npiq_panic) */
    volatile uint32_t fm_patch_req;   /* the FM TRACK's factory patch (enum npiq_fm_factory), taken at a block start */
    /* written by the render only, read by the UI */
    volatile uint32_t ack;         /* the last publish taken */
    volatile uint32_t panic_ack;   /* the last panic taken */
    volatile uint32_t live;        /* which pattern the render reads */
    volatile uint32_t playing;
    volatile uint32_t playhead[NPIQ_TRACKS];   /* the step each TRACK last played, or NPIQ_PLAYHEAD_NONE */
    volatile uint32_t events;      /* events emitted since init (every TRACK, bounces included) */
    volatile uint32_t kit_hits;    /* KIT hits (steps and bounces) since init */
    volatile uint32_t inst_hits[NPIQ_KIT_INSTR];   /* the same, per instrument (plan 03-06) */
    volatile int32_t kit_dev;      /* the last KIT hit's DEVIATION, samples (+ late) */
    volatile int32_t inst_dev[NPIQ_KIT_INSTR];   /* each KIT instrument's last DEVIATION, samples */
    volatile uint8_t rico_k[NPIQ_VOICES + 1u];  /* each voice's last sound: 0 its hit, k its RICOCHET bounce k;
                                              NPIQ_RICO_K_NONE since init or the transport's start (plan 03-07). The
                                              extra byte (in what was padding) takes the masked index's one value
                                              past the voices, so a corrupt track can never write outside */
    /* the UI's own */
    uint32_t edit_pending;         /* published, and not yet brought up to date by npiq_edit_sync */
    uint32_t note_full;            /* pushes refused: the queue was full */

    /* live notes: two single-producer single-consumer rings (indices wrap freely; entry before index, NPIQ_BARRIER) */
    npiq_note note_q[NPIQ_NOTE_QUEUE];
    volatile uint32_t note_head;   /* written by the UI only */
    volatile uint32_t note_tail;   /* written by the render only */
    npiq_note_stamp stamp_q[NPIQ_NOTE_QUEUE];
    volatile uint32_t stamp_head;  /* written by the render only */
    volatile uint32_t stamp_tail;  /* written by the UI only */
    volatile uint32_t stamp_lost;  /* stamps the render could not hand back (the ring full): their notes still sound */
    volatile uint32_t live_hits;   /* live KIT notes played since init */
    volatile uint32_t fm_notes;    /* FM note-ons given to the pool since init (sequencer and live) */
    volatile uint32_t fm_offs_forced;   /* gate offs applied at once: the pending table was full (should stay 0) */
    volatile uint32_t fm_dropped;  /* FM events past NPIQ_FM_EV_MAX in a chunk (only after a tempo jump; should
                                    * stay 0) */
    /* the render's own: how many live KIT hits this call's first chunk carries (in ev[0..nlive), before the
     * sequencer's events) */
    uint32_t nlive;
} npiq_engine;

#endif
