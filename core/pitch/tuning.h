/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - TUNING: 12 offsets in cents per pitch class plus a reference note (HANDOFF 5.3, docs/PITCH.md).
 *
 * A table holds, for each degree above the reference note, its deviation from 12-TET in hundredths of a cent.
 * Degree 0 (the reference note's own pitch class) is always 0: the reference keeps its 12-TET pitch, and the other
 * eleven classes move around it. Tables 0-7 are factory tables (const, in flash), 8-15 are user tables (RAM, in
 * npiq_tuning_bank; later written by MTS SysEx).
 *
 * Concurrency: the write functions are not for the audio path. The render reads tunings only from data handed over
 * at a block start (docs/CORE.md, "Pattern handover"), never from a table the UI is writing. */
#ifndef NPIQ_TUNING_H
#define NPIQ_TUNING_H

#include <stdint.h>

#define NPIQ_TUNING_DEGREES   12u
#define NPIQ_TUNING_FACTORY    8u
#define NPIQ_TUNING_USER       8u
#define NPIQ_TUNINGS          (NPIQ_TUNING_FACTORY + NPIQ_TUNING_USER)
#define NPIQ_TUNING_OFF_MAX   20000   /* +-200.00 cents, hundredths of a cent */

/* factory tables */
enum npiq_tuning_id {
    NPIQ_TUNING_12TET,        /* GRID: all zero */
    NPIQ_TUNING_JUST,         /* 5-limit just intonation */
    NPIQ_TUNING_PYTHAGOREAN,  /* chain of 3/2 fifths, Eb..G# */
    NPIQ_TUNING_MEANTONE,     /* quarter-comma meantone, fifths of 5^(1/4), Eb..G# */
    NPIQ_TUNING_AUTHOR1,      /* 4-7: authorial tables, 12-TET placeholders until Carlos defines them */
    NPIQ_TUNING_AUTHOR2,      /*      (HANDOFF 12 #2) */
    NPIQ_TUNING_AUTHOR3,
    NPIQ_TUNING_AUTHOR4
};

typedef struct npiq_tuning {
    int16_t off[NPIQ_TUNING_DEGREES];   /* hundredths of a cent, deviation from 12-TET, degree 0 = 0 */
} npiq_tuning;

typedef struct npiq_tuning_bank {
    npiq_tuning user[NPIQ_TUNING_USER]; /* tables 8-15 */
} npiq_tuning_bank;

/* All user tables to 12-TET. Not for the audio path. */
void npiq_tuning_bank_init(npiq_tuning_bank *b);

/* Table idx (0-15); any other index gives table 0 (12-TET). Never NULL. */
const npiq_tuning *npiq_tuning_get(const npiq_tuning_bank *b, uint32_t idx);

/* Write user table idx (8-15): each offset clamped to +-NPIQ_TUNING_OFF_MAX, degree 0 forced to 0. Returns how
 * many values were changed by clamping or forcing, or -1 for a factory or bad index (nothing written).
 * Not for the audio path. */
int npiq_tuning_set_user(npiq_tuning_bank *b, uint32_t idx, const int16_t off[NPIQ_TUNING_DEGREES]);

/* The pitch of a MIDI note, in cents relative to A4 = 440 Hz:
 *   100 (note - 69) + off[(note - ref) mod 12] / 100 + extra
 * ref is the reference note's pitch class (0 = C .. 11 = B; taken mod 12). extra: RICOCHET rise, glide, DRIFT... */
float npiq_pitch_cents(const npiq_tuning *t, uint32_t ref, uint32_t note, float extra);

/* Cents relative to A4 -> turns per sample at Fs = 24 000 000 / 544 Hz, clamped to [NPIQ_PITCH_INC_MIN,
 * NPIQ_PITCH_INC_MAX]: 0.044 Hz (far below MIDI note 0 two octaves down, 2.04 Hz) to 0.45 Fs. */
#define NPIQ_PITCH_INC_MAX 0.45f
#define NPIQ_PITCH_INC_MIN 1e-6f
float npiq_pitch_inc(float cents);

#endif
