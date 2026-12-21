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

typedef struct npiq_echo {
    int16_t *line;           /* NPIQ_ECHO_LEN samples (attached), scale NPIQ_FX_SCALE */
    uint32_t wr;             /* the write index, 0 .. LEN - 1 */
    uint32_t quiet;          /* samples written as 0 in a row (capped at LEN): the line is all zeros at LEN */
    float d, d_i;            /* the read delay in samples and its step a sample (across the tick) */
    float base, tgt;         /* the delay before wow, gliding to the target */
    float wow;               /* the wow's phase, turns */
    float lp, lp_c;          /* the tone's state and coefficient (1: bypass) */
    float hx, hy;            /* the DC blocker's states */
    float fb, fb_i, fb_tgt;  /* the feedback gain, its step a sample, its target */
    float ret, ret_i, ret_tgt;   /* the return, its step a sample, its target */
} npiq_echo;

/* k half-rate samples: in the decimated send (already gated: zeros while the input is closed); outl and outr are set
 * to return x read (the echo sits in the centre) */
void npiq_echo_run(npiq_echo *e, const float *in, float *outl, float *outr, uint32_t k);

#endif
