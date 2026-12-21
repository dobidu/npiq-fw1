/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the half-rate converters both FX share (plan 05-03, docs/FX.md "Half rate"): the echo and the reverb run
 * at Fs/2 = 22 058.8 Hz on the mono send buses, so a second of echo fits in 44 KiB of int16.
 *
 * The filter is a polyphase IIR half-band (Valenzuela and Constantinides, "Digital signal processing schemes for
 * efficient interpolation and decimation", IEE Proc. G 130(6), 1983; Harris, "Multirate Signal Processing", ch. 10):
 *
 *     H(z) = 1/2 [ A0(z^2) + z^-1 A1(z^2) ],   Ai = a cascade of first-order allpass sections (a + z^-1)/(1 + a z^-1)
 *
 * five coefficients from the elliptic half-band prototype, computed and checked by tools/fx/halfband_design.py 5 0.03:
 * flat (ripple < 1e-6 dB) to 9.7 kHz, -71 dB and lower from 12.35 kHz. Branch 0 takes a[0], a[2], a[4]; branch 1
 * a[1], a[3]. Each section is one multiply-add in the transposed form y = a x + s, s = x - a y (one state).
 *
 * Decimation (Fs -> Fs/2): at an even frame f (the frame count since init), h = 1/2 [A0(x[f]) + A1(x[f - 1])], the odd
 * sample kept from the frame before. Interpolation (Fs/2 -> Fs): a half-rate sample u gives frame f = A0(u) and frame
 * f + 1 = A1(u) (unity gain at DC). The pair's phase is the frame count's low bit, so a block may start or end on any
 * frame. The round trip's group delay at DC is NPIQ_HB_DELAY_H half-rate samples (measured by test_echo); the echo
 * subtracts it from its read delay. */
#ifndef NPIQ_FX_HALFRATE_H
#define NPIQ_FX_HALFRATE_H

#include "../util/hot.h"

#define NPIQ_HB_A0 0.074722979f
#define NPIQ_HB_A1 0.261946355f
#define NPIQ_HB_A2 0.488017963f
#define NPIQ_HB_A3 0.702382951f
#define NPIQ_HB_A4 0.899166439f
/* the round trip's group delay at DC in half-rate samples (2 x 2.518 Fs samples / 2; test_echo measures it) */
#define NPIQ_HB_DELAY_H 2.518f

/* a decimator: the five sections' states, then (s[5]) the odd sample waiting for its even one */
typedef struct npiq_hb_dec {
    float s[6];
} npiq_hb_dec;

/* an interpolator: the five sections' states, then (s[5]) the odd frame's sample, computed with the even one */
typedef struct npiq_hb_int {
    float s[6];
} npiq_hb_int;
#define NPIQ_HB_ODD 5u

NPIQ_INLINE float npiq_hb_ap(float a, float x, float *s)
{
    float y = a * x + *s;
    *s = x - a * y;
    return y;
}

/* branch 0 on x, with the states s[0], s[2], s[4] */
NPIQ_INLINE float npiq_hb_b0(float *s, float x)
{
    x = npiq_hb_ap(NPIQ_HB_A0, x, &s[0]);
    x = npiq_hb_ap(NPIQ_HB_A2, x, &s[2]);
    return npiq_hb_ap(NPIQ_HB_A4, x, &s[4]);
}

/* branch 1 on x, with the states s[1], s[3] */
NPIQ_INLINE float npiq_hb_b1(float *s, float x)
{
    x = npiq_hb_ap(NPIQ_HB_A1, x, &s[1]);
    return npiq_hb_ap(NPIQ_HB_A3, x, &s[3]);
}

/* one half-rate sample from an even frame x and the odd frame before it */
NPIQ_INLINE float npiq_hb_down(npiq_hb_dec *d, float x)
{
    return 0.5f * (npiq_hb_b0(d->s, x) + npiq_hb_b1(d->s, d->s[NPIQ_HB_ODD]));
}

/* one half-rate sample u: returns the even frame, keeps the odd one */
NPIQ_INLINE float npiq_hb_up(npiq_hb_int *p, float u)
{
    p->s[NPIQ_HB_ODD] = npiq_hb_b1(p->s, u);
    return npiq_hb_b0(p->s, u);
}

#endif
