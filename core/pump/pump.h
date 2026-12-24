/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - PUMP (plan 05-04, docs/PUMP.md): a key fires a ducking envelope; each TRACK other than the key's own is
 * pulled down by its amount, gain = 1 - depth x amount x env, before the mix bus (so its sends are ducked with it).
 *
 * The envelope follows the key's events, not the audio: a key event at sample n0 starts the attack at n0 exactly.
 * Attack: a linear rise from where env is to 1 over A samples (the sample n0 carries the first step). Hold: 1 for H
 * samples. Release: env x r each sample, r = e^(-1/tau), tau samples to 1/e; below NPIQ_PUMP_FLOOR it is 0 (idle).
 *
 * Block independence: everything is per sample. A chunk's key events go into a mask of offsets (one bit per sample:
 * sorted and de-duplicated by construction, nothing dropped; 32 B on the render's stack); each ducked TRACK walks the chunk from the same start
 * state with the same mask, so all of them see the same envelope sample for sample; the last walk commits the state
 * (or a walk with no buffer, when no TRACK is ducked). Depth and the amounts ramp over NPIQ_MIX_RAMP samples, counted
 * across chunks and calls, as the mix's gains. Settings change only at a call's start. No libm, no division per
 * sample, no struct copies. */
#ifndef NPIQ_PUMP_H
#define NPIQ_PUMP_H

#include <stdint.h>
#include "../util/hot.h"
#include "../seq/pattern.h"
#include "../seq/seq.h"
#include "../mix/mix.h"

/* Fs = 24 MHz / 544 = 44117.647 Hz throughout (as core/mix/limiter.h) */
#define NPIQ_PUMP_FLOOR   1e-6f    /* env below this is 0 and the envelope idle (docs/CORE.md rule 5: no denormal) */
#define NPIQ_PUMP_FALL_N  32u      /* a panic takes env to 0 over this many samples (the KIT's panic fade) */
#define NPIQ_PUMP_CHUNK   256u     /* the most samples a chunk has (NPIQ_ENGINE_CHUNK): the mask's bits */
#define NPIQ_PUMP_MASK_WORDS (NPIQ_PUMP_CHUNK / 32u)
#define NPIQ_PUMP_TRACKS  4u       /* the TRACKS it can duck: KIT, FM, CLOUD, TAPE (plan 06-01) */

enum npiq_pump_phase { NPIQ_PUMP_IDLE, NPIQ_PUMP_ATTACK, NPIQ_PUMP_HOLD, NPIQ_PUMP_RELEASE, NPIQ_PUMP_FALL };

/* the ramped values: depth, then each TRACK's amount (index 1 + TRACK) */
#define NPIQ_PUMP_VALS (1u + NPIQ_PUMP_TRACKS)

/* The state (44 B: the engine has little room left, plan 05-04 AC-4; the TAPE's amount, plan 06-01, took the pad).
 * Each ramped value now is derived, never stored:
 * value k = tgt[k] % - step[k] x rleft (exactly the target once rleft is 0), so a walk only stores the counter. */
typedef struct npiq_pump {
    float rel_r;                 /* release factor a sample (from the block) */
    float x;                     /* the envelope, by phase: the attack's step (env = 1 - x x samples still to go), the
                                  * fall's step (env = x x samples still to go), or env itself in the release; hold is
                                  * env 1, idle env 0 (one float: the engine has little room) */
    float step[NPIQ_PUMP_VALS];  /* each value's step a sample while ramping */
    uint16_t att_n;              /* attack, samples (>= 1; from the block) */
    uint16_t hold_n;             /* hold, samples (from the block) */
    uint16_t left;               /* samples left in the attack, hold or fall */
    uint8_t rleft;               /* samples of ramp left (one counter for all five: a change re-ramps all from where
                                  * they are, as the mix's gains) */
    uint8_t ph;                  /* enum npiq_pump_phase */
    uint8_t key;                 /* the block's key, 0..9 */
    uint8_t todo;                /* this chunk: TRACKS still to duck (bit = TRACK) */
    uint8_t flags;               /* NPIQ_PUMP_F_* */
    uint8_t tgt[NPIQ_PUMP_VALS]; /* each value's target, 0..100 % */
} npiq_pump;

#define NPIQ_PUMP_F_HIT  1u      /* a manual hit waits for the next chunk's sample 0 */
#define NPIQ_PUMP_F_WALK 2u      /* this chunk's walk is not committed yet */

/* a chunk's key events, one bit per sample (sorted and de-duplicated by construction): the render's, on its stack */
typedef uint32_t npiq_pump_mask[NPIQ_PUMP_MASK_WORDS];

/* the state, the block copy (8 B, the engine's) and the mask in 128 B (plan 05-04 AC-4) */
typedef char npiq_pump_size[sizeof(npiq_pump) + sizeof(npiq_pump_signal) + sizeof(npiq_pump_mask) <= 128u ? 1 : -1];
typedef char npiq_pump_chunk[NPIQ_PUMP_CHUNK % 32u == 0u ? 1 : -1];
typedef char npiq_pump_holds_fit[(100u * 48000u + 272u) / 544u <= 65535u ? 1 : -1];   /* hold_n, left: uint16 */
typedef char npiq_pump_ramp_fits[NPIQ_MIX_RAMP <= 255u ? 1 : -1];                     /* rleft: uint8 */

/* the tables (exposed for the tests and docs/PUMP.md; core/pump/pump_tables.h, generated in double by
 * tools/pump/gen_pump_tables.py); v clamped to 0..100 */
uint32_t npiq_pump_attack_n(uint32_t v);     /* round(0.5 ms x 100^(v/100) x Fs), >= 1 */
uint32_t npiq_pump_hold_n(uint32_t v);       /* round(v x 2 ms x Fs) */
float npiq_pump_release_tau(uint32_t v);     /* 20 ms x 100^(v/100) x Fs, samples to 1/e (npiq_exp2: docs, tests) */
float npiq_pump_release_r(uint32_t v);       /* e^(-1/tau), from the table */

/* cleared: idle, depth 0, amounts 0, the zeroed block's coefficients (the engine's init; not the audio path) */
void npiq_pump_init(npiq_pump *p);

/* a block (the engine's, at a call's start when it changed): the coefficients and the key; an attack, hold or fall
 * under way keeps its own step and count, a release goes on with the new factor */
void npiq_pump_set(npiq_pump *p, const npiq_pump_signal *b);

/* the targets, at a call's start: depth and each TRACK's amount, 0..100 % (clamped). A change re-ramps all five from
 * where they are over NPIQ_MIX_RAMP samples. Returns 1 if anything changed */
uint32_t npiq_pump_targets(npiq_pump *p, uint32_t depth, const uint8_t amount[NPIQ_PUMP_TRACKS]);

/* the same, there at once (the engine's init; not the audio path) */
void npiq_pump_targets_now(npiq_pump *p, uint32_t depth, const uint8_t amount[NPIQ_PUMP_TRACKS]);

/* 1 while PUMP is skipped: depth 0 and heading for 0. Then key events are ignored and env is 0, idle */
uint32_t npiq_pump_skipped(const npiq_pump *p);

/* a manual hit: fires at the next chunk's sample 0 (the engine's, at a call's start) */
void npiq_pump_hit(npiq_pump *p);

/* a panic: env falls to 0 over NPIQ_PUMP_FALL_N samples */
void npiq_pump_panic(npiq_pump *p);

/* A chunk of m samples (1..NPIQ_PUMP_CHUNK): the key's events in ev[0..ne) (vel > 0; a KIT key: that instrument's,
 * an FM / CLOUD key: that TRACK's) and live0 (a key event at sample 0 from elsewhere: the FM / CLOUD TRACK's live
 * notes) into the mask. Returns the TRACKS to duck (bit = TRACK): not the key's own, not one whose amount is 0 and
 * heading for 0; none while skipped or while nothing moves (idle, no ramp, no key event) */
uint32_t npiq_pump_begin(npiq_pump *p, npiq_pump_mask mask, const npiq_event *ev, uint32_t ne, uint32_t live0,
                         uint32_t m);

/* TRACK t's chunk ducked in place: m mono samples, or m interleaved stereo frames (stereo != 0). Only a TRACK
 * npiq_pump_begin returned; the last one commits the state */
void npiq_pump_duck(npiq_pump *p, const npiq_pump_mask mask, float *buf, uint32_t m, uint32_t stereo, uint32_t t);

/* the chunk's end: commits the state if no duck did */
void npiq_pump_end(npiq_pump *p, const npiq_pump_mask mask, uint32_t m);

/* value k now: 0 depth, 1 + TRACK that TRACK's amount, 0..1 */
float npiq_pump_value(const npiq_pump *p, uint32_t k);

/* the envelope now, 0..1 */
float npiq_pump_env(const npiq_pump *p);

/* depth x env, 0..255 (the UI's word) */
uint32_t npiq_pump_word(const npiq_pump *p);

#endif
