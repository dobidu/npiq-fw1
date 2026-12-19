/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - float helpers for core/'s DSP: no libm (core/ links none), single precision, no fused multiply-add
 * (-ffp-contract=off), so the results are the same on every compiler that follows IEEE-754 single precision. */
#ifndef NPIQ_DSPMATH_H
#define NPIQ_DSPMATH_H

#include <stdint.h>
#include "hot.h"

/* sin(pi * x) for x in [-1, 1): parabola 4x(1 - |x|) with one refinement step, max error ~0.001 (the classic
 * "fast sine" refinement, coefficient 0.225). Moved here from voice/probe.c unchanged (the probe's golden). */
NPIQ_INLINE float npiq_sin_pi(float x)
{
    float ax = x < 0.0f ? -x : x;
    float y = 4.0f * x * (1.0f - ax);
    float ay = y < 0.0f ? -y : y;
    return 0.225f * (y * ay - y) + y;
}

/* sin(2 pi p) for a phase p in [0, 1) (sign flipped: -sin; the voices do not care) */
NPIQ_INLINE float npiq_sin_turn(float p)
{
    return npiq_sin_pi(2.0f * p - 1.0f);
}

/* x - floor(x), for |x| < 2^31 */
NPIQ_INLINE float npiq_wrap1(float x)
{
    int32_t i = (int32_t)x;
    if (x < (float)i)
        i--;
    return x - (float)i;
}

/* 2^x for |x| <= 126. x = i + f with i the nearest integer, |f| <= 1/2; 2^f by its Taylor series
 * sum (f ln 2)^n / n! to n = 5: the first term left out is (ln2 / 2)^6 / 6! = 2.4e-6 relative (0.004 cent);
 * 2^i goes straight into the float's exponent. Error < 0.1 cent is tested against libm (tests/test_kit.c). */
NPIQ_INLINE float npiq_exp2(float x)
{
    union { float f; uint32_t u; } s;
    int32_t i;
    float f;
    if (x > 126.0f) x = 126.0f;
    if (x < -126.0f) x = -126.0f;
    i = (int32_t)(x >= 0.0f ? x + 0.5f : x - 0.5f);
    f = x - (float)i;
    s.u = (uint32_t)(i + 127) << 23;
    return s.f * (1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f
                 + f * 0.00133336f)))));
}

/* tan(pi x) for x in [0, 0.49] (clamped): the TPT filter's prewarp (plan 04-04, core/voice/cloud.c, once a tick).
 * sin and cos of t = pi x by their Taylor series to t^13 and t^14, in nested form, then one division. The first terms
 * left out are t^15 / 15! < 5e-10 and t^16 / 16! < 5e-11 at t = 0.49 pi; float rounding dominates: relative error
 * < 1e-5 over the range (cos is 0.031 at the top), tested against libm (tests/test_cloud.c). */
NPIQ_INLINE float npiq_tan_pi(float x)
{
    float t, t2, s, c;
    if (x < 0.0f) x = 0.0f;
    if (x > 0.49f) x = 0.49f;
    t = 3.14159265f * x;
    t2 = t * t;
    s = t * (1.0f - t2 * (1.0f / 6.0f) * (1.0f - t2 * (1.0f / 20.0f) * (1.0f - t2 * (1.0f / 42.0f)
            * (1.0f - t2 * (1.0f / 72.0f) * (1.0f - t2 * (1.0f / 110.0f) * (1.0f - t2 * (1.0f / 156.0f)))))));
    c = 1.0f - t2 * 0.5f * (1.0f - t2 * (1.0f / 12.0f) * (1.0f - t2 * (1.0f / 30.0f) * (1.0f - t2 * (1.0f / 56.0f)
            * (1.0f - t2 * (1.0f / 90.0f) * (1.0f - t2 * (1.0f / 132.0f) * (1.0f - t2 * (1.0f / 182.0f)))))));
    return s / c;
}

/* the per-sample factor of an exponential decay that falls 60 dB in `samples` (>= 1): 2^(-log2(1000) / samples) */
NPIQ_INLINE float npiq_decay60(float samples)
{
    return npiq_exp2(-9.9657843f / (samples < 1.0f ? 1.0f : samples));
}

#endif
