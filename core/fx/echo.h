/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the tape echo on the echo send (plan 05-03, docs/FX.md "Echo", HANDOFF 5.4): one int16 line at Fs/2,
 * read by a moving head (linear interpolation) whose delay glides to a new time like varispeed and wobbles with a
 * slow wow; in the loop a one-pole lowpass (tone), a DC blocker, the feedback gain and a cubic soft clip (WEAR's
 * curve, ceiling NPIQ_ECHO_CEIL), so feedback over 100 % self-oscillates and stays bounded. The line is not a power
 * of two (1 000 ms = 22 059 samples; 32 768 would not fit NPIQ_RAM_ECHO): its indices wrap by one compare. */
#ifndef NPIQ_FX_ECHO_H
#define NPIQ_FX_ECHO_H

#include <stdint.h>
#include "../util/hot.h"

#define NPIQ_ECHO_LEN 22528u           /* samples at Fs/2: 1.021 s, 45 056 B = NPIQ_RAM_ECHO */
/* time: 20 ms (the knob at 0) -> 1 000 ms (255), exponential: 441.18 x 50^(t/255) samples at Fs/2 */
#define NPIQ_ECHO_MIN_H 441.176471f
#define NPIQ_ECHO_T_L2 0.0221327694f   /* log2(50) / 255 */
/* the head: delay within [NPIQ_ECHO_GUARD, LEN - NPIQ_ECHO_GUARD] (clamped and counted) */
#define NPIQ_ECHO_GUARD 3.0f
/* wow on the read: +-0.2 % pitch at 0.5 Hz = a delay swing of +-0.002 Fs/2 / (2 pi 0.5) samples */
#define NPIQ_ECHO_WOW_A 14.0430f
#define NPIQ_ECHO_WOW_INC 0.000362667f /* 0.5 Hz x 32 / Fs, a tick */
/* the glide: 1/32 of the gap a tick, at most 8 samples a tick (a pitch ratio within 0.5 .. 1.5) */
#define NPIQ_ECHO_SLEW 0.03125f
#define NPIQ_ECHO_SLEW_MAX 8.0f
/* the DC blocker in the loop: y = x - x1 + R y1, 20 Hz at Fs/2 (R = 1 - 2 pi 20 / (Fs/2)) */
#define NPIQ_ECHO_DC_R 0.994303f
/* the loop's soft clip: ceiling x S(u / ceiling), S(u) = u - (4/27) u^3 within +-1.5, +-1 beyond */
#define NPIQ_ECHO_CEIL 0.8f             /* the loop's ceiling: the interpolator's overshoot on a clipped
                                        * oscillation (up to ~18 %) keeps the return within 1.0 */
#define NPIQ_ECHO_FB_MAX 120u          /* % */
/* the loop clip's first-order ADAA (plan 05-07): a crossing of the knee closer than this falls back to the curve at
 * the midpoint (the quotient of two F values near 0.94 would lose its digits); WEAR's value (core/wear/wear.h) */
#define NPIQ_ECHO_ADAA_EPS 1e-3f
/* ADAA1 delays the loop by half a sample at Fs/2: the read delay gives it back, so a repeat lands every d (plan 05-07) */
#define NPIQ_ECHO_ADAA_DELAY 0.5f

typedef struct npiq_echo {
    int16_t *line;           /* NPIQ_ECHO_LEN samples (attached), scale NPIQ_FX_SCALE */
    uint32_t wr;             /* the write index, 0 .. LEN - 1 */
    uint32_t quiet;          /* samples written as 0 in a row (capped at LEN): the line is all zeros at LEN */
    float d, d_i;            /* the read delay in samples and its step a sample (across the tick) */
    float base, tgt;         /* the delay before wow, gliding to the target */
    float wow;               /* the wow's phase, turns */
    float lp, lp_c;          /* the tone's state and coefficient (1: bypass) */
    float hx, hy;            /* the DC blocker's states */
    float cu;                /* the loop clip's previous input u (ADAA1), at the ceiling's scale */
    float fb, fb_i, fb_tgt;  /* the feedback gain, its step a sample, its target */
    float ret, ret_i, ret_tgt;   /* the return, its step a sample, its target */
} npiq_echo;

/* the loop's soft clip: c S(u), u = v / c, S(u) = u - (4/27) u^3 within +-1.5, +-1 beyond (WEAR's curve). Plan 05-07:
 * first-order ADAA, the mean of S over [u1, u] (Parker, Zavalishin, Le Bivic, DAFx-16), the same branches as WEAR's
 * sat_adaa (core/wear/wear.c): both inside the knee, the difference quotient of F = u^2/2 - u^4/27 in closed form (no
 * division, no cancellation); both beyond on one side, +-1; a crossing, (F(u) - F(u1)) / (u - u1), or S at the
 * midpoint when |u - u1| < NPIQ_ECHO_ADAA_EPS. |result| <= c for any finite input. On the linear part the mean is
 * (u + u1) / 2: half a sample of delay (given back in the read delay, fx.c) and |H| = cos(pi f / (Fs/2)) a pass */
NPIQ_INLINE float fx_echo_S(float u)
{
    if (u > 1.5f)
        return 1.0f;
    if (u < -1.5f)
        return -1.0f;
    return u - (4.0f / 27.0f) * u * u * u;
}

NPIQ_INLINE float fx_echo_F(float u)
{
    float au = u < 0.0f ? -u : u;
    if (au > 1.5f)
        return au - 0.5625f;
    return u * u * (0.5f - u * u * (1.0f / 27.0f));
}

NPIQ_INLINE float fx_echo_clip(float u, float u1)
{
    float du;
    if (u <= 1.5f && u >= -1.5f && u1 <= 1.5f && u1 >= -1.5f)
        return NPIQ_ECHO_CEIL * ((u + u1) * (0.5f - (u * u + u1 * u1) * (1.0f / 27.0f)));
    if (u > 1.5f && u1 > 1.5f)
        return NPIQ_ECHO_CEIL;
    if (u < -1.5f && u1 < -1.5f)
        return -NPIQ_ECHO_CEIL;
    du = u - u1;
    if (du < NPIQ_ECHO_ADAA_EPS && du > -NPIQ_ECHO_ADAA_EPS)
        return NPIQ_ECHO_CEIL * fx_echo_S(0.5f * (u + u1));
    {
        float y = (fx_echo_F(u) - fx_echo_F(u1)) / du;
        y = y > 1.0f ? 1.0f : (y < -1.0f ? -1.0f : y);
        return NPIQ_ECHO_CEIL * y;
    }
}

/* k half-rate samples: in the decimated send (already gated: zeros while the input is closed); outl and outr are set
 * to return x read (the echo sits in the centre) */
void npiq_echo_run(npiq_echo *e, const float *in, float *outl, float *outr, uint32_t k);

#endif
