/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - MIDI Tuning Standard SysEx into the user TUNING tables (plan 04-09, docs/MIDI.md "MTS").
 *
 * The MIDI 1.0 Detailed Specification's MIDI Tuning Standard (MMA, 1992; and the 1999 scale/octave additions,
 * CA-020/021). A frame is given as the bytes between F0 and F7, as the platform's app_sysex hands them over.
 * Accepted:
 *   scale/octave 1-byte   7E|7F dev 08 08 ff gg hh ss x12          19 bytes; ss 0x40 = 0, 1 cent a step (-64..+63)
 *   scale/octave 2-byte   7E|7F dev 08 09 ff gg hh (msb lsb) x12   31 bytes; 14 bits, 0x2000 = 0, +-100 cents
 *   bulk tuning dump      7E dev 08 01 tt name[16] (xx yy zz) x128 cs                406 bytes
 *   single note change    7F dev 08 02 tt ll (kk xx yy zz) x ll                       6 + 4 ll bytes
 *   the same, banked      7E|7F dev 08 07 bb tt ll (kk xx yy zz) x ll                 7 + 4 ll bytes, bank 0 only
 * A frequency word xx yy zz is note xx plus yyzz / 16384 of a semitone; 7F 7F 7F is "no change".
 *
 * One rule for every form: the 12 absolute offsets per pitch class C..B are built, C's is subtracted from all (a
 * table's degree 0 is always 0, tuning.h), and the result goes through npiq_tuning_set_user (clamp to +-200 cents).
 * Classes a frame does not set keep the table's current values. The target: tuning program tt 0-7 -> user table
 * 8 + tt; scale/octave (no program) -> table 8 (user1). The device ID is not filtered (any 0x00-0x7F).
 * Conversions, in hundredths of a cent, rounded half away from zero, integer only (no libm, no 64-bit):
 *   1-byte ss            (ss - 64) x 100
 *   2-byte v (14 bits)   round((v - 8192) x 10000 / 8192)
 *   frequency word       round(((xx - note) x 16384 + yyzz) x 10000 / 16384), against the note it tunes
 *
 * Not for the audio path (the UI's main loop; not NPIQ_HOT, not RAM code). Writes nothing unless the whole frame is
 * valid. */
#ifndef NPIQ_MTS_H
#define NPIQ_MTS_H

#include <stdint.h>
#include "tuning.h"

#define NPIQ_MTS_BULK_LEN   406u
#define NPIQ_MTS_SCALE1_LEN  19u
#define NPIQ_MTS_SCALE2_LEN  31u

enum npiq_mts_kind {
    NPIQ_MTS_NONE,          /* not an MTS frame: the parser returned 0 */
    NPIQ_MTS_SCALE1,        /* 08 08 */
    NPIQ_MTS_SCALE2,        /* 08 09 */
    NPIQ_MTS_BULK,          /* 08 01 */
    NPIQ_MTS_NOTE,          /* 08 02 */
    NPIQ_MTS_NOTE_BANKED    /* 08 07 */
};

enum npiq_mts_refusal {
    NPIQ_MTS_OK,            /* written */
    NPIQ_MTS_LENGTH,        /* truncated, or longer than the form */
    NPIQ_MTS_BYTE,          /* a byte >= 0x80 inside the frame */
    NPIQ_MTS_CHECKSUM,      /* bulk dump: the checksum does not match */
    NPIQ_MTS_PROGRAM,       /* tuning program 8-127, or a bank other than 0: no user table there */
    NPIQ_MTS_REFUSALS
};

typedef struct npiq_mts_result {
    uint32_t kind;              /* enum npiq_mts_kind */
    uint32_t refused;           /* enum npiq_mts_refusal; NPIQ_MTS_OK when a table was written */
    uint32_t table;             /* the table written (8-15), or the one addressed */
    uint32_t changes;           /* values the frame set (classes, or single-note entries) */
    uint32_t nochange;          /* 7F 7F 7F entries, skipped */
    uint32_t clamped;           /* values npiq_tuning_set_user clamped (beyond +-200 cents after C's subtraction) */
    uint32_t octave_mismatch;   /* bulk: pitch classes whose other octaves differ from C4's octave by > 1 cent */
} npiq_mts_result;

/* Parse one SysEx frame p[0..n) (between F0 and F7) into bank. Returns 1 when the frame is an MTS message this
 * parser knows (r->kind != NPIQ_MTS_NONE): written (r->refused == NPIQ_MTS_OK) or refused for the reason in
 * r->refused, in which case nothing is written. Returns 0 for anything else (another manufacturer or sub-ID, a
 * frame too short to tell), with r->kind NPIQ_MTS_NONE and nothing written. r is always filled; p is never read past
 * n. */
int npiq_mts_parse(npiq_tuning_bank *b, const uint8_t *p, uint32_t n, npiq_mts_result *r);

/* The conversions above, exposed for the tests. */
int32_t npiq_mts_freq_hundredths(uint32_t note, uint32_t xx, uint32_t yy, uint32_t zz);
int32_t npiq_mts_scale2_hundredths(uint32_t msb, uint32_t lsb);

#endif
