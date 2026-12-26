/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - a project in a file (plan 07-02, docs/PROJECT-FORMAT.md): the pattern, the SCENES A and B, the morph and
 * the tempo, as versioned sections. No platform header: the format is tested on the host on its own; the app writes
 * it with plat_file_* and reads it in place (plat_file_data).
 *
 * Main loop only: never on the audio thread (no allocation, no I/O of its own; the caller's put does the writing). */
#ifndef NPIQ_PROJECT_H
#define NPIQ_PROJECT_H

#include <stdint.h>
#include "../../core/seq/pattern.h"
#include "../../core/seq/scene.h"

#define NPIQ_PROJECT_MAGIC 0x5051504Eu   /* "NPQP", little-endian */
#define NPIQ_PROJECT_MAJOR 1u            /* a layout or meaning change: a new decoder, or the old one refused */
#define NPIQ_PROJECT_MINOR 0u            /* a section added: older readers skip it */
#define NPIQ_PROJECT_HEAD 16u            /* magic, major, minor, sections, head bytes, layout word */
#define NPIQ_PROJECT_SECT 8u             /* a section's head: tag, flags, length */

enum npiq_project_tag { NPIQ_PT_PATTERN = 1, NPIQ_PT_SCENE_A = 2, NPIQ_PT_SCENE_B = 3, NPIQ_PT_MORPH = 4 };
#define NPIQ_PROJECT_MORPH_BYTES 8u      /* morph (1), 3 reserved, tempo in hundredths of a BPM (4) */

/* the whole file's size, every section written (v1.0) */
#define NPIQ_PROJECT_BYTES (NPIQ_PROJECT_HEAD + 4u * NPIQ_PROJECT_SECT + (uint32_t)sizeof(npiq_pattern) + \
                            2u * (uint32_t)sizeof(npiq_scene) + NPIQ_PROJECT_MORPH_BYTES)

/* what is read (decode, into the caller's) and written (encode, from the caller's) */
typedef struct npiq_project {
    npiq_pattern *pat;
    npiq_scene *a, *b;
    uint32_t morph;                      /* 0..100 */
    uint32_t bpm100;                     /* NPIQ_BPM100_MIN..MAX */
} npiq_project;

enum npiq_project_err {
    NPIQ_PE_OK = 0,
    NPIQ_PE_SHORT = -1,                  /* fewer bytes than the head, or a section running past the end */
    NPIQ_PE_MAGIC = -2,                  /* not a project */
    NPIQ_PE_NEWER = -3,                  /* a newer major version: refused, never written over (a locked slot) */
    NPIQ_PE_LAYOUT = -4,                 /* this major, another layout word: a build that broke the rule */
    NPIQ_PE_HEAD = -5,                   /* the head's own fields out of range */
    NPIQ_PE_PATTERN = -6,                /* no pattern section, or one of another size */
    NPIQ_PE_WRITE = -7                   /* encode: the caller's put failed */
};

/* the layout word (project_layout.h's values hashed, FNV-1a 32) */
uint32_t npiq_project_layout(void);

/* zlib's crc32 (as fm1-base's plat_file_commit checks it): crc = npiq_project_crc(crc, p, n), from 0 */
uint32_t npiq_project_crc(uint32_t crc, const uint8_t *p, uint32_t n);

/* The file into put(ctx, off, src, n), in order, from the caller's state (read only); *crc gets the CRC of all of it.
 * Returns the byte count (NPIQ_PROJECT_BYTES), or NPIQ_PE_WRITE if a put returned nonzero (stopping there). */
typedef int (*npiq_project_put)(void *ctx, uint32_t off, const void *src, uint32_t n);
int npiq_project_encode(const npiq_project *in, npiq_project_put put, void *ctx, uint32_t *crc);

/* n bytes at p checked whole first; on any error nothing of out is written. Then: the pattern copied in and made safe
 * (npiq_pattern_sanitize); each SCENE copied and made safe, or taken from the pattern if its section is missing or of
 * another size; morph held at 0..100 (missing: 0), tempo at NPIQ_BPM100_MIN..MAX (missing: out->bpm100 kept). Unknown
 * sections are skipped; a repeated one: the first counts. Returns how many fields were made safe (>= 0), or an error. */
int npiq_project_decode(const uint8_t *p, uint32_t n, npiq_project *out);

/* n bytes at p checked as decode checks them, nothing written: NPIQ_PE_OK if decode would take them, else its error
 * (the app's locked slots) */
int npiq_project_check(const uint8_t *p, uint32_t n);
/* the major version of n bytes at p, if they hold a project's head (0: not a project) */
uint32_t npiq_project_major(const uint8_t *p, uint32_t n);

#endif
