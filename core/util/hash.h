/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - a 32-bit integer hash for repeatable randomness (JITTER, probability: docs/SEQ.md).
 *
 * Every random decision in the sequencer is a pure function of its inputs (seed, TRACK, step, loop), not a stream:
 * it never depends on block size or on the order things are computed in. The mixer is the usual xorshift-multiply
 * finaliser shape (three xor-shifts, two odd multipliers). The two multipliers and the shifts 16/15/16 are numbers
 * published by Chris Wellons (hash-prospector, "lowbias32"); a pair of constants, no code copied. */
#ifndef NPIQ_HASH_H
#define NPIQ_HASH_H

#include <stdint.h>
#include "hot.h"

NPIQ_INLINE uint32_t npiq_hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

/* Three inputs, order-sensitive. */
NPIQ_INLINE uint32_t npiq_hash3(uint32_t a, uint32_t b, uint32_t c)
{
    return npiq_hash32(a ^ npiq_hash32(b + 0x9E3779B9u * npiq_hash32(c + 0x632BE5ABu)));
}

#endif
