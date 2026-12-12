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
    uint8_t bounce;        /* 0: the step's hit; k: RICOCHET bounce k (NPIQ_BOUNCE_THROW only inside the queue) */
    int16_t cents;         /* pitch offset (RICOCHET rise), cents */
    int32_t dev;           /* the DEVIATION applied to the hit, in samples (+ late); a bounce carries its hit's */
} npiq_event;              /* 16 bytes: a larger struct copy becomes a memcpy call on the target (no libc) */

/* in the step queue, a hit that throws a RICOCHET ball; it is emitted with bounce 0 */
#define NPIQ_BOUNCE_THROW 0xFFu

/* voices for RICOCHET: one ball each. The KIT's 8 instruments, then TRACKS 1..3 */
#define NPIQ_VOICES (NPIQ_KIT_INSTR + NPIQ_TRACKS - 1u)

/* a ball in flight: all its gaps are computed when its hit is emitted (Q7 samples, in playing order) */
typedef struct npiq_ball {
    uint32_t gap[NPIQ_RICO_COUNT_MAX];
    uint32_t t0;           /* the hit's absolute sample */
    uint32_t cum;          /* Q7 samples from t0 to the next bounce */
    uint32_t next;         /* the next bounce's absolute sample */
    uint32_t vel8;         /* the last velocity, Q8 (<= 127 x 256) */
    uint32_t keep16;       /* the share kept per bounce, Q16: round((100 - decay) % x 65536) */
    uint8_t k, n;          /* the next bounce (1..n); k > n: at rest */
    uint8_t track, inst, note, step;
    int16_t rise;
    int32_t dev;
} npiq_ball;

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
    npiq_rico kit_rico[NPIQ_KIT_INSTR];   /* RICOCHET per KIT instrument */
    npiq_ball ball[NPIQ_VOICES];
    uint16_t balls_on;     /* bit v: ball[v] has bounces left */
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

/* RICOCHET settings for a voice (TRACK, and the instrument on the KIT), clamped to their ranges (pattern.h).
 * Returns 0, or -1 for a bad TRACK or instrument. Written from outside the render: between blocks (RT-01). */
int npiq_seq_rico_set(npiq_seq *s, uint32_t track, uint32_t inst, const npiq_rico *r);

/* The quantized values the sequencer uses, for tests and the UI: the first gap in Q7 samples, r in Q8. */
uint32_t npiq_rico_first_gap_q7(uint32_t grav);
uint32_t npiq_rico_r_q8(uint32_t bounce);
#define NPIQ_RICO_MIN_GAP 88u     /* 2 ms in samples (88.2): a shorter gap means the ball is at rest */

/* Run n samples (any n): the events that fall inside them, in time order (ties: TRACK order, then the order they
 * were scheduled in), into out (at most
 * max; more are counted in dropped). Returns how many. */
uint32_t npiq_seq_block(npiq_seq *s, uint32_t n, npiq_event *out, uint32_t max);

/* Helpers, exposed for tests and the UI. */
uint32_t npiq_seq_ticks_per_step(uint32_t div);
int32_t npiq_seq_ms10_to_samples(int32_t ms10);

#endif
