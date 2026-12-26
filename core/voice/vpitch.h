/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - a pitched TRACK's PITCH DEVIATION in its voice pool (plan 04-07, docs/PITCH.md "PITCH per TRACK").
 *
 * Shared by the FM and CLOUD pools and the engine (static inline: no call across RAM code and XIP, whichever way each
 * is placed on the FM-1). Audio path: no allocation, lock, I/O, libm. */
#ifndef NPIQ_VPITCH_H
#define NPIQ_VPITCH_H

#include <stdint.h>
#include "../seq/pattern.h"
#include "../pitch/pmod.h"
#include "../pitch/tuning.h"
#include "../util/hot.h"

/* A note's whole pitch (TUNING pitch + RICOCHET rise), in cents from A4, is held within MIDI notes 0..127 in 12-TET:
 * the range every pitch test and the aliasing audits cover (plan 04-07 AC-2). A pitch inside it is unchanged. */
#define NPIQ_VPITCH_LO (-6900.0f)   /* MIDI 0 */
#define NPIQ_VPITCH_HI  (5800.0f)   /* MIDI 127 */

NPIQ_INLINE float npiq_vpitch_clamp(float c)
{
    if (c < NPIQ_VPITCH_LO)
        return NPIQ_VPITCH_LO;
    return c > NPIQ_VPITCH_HI ? NPIQ_VPITCH_HI : c;
}

/* The pitch modulation settings in force: the patch's (tp NULL or own 0), or the block's over them (own 1; the
 * patch's DRIFT seed is kept: npiq_pmod_set does not reseed anyway). The block's cents (plan 07-01) always. */
NPIQ_INLINE npiq_pmod_cfg npiq_vpitch_cfg(const npiq_track_pitch *tp, const npiq_pmod_cfg *patch)
{
    /* field by field (no struct copy): clang 4.0.1 made "c = *patch" plus the cents store a memcpy call, which core/
     * cannot link. The PITCH DEVIATION (plan 07-01) acts whatever own is */
    npiq_pmod_cfg c;
    uint32_t own = tp && tp->own;
    c.drift_rate = own ? tp->drift_rate : patch->drift_rate;
    c.glide_ms = own ? tp->glide_ms : patch->glide_ms;
    c.vib_rate = own ? tp->vib_rate : patch->vib_rate;
    c.vib_delay_ms = own ? tp->vib_delay_ms : patch->vib_delay_ms;
    c.drift_depth = own ? tp->drift_depth : patch->drift_depth;
    c.vib_depth = own ? tp->vib_depth : patch->vib_depth;
    c.off = tp ? tp->cents : patch->off;
    c.pad = 0;
    c.seed = patch->seed;
    return c;
}

/* The pitch a voice's npiq_pmod_hold gives its next sample, cents: at a tick boundary the next tick's start value
 * (b), inside a tick the held value (a). */
NPIQ_INLINE float npiq_vpitch_now(const npiq_pmod *m)
{
    return m->j == 0u ? m->b : m->a;
}

/* cents -> tenths of a cent, rounded, held to int16 */
NPIQ_INLINE int32_t npiq_vpitch_tenths(float c)
{
    float x = c * 10.0f;
    if (x > 32767.0f)
        return 32767;
    if (x < -32767.0f)
        return -32767;
    return (int32_t)(x >= 0.0f ? x + 0.5f : x - 0.5f);
}

/* The PITCH screen's word for one voice (engine.h, pitch_word): bits 0-6 the note, bit 7 sounding, bits 16-31 the
 * whole DEVIATION from 12-TET in tenths of a cent (int16, held at +-3276.7 cents). */
#define NPIQ_PW_ON 0x80u

NPIQ_INLINE uint32_t npiq_vpitch_word(uint32_t note, uint32_t on, int32_t dev10)
{
    return (note & 127u) | (on ? NPIQ_PW_ON : 0u) | ((uint32_t)(uint16_t)(int16_t)dev10 << 16);
}

NPIQ_INLINE int32_t npiq_pw_dev10(uint32_t w)
{
    return (int32_t)(int16_t)(uint16_t)(w >> 16);
}

#endif
