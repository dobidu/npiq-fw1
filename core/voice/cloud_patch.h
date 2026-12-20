/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the CLOUD patch: the settings a pattern stores and the pool prepares (plan 04-08: apart from cloud.h so the
 * pattern can hold one; cloud.h includes it) */
#ifndef NPIQ_CLOUD_PATCH_H
#define NPIQ_CLOUD_PATCH_H

#include <stdint.h>
#include "../pitch/pmod.h"

#define NPIQ_CLOUD_OSC_MAX     2u      /* oscillators a voice (the patch's osc, 1..2): Carlos, 04-04 checkpoint,
                                        * provisional until the M0 calibration (docs/BUDGETS.md) */
#define NPIQ_CLOUD_VOICES_MAX  2u      /* HANDOFF 5.1 asks 4; 2 by cost (Carlos, 04-04 checkpoint, provisional until the
                                        * M0 calibration); the count in use is set at init */
#define NPIQ_CLOUD_SPREAD_MAX  100u    /* cents, the whole spread (oscillators from -S/2 to +S/2) */
#define NPIQ_CLOUD_TUNE_MAX    1200    /* cents, either way */
#define NPIQ_CLOUD_WIDTH_MIN   5u      /* pulse width, % */
#define NPIQ_CLOUD_WIDTH_MAX   95u
#define NPIQ_CLOUD_RESO_MAX    99u
#define NPIQ_CLOUD_FENV_MAX    96      /* semitones, either way */
#define NPIQ_CLOUD_KEY_MAX     100u    /* keytrack, % */
#define NPIQ_CLOUD_LEVEL_MAX   99u
#define NPIQ_CLOUD_VEL_MAX     7u
#define NPIQ_CLOUD_TIME_MAX    10000u  /* ms, attack / decay / release */
#define NPIQ_CLOUD_XFADE       32u     /* samples: a retriggered or stolen voice's old sound fades over this */

enum npiq_cloud_wave { NPIQ_CLOUD_SAW, NPIQ_CLOUD_PULSE };

typedef struct npiq_cloud_env_set {
    uint16_t attack;       /* ms, 0..10 000: linear; 0 = full at the note's own sample */
    uint16_t decay;        /* ms, 0..10 000: full to sustain, exponential */
    uint16_t release;      /* ms, 0..10 000: time to fall 60 dB, exponential */
    uint8_t sustain;       /* 0..99: 2^((s - 99) / 8), 0 = the decay falls to silence */
    uint8_t pad;
} npiq_cloud_env_set;

typedef struct npiq_cloud_patch {
    npiq_cloud_env_set amp;    /* the amplitude envelope */
    npiq_cloud_env_set flt;    /* the filter envelope (0..1, times fenv) */
    int16_t tune;          /* cents, -1200..+1200, on every oscillator */
    uint8_t wave;          /* enum npiq_cloud_wave */
    uint8_t width;         /* pulse width, 5..95 % */
    uint8_t osc;           /* oscillators, 1..NPIQ_CLOUD_OSC_MAX */
    uint8_t spread;        /* cents, 0..100: the oscillators sit in equal steps from -spread/2 to +spread/2 */
    uint8_t cutoff;        /* 0..127, as a MIDI note's pitch (69 = 440 Hz) */
    uint8_t reso;          /* 0..99 */
    int8_t fenv;           /* semitones, -96..+96: the filter envelope's reach */
    uint8_t key;           /* 0..100 %: how far the cutoff follows the note (100: one semitone a semitone) */
    uint8_t level;         /* 0..99: 2^((level - 99) / 8), 0 = off */
    uint8_t vel_sens;      /* 0..7: gain in dB = -(s / 7) x 40 x (127 - vel) / 126, npiq_fm_vel's curve */
    uint8_t table;         /* TUNING 0..15 */
    uint8_t ref;           /* TUNING reference pitch class 0..11 */
    uint8_t phase_reset;   /* 0/1: every oscillator's phase to 0 at a note (default 0: phases run free; docs/CLOUD.md) */
    uint8_t pad;
    npiq_pmod_cfg pmod;    /* glide, vibrato on the note; DRIFT depth and rate on every oscillator, each its own walk */
} npiq_cloud_patch;

#endif
