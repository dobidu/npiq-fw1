/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the mix bus (plan 05-01, docs/MIX.md): each TRACK's SIGNAL block (level, pan, sends) turned into gains,
 * and a TRACK's chunk put into the dry stereo bus and the two mono send buses. Gains move by a linear ramp of
 * NPIQ_MIX_RAMP samples, counted in samples across chunks and calls, so the output never depends on how the render
 * is split. No libm, no division on the audio path, no struct copies. */
#ifndef NPIQ_MIX_H
#define NPIQ_MIX_H

#include <stdint.h>
#include "../util/hot.h"
#include "../seq/pattern.h"

/* a changed gain reaches its target in this many samples (1.45 ms), from wherever it was */
#define NPIQ_MIX_RAMP 64u
typedef char npiq_mix_ramp_pow2[(NPIQ_MIX_RAMP & (NPIQ_MIX_RAMP - 1u)) == 0u ? 1 : -1];

enum { NPIQ_MIX_L, NPIQ_MIX_R, NPIQ_MIX_ECHO, NPIQ_MIX_REV, NPIQ_MIX_GAINS };

/* one TRACK's gains on the bus: current, target, per-sample step while ramping, samples of ramp left */
typedef struct npiq_mix_ch {
    float g[NPIQ_MIX_GAINS];     /* now: L, R (level x pan), echo, reverb (level x send) */
    float tgt[NPIQ_MIX_GAINS];
    float step[NPIQ_MIX_GAINS];
    uint32_t left;               /* 0: holding exactly at tgt */
} npiq_mix_ch;

/* the gains a SIGNAL block asks for (level table x pan table; sends post-level, pre-pan) */
void npiq_mix_gains(const npiq_track_signal *b, float g[NPIQ_MIX_GAINS]);

/* a new block for the TRACK: now != 0 sets the gains at once (init); else a gain that differs from where the TRACK
 * is heading ramps to it over NPIQ_MIX_RAMP samples, from the gain reached (no jump); an unchanged one never ramps */
void npiq_mix_set(npiq_mix_ch *c, const npiq_track_signal *b, uint32_t now);

/* 1 while the TRACK sends anything (now or where it is heading) */
uint32_t npiq_mix_sends(const npiq_mix_ch *c);

/* The KIT's stereo chunk, in place in mix (2m floats): L x gL, R x gR; with sends != 0 its mono (L + R) / 2 (taken
 * before its pan) x the echo and reverb gains written into se and sr (m floats each): the KIT is the first TRACK on
 * the send buses, so it sets them and no chunk needs them zeroed first */
void npiq_mix_stereo(npiq_mix_ch *c, float *mix, uint32_t m, uint32_t sends, float *se, float *sr);

/* A pool's mono chunk o (m floats) added into mix x gL / gR (after what is there) and, with sends != 0, into se / sr;
 * o is zeroed for the next chunk */
void npiq_mix_mono(npiq_mix_ch *c, float *o, float *mix, uint32_t m, uint32_t sends, float *se, float *sr);

/* m samples of a TRACK that adds nothing this chunk (plan 06-01: the TAPE while silent): the ramp moves on exactly as
 * npiq_mix_mono's would (each gain follows from its target, step and the samples left) */
void npiq_mix_skip(npiq_mix_ch *c, uint32_t m);

#endif
