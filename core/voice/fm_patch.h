/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the FM patch: the settings a pattern stores and the pool prepares (plan 04-08: apart from fm.h so
 * the pattern can hold one; fm.h includes it) */
#ifndef NPIQ_FM_PATCH_H
#define NPIQ_FM_PATCH_H

#include <stdint.h>
#include "../pitch/pmod.h"

#define NPIQ_FM_OPS         4u
#define NPIQ_FM_ALGS        8u
#define NPIQ_FM_VOICES_MAX  6u      /* HANDOFF 5.1: 4-6; the count in use is set at init (plan 04-02 checkpoint) */
#define NPIQ_FM_FB_MAX      7u
#define NPIQ_FM_LEVEL_MAX  99u
#define NPIQ_FM_COARSE_MAX 31u      /* 0 = x0.5, n = xn */
#define NPIQ_FM_FINE_MAX   99u      /* + fine % of the coarse ratio */
#define NPIQ_FM_DETUNE_MAX 50       /* cents, either way */
#define NPIQ_FM_VEL_MAX     7u
#define NPIQ_FM_TIME_MAX 10000u     /* ms, attack / decay / release */
#define NPIQ_FM_MONO_STACK  8u      /* held notes remembered in mono-legato (last-note priority) */
#define NPIQ_FM_XFADE      32u      /* samples: a retriggered or stolen voice's old sound fades over this */

enum npiq_fm_mode { NPIQ_FM_POLY, NPIQ_FM_MONO };

typedef struct npiq_fm_op_set {
    uint8_t coarse;        /* 0..31 */
    uint8_t fine;          /* 0..99 */
    int8_t detune;         /* cents, -50..+50 */
    uint8_t level;         /* 0..99: amplitude 2^((level - 99) / 8), 0 = off */
    uint8_t vel_sens;      /* 0..7: gain_dB = -(s / 7) x 40 x (127 - vel) / 126 */
    uint8_t sustain;       /* 0..99, same curve as level; 0: the decay falls to silence */
    uint16_t attack;       /* ms, 0..10 000: linear in amplitude, 0 = full at the note's own sample */
    uint16_t decay;        /* ms, 0..10 000: full level to sustain, exponential (a straight line in dB) */
    uint16_t release;      /* ms, 0..10 000: time to fall 60 dB, exponential */
} npiq_fm_op_set;

typedef struct npiq_fm_patch {
    npiq_fm_op_set op[NPIQ_FM_OPS];   /* op[0] = operator 1 .. op[3] = operator 4 (feedback) */
    uint8_t alg;           /* 0..7 (docs/FM.md) */
    uint8_t fb;            /* 0..7 */
    uint8_t mode;          /* enum npiq_fm_mode */
    uint8_t level;         /* 0..99: the voice's output, same curve */
    uint8_t table;         /* TUNING 0..15 */
    uint8_t ref;           /* TUNING reference pitch class 0..11 */
    uint8_t bandlimit;     /* 0/1: cap the modulation index at each note so the spectrum stays under 0.45 Fs
                            * (Carson's rule; docs/FM.md "Aliasing"); 1 in npiq_fm_patch_init */
    uint8_t pad;
    npiq_pmod_cfg pmod;    /* DRIFT, glide, vibrato; each voice seeds its DRIFT with seed ^ (0x9E3779B9 (voice + 1)) */
} npiq_fm_patch;

#endif
