/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the master limiter (plan 05-01, docs/MIX.md "Limiter"): a stereo-linked peak limiter on the dry bus,
 * before MASTER. Threshold -1 dBFS, attack instantaneous (no lookahead: nothing is added to the KEYS' latency),
 * after each attack the gain is held for 5 ms (plan 05-07), then a one-pole release of 80 ms toward 1. A signal that never reaches the threshold passes bit for bit
 * (the gain is exactly 1.0f). No libm; one division a frame, only on a frame over the threshold. */
#ifndef NPIQ_LIMITER_H
#define NPIQ_LIMITER_H

#include <stdint.h>
#include "../util/hot.h"

/* -1 dBFS = 10^(-1/20) = 0.891250938, as a float (full scale is 1.0 on the bus) */
#define NPIQ_LIM_THR 0.891250908f
/* release: exp(-1 / (0.080 s x Fs)), Fs = 24 MHz / 544 = 44117.647 Hz: exp(-1 / 3529.41) = 0.999716707 (double),
 * 0.999716699 as a float; tests/test_mix.c checks it against exp in double */
#define NPIQ_LIM_REL 0.999716699f
/* the peak hold (plan 05-07): after an attack the gain stays put for round(0.005 s x Fs) = round(220.59) = 221 frames
 * before the release starts; a new attack during the hold re-arms it from its own frame. The hold flattens the
 * release ripple between close peaks (05-01's burst), at no latency. tests/test_mix.c checks it against Fs */
#define NPIQ_LIM_HOLD 221u
/* the deepest the gain goes: 1 - d >= 2^-24 (the smallest step below 1.0f). An Inf taken as NPIQ_LIM_BIG gives
 * g = thr / 1e30, and 1 - g rounds to exactly 1: a gain of 0 that the hold would keep for 5 ms (silence after one
 * bad sample). Capped, the gain stays > 0 and the next huge sample is still an attack; reached only above ~1.5e7 */
#define NPIQ_LIM_DMAX 0.99999994f
/* within 1e-6 of 1 the gain snaps to exactly 1.0f */
#define NPIQ_LIM_SNAP 1e-6f
/* inputs beyond this are taken as this (an Inf held at the threshold with a finite gain; NaN passes, and the output
 * stage turns it into 0) */
#define NPIQ_LIM_BIG 1e30f

typedef struct npiq_limiter {
    float d;          /* 1 - the gain: 0 at rest. Kept as the distance to 1, not the gain: near 1 a float gain's
                       * release step falls under half an ulp and stalls (0.9999 never reaches 1); d decays at full
                       * precision down to the snap */
    uint32_t hold;    /* frames left in the hold after the last attack; 0 = releasing (or at rest) */
    uint32_t off;     /* host demos only (host/render --no-limiter, make demo-mix's comparison): never set on the
                       * target; 1 passes the bus through untouched */
} npiq_limiter;

/* the gain at 1 (the engine's init; a panic, a stop or a pattern change keeps the state: it releases on its own) */
void npiq_limit_init(npiq_limiter *l);

/* m stereo frames of the bus x (2m floats), in place: no sample comes out above the threshold */
void npiq_limit(npiq_limiter *l, float *x, uint32_t m);

#endif
