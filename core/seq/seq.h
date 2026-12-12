/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the sequencer: TIME DEVIATION, events at exact samples (HANDOFF 5.2, docs/SEQ.md).
 *
 * Each block, every TRACK's coming steps are scheduled as soon as their earliest possible time (the grid less half a
 * step) falls inside the block; each gets its offset (DRAG, JITTER, time lock: in all, within half a step) and its
 * play decision (probability, condition, fill), and waits in a small queue until its sample comes. Every random
 * choice is a hash of (seed, TRACK, step, loop): the events never depend on how the time is cut into blocks. */
#ifndef NPIQ_SEQ_H
#define NPIQ_SEQ_H

#include <stdint.h>
#include "pattern.h"
#include "../clock/clock.h"

#define NPIQ_SEQ_QUEUE   32u      /* events waiting per TRACK (a KIT step makes up to 8) */
#define NPIQ_SEQ_CHUNK   1024u    /* samples scheduled at once (keeps the lookahead within the clock's bound) */

typedef struct npiq_event {
    uint32_t offset;       /* sample within the block passed to npiq_seq_block */
    uint8_t track, inst, note, vel;   /* inst: KIT instrument 0..7; 0 on the other TRACKS */
    uint8_t step;          /* the pattern step it came from */
    int32_t dev;           /* the DEVIATION applied, in samples (+ late) */
} npiq_event;

typedef struct npiq_track_run {
    uint32_t next_grid;    /* tick of the next step to schedule */
    uint32_t steps_done;   /* steps scheduled since the start */
    uint8_t pos;           /* the next step's position in the pattern */
    uint32_t loop;         /* the next step's loop number */
    npiq_event q[NPIQ_SEQ_QUEUE];   /* a ring in time order (ties: scheduling order); offset = absolute sample */
    uint8_t head, nq;
    uint32_t last[NPIQ_KIT_INSTR];  /* each instrument's last scheduled sample (absolute): keeps its order */
} npiq_track_run;

typedef struct npiq_seq {
    npiq_clock clock;
    npiq_track_cfg trk[NPIQ_TRACKS];
    int16_t kit_drag10[NPIQ_KIT_INSTR];   /* DRAG per KIT instrument, added to the KIT's */
    npiq_track_run run[NPIQ_TRACKS];
    uint32_t bpm_pending;  /* written by the UI (one word), taken at the next block */
    uint8_t fill;
    uint32_t dropped;      /* events refused: a full queue (should stay 0) */
    uint32_t late;         /* events that would have fallen before now (only at the start or after a jump) */
} npiq_seq;

void npiq_seq_init(npiq_seq *s, uint32_t bpm100);

/* One word, safe to write from outside the render; applied at the next block. */
void npiq_seq_set_bpm(npiq_seq *s, uint32_t bpm100);

/* Store a param-lock; returns 0, or -1 if the TRACK already has NPIQ_LOCKS_MAX (nothing is overwritten). A lock
 * on the same step and parameter is replaced. */
int npiq_seq_lock_set(npiq_seq *s, uint32_t track, uint32_t step, uint32_t param, int32_t value);
void npiq_seq_lock_clear(npiq_seq *s, uint32_t track, uint32_t step, uint32_t param);

/* Run n samples (any n): the events that fall inside them, in time order (ties: TRACK order, then the order they
 * were scheduled in), into out (at most
 * max; more are counted in dropped). Returns how many. */
uint32_t npiq_seq_block(npiq_seq *s, uint32_t n, npiq_event *out, uint32_t max);

/* Helpers, exposed for tests and the UI. */
uint32_t npiq_seq_ticks_per_step(uint32_t div);
int32_t npiq_seq_ms10_to_samples(int32_t ms10);

#endif
