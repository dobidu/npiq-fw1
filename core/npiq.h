/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - core/'s public interface.
 *
 * core/ is pure C99: no SDK, no platform header, no allocation, no I/O, no locks, no libm, no mutable
 * globals. Everything lives in an npiq_engine the caller owns. See docs/CORE.md. */
#ifndef NPIQ_H
#define NPIQ_H

#include <stdint.h>
#include "engine.h"

/* The FM-1's sample rate: 24 MHz / 544 = 44117.647... Hz (HANDOFF section 3). */
#define NPIQ_FS_NUM      24000000u
#define NPIQ_FS_DEN      544u
#define NPIQ_FS_NOMINAL  44118u          /* the integer rate written in WAV headers */

/* master_q12 at unity (fm1-base plat_master: 0..4096). */
#define NPIQ_MASTER_UNITY 4096u

/* Set up an engine from a seed. Same seed, same output, bit for bit, on the same binary. */
void npiq_init(npiq_engine *e, uint32_t seed);

/* Render n stereo frames, interleaved L R, 24-bit in int32 (+-8388607): the same shape as fm1-base's
 * app_render (plat.h), which calls it from the audio interrupt. master_q12: 0..4096 (4096 = unity,
 * higher values count as 4096), read once per call. Any n, including 0 (writes nothing); the output
 * does not depend on how a render is split into calls. lr must hold 2 * n samples (the caller checks it:
 * nothing is checked here, in the audio interrupt). */
void npiq_render(npiq_engine *e, int32_t *lr, uint32_t n, uint32_t master_q12);

#endif
