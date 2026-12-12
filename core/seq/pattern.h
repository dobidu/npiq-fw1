/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the sequencer's data: steps, TRACK settings, param-locks (docs/SEQ.md). */
#ifndef NPIQ_PATTERN_H
#define NPIQ_PATTERN_H

#include <stdint.h>

#define NPIQ_TRACKS      4u
#define NPIQ_TRACK_KIT   0u
#define NPIQ_STEPS_MAX   64u
#define NPIQ_KIT_INSTR   8u
#define NPIQ_LOCKS_MAX   16u      /* per TRACK pattern (HANDOFF 5.2: up to 16 param-locks; revisit with real RAM) */

/* step flags */
#define NPIQ_STEP_FILL      0x01u /* plays only while fill is on */
#define NPIQ_STEP_RICOCHET  0x02u /* reserved: 03-02 */

/* divisors: ticks per step (384 per beat) */
enum npiq_div { NPIQ_DIV_32, NPIQ_DIV_16T, NPIQ_DIV_16, NPIQ_DIV_8T, NPIQ_DIV_8, NPIQ_DIV_4, NPIQ_DIVS };

/* lockable parameters */
enum npiq_lock_param { NPIQ_LOCK_TIME, NPIQ_LOCK_VEL, NPIQ_LOCK_PARAMS };

typedef struct npiq_step {
    uint8_t on;
    uint8_t kit;           /* KIT: the instruments it plays, bit i = instrument i (several at once); others: unused */
    uint8_t note;          /* MIDI note */
    uint8_t vel;           /* 1..127 */
    uint8_t prob;          /* 0..100 % */
    uint8_t cond_a, cond_b;/* plays on loop A of every B (1..B); B = 0: always */
    uint8_t flags;
} npiq_step;

typedef struct npiq_lock {
    uint8_t step, param;
    int16_t value;         /* NPIQ_LOCK_TIME: tenths of ms; NPIQ_LOCK_VEL: 1..127 */
} npiq_lock;

typedef struct npiq_track_cfg {
    npiq_step step[NPIQ_STEPS_MAX];
    npiq_lock lock[NPIQ_LOCKS_MAX];
    uint8_t nlocks;
    uint8_t length;        /* 1..64 */
    uint8_t div;           /* enum npiq_div */
    uint8_t jitter;        /* 0..100 % of half a step */
    uint8_t live;          /* 0: JITTER seed fixed (repeats every loop); 1: live */
    int16_t drag10;        /* DRAG, tenths of ms (+ late) */
    uint32_t seed;
} npiq_track_cfg;

#endif
