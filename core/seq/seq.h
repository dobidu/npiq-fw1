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
    const npiq_pattern *pat;   /* read at each block; swapped between blocks only (docs/CORE.md) */
    npiq_ball ball[NPIQ_VOICES];
    uint16_t balls_on;     /* bit v: ball[v] has bounces left */
    npiq_track_run run[NPIQ_TRACKS];
    volatile uint32_t bpm_pending;   /* written by the UI (one word), read once a block; a start sets it clamped */
    uint8_t fill;
    uint8_t tape_flags;    /* NPIQ_SEQ_TAPE_* (plan 06-01; in what was padding) */
    uint32_t dropped;      /* events refused: a full queue (should stay 0) */
    uint32_t late;         /* events that would have fallen before now (only at the start or after a jump) */
    /* TRACK 4's loop start (plan 06-01, docs/TAPE.md): the TAPE's loop clock. Not an event: no event list or count
     * moves. */
    uint32_t tape_due;     /* the next loop start, an absolute sample (NPIQ_SEQ_TAPE_DUE) */
    uint32_t tape_loop;    /* after npiq_seq_block: the offset of its first loop start in the block, or
                            * NPIQ_SEQ_NO_LOOP (inside it: that start, absolute, while NPIQ_SEQ_TAPE_HIT) */
} npiq_seq;
#define NPIQ_SEQ_TAPE_DUE 1u
#define NPIQ_SEQ_TAPE_HIT 2u
#define NPIQ_SEQ_NO_LOOP  0xFFFFFFFFu

/* Set up a sequencer that plays pattern p (kept by pointer: p must outlive it). */
void npiq_seq_init(npiq_seq *s, const npiq_pattern *p, uint32_t bpm100);

/* Back to the start, as npiq_seq_init leaves it, at the tempo last set: every TRACK at step 0, loop 0, no queued
 * event, no ball. Its cost does not depend on the pattern (no pass over the pattern). */
void npiq_seq_restart(npiq_seq *s);

/* Back to the start at tick T (plan 07-04: an SPP position, 96 ticks a sixteenth), as playing from 0 would stand at T
 * for what comes next: the clock's tick T falls on this sample, and each TRACK's next step is the first whose grid is
 * at or after T (k = ceil(T / its ticks a step)): next_grid k x tps, k steps done, position k mod its length, loop k /
 * its length, so its hashes (seed, TRACK, step, loop) and conditions are the ones a run from 0 gives there. Not
 * replayed: RICOCHET balls thrown before T and steps whose grid is before T but whose DRAG falls after it. TRACK 4's
 * loop start waits for the TRACK's next step 0. T 0 is npiq_seq_restart. Not the audio path's per-sample work (one
 * division a TRACK, at a start): XIP, through NPIQ_FAR. */
#define NPIQ_SEQ_TICK_MAX 0x0FFFFFFFu   /* T above this is taken as this (an SPP gives at most 16 383 x 96) */
void npiq_seq_restart_at(npiq_seq *s, uint32_t tick);

/* Drop every queued event and ball (the transport's stop): nothing more is emitted until a restart. */
void npiq_seq_stop(npiq_seq *s);

/* One word, safe to write from outside the render; applied at the next block. */
void npiq_seq_set_bpm(npiq_seq *s, uint32_t bpm100);


/* The quantized values the sequencer uses, for tests and the UI: the first gap in Q7 samples, r in Q8. */
uint32_t npiq_rico_first_gap_q7(uint32_t grav);
uint32_t npiq_rico_r_q8(uint32_t bounce);
#define NPIQ_RICO_MIN_GAP 88u     /* 2 ms in samples (88.2): a shorter gap means the ball is at rest */

/* The gaps a ball thrown with r plays (r clamped first), Q7 samples in playing order: the sequencer's own rule
 * (plan 03-07), for the UI's RICOCHET figure and tests. Returns how many (0..NPIQ_RICO_COUNT_MAX). Bounce k sounds at
 * t0 + ((g[0] + ... + g[k-1] + 64) >> 7). */
uint32_t npiq_rico_gaps(const npiq_rico *r, uint32_t gap_q7[NPIQ_RICO_COUNT_MAX]);
/* The share of the velocity each bounce keeps, Q16 (vel8 = vel8 x keep16 >> 16 per bounce). */
uint32_t npiq_rico_keep16(uint32_t decay);

/* Run n samples (any n): the events that fall inside them, in time order (ties: TRACK order, then the order they
 * were scheduled in), into out (at most
 * max; more are counted in dropped). Returns how many. */
uint32_t npiq_seq_block(npiq_seq *s, uint32_t n, npiq_event *out, uint32_t max);

/* What the UI draws (not for the audio path): a hit's DEVIATION from its grid in samples without JITTER (DRAG of
 * the TRACK and, on the KIT, of the instrument, plus the step's time lock; all held within half a step, as the
 * scheduler holds them: the same code), and half a step in samples (JITTER's reach at 100 %). */
int32_t npiq_seq_planned_dev(const npiq_pattern *p, uint32_t t, uint32_t inst, uint32_t pos, uint32_t bpm100);
uint32_t npiq_seq_half_step(uint32_t div, uint32_t bpm100);

/* Where TRACK t is now (the current sample, between blocks): the step whose grid is nearest, as the render reads it
 * for a live note (docs/CORE.md, "Live notes"). Pure integer, no pass over the pattern. */
typedef struct npiq_where {
    uint8_t pos;           /* the nearest step's position in the pattern, 0..len-1 */
    uint8_t len, div;      /* the TRACK's length and divisor as played */
    uint8_t pad;
    int32_t dev;           /* now - that step's grid, samples (+ late); a tie (now halfway) goes to the later step */
    int32_t half;          /* half a step in samples at the current tempo (npiq_seq_half_step) */
} npiq_where;
void npiq_seq_where(const npiq_seq *s, uint32_t t, npiq_where *w);

/* An FM note's gate (plan 04-03): one step of TRACK t at the current tempo and divisor, in samples, rounded so it
 * is never shorter than the gap between two of the TRACK's grid points (each grid point is rounded up to a sample:
 * a gap is at most ceil(step)): 2 x ceil(half a step). Audio path; read right after npiq_seq_block, for the notes it
 * just gave. */
uint32_t npiq_seq_gate(const npiq_seq *s, uint32_t t);

/* End voice v's ball (v as in NPIQ_VOICES): a hit from outside the sequencer (a live note) cuts it as a step's hit
 * does. */
void npiq_seq_cut_ball(npiq_seq *s, uint32_t v);

/* Helpers, exposed for tests and the UI. */
uint32_t npiq_seq_ticks_per_step(uint32_t div);
int32_t npiq_seq_ms10_to_samples(int32_t ms10);

#endif
