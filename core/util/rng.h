/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - deterministic random numbers for core/.
 *
 * xorshift32 (Marsaglia, "Xorshift RNGs", J. Stat. Softw. 8(14), 2003, the (13, 17, 5) triple).
 * Period 2^32 - 1; the state is never 0. Same seed, same sequence, on every compiler and on the target:
 * only shifts and xors on uint32_t. */
#ifndef NPIQ_RNG_H
#define NPIQ_RNG_H

#include <stdint.h>
#include "hot.h"

#define NPIQ_RNG_DEFAULT_SEED 0x6E706971u   /* "npiq" */

typedef struct {
    uint32_t s;
} npiq_rng;

/* A seed of 0 would lock xorshift at 0: it is replaced by NPIQ_RNG_DEFAULT_SEED. */
NPIQ_INLINE void npiq_rng_seed(npiq_rng *r, uint32_t seed)
{
    r->s = seed ? seed : NPIQ_RNG_DEFAULT_SEED;
}

NPIQ_INLINE uint32_t npiq_rng_next(npiq_rng *r)
{
    uint32_t x = r->s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    r->s = x;
    return x;
}

/* Uniform in [-1, 1): the top 24 bits, exact in a float. */
NPIQ_INLINE float npiq_rng_bipolar(npiq_rng *r)
{
    return (float)(npiq_rng_next(r) >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

/* Uniform in [0, 1): the top 24 bits, exact in a float. */
NPIQ_INLINE float npiq_rng_unit(npiq_rng *r)
{
    return (float)(npiq_rng_next(r) >> 8) * (1.0f / 16777216.0f);
}

#endif
