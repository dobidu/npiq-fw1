/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the clock (clock.h, docs/SEQ.md). */
#include "clock.h"

/* 1 <= u <= DEN always (init: u = inc <= DEN; advance leaves u - 1 < DEN; set_bpm keeps u), so u + j x DEN fits
 * 32 bits for every lookahead j */
typedef char npiq_clock_lookahead_fits[((uint64_t)(NPIQ_CLOCK_LOOKAHEAD_TICKS + 1u) * NPIQ_CLOCK_DEN
                                        < 4294967296ull) ? 1 : -1];
typedef char npiq_clock_advance_fits[((uint64_t)4096u * NPIQ_BPM100_MAX * NPIQ_CLOCK_K + NPIQ_CLOCK_DEN
                                      < 4294967296ull) ? 1 : -1];

NPIQ_INLINE uint32_t clamp_bpm(uint32_t bpm100)
{
    return bpm100 < NPIQ_BPM100_MIN ? NPIQ_BPM100_MIN : (bpm100 > NPIQ_BPM100_MAX ? NPIQ_BPM100_MAX : bpm100);
}

void npiq_clock_init(npiq_clock *c, uint32_t bpm100, uint32_t start_sample)
{
    c->inc = clamp_bpm(bpm100) * NPIQ_CLOCK_K;
    c->u = c->inc;                         /* tick 0 falls on this sample */
    c->tick = 0;
    c->sample = start_sample;
}

NPIQ_HOT void npiq_clock_restart(npiq_clock *c)
{
    c->u = c->inc;
    c->tick = 0;
    c->sample = 0;
}

/* u is the part of a tick still to go, in units of 1 / DEN tick: it does not depend on the tempo. A new tempo
 * changes only how fast it runs out, so the position in the beat is kept exactly. */
NPIQ_HOT void npiq_clock_set_bpm(npiq_clock *c, uint32_t bpm100)
{
    c->inc = clamp_bpm(bpm100) * NPIQ_CLOCK_K;
}

NPIQ_HOT uint32_t npiq_clock_advance(npiq_clock *c, uint32_t n)
{
    uint32_t ticks = 0;
    while ((c->u - 1u) / c->inc < n) {    /* the next tick falls inside these n samples */
        c->u += NPIQ_CLOCK_DEN;
        c->tick++;
        ticks++;
    }
    c->u -= n * c->inc;                    /* stays >= 1: (u - 1) / inc >= n */
    c->sample += n;
    return ticks;
}

/* j x DEN = j x q x inc + j x r with q = DEN / inc, r = DEN % inc < inc: j x r < 384 x 510 000 < 2^28 */
typedef char npiq_clock_span_fits[(uint64_t)NPIQ_CLOCK_SPAN_TICKS * NPIQ_BPM100_MAX * NPIQ_CLOCK_K + NPIQ_CLOCK_DEN
                                  < 2147483648ull ? 1 : -1];

NPIQ_HOT uint32_t npiq_clock_samples_ahead(const npiq_clock *c, uint32_t j)
{
    uint32_t q = NPIQ_CLOCK_DEN / c->inc, r = NPIQ_CLOCK_DEN % c->inc;
    if (j > NPIQ_CLOCK_SPAN_TICKS)
        j = NPIQ_CLOCK_SPAN_TICKS;
    return j * q + (c->u - 1u + j * r) / c->inc;
}

NPIQ_HOT uint32_t npiq_clock_samples_since(const npiq_clock *c, uint32_t j)
{
    uint32_t q = NPIQ_CLOCK_DEN / c->inc, r = NPIQ_CLOCK_DEN % c->inc;
    int32_t x;
    if (j < 1u)
        j = 1u;
    if (j > NPIQ_CLOCK_SPAN_TICKS)
        j = NPIQ_CLOCK_SPAN_TICKS;
    x = (int32_t)(j * r) - (int32_t)(c->u - 1u);                 /* |x| < 2^31 (above) */
    /* ceil(x / inc): C division truncates toward zero, which is the ceiling for a negative x */
    return j * q + (uint32_t)(x >= 0 ? (x + (int32_t)c->inc - 1) / (int32_t)c->inc : -((-x) / (int32_t)c->inc));
}
