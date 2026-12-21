/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the reverb on the reverb send (plan 05-03, docs/FX.md "Reverb", HANDOFF 5.4): long and cheap. At Fs/2,
 * mono in: two Schroeder allpass diffusers, then a feedback delay network of four int16 lines (Jot and Chaigne,
 * "Digital delay networks for designing artificial reverberators", AES 90, 1991) mixed by a 4 x 4 Hadamard matrix / 2
 * (orthonormal: lossless), each line with a one-pole lowpass (damp) and a gain from the T60 asked for,
 *     g_i = 10^(-3 len_i / (T60 Fs/2)),
 * so every line loses 60 dB in T60 whatever its length. Stereo from two orthogonal sign patterns of the line outputs.
 *
 * The lines sit in the attached buffer, each in a power-of-two ring indexed by one free-running counter (a mask, no
 * per-line index); a line of length len reads what it wrote len samples ago. Lengths are mutually prime. */
#ifndef NPIQ_FX_REVERB_H
#define NPIQ_FX_REVERB_H

#include <stdint.h>
#include "../util/hot.h"

/* the diffusers: length / ring / offset in the buffer; coefficient */
#define NPIQ_REV_D1_LEN 113u
#define NPIQ_REV_D1_RING 128u
#define NPIQ_REV_D1_AT 0u
#define NPIQ_REV_D2_LEN 337u
#define NPIQ_REV_D2_RING 512u
#define NPIQ_REV_D2_AT 128u
#define NPIQ_REV_DIFF 0.6f
/* the four lines (40, 46, 62 and 77 ms at Fs/2) */
#define NPIQ_REV_L0 887u
#define NPIQ_REV_L1 1009u
#define NPIQ_REV_L2 1361u
#define NPIQ_REV_L3 1693u
#define NPIQ_REV_R0 1024u
#define NPIQ_REV_R1 1024u
#define NPIQ_REV_R2 2048u
#define NPIQ_REV_R3 2048u
#define NPIQ_REV_AT0 640u
#define NPIQ_REV_AT1 1664u
#define NPIQ_REV_AT2 2688u
#define NPIQ_REV_AT3 4736u
#define NPIQ_REV_LEN 6784u              /* samples the buffer must hold (13 568 B of NPIQ_RAM_REVERB 16 384) */
/* every read is all zeros once this many samples in a row were written as 0 (the longest line, plus one) */
#define NPIQ_REV_QUIET 1694u
#define NPIQ_REV_ROUND 16.0f            /* steps: rounded above (-60 dB of +-2.0), truncated below */
/* the input into each line */
#define NPIQ_REV_IN 0.35f
/* T60: 0.3 s (decay 0) -> 8 s (100), exponential: 1/T60 = (1/0.3) x 2^(log2(0.3/8) x decay/100) */
#define NPIQ_REV_IT60_0 3.33333333f
#define NPIQ_REV_IT60_L2 (-4.73696559f)
/* -3 log2(10) / (Fs/2): g_i = 2^(NPIQ_REV_G_L2 x len_i / T60) */
#define NPIQ_REV_G_L2 (-4.517822e-4f)

typedef char npiq_rev_layout[NPIQ_REV_D1_AT + NPIQ_REV_D1_RING <= NPIQ_REV_D2_AT &&
                             NPIQ_REV_D2_AT + NPIQ_REV_D2_RING <= NPIQ_REV_AT0 &&
                             NPIQ_REV_AT0 + NPIQ_REV_R0 <= NPIQ_REV_AT1 && NPIQ_REV_AT1 + NPIQ_REV_R1 <= NPIQ_REV_AT2 &&
                             NPIQ_REV_AT2 + NPIQ_REV_R2 <= NPIQ_REV_AT3 && NPIQ_REV_AT3 + NPIQ_REV_R3 <= NPIQ_REV_LEN &&
                             NPIQ_REV_L0 < NPIQ_REV_R0 && NPIQ_REV_L1 < NPIQ_REV_R1 && NPIQ_REV_L2 < NPIQ_REV_R2 &&
                             NPIQ_REV_L3 < NPIQ_REV_R3 && NPIQ_REV_D1_LEN < NPIQ_REV_D1_RING &&
                             NPIQ_REV_D2_LEN < NPIQ_REV_D2_RING && NPIQ_REV_QUIET > NPIQ_REV_L3 ? 1 : -1];

typedef struct npiq_reverb {
    int16_t *buf;            /* NPIQ_REV_LEN samples (attached), scale NPIQ_FX_SCALE */
    uint32_t w;              /* the free-running write counter */
    uint32_t quiet;          /* samples written as 0 in a row (capped) */
    float lp[4];             /* the damp lowpass states */
    float g[4];              /* the line gains */
    float damp_c;            /* the damp coefficient (1: bypass) */
    float ret, ret_i, ret_tgt;
} npiq_reverb;

/* the gains for a decay 0..100 (four exp2; at a change only) */
void npiq_reverb_decay(npiq_reverb *r, uint32_t decay);

/* k half-rate samples: in the decimated send (gated), outL/outR += return x the two sign patterns */
void npiq_reverb_run(npiq_reverb *r, const float *in, float *outl, float *outr, uint32_t k);

#endif
