/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - one note event for a voice pool (plan 04-06). The FM and CLOUD pools take the same event (npiq_fm_event
 * and npiq_cloud_event are this type), so the engine routes both TRACKS with one piece of code (docs/CORE.md,
 * "Note routing"). */
#ifndef NPIQ_VEV_H
#define NPIQ_VEV_H

#include <stdint.h>

enum npiq_vev_type { NPIQ_VEV_ON, NPIQ_VEV_OFF, NPIQ_VEV_ALL_OFF };

typedef struct npiq_vev {
    uint16_t offset;       /* sample in the render call, in order */
    uint8_t type;          /* enum npiq_vev_type (= the pool's own enum, value for value) */
    uint8_t note;          /* 0..127 */
    uint8_t vel;           /* 1..127 (note-on) */
    uint8_t pad;
    int16_t cents;         /* note-on: pitch offset added to the note's TUNING pitch (RICOCHET rise, plan 04-07); the
                            * sequencer's k x rise, live notes 0 */
} npiq_vev;                /* 8 bytes */

typedef char npiq_vev_size[sizeof(npiq_vev) == 8u ? 1 : -1];

#endif
