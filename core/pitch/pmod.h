/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - per-voice pitch modulation: DRIFT, glide, vibrato (HANDOFF 5.3, docs/PITCH.md).
 *
 * Everything is in cents relative to A4 (npiq_pitch_cents). A control tick runs every NPIQ_PMOD_TICK samples,
 * counted on the voice's own sample counter, so the output does not depend on how the render splits its blocks.
 * At each tick the value for the next tick boundary is computed (DRIFT walk, glide step, vibrato); between two
 * boundaries the output ramps linearly in cents (npiq_pmod_run) or geometrically in frequency (npiq_pmod_run_inc,
 * the same curve: exp of a linear ramp), so a voice reads one value a sample, without zipper.
 *
 * Audio path: npiq_pmod_note, npiq_pmod_run, npiq_pmod_run_inc, npiq_pmod_hold and npiq_pmod_set (no allocation,
 * lock, I/O, libm).
 * npiq_pmod_cfg_clamp is for the UI side. */
#ifndef NPIQ_PMOD_H
#define NPIQ_PMOD_H

#include <stdint.h>
#include "../util/rng.h"

#define NPIQ_PMOD_TICK              32u     /* samples per control tick */
#define NPIQ_PMOD_DRIFT_DEPTH_MAX  100u     /* cents */
#define NPIQ_PMOD_DRIFT_RATE_MIN     5u     /* hundredths of a Hz: 0.05 Hz */
#define NPIQ_PMOD_DRIFT_RATE_MAX  1000u     /* 10 Hz */
#define NPIQ_PMOD_GLIDE_MAX      10000u     /* ms */
#define NPIQ_PMOD_VIB_DEPTH_MAX    100u     /* cents */
#define NPIQ_PMOD_VIB_RATE_MIN      10u     /* hundredths of a Hz: 0.1 Hz */
#define NPIQ_PMOD_VIB_RATE_MAX    1200u     /* 12 Hz */
#define NPIQ_PMOD_VIB_DELAY_MAX   5000u     /* ms */
#define NPIQ_PMOD_VIB_FADE_MS      200u     /* the vibrato fades in over this after its delay */
#define NPIQ_PMOD_OFF_MAX           50      /* cents (plan 07-01) */

typedef struct npiq_pmod_cfg {
    uint16_t drift_rate;     /* hundredths of a Hz, the walk's corner */
    uint16_t glide_ms;       /* time of a legato glide, any interval */
    uint16_t vib_rate;       /* hundredths of a Hz */
    uint16_t vib_delay_ms;   /* from the note to the start of the vibrato */
    uint8_t drift_depth;     /* cents: |DRIFT| never exceeds it */
    uint8_t vib_depth;       /* cents, peak */
    int8_t off;              /* cents added to the pitch at every tick (plan 07-01: the TRACK's PITCH DEVIATION),
                              * -NPIQ_PMOD_OFF_MAX..NPIQ_PMOD_OFF_MAX */
    uint8_t pad;
    uint32_t seed;           /* the DRIFT walk's seed, read by npiq_pmod_init */
} npiq_pmod_cfg;

typedef struct npiq_pmod {
    /* from the settings (npiq_pmod_set) */
    float d_depth, d_k, d_s;     /* DRIFT: depth (cents), one-pole coefficient, noise scale */
    float v_depth, v_inc;        /* vibrato: depth (cents), phase step a tick (turns) */
    float v_fade_inv;            /* 1 / fade length (samples) */
    float g_samples;             /* glide time, samples */
    uint32_t v_delay;            /* vibrato delay, samples */
    float off;                   /* the offset the sounding pitch carries (plan 07-01): npiq_pmod_set moves base and target
                                  * by a change; a new note's target has it already (the engine's event cents) */
    /* state */
    npiq_rng rng;
    float y1, y2;                /* the DRIFT walk's two lowpasses */
    float drift_b;               /* DRIFT at the next boundary */
    float base;                  /* the note's pitch (glide included) at the next boundary */
    float target, g_step;
    uint32_t g_left;             /* glide ticks left */
    float v_phase;               /* turns */
    uint32_t since;              /* samples since the note, now (saturates) */
    uint32_t v_start;            /* since-value of the tick boundary where the vibrato starts */
    float a, b;                  /* output at the last and the next boundary (cents) */
    float inc, ratio, inc_b;     /* run_inc: increment now, per-sample ratio, increment at b */
    uint32_t j;                  /* position in the tick, 0 .. NPIQ_PMOD_TICK - 1 */
} npiq_pmod;

/* Clamp every setting to its range; returns how many were changed. */
int npiq_pmod_cfg_clamp(npiq_pmod_cfg *c);

/* A voice's modulation at rest on `cents`: DRIFT walk at 0 seeded from c->seed, no glide, no vibrato running. */
void npiq_pmod_init(npiq_pmod *m, const npiq_pmod_cfg *c, float cents);

/* New settings (clamped on a copy); the state carries on. A glide in progress keeps its time. */
void npiq_pmod_set(npiq_pmod *m, const npiq_pmod_cfg *c);

/* A note at `target` cents, before the next sample. legato != 0 glides there over the glide time, from where the
 * pitch is; otherwise (or with a glide time that rounds to no tick) the pitch is the target from the next sample.
 * Either way the vibrato is re-armed: zero until its delay, then a 200 ms fade-in. */
void npiq_pmod_note(npiq_pmod *m, float target, int legato);

/* n samples of pitch, in cents (tests, the PITCH screen). */
void npiq_pmod_run(npiq_pmod *m, uint32_t n, float *cents_out);

/* n samples of pitch, in turns per sample (npiq_pitch_inc of the same curve, within 0.1 cent): what a voice uses.
 * Two npiq_exp2 a tick, one multiply a sample. */
void npiq_pmod_run_inc(npiq_pmod *m, uint32_t n, float *inc_out);

/* k samples of pitch held at one value (1 <= k <= NPIQ_PMOD_TICK - m->j: within one tick), moving on by k. Returns the
 * increment at the tick's first sample, or at the note's after npiq_pmod_note: what npiq_pmod_run_inc puts in
 * inc_out[0] when it is called at a boundary or first after a note. Inside a tick it does not ramp (run_inc's in-tick
 * ramp is not kept), so a voice uses either this or npiq_pmod_run_inc, never both. One npiq_exp2 a tick, nothing a
 * sample (plan 04-02 Task 4: the FM voice holds its frequency over a tick). */
float npiq_pmod_hold(npiq_pmod *m, uint32_t k);

#endif
