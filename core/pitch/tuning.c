/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - TUNING tables and note-to-frequency (docs/PITCH.md). */
#include "tuning.h"
#include "../npiq.h"
#include "../util/dspmath.h"

/* Offsets in hundredths of a cent: round(100 x (1200 log2(ratio) - 100 x degree)). core/ has no libm: the values
 * are literals, and tests/test_pitch.c recomputes them from the ratios with libm. */
static const npiq_tuning factory[NPIQ_TUNING_FACTORY] = {
    /* 0 12-TET */
    { { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    /* 1 5-limit just: 1, 16/15, 9/8, 6/5, 5/4, 4/3, 45/32, 3/2, 8/5, 5/3, 9/5, 15/8 */
    { { 0, 1173, 391, 1564, -1369, -196, -978, 196, 1369, -1564, 1760, -1173 } },
    /* 2 Pythagorean: degree 7k mod 12 = k fifths of 3/2 (k = -3..8, Eb..G#), octave-reduced */
    { { 0, 1369, 391, -587, 782, -196, 1173, 196, 1564, 587, -391, 978 } },
    /* 3 quarter-comma meantone: k fifths of 5^(1/4) (696.578 cents), k = -3..8, Eb..G# */
    { { 0, -2395, -684, 1026, -1369, 342, -2053, -342, -2737, -1026, 684, -1711 } },
    /* 4-7 authorial: 12-TET placeholders (HANDOFF 12 #2) */
    { { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    { { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    { { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
    { { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 } },
};

void npiq_tuning_bank_init(npiq_tuning_bank *b)
{
    volatile int16_t *o = &b->user[0].off[0];   /* volatile: the loop would become a memset call (core/ links no libc) */
    uint32_t i;
    for (i = 0; i < NPIQ_TUNING_USER * NPIQ_TUNING_DEGREES; i++)
        o[i] = 0;
}

NPIQ_HOT const npiq_tuning *npiq_tuning_get(const npiq_tuning_bank *b, uint32_t idx)
{
    if (idx < NPIQ_TUNING_FACTORY)
        return &factory[idx];
    if (idx < NPIQ_TUNINGS && b)
        return &b->user[idx - NPIQ_TUNING_FACTORY];
    return &factory[0];
}

int npiq_tuning_set_user(npiq_tuning_bank *b, uint32_t idx, const int16_t off[NPIQ_TUNING_DEGREES])
{
    uint32_t d;
    int changed = 0;
    if (!b || idx < NPIQ_TUNING_FACTORY || idx >= NPIQ_TUNINGS)
        return -1;
    for (d = 0; d < NPIQ_TUNING_DEGREES; d++) {
        int32_t v = off[d];
        if (d == 0 && v != 0) {
            v = 0;
            changed++;
        } else if (v > NPIQ_TUNING_OFF_MAX) {
            v = NPIQ_TUNING_OFF_MAX;
            changed++;
        } else if (v < -NPIQ_TUNING_OFF_MAX) {
            v = -NPIQ_TUNING_OFF_MAX;
            changed++;
        }
        b->user[idx - NPIQ_TUNING_FACTORY].off[d] = (int16_t)v;
    }
    return changed;
}

NPIQ_HOT float npiq_pitch_cents(const npiq_tuning *t, uint32_t ref, uint32_t note, float extra)
{
    uint32_t deg = (note % 12u + 12u - ref % 12u) % 12u;
    return (float)(100 * ((int32_t)note - 69)) + (float)t->off[deg] * 0.01f + extra;
}

/* A4 = 440 Hz in turns per sample: 440 / Fs = 440 x NPIQ_FS_DEN / NPIQ_FS_NUM = 440 x 544 / 24 000 000
 * = 0.0099733333... */
#define PITCH_A4_INC ((float)(440.0 * NPIQ_FS_DEN / NPIQ_FS_NUM))

NPIQ_HOT float npiq_pitch_inc(float cents)
{
    float inc = PITCH_A4_INC * npiq_exp2(cents * (1.0f / 1200.0f));
    if (inc < NPIQ_PITCH_INC_MIN)   /* never a denormal increment, whatever the cents (RT-03) */
        return NPIQ_PITCH_INC_MIN;
    return inc > NPIQ_PITCH_INC_MAX ? NPIQ_PITCH_INC_MAX : inc;
}
