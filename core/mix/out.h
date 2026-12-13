/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the output stage: float full scale +-1.0 -> the platform's 24-bit samples in int32. */
#ifndef NPIQ_OUT_H
#define NPIQ_OUT_H

#include <stdint.h>
#include "../util/hot.h"

#define NPIQ_OUT_MAX       8388607         /* 2^23 - 1: the platform's full scale (plat.h, app_render) */

/* The master gain as a float factor: master_q12 saturated at 4096, then / 4096. */
float npiq_out_gain(uint32_t master_q12);

/* One sample: x (full scale +-1.0) times gain -> int32 in [-NPIQ_OUT_MAX, NPIQ_OUT_MAX].
 * NaN -> 0; +-Inf and anything past full scale -> the limit. The limit is applied in float before the
 * conversion, so the float -> int conversion is always in range (out of range is undefined in C).
 * Rounding: half away from zero, then clamped again in integer. */
int32_t npiq_out_sample(float x, float gain);

/* n samples, as npiq_out_sample each, into out; x is zeroed as it is read (the next chunk mixes into it). One call
 * a chunk: no call a sample on the audio path (plan 03-03, make cost). */
void npiq_out_block(float *x, int32_t *out, uint32_t n, float gain);

#endif
