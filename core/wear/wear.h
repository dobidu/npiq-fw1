/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - WEAR (plan 05-02, docs/WEAR.md, HANDOFF 5.4): the signal-degradation chain on the master bus, between
 * the TRACK mix and the limiter, in this fixed order:
 *
 *   saturation -> rate reduction -> bit reduction -> wow/flutter -> noise/crackle -> compressor
 *
 * One macro 0..100 % walks the chain in that order (each stage on its own stretch of the macro), and each stage can
 * be set on its own (the master block, core/seq/pattern.h npiq_master_signal). WEAR off (every target and every
 * smoothed amount 0) costs one compare a call and leaves the bus untouched, bit for bit.
 *
 * Control runs on a tick of NPIQ_WEAR_TICK frames aligned to the frame count since init, so a render split into
 * any blocks gives the same output: a new target takes effect at the next tick. Saturation, wow/flutter, noise and
 * the compressor ramp their amount per tick (one pole, 8 ticks to 63 %) and interpolate their per-frame
 * coefficients linearly across the tick; rate and bits step at a tick. No libm, no allocation, no division on the
 * audio path except the ADAA one (on a sample that crosses the saturation's knee) and the compressor's ratio
 * (once a tick). */
#ifndef NPIQ_WEAR_H
#define NPIQ_WEAR_H

#include <stdint.h>
#include "../util/hot.h"
#include "../seq/pattern.h"

/* the stages, in chain order (the master block's stage[] uses the same indices) */
enum { NPIQ_WEAR_SAT, NPIQ_WEAR_RATE, NPIQ_WEAR_BITS, NPIQ_WEAR_WOW, NPIQ_WEAR_NOISE, NPIQ_WEAR_COMP };

#define NPIQ_WEAR_TICK 32u                  /* frames: the control tick (as the pitch modulation's) */
#define NPIQ_WEAR_RING 128u                 /* frames: the wow/flutter delay ring (int16 stereo, 512 B) */
typedef char npiq_wear_ring_pow2[(NPIQ_WEAR_RING & (NPIQ_WEAR_RING - 1u)) == 0u ? 1 : -1];

/* Fs = 24 MHz / 544 = 44117.647 Hz throughout (as core/mix/limiter.h) */
/* the amounts' ramp: 1 - exp(-1/8) a tick: 63 % in 8 ticks (5.8 ms); within NPIQ_WEAR_SNAP of its target it snaps */
#define NPIQ_WEAR_RAMP 0.117503097f
#define NPIQ_WEAR_SNAP 1e-4f
/* inputs beyond this are taken as this; NaN as 0 (entry sanitising: no WEAR state ever holds a non-finite value) */
#define NPIQ_WEAR_BIG 1e30f

/* saturation: drive 0 -> +18 dB; the cubic S(u) = u - (4/27) u^3 for |u| <= 1.5, +-1 beyond (slope 1 at 0, flat at
 * the knee); make-up so a -12 dBFS sine keeps its level (table in wear.c, per dB of drive) */
#define NPIQ_WEAR_SAT_DB 18.0f
#define NPIQ_WEAR_KNEE 1.5f
/* ADAA: a crossing of the knee with |du| below this uses the curve at the midpoint (no cancellation) */
#define NPIQ_WEAR_ADAA_EPS 1e-3f
/* rate: held rate Fs (2000 / Fs)^a: log2(2000 / Fs) = -4.46328394 */
#define NPIQ_WEAR_RATE_L2 (-4.46328394f)
/* bits: 24 - 20 a; the quantiser's input held to +-NPIQ_WEAR_BITS_FS (headroom over full scale, so the stage does not
 * clip a hot bus at small amounts) */
#define NPIQ_WEAR_BITS_TOP 24.0f
#define NPIQ_WEAR_BITS_SPAN 20.0f
#define NPIQ_WEAR_BITS_FS 4.0f
/* wow/flutter: wow 0.6 Hz +-1.0 ms, flutter 7 Hz +-0.05 ms at 100 %; the phases step once a tick (f x 32 / Fs);
 * the delay sits at NPIQ_WEAR_WOW_D0 frames, so the read stays within 1.7 .. 94.3 frames of the write */
#define NPIQ_WEAR_WOW_INC 0.0004352f
#define NPIQ_WEAR_FLUT_INC 0.00507733333f
#define NPIQ_WEAR_WOW_DEPTH 44.1176471f
#define NPIQ_WEAR_FLUT_DEPTH 2.20588235f
#define NPIQ_WEAR_WOW_D0 48.0f
/* the ring holds int16 at this scale: +-2.0 full range (6 dB over full scale), quantisation ~-95 dBFS RMS */
#define NPIQ_WEAR_RING_SCALE 16384.0f
#define NPIQ_WEAR_RING_INV (1.0f / 16384.0f)
/* noise: hiss RMS -72 -> -36 dBFS: 2^(-11.9589411 + 5.97947057 a), faded in over the first 5 % of the amount;
 * white noise through a one-pole lowpass (coefficient 1/2, a gentle tilt), scaled by 3 to unit RMS; crackle 0 -> 20
 * a second: the chance of one click in a tick is 20 x 32 / Fs x a */
#define NPIQ_WEAR_HISS_L2 (-11.9589411f)
#define NPIQ_WEAR_HISS_SPAN_L2 5.97947057f
#define NPIQ_WEAR_CRACKLE_P 0.0145066667f
#define NPIQ_WEAR_SEED 0x5745A12Eu          /* the noise's LCG, set at init only */
/* the wet of wow/flutter and the hiss's fade: min(1, 20 a); the wow's wet slews at most 1/4 a tick */
#define NPIQ_WEAR_FADE 20.0f
#define NPIQ_WEAR_WET_SLEW 0.25f
/* compressor: peak detector, one pole each way: attack 1 ms, release 100 ms (1 - exp(-1 / (t Fs))); threshold
 * 0 -> -24 dBFS, ratio 1 -> 10, make-up half the threshold's depth (12 dB at 100 %); levels in log2 units
 * (dB x 0.166096405) */
#define NPIQ_WEAR_COMP_ATT 0.0224117078f
#define NPIQ_WEAR_COMP_REL 0.00022664098f
#define NPIQ_WEAR_COMP_THR_L2 (-3.98631371f)
#define NPIQ_WEAR_COMP_MK_L2 1.99315686f
#define NPIQ_WEAR_COMP_RATIO 9.0f
#define NPIQ_WEAR_COMP_FLOOR 1e-6f          /* the detector snaps to 0 below this (no subnormals) */

typedef struct npiq_wear {
    uint32_t frame;          /* frames since init (wraps): the tick's phase */
    uint32_t want;           /* 1 while any stage's target is not 0 */
    uint32_t on;             /* the stages running this tick (bit k = stage k) */
    uint32_t fresh;          /* the stages that turned on at this tick: their state set from their first input */
    float tgt[NPIQ_WEAR_STAGES];   /* targets 0..1, from the master block (npiq_wear_set) */
    float amt[NPIQ_WEAR_STAGES];   /* the amounts in force, ramped per tick (rate, bits: the target at a tick) */
    /* saturation: y = dry x + post S_adaa(drive x); each coefficient and its per-frame step across the tick */
    float s_drive, s_drive_i, s_post, s_post_i, s_dry, s_dry_i;
    float s_drive_e, s_post_e, s_dry_e;   /* the values at the tick's end: landed on exactly at the next tick */
    float s_u[2];            /* the last drive input per channel (ADAA history) */
    /* rate: phase accumulator; a new sample is held each time it wraps */
    float r_inc, r_ph, r_hold[2];
    /* bits: levels per unit and their size */
    float b_iq, b_q;
    /* wow/flutter: the delay in frames and the wet, each with its per-frame step; the two phases (turns) */
    float w_d, w_d_i, w_wet, w_wet_i, w_ph_wow, w_ph_flut;
    float w_d_e, w_wet_e;
    uint32_t w_wr;           /* the ring's write index (free running, masked) */
    uint32_t w_fill;         /* ticks since the stage turned on (the wet waits for a full ring) */
    /* noise/crackle */
    float n_lev, n_lp[2], n_crk_amp;
    uint32_t n_rng;          /* the noise's own LCG */
    uint32_t n_crk_at;       /* the frame a click starts (frame count), its 3 frames decaying */
    /* compressor: the detector, the gain and its per-frame step */
    float c_env, c_gain, c_gain_i, c_gain_e;
    int16_t ring[2u * NPIQ_WEAR_RING];
} npiq_wear;

/* RAM: the chain's state stays within 900 B (plan 05-02 audit S2) */
typedef char npiq_wear_size[sizeof(npiq_wear) <= 900u ? 1 : -1];

/* WEAR off, state cleared, the noise seeded (the engine's init; a panic, a stop or a pattern change keeps it) */
void npiq_wear_init(npiq_wear *w);

/* the targets from a master block (the engine's wear_take, at a call's start when the block changed): each stage's
 * own setting, or its stretch of the macro. They take effect at the next tick */
void npiq_wear_set(npiq_wear *w, const npiq_master_signal *b);

/* one stage's amount 0..1 for a macro 0..100 % (its stretch; exposed for the tests and the SIGNAL screen) */
float npiq_wear_macro_amount(uint32_t stage, uint32_t macro);

/* m stereo frames of the bus x (2m floats), in place */
void npiq_wear_run(npiq_wear *w, float *x, uint32_t m);

#endif
