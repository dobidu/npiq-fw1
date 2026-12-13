/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the engine's state. Exposed so the caller can place it in static memory (no allocation
 * anywhere in core/); its fields are core/'s business, not the caller's: the UI goes through npiq.h. */
#ifndef NPIQ_ENGINE_H
#define NPIQ_ENGINE_H

#include <stdint.h>
#include "voice/probe.h"
#include "voice/kit.h"
#include "seq/seq.h"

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
                            NPIQ_VOICES * NPIQ_ENGINE_BOUNCES_PER_CHUNK)                       /* 22 + 33 = 55 */
/* of which on the KIT (each a trigger and at most one cut of the KIT's render; make cost's bound): its steps and the
 * balls of its 8 voices */
#define NPIQ_ENGINE_KIT_EV_MAX (NPIQ_ENGINE_STEPS_PER_CHUNK * NPIQ_KIT_INSTR + \
                                NPIQ_KIT_INSTR * NPIQ_ENGINE_BOUNCES_PER_CHUNK)                /* 16 + 24 = 40 */
/* one KIT voice's events in a chunk: its 2 steps and its ball's 3 bounces (make cost's bound on each voice's run; the
 * open hat's also holds the closed hat's as chokes: twice this) */
#define NPIQ_ENGINE_VOICE_EV_MAX (NPIQ_ENGINE_STEPS_PER_CHUNK + NPIQ_ENGINE_BOUNCES_PER_CHUNK)              /* 5 */

/* the shortest step in samples >= a chunk: 48 ticks at NPIQ_BPM100_MAX (Fs x 60 x 100 / (bpm100 x 384) per tick) */
typedef char npiq_engine_step_fits[(48ull * 24000000ull * 6000ull) / (544ull * NPIQ_BPM100_MAX * 384ull)
                                   >= NPIQ_ENGINE_CHUNK ? 1 : -1];

enum npiq_mode { NPIQ_MODE_PROBE, NPIQ_MODE_INSTRUMENT };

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

    /* written by the UI only, read by the render at a block start */
    volatile uint32_t published;   /* publishes so far */
    volatile uint32_t play_req;    /* the wanted transport state: 0 stopped, 1 playing (a level, not an edge) */
    volatile uint32_t panic_req;   /* panics asked for so far (npiq_panic) */
    /* written by the render only, read by the UI */
    volatile uint32_t ack;         /* the last publish taken */
    volatile uint32_t panic_ack;   /* the last panic taken */
    volatile uint32_t live;        /* which pattern the render reads */
    volatile uint32_t playing;
    volatile uint32_t playhead[NPIQ_TRACKS];   /* the step each TRACK last played, or NPIQ_PLAYHEAD_NONE */
    volatile uint32_t events;      /* events emitted since init (every TRACK, bounces included) */
    volatile uint32_t kit_hits;    /* KIT hits (steps and bounces) since init */
    volatile int32_t kit_dev;      /* the last KIT hit's DEVIATION, samples (+ late) */
    volatile int32_t inst_dev[NPIQ_KIT_INSTR];   /* each KIT instrument's last DEVIATION, samples */
    /* the UI's own */
    uint32_t edit_pending;         /* published, and not yet brought up to date by npiq_edit_sync */
} npiq_engine;

#endif
