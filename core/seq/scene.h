/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - SCENES (plan 07-01, docs/SEQ.md "SCENES"): the full state of the three DEVIATIONS plus the mutes, two of
 * them (A and B), and the morph between them.
 *
 * A SCENE holds, per TRACK, DRAG and JITTER; per KIT instrument, DRAG and JITTER; the PITCH DEVIATION in cents (FM
 * and CLOUD; 0 on KIT and TAPE); the WEAR macro; and the mute mask. RICOCHET, the sound, the sends and the TAPE's
 * settings are not part of it (Carlos, 07-01).
 *
 * UI side only: npiq_scene_take and npiq_scene_apply read and write a pattern that the engine's handover then carries
 * to the render (docs/CORE.md "Pattern handover"); the render never calls them. 32-bit integer math, no libc. */
#ifndef NPIQ_SCENE_H
#define NPIQ_SCENE_H

#include <stdint.h>
#include "pattern.h"

#define NPIQ_SCENE_VERSION 1u      /* the layout below; 07-02 stores it with the SCENE */
#define NPIQ_SCENE_MORPH_MAX 100u  /* the morph, 0 (A) .. 100 (B) % */
#define NPIQ_SCENE_MUTE_AT 50u     /* the mutes are A's below it, B's from it */

typedef struct npiq_scene {
    int16_t drag10[NPIQ_TRACKS];          /* DRAG, tenths of ms (the TRACK's) */
    int16_t kit_drag10[NPIQ_KIT_INSTR];   /* DRAG per KIT instrument, tenths of ms */
    uint8_t jitter[NPIQ_TRACKS];          /* JITTER, 0..100 % */
    uint8_t kit_jitter[NPIQ_KIT_INSTR];   /* JITTER per KIT instrument, 0..100 % */
    int8_t cents[NPIQ_TRACKS];            /* PITCH DEVIATION, -50..50 (TRACKS 2 and 3, FM and CLOUD; 0 elsewhere) */
    uint8_t wear;                         /* the WEAR macro, 0..100 % */
    uint8_t mutes;                        /* bit t: TRACK t muted */
    uint8_t version;                      /* NPIQ_SCENE_VERSION */
    uint8_t pad;
} npiq_scene;                             /* 44 bytes */

typedef char npiq_scene_size[sizeof(npiq_scene) == 44u ? 1 : -1];

/* The SCENE fields of a pattern, clamped to their ranges (version set, pad zeroed). */
void npiq_scene_take(npiq_scene *s, const npiq_pattern *p);

/* Write into p the morph of a and b at m (0..100, held there): each number a + round((b - a) m / 100), half away from
 * zero (m 0 is exactly a, 100 exactly b; every field moves monotonically between them); the mutes are a's below 50
 * and b's from 50. Inputs out of range are clamped first. Nothing else in p changes (the WEAR stages, the PITCH
 * block's other fields, the SIGNAL block's other fields included). Not for the audio path. */
void npiq_scene_apply(const npiq_scene *a, const npiq_scene *b, uint32_t m, npiq_pattern *p);

/* 1 if the morph m is nearer B (m >= 50): the SCENE an edit goes to, the one the status band shows */
uint32_t npiq_scene_near_b(uint32_t m);

#endif
