/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the clock: exact integer time at 384 ticks per beat (HANDOFF 5.2; docs/SEQ.md).
 *
 * Ticks per sample = bpm x 384 / 60 / Fs, with Fs = 24 000 000 / 544. With the tempo in hundredths of a BPM
 * (bpm100), that is bpm100 x 384 x 544 / (100 x 60 x 24 000 000) = bpm100 x 17 / 11 718 750 (gcd 12 288): one
 * integer step per tempo, no rounding, no float. Tick T falls on sample ceil(T x 11 718 750 / (bpm100 x 17)).
 *
 * State: u, the part of a tick left before the next tick, in units of 1 / DEN tick (1 <= u <= DEN; it does not
 * depend on the tempo). One sample uses up inc units. The next tick is floor((u - 1) / inc) samples ahead; tick
 * T + j is floor((u - 1 + j x DEN) / inc) samples ahead, in 32 bits for j <= NPIQ_CLOCK_LOOKAHEAD_TICKS. */
#ifndef NPIQ_CLOCK_H
#define NPIQ_CLOCK_H

#include <stdint.h>
#include "../util/hot.h"

#define NPIQ_TICKS_PER_BEAT        384u
#define NPIQ_CLOCK_DEN             11718750u
#define NPIQ_CLOCK_K               17u           /* inc = bpm100 x 17 */
#define NPIQ_BPM100_MIN            2000u         /* 20.00 BPM */
#define NPIQ_BPM100_MAX            30000u        /* 300.00 BPM */
#define NPIQ_CLOCK_LOOKAHEAD_TICKS 340u          /* (340 + 1) x DEN < 2^32, with margin */

typedef struct npiq_clock {
    uint32_t u;          /* see above */
    uint32_t inc;        /* bpm100 x 17 */
    uint32_t tick;       /* the next tick's number */
    uint32_t sample;     /* samples since the start (wraps after ~27 h; only differences are used) */
} npiq_clock;

void npiq_clock_init(npiq_clock *c, uint32_t bpm100, uint32_t start_sample);

/* A new tempo from now. The position in the beat is kept exactly; the time left to the next tick scales by old / new. */
void npiq_clock_set_bpm(npiq_clock *c, uint32_t bpm100);

/* Back to tick 0 on sample 0 at the current tempo, as npiq_clock_init(c, bpm, 0) would (audio path: the transport's
 * start). */
void npiq_clock_restart(npiq_clock *c);

/* Samples from now to tick (c->tick + j), 0 = this sample; j <= NPIQ_CLOCK_LOOKAHEAD_TICKS. */
NPIQ_INLINE uint32_t npiq_clock_samples_to(const npiq_clock *c, uint32_t j)
{
    return (c->u - 1u + j * NPIQ_CLOCK_DEN) / c->inc;
}

/* The same, for any j <= NPIQ_CLOCK_SPAN_TICKS (a whole step at 1/4): DEN / inc and DEN % inc split the product, so
 * nothing overflows 32 bits. Not for the scheduler's hot loop (two divisions). */
#define NPIQ_CLOCK_SPAN_TICKS 384u
uint32_t npiq_clock_samples_ahead(const npiq_clock *c, uint32_t j);

/* Samples since tick (c->tick - j) fell, 1 <= j <= NPIQ_CLOCK_SPAN_TICKS, at the current tempo: the same rule as
 * npiq_clock_samples_to read backwards (tick k falls on floor((u - 1 + (k - tick) x DEN) / inc) samples from now,
 * for a past k too), so ceil((j x DEN - (u - 1)) / inc). After a tempo change it measures the past at the new
 * tempo. */
uint32_t npiq_clock_samples_since(const npiq_clock *c, uint32_t j);

/* Move n samples on (n <= 4096); returns how many ticks fell inside them. */
uint32_t npiq_clock_advance(npiq_clock *c, uint32_t n);

#endif
