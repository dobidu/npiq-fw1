/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the FM voice and its pool (docs/FM.md). */
#include "fm.h"
#include "../npiq.h"
#include "../util/dspmath.h"
#include "../util/hot.h"

#define FS        ((float)NPIQ_FS_NUM / (float)NPIQ_FS_DEN)   /* 44 117.647 Hz */
#define TICK      NPIQ_PMOD_TICK
#define TICK_INV  (1.0f / (float)NPIQ_PMOD_TICK)
#define LOG2_M60  (-9.9657843f)       /* log2(0.001): -60 dB */
#define FLOOR_M60 0.001f
#define XF_STEP   (1.0f / (float)NPIQ_FM_XFADE)

/* carriers per algorithm (bit k = operator k + 1) and their count; the graphs are in the run loops below and in
 * docs/FM.md:
 *   0: 4>3>2>[1]   1: 4>2, 3>2, 2>[1]   2: 4>3>[1], 2>[1]   3: 3>2>[1], 4>[1]
 *   4: 4>[3], 2>[1]   5: 4>[1], 4>[2], 4>[3]   6: 4>[3], [2], [1]   7: [1] [2] [3] [4] */
static const uint8_t alg_car[NPIQ_FM_ALGS] = { 0x1u, 0x1u, 0x1u, 0x1u, 0x5u, 0x7u, 0x7u, 0xFu };
static const uint8_t alg_ncar[NPIQ_FM_ALGS] = { 1u, 1u, 1u, 1u, 2u, 3u, 3u, 4u };

void npiq_fm_patch_init(npiq_fm_patch *p)
{
    /* volatile: the stores would become a memset call (core/ links no libc) */
    volatile uint8_t *b = (volatile uint8_t *)p;
    uint32_t i, k;
    for (i = 0; i < sizeof *p; i++)
        b[i] = 0;
    for (k = 0; k < NPIQ_FM_OPS; k++)
        p->op[k].coarse = 1u;
    p->level = NPIQ_FM_LEVEL_MAX;
    p->bandlimit = 1u;
    p->pmod.drift_rate = NPIQ_PMOD_DRIFT_RATE_MIN;
    p->pmod.vib_rate = NPIQ_PMOD_VIB_RATE_MIN;
}

int npiq_fm_patch_clamp(npiq_fm_patch *p)
{
    int n = 0;
    uint32_t k;
#define HI(f, hi) do { if (p->f > (hi)) { p->f = (hi); n++; } } while (0)
    for (k = 0; k < NPIQ_FM_OPS; k++) {
        HI(op[k].coarse, NPIQ_FM_COARSE_MAX);
        HI(op[k].fine, NPIQ_FM_FINE_MAX);
        if (p->op[k].detune > NPIQ_FM_DETUNE_MAX) { p->op[k].detune = NPIQ_FM_DETUNE_MAX; n++; }
        if (p->op[k].detune < -NPIQ_FM_DETUNE_MAX) { p->op[k].detune = -NPIQ_FM_DETUNE_MAX; n++; }
        HI(op[k].level, NPIQ_FM_LEVEL_MAX);
        HI(op[k].vel_sens, NPIQ_FM_VEL_MAX);
        HI(op[k].sustain, NPIQ_FM_LEVEL_MAX);
        HI(op[k].attack, NPIQ_FM_TIME_MAX);
        HI(op[k].decay, NPIQ_FM_TIME_MAX);
        HI(op[k].release, NPIQ_FM_TIME_MAX);
    }
    HI(alg, NPIQ_FM_ALGS - 1u);
    HI(fb, NPIQ_FM_FB_MAX);
    HI(mode, NPIQ_FM_MONO);
    HI(level, NPIQ_FM_LEVEL_MAX);
    HI(table, NPIQ_TUNINGS - 1u);
    HI(ref, NPIQ_TUNING_DEGREES - 1u);
    HI(bandlimit, 1u);
#undef HI
    return n + NPIQ_FAR(npiq_pmod_cfg_clamp)(&p->pmod);   /* XIP -> RAM code (deferred from 04-06) */
}

/* the level curve: 0.75 dB a step, 99 = 1, 0 = silence */
static NPIQ_HOT float level_amp(uint32_t l)
{
    return l ? npiq_exp2(((float)l - 99.0f) * 0.125f) : 0.0f;
}

static NPIQ_HOT float ms_samples(uint32_t ms)
{
    float s = (float)ms * (0.001f * FS);
    return s < 1.0f ? 1.0f : s;
}

#define SINE_N ((float)NPIQ_FM_SINE_N)

/* sin(2 pi y / N) for y in table units (N = NPIQ_FM_SINE_N a turn), |y| < 2^31: the table at y mod N, linear between
 * its points. The truncation goes toward 0, so for y < 0 the value is the segment above extrapolated by up to one
 * step: error <= (2 pi / N)^2 = 3.8e-5 there, (2 pi / N)^2 / 8 = 4.7e-6 for y >= 0 (phases are >= 0; only a
 * modulated argument goes below). Chosen over npiq_sin_pi (error 1.1e-3, more cycles) by measurement (plan 04-02,
 * docs/FM.md). */
NPIQ_INLINE float fm_sin(float y)
{
    int32_t i = (int32_t)y;
    float f = y - (float)i;
    const float *t = &npiq_fm_sine[(uint32_t)i & (NPIQ_FM_SINE_N - 1u)];
    return t[0] + f * (t[1] - t[0]);
}

float npiq_fm_sin(float x)
{
    return fm_sin(x * SINE_N);
}

/* an operator's envelope after n samples from the value s (0 < n < TICK: a note or release inside a tick; a whole
 * tick is env_next_tick's); moves the stage on. Bit tests, not a switch (enum npiq_fm_stage) */
static NPIQ_HOT float env_next(npiq_fm_opv *o, float s, uint32_t n)
{
    float x;
    uint32_t st = o->st;
    if (st & NPIQ_FM_ENV_ATT) {
        x = s + (float)n * o->att;
        if (x >= 1.0f) {
            x = 1.0f;
            o->st = NPIQ_FM_ENV_DEC;
        }
    } else if (st & NPIQ_FM_ENV_DEC) {
        x = s * npiq_exp2(o->kd * (float)n);
        if (x <= o->sfl) {
            x = o->sus;
            o->st = o->sus > 0.0f ? NPIQ_FM_ENV_SUS : NPIQ_FM_ENV_OFF;
        }
    } else if (st & NPIQ_FM_ENV_REL) {
        x = s * npiq_exp2(o->kr * (float)n);
        if (x < FLOOR_M60) {
            x = 0.0f;
            o->st = NPIQ_FM_ENV_OFF;
        }
    } else {
        x = (st & NPIQ_FM_ENV_SUS) ? o->sus : 0.0f;
    }
    if (x < 1e-20f)   /* no denormals, ever */
        x = 0.0f;
    return x;
}

/* env_next over a whole tick (n = TICK: the decay and release take their tick factors, no npiq_exp2) */
static NPIQ_HOT float env_next_tick(npiq_fm_opv *o, float s)
{
    float x;
    uint32_t st = o->st;
    if (st & NPIQ_FM_ENV_ATT) {
        x = s + (float)TICK * o->att;
        if (x >= 1.0f) {
            x = 1.0f;
            o->st = NPIQ_FM_ENV_DEC;
        }
    } else if (st & NPIQ_FM_ENV_DEC) {
        x = s * o->fd;
        if (x <= o->sfl) {
            x = o->sus;
            o->st = o->sus > 0.0f ? NPIQ_FM_ENV_SUS : NPIQ_FM_ENV_OFF;
        }
    } else if (st & NPIQ_FM_ENV_REL) {
        x = s * o->fr;
        if (x < FLOOR_M60) {
            x = 0.0f;
            o->st = NPIQ_FM_ENV_OFF;
        }
    } else {
        x = (st & NPIQ_FM_ENV_SUS) ? o->sus : 0.0f;
    }
    if (x < 1e-20f)   /* no denormals, ever */
        x = 0.0f;
    return x;
}

/* a new ramp from the value s now to the next tick boundary, r samples away (0: the boundary is now) */
static NPIQ_HOT void env_ramp(npiq_fm_opv *o, float s, uint32_t r)
{
    o->e0 = s;
    if (r) {
        float x = env_next(o, s, r);
        o->de = (x - s) * (1.0f / (float)r);
        o->eb = x;
    } else {
        o->de = 0.0f;
        o->eb = s;
    }
    o->m = o->g * s;
    o->d = o->g * o->de;
}

NPIQ_HOT void npiq_fm_voice_init(npiq_fm_voice *v, const npiq_fm_patch *p, uint32_t seed)
{
    npiq_pmod_cfg c = p->pmod;
    uint32_t k;
    c.seed = seed;
    for (k = 0; k < NPIQ_FM_OPS; k++) {
        volatile npiq_fm_opv *o = &v->op[k];   /* volatile: the stores would become a memset call */
        o->p = o->r = o->c = o->g = o->e0 = o->de = o->eb = o->m = o->d = 0.0f;
        o->att = o->kd = o->fd = o->kr = o->fr = o->sus = o->sfl = 0.0f;
        o->st = NPIQ_FM_ENV_OFF;
    }
    npiq_pmod_init(&v->pm, &c, 0.0f);
    v->f1 = v->f2 = v->fbc = v->role4 = 0.0f;
    v->fresh = 0;
    v->last = v->tail = 0.0f;
    v->mix = 1.0f;
    v->xn = 0;
    v->alg = 0;
    v->car = alg_car[0];
    v->on = v->gate = 0;
    v->note = 0;
    v->start = 0;
    v->j0 = 0;
}

/* everything a note needs that depends on the patch alone, worked out once a patch (npiq_fm_init, npiq_fm_set_patch):
 * a note then costs a copy, a few multiplies an operator (velocity) and the pitch's own (plan 04-02, make cost) */
static NPIQ_HOT void band_table(npiq_fm_prep *d);

NPIQ_HOT void npiq_fm_prepare(npiq_fm_prep *d, const npiq_fm_patch *p)
{
    uint32_t k, alg = p->alg < NPIQ_FM_ALGS ? p->alg : 0u, fb = p->fb <= NPIQ_FM_FB_MAX ? p->fb : NPIQ_FM_FB_MAX;
    float vamp = level_amp(p->level <= NPIQ_FM_LEVEL_MAX ? p->level : NPIQ_FM_LEVEL_MAX);
    float carg = vamp / (float)alg_ncar[alg];
    d->alg = alg;
    d->car = alg_car[alg];
    d->bandlimit = p->bandlimit != 0u;
    /* a modulator's output and the feedback are in table units (N a turn): the sine's argument needs no scaling */
    d->role4 = (d->car & 0x8u) ? carg : NPIQ_FM_INDEX_MAX * SINE_N;
    d->fbc = fb ? NPIQ_FM_FB_TURNS * 0.5f * SINE_N * npiq_exp2((float)fb - 7.0f) : 0.0f;
    for (k = 0; k < NPIQ_FM_OPS; k++) {
        const npiq_fm_op_set *s = &p->op[k];
        npiq_fm_prep_op *o = &d->op[k];
        uint32_t sl = s->sustain <= NPIQ_FM_LEVEL_MAX ? s->sustain : NPIQ_FM_LEVEL_MAX;
        uint32_t vs = s->vel_sens <= NPIQ_FM_VEL_MAX ? s->vel_sens : NPIQ_FM_VEL_MAX;
        float amp, l2;
        int32_t dt = s->detune;
        if (dt > NPIQ_FM_DETUNE_MAX) dt = NPIQ_FM_DETUNE_MAX;
        if (dt < -NPIQ_FM_DETUNE_MAX) dt = -NPIQ_FM_DETUNE_MAX;
        /* ratio: coarse (0 = 0.5), + fine %, detune in cents */
        o->r = (s->coarse ? (float)(s->coarse <= NPIQ_FM_COARSE_MAX ? s->coarse : NPIQ_FM_COARSE_MAX) : 0.5f)
               * (1.0f + (float)(s->fine <= NPIQ_FM_FINE_MAX ? s->fine : NPIQ_FM_FINE_MAX) * 0.01f)
               * npiq_exp2((float)dt * (1.0f / 1200.0f));
        /* gain: level x role; velocity at the note: gain_dB = -(s/7) 40 (127 - vel) / 126, which is npiq_fm_vel[vel]
         * (sensitivity 1) to the power s */
        amp = level_amp(s->level <= NPIQ_FM_LEVEL_MAX ? s->level : NPIQ_FM_LEVEL_MAX);
        if (k == 3u)
            o->amp = amp;                                  /* operator 4: role4 applies after the feedback tap */
        else
            o->amp = (d->car & (1u << k)) ? amp * carg : amp * (NPIQ_FM_INDEX_MAX * SINE_N);
        o->vs = vs;
        /* envelope */
        o->att0 = s->attack == 0u;
        o->att = 1.0f / ms_samples(s->attack <= NPIQ_FM_TIME_MAX ? s->attack : NPIQ_FM_TIME_MAX);
        o->sus = level_amp(sl);
        o->sfl = sl ? o->sus : FLOOR_M60;
        l2 = sl ? ((float)sl - 99.0f) * 0.125f : LOG2_M60;
        o->kd = l2 / ms_samples(s->decay <= NPIQ_FM_TIME_MAX ? s->decay : NPIQ_FM_TIME_MAX);
        o->fd = npiq_exp2(o->kd * (float)TICK);
        o->kr = LOG2_M60 / ms_samples(s->release <= NPIQ_FM_TIME_MAX ? s->release : NPIQ_FM_TIME_MAX);
        o->fr = npiq_exp2(o->kr * (float)TICK);
    }
    if (d->bandlimit)
        band_table(d);
}

/* the graph again, for the band cap: alg_mods[a][k] = the operators modulating operator k + 1 (bit j = operator j + 1);
 * the same graphs as the algorithm functions below (tests/test_fm.c checks both against docs/FM.md's table) */
static const uint8_t alg_mods[NPIQ_FM_ALGS][NPIQ_FM_OPS] = {
    { 0x2, 0x4, 0x8, 0x0 }, { 0x2, 0xC, 0x0, 0x0 }, { 0x6, 0x0, 0x8, 0x0 }, { 0xA, 0x4, 0x0, 0x0 },
    { 0x2, 0x0, 0x8, 0x0 }, { 0x8, 0x8, 0x8, 0x0 }, { 0x0, 0x0, 0x8, 0x0 }, { 0x0, 0x0, 0x0, 0x0 },
};

/* The band cap (patch.bandlimit; plan 04-02 aliasing audit). Carson's rule through the graph: an operator's output
 * spans about B_k = f_k + sum over its modulators j of (beta_j + 1) B_j (a modulator's own band already widened by
 * what modulates it; operator 4's feedback makes its base (beta_fb + 1) f_4), beta in radians at the envelope's peak.
 * One factor s in [0, 1] on every index (and the feedback) keeps the widest carrier's B under BAND_LIMIT. Every f is
 * the note's frequency times a ratio, so B = inc x P(s): npiq_fm_prepare tabulates P at s = i / 16 with the indices at
 * velocity 127 (a softer note has smaller indices: the cap is then on the safe side), and a note looks up the largest
 * s with P(s) <= BAND_LIMIT / inc. Frequencies in turns a sample at the note's pitch (a glide or vibrato after the
 * note is not followed). */
#define BAND_LIMIT 0.45f

static NPIQ_HOT float band_of(uint32_t alg, uint32_t car, const float *f, const float *beta, float bfb, float s)
{
    float bw[NPIQ_FM_OPS], top = 0.0f;
    const uint8_t *m = alg_mods[alg];
    int32_t k;
    for (k = NPIQ_FM_OPS - 1; k >= 0; k--) {   /* every edge goes from a higher operator to a lower one */
        float x = k == 3 ? (s * bfb + 1.0f) * f[3] : f[k];
        uint32_t j;
        for (j = (uint32_t)k + 1u; j < NPIQ_FM_OPS; j++)
            if (m[k] & (1u << j))
                x += (s * beta[j] + 1.0f) * bw[j];
        bw[k] = x;
        if ((car & (1u << k)) && x > top)
            top = x;
    }
    return top;
}

static NPIQ_HOT void band_table(npiq_fm_prep *d)
{
    const float to_rad = 6.2831853f / SINE_N;   /* a modulator's gain is its peak index in table units */
    float f[NPIQ_FM_OPS], beta[NPIQ_FM_OPS], bfb;
    uint32_t k;
    for (k = 0; k < NPIQ_FM_OPS; k++) {
        f[k] = d->op[k].r;
        beta[k] = (d->car & (1u << k)) ? 0.0f : d->op[k].amp * to_rad;
    }
    if (!(d->car & 0x8u))
        beta[3] = d->op[3].amp * d->role4 * to_rad;
    bfb = d->fbc * 2.0f * d->op[3].amp * to_rad;   /* the feedback's phase swing: fbc x (f1 + f2), |f| <= g4 */
    for (k = 0; k <= NPIQ_FM_BAND_STEPS; k++)
        d->band[k] = band_of(d->alg, d->car, f, beta, bfb, (float)k * (1.0f / (float)NPIQ_FM_BAND_STEPS));
}

/* One step of the band cap's search: band[lo] <= lim < band[lo + 2 step] narrowed to a span of step */
#define BAND_STEP(step) do { if (d->band[lo + (step)] <= lim) lo += (step); } while (0)

/* The 16 steps are searched in 4 halvings, written out (no loop: make cost takes its longest path). */
static NPIQ_HOT NPIQ_NOINLINE void band_cap(npiq_fm_voice *v, const npiq_fm_prep *d, float cents)
{
    float lim = BAND_LIMIT / npiq_pitch_inc(cents), s;
    uint32_t lo = 0;
    if (d->band[NPIQ_FM_BAND_STEPS] <= lim)
        return;
    /* band[lo] <= lim < band[lo + 16] (or lo = 0: no modulation fits) */
    BAND_STEP(8u);
    BAND_STEP(4u);
    BAND_STEP(2u);
    BAND_STEP(1u);
    s = (float)lo * (1.0f / (float)NPIQ_FM_BAND_STEPS);
    if (!(v->car & 0x1u)) v->op[0].g *= s;
    if (!(v->car & 0x2u)) v->op[1].g *= s;
    if (!(v->car & 0x4u)) v->op[2].g *= s;
    if (!(v->car & 0x8u)) v->role4 *= s;
    v->fbc *= s;
    /* the multipliers env_ramp set from g */
    v->op[0].m = v->op[0].g * v->op[0].e0;
    v->op[0].d = v->op[0].g * v->op[0].de;
    v->op[1].m = v->op[1].g * v->op[1].e0;
    v->op[1].d = v->op[1].g * v->op[1].de;
    v->op[2].m = v->op[2].g * v->op[2].e0;
    v->op[2].d = v->op[2].g * v->op[2].de;
}

#undef BAND_STEP

/* one operator's start at a note: its patch values, the velocity gain (vel1 = npiq_fm_vel[vel], vel2, vel4 its square
 * and fourth power: the gain is vel1^vs by up to three multiplies), phase 0, the envelope ramping from 0 (attack) or
 * full (attack 0) to the tick boundary r samples away */
static NPIQ_HOT NPIQ_NOINLINE void op_note(npiq_fm_opv *o, const npiq_fm_prep_op *s, float vel1, float vel2,
                                           float vel4, uint32_t r)
{
    float g = s->amp;
    if (s->vs & 1u) g *= vel1;
    if (s->vs & 2u) g *= vel2;
    if (s->vs & 4u) g *= vel4;
    o->r = s->r;
    o->g = g;
    o->att = s->att;
    o->sus = s->sus;
    o->sfl = s->sfl;
    o->kd = s->kd;
    o->fd = s->fd;
    o->kr = s->kr;
    o->fr = s->fr;
    o->p = 0.0f;
    if (s->att0) {
        o->st = NPIQ_FM_ENV_DEC;
        env_ramp(o, 1.0f, r);   /* full at the note's own sample */
    } else {
        o->st = NPIQ_FM_ENV_ATT;
        env_ramp(o, 0.0f, r);
    }
}

NPIQ_HOT void npiq_fm_voice_note(npiq_fm_voice *v, const npiq_fm_prep *d, uint32_t note, float cents, uint32_t vel,
                                 int legato)
{
    uint32_t r;
    float vel1, vel2, vel4;
    if (legato && v->on && v->gate) {
        npiq_pmod_note(&v->pm, cents, 1);
        v->note = note;
        return;
    }
    /* a restart: the old sound (if any) fades out under the new one */
    if (v->on || v->xn || v->last != 0.0f) {
        v->tail = v->last;
        v->mix = 0.0f;
        v->xn = NPIQ_FM_XFADE;
    }
    npiq_pmod_note(&v->pm, cents, 0);
    v->alg = d->alg;
    v->car = d->car;
    v->role4 = d->role4;
    v->fbc = d->fbc;
    v->fresh = 1;
    v->f1 = v->f2 = 0.0f;
    if (vel > 127u)
        vel = 127u;
    vel1 = npiq_fm_vel[vel];
    vel2 = vel1 * vel1;
    vel4 = vel2 * vel2;
    r = (TICK - v->pm.j) & (TICK - 1u);   /* samples to the next tick boundary */
    op_note(&v->op[0], &d->op[0], vel1, vel2, vel4, r);
    op_note(&v->op[1], &d->op[1], vel1, vel2, vel4, r);
    op_note(&v->op[2], &d->op[2], vel1, vel2, vel4, r);
    op_note(&v->op[3], &d->op[3], vel1, vel2, vel4, r);
    if (d->bandlimit)
        band_cap(v, d, cents);
    v->j0 = v->pm.j;
    v->note = note;
    v->on = 1;
    v->gate = 1;
}

NPIQ_HOT float npiq_fm_env_now(const npiq_fm_voice *v, uint32_t k)
{
    const npiq_fm_opv *o = &v->op[k & (NPIQ_FM_OPS - 1u)];
    /* at a boundary the ramp has reached eb (the tick's work, at the next sample, starts from it) */
    return v->pm.j ? o->e0 + (float)(v->pm.j - v->j0) * o->de : o->eb;
}

/* one operator's release, from its envelope now (e) to the tick boundary r samples away */
static NPIQ_HOT NPIQ_NOINLINE void op_release(npiq_fm_opv *o, float e, uint32_t r)
{
    if (o->st != NPIQ_FM_ENV_OFF)
        o->st = NPIQ_FM_ENV_REL;
    env_ramp(o, e, r);
}

NPIQ_HOT void npiq_fm_voice_release(npiq_fm_voice *v)
{
    uint32_t r = (TICK - v->pm.j) & (TICK - 1u);
    v->gate = 0;
    if (!v->on)
        return;
    op_release(&v->op[0], npiq_fm_env_now(v, 0), r);
    op_release(&v->op[1], npiq_fm_env_now(v, 1), r);
    op_release(&v->op[2], npiq_fm_env_now(v, 2), r);
    op_release(&v->op[3], npiq_fm_env_now(v, 3), r);
    v->j0 = v->pm.j;
}

NPIQ_HOT void npiq_fm_voice_kill(npiq_fm_voice *v)
{
    if (v->on || v->xn) {
        v->tail = v->last;
        v->mix = 0.0f;
        v->xn = NPIQ_FM_XFADE;
    }
    v->on = 0;
    v->gate = 0;
}

/* one operator at a tick boundary: its envelope snaps to the boundary value and ramps to the next; its phase wraps.
 * Returns whether it keeps a carrier sounding (car: it is one). */
static NPIQ_HOT NPIQ_NOINLINE uint32_t op_tick(npiq_fm_opv *o, uint32_t car)
{
    float e = o->eb, x;
    uint32_t live = car && (o->st != NPIQ_FM_ENV_OFF || e != 0.0f);
    o->e0 = e;
    x = env_next_tick(o, e);
    o->de = (x - e) * TICK_INV;
    o->eb = x;
    o->m = o->g * e;
    o->d = o->g * o->de;
    o->p -= (float)(int32_t)(o->p * (1.0f / SINE_N)) * SINE_N;
    return live;
}

/* the control tick, at a boundary: every operator's (op_tick); a voice whose carriers are all silent and done turns
 * off */
static NPIQ_HOT NPIQ_NOINLINE void env_tick(npiq_fm_voice *v)
{
    uint32_t live = op_tick(&v->op[0], v->car & 0x1u);
    live |= op_tick(&v->op[1], v->car & 0x2u);
    live |= op_tick(&v->op[2], v->car & 0x4u);
    live |= op_tick(&v->op[3], v->car & 0x8u);
    v->j0 = 0;
    if (!live) {
        v->on = 0;
        v->last = 0.0f;   /* its ramp ended at 0: an idle voice starts its next note with no crossfade */
    }
}

/* the old sound's tail alone (a stopped voice still fading) */
static NPIQ_HOT NPIQ_NOINLINE void tail_run(npiq_fm_voice *v, uint32_t n, float *out)
{
    uint32_t i;
    for (i = 0; i < n && v->xn; i++) {
        float y;
        v->mix += XF_STEP;
        v->xn--;
        y = v->tail * (1.0f - v->mix);
        out[i] += y;
        v->last = y;
    }
    if (!v->xn)
        v->last = 0.0f;
}

/* ---- the operators, one at a time ------------------------------------------------------------------------------
 * A kernel runs one operator over a tick segment of k samples (k <= TICK): its phase steps by c, its multiplier by d
 * (the envelope's ramp times its gain), and its sine goes into y. src: no modulation; mod: its phase moved by x
 * (another kernel's output, already in table units); fb: operator 4, its phase moved by its own last two outputs.
 * set writes y, add adds into it (a second modulator, or a carrier into the output). Each returns the last value it
 * put in: the voice's last sample is the sum over its carriers. One loop a kernel, out of line: make cost bounds each
 * on its own (tools/cost/fm_cost.py). Plan 04-02 Task 4: one operator at a time replaced one loop of four. */
#define FM_KERNEL(NAME, IN, STORE, ...)                                                           \
    static NPIQ_HOT NPIQ_NOINLINE float NAME(npiq_fm_opv *o, __VA_ARGS__, uint32_t k)             \
    {                                                                                             \
        float p = o->p, c = o->c, m = o->m, d = o->d, z = 0.0f;                                   \
        uint32_t i;                                                                               \
        for (i = 0; i < k; i++) {                                                                 \
            p += c;                                                                               \
            z = m * fm_sin(IN);                                                                   \
            STORE;                                                                                \
            m += d;                                                                               \
        }                                                                                         \
        o->p = p;                                                                                 \
        o->m = m;                                                                                 \
        return z;                                                                                 \
    }

FM_KERNEL(op_src_set, p, y[i] = z, float *restrict y)
FM_KERNEL(op_src_add, p, y[i] += z, float *restrict y)
FM_KERNEL(op_mod_set, p + x[i], y[i] = z, const float *restrict x, float *restrict y)
FM_KERNEL(op_mod_add, p + x[i], y[i] += z, const float *restrict x, float *restrict y)

/* operator 4: u = m sin(p + fbc (f1 + f2)), f1 and f2 its last two values of u; it puts out u x role4 */
#define FM_KERNEL_FB(NAME, STORE)                                                                 \
    static NPIQ_HOT NPIQ_NOINLINE float NAME(npiq_fm_voice *v, float *restrict y, uint32_t k)     \
    {                                                                                             \
        npiq_fm_opv *o = &v->op[3];                                                               \
        float p = o->p, c = o->c, m = o->m, d = o->d, z = 0.0f;                                   \
        float f1 = v->f1, f2 = v->f2, fbc = v->fbc, role4 = v->role4;                             \
        uint32_t i;                                                                               \
        for (i = 0; i < k; i++) {                                                                 \
            float u;                                                                              \
            p += c;                                                                               \
            u = m * fm_sin(p + fbc * (f1 + f2));                                                  \
            f2 = f1;                                                                              \
            f1 = u;                                                                               \
            z = u * role4;                                                                        \
            STORE;                                                                                \
            m += d;                                                                               \
        }                                                                                         \
        o->p = p;                                                                                 \
        o->m = m;                                                                                 \
        v->f1 = f1;                                                                               \
        v->f2 = f2;                                                                               \
        return z;                                                                                 \
    }

FM_KERNEL_FB(op_fb_set, y[i] = z)
FM_KERNEL_FB(op_fb_add, y[i] += z)

/* The 8 graphs (docs/FM.md), operator 4 always first (every edge goes from a higher operator to a lower one); a and b
 * are the scratch's modulator buffers, out takes the carriers. Each returns the voice's last sample. A second input
 * is added into the first's buffer in the order the old one-loop voice summed it, so a single-carrier algorithm puts
 * out the same samples bit for bit. */
#define OP1 (&v->op[0])
#define OP2 (&v->op[1])
#define OP3 (&v->op[2])

/* the graphs, two at a time (alg >> 1); the dispatch is a tree of bit tests, not a switch (a jump table, which make
 * cost would count whole) */
static NPIQ_HOT NPIQ_NOINLINE float alg_01(npiq_fm_voice *v, npiq_fm_scratch *s, float *restrict out, uint32_t k)
{
    float *a = s->a, *b = s->b;
    op_fb_set(v, a, k);
    if (!(v->alg & 1u)) {   /* 0: 4>3>2>[1] */
        op_mod_set(OP3, a, b, k);
        op_mod_set(OP2, b, a, k);
        return op_mod_add(OP1, a, out, k);
    }
    /* 1: 4>2, 3>2, 2>[1] */
    op_src_add(OP3, a, k);
    op_mod_set(OP2, a, b, k);
    return op_mod_add(OP1, b, out, k);
}

static NPIQ_HOT NPIQ_NOINLINE float alg_23(npiq_fm_voice *v, npiq_fm_scratch *s, float *restrict out, uint32_t k)
{
    float *a = s->a, *b = s->b;
    op_fb_set(v, a, k);
    if (!(v->alg & 1u)) {   /* 2: 4>3>[1], 2>[1] */
        op_mod_set(OP3, a, b, k);
        op_src_add(OP2, b, k);
        return op_mod_add(OP1, b, out, k);
    }
    /* 3: 3>2>[1], 4>[1] */
    op_src_set(OP3, b, k);
    op_mod_add(OP2, b, a, k);
    return op_mod_add(OP1, a, out, k);
}

static NPIQ_HOT NPIQ_NOINLINE float alg_45(npiq_fm_voice *v, npiq_fm_scratch *s, float *restrict out, uint32_t k)
{
    float *a = s->a, *b = s->b, z;
    op_fb_set(v, a, k);
    if (!(v->alg & 1u)) {   /* 4: 4>[3], 2>[1] */
        op_src_set(OP2, b, k);
        z = op_mod_add(OP1, b, out, k);
        return z + op_mod_add(OP3, a, out, k);
    }
    /* 5: 4>[1], 4>[2], 4>[3] */
    z = op_mod_add(OP1, a, out, k);
    z += op_mod_add(OP2, a, out, k);
    return z + op_mod_add(OP3, a, out, k);
}

static NPIQ_HOT NPIQ_NOINLINE float alg_67(npiq_fm_voice *v, npiq_fm_scratch *s, float *restrict out, uint32_t k)
{
    float z;
    if (!(v->alg & 1u)) {   /* 6: 4>[3], [2], [1] */
        op_fb_set(v, s->a, k);
        z = op_src_add(OP1, out, k);
        z += op_src_add(OP2, out, k);
        return z + op_mod_add(OP3, s->a, out, k);
    }
    /* 7: [1] [2] [3] [4] */
    z = op_src_add(OP1, out, k);
    z += op_src_add(OP2, out, k);
    z += op_src_add(OP3, out, k);
    return z + op_fb_add(v, out, k);
}

static NPIQ_HOT NPIQ_NOINLINE float alg_run(npiq_fm_voice *v, npiq_fm_scratch *s, float *restrict out, uint32_t k)
{
    if (v->alg & 4u)
        return (v->alg & 2u) ? alg_67(v, s, out, k) : alg_45(v, s, out, k);
    return (v->alg & 2u) ? alg_23(v, s, out, k) : alg_01(v, s, out, k);
}

#undef OP1
#undef OP2
#undef OP3

/* the crossfade's buffer cleared (volatile: the loop would become a memset call, which core/ cannot link) */
static NPIQ_HOT NPIQ_NOINLINE void y_zero(float *y, uint32_t k)
{
    volatile float *z = y;
    uint32_t i;
    for (i = 0; i < k; i++)
        z[i] = 0.0f;
}

/* the voice's samples into out under a crossfade: the old sound's last value fading, the new one rising (weights sum
 * to 1); at most NPIQ_FM_XFADE samples a note */
static NPIQ_HOT NPIQ_NOINLINE uint32_t out_fade(npiq_fm_voice *v, const float *y, uint32_t k, float *out)
{
    uint32_t i;
    for (i = 0; i < k && v->xn; i++) {
        float z;
        v->mix += XF_STEP;
        v->xn--;
        z = y[i] * v->mix + v->tail * (1.0f - v->mix);
        out[i] += z;
        v->last = z;
    }
    return i;
}

/* a segment under a crossfade (k <= xn: npiq_fm_voice_run ends the segment where the fade ends, so a sample is summed
 * the same way whatever the render's cuts): the voice into the scratch, then faded into out */
static NPIQ_HOT NPIQ_NOINLINE void seg_fade(npiq_fm_voice *v, npiq_fm_scratch *s, uint32_t k, float *out)
{
    y_zero(s->y, k);
    alg_run(v, s, s->y, k);
    out_fade(v, s->y, k, out);
}

/* Its one loop is over tick segments (at most n / TICK + 1, and one more an event); everything inside is a call
 * (make cost composes them, tools/cost/fm_cost.py). */
NPIQ_HOT NPIQ_NOINLINE void npiq_fm_voice_run(npiq_fm_voice *v, npiq_fm_scratch *s, uint32_t n, float *out)
{
    if (!v->on) {
        if (v->xn)
            tail_run(v, n, out);
        return;
    }
    while (n) {
        uint32_t j = v->pm.j, k = TICK - j;
        float in;
        if (k > n)
            k = n;
        if (v->xn && k > v->xn)
            k = v->xn;   /* a crossfade ends: the segment too */
        if (j == 0) {
            env_tick(v);
            if (!v->on) {
                if (v->xn)
                    tail_run(v, n, out);
                return;
            }
        }
        /* the pitch modulation once a tick (npiq_pmod_hold): the operators' phase steps hold for the tick, from its
         * first sample (or the note's, after a note), so no cut of the render moves them; the frequency steps every
         * 32 samples, the phase stays continuous */
        in = npiq_pmod_hold(&v->pm, k);
        if (j == 0u || v->fresh) {
            in *= SINE_N;
            v->op[0].c = in * v->op[0].r;
            v->op[1].c = in * v->op[1].r;
            v->op[2].c = in * v->op[2].r;
            v->op[3].c = in * v->op[3].r;
            v->fresh = 0;
        }
        if (v->xn)
            seg_fade(v, s, k, out);
        else
            v->last = alg_run(v, s, out, k);
        out += k;
        n -= k;
    }
}

/* ---- the pool -------------------------------------------------------------------------------------------- */

NPIQ_HOT void npiq_fm_init(npiq_fm *fm, uint32_t nv, const npiq_fm_patch *p, const npiq_tuning_bank *bank, uint32_t seed)
{
    uint32_t i;
    if (nv < 1u) nv = 1u;
    if (nv > NPIQ_FM_VOICES_MAX) nv = NPIQ_FM_VOICES_MAX;
    for (i = 0; i < NPIQ_FM_VOICES_MAX; i++)
        npiq_fm_voice_init(&fm->v[i], p, seed ^ (0x9E3779B9u * (i + 1u)));
    {
        /* volatile: these loops would become memset calls (core/ links no libc) */
        volatile float *sa = fm->s.a, *sb = fm->s.b, *sy = fm->s.y;
        volatile uint8_t *h = fm->held;
        for (i = 0; i < NPIQ_PMOD_TICK; i++)
            sa[i] = sb[i] = sy[i] = 0.0f;
        for (i = 0; i < NPIQ_FM_MONO_STACK; i++)
            h[i] = 0;
    }
    fm->patch = p;
    npiq_fm_prepare(&fm->prep, p);
    fm->bank = bank;
    fm->tp = 0;
    fm->table = p->table;
    fm->ref = p->ref;
    fm->nv = nv;
    fm->mode = p->mode;
    fm->count = 0;
    fm->nheld = 0;
    fm->refused = fm->stray = fm->late = fm->dropped = 0;
}

NPIQ_HOT void npiq_fm_all_off(npiq_fm *fm)
{
    uint32_t i;
    for (i = 0; i < fm->nv; i++)
        npiq_fm_voice_kill(&fm->v[i]);
    fm->nheld = 0;
}

/* the pitch in force: the patch's, or the PITCH block's over it (plan 04-07); pitch modulation at once */
static NPIQ_HOT NPIQ_NOINLINE void pitch_apply(npiq_fm *fm)
{
    const npiq_fm_patch *p = fm->patch;
    const npiq_track_pitch *tp = fm->tp;
    npiq_pmod_cfg c = npiq_vpitch_cfg(tp, &p->pmod);
    uint32_t i;
    if (tp && tp->own) {
        fm->table = tp->table;
        fm->ref = tp->ref;
    } else {
        fm->table = p->table;
        fm->ref = p->ref;
    }
    for (i = 0; i < fm->nv; i++)
        npiq_pmod_set(&fm->v[i].pm, &c);
}

NPIQ_HOT void npiq_fm_set_pitch(npiq_fm *fm, const npiq_track_pitch *tp)
{
    fm->tp = tp;
    pitch_apply(fm);
}

NPIQ_HOT void npiq_fm_set_patch(npiq_fm *fm, const npiq_fm_patch *p)
{
    fm->patch = p;
    npiq_fm_prepare(&fm->prep, p);
    pitch_apply(fm);
    if (p->mode != fm->mode) {
        npiq_fm_all_off(fm);
        fm->mode = p->mode;
    }
}

/* the note's pitch: TUNING in force + the event's cents (RICOCHET rise), within MIDI 0..127 (plan 04-07 AC-2) */
static NPIQ_HOT float note_cents(const npiq_fm *fm, uint32_t note, int32_t cents)
{
    return npiq_vpitch_clamp(npiq_pitch_cents(npiq_tuning_get(fm->bank, fm->table), fm->ref, note, (float)cents));
}

static NPIQ_HOT NPIQ_NOINLINE void poly_on(npiq_fm *fm, uint32_t note, uint32_t vel, int32_t cents)
{
    uint32_t i, best = 0, age = 0;
    npiq_fm_voice *v = 0;
    for (i = 0; i < fm->nv; i++)        /* the voice already playing this note: one voice per note */
        if ((fm->v[i].on || fm->v[i].xn) && fm->v[i].note == note && fm->v[i].start != 0u) {
            v = &fm->v[i];
            break;
        }
    if (!v)
        for (i = 0; i < fm->nv; i++)    /* an idle voice */
            if (!fm->v[i].on) {
                v = &fm->v[i];
                break;
            }
    if (!v) {                            /* the oldest note */
        for (i = 0; i < fm->nv; i++) {
            uint32_t a = fm->count - fm->v[i].start;
            if (a >= age) {
                age = a;
                best = i;
            }
        }
        v = &fm->v[best];
    }
    fm->count++;
    v->start = fm->count;
    npiq_fm_voice_note(v, &fm->prep, note, note_cents(fm, note, cents), vel, 0);
}

static NPIQ_HOT NPIQ_NOINLINE void poly_off(npiq_fm *fm, uint32_t note)
{
    uint32_t i;
    for (i = 0; i < fm->nv; i++)
        if (fm->v[i].on && fm->v[i].gate && fm->v[i].note == note) {
            npiq_fm_voice_release(&fm->v[i]);
            return;
        }
    fm->stray++;
}

/* mono: the held stack's entries from `from` move down one (volatile: the loop would become a memmove call, which
 * core/ cannot link) */
static NPIQ_HOT NPIQ_NOINLINE void held_shift(npiq_fm *fm, uint32_t from)
{
    volatile uint8_t *h = fm->held;
    uint32_t j;
    for (j = from; j < fm->nheld; j++)
        h[j - 1u] = h[j];
    fm->nheld--;
}

/* mono: remove note from the held stack; returns 1 if it was there. The search, then one shift (two loops one after
 * the other, out of line: make cost bounds them 8 + 8, not 8 x 8) */
static NPIQ_HOT NPIQ_NOINLINE uint32_t held_remove(npiq_fm *fm, uint32_t note)
{
    uint32_t i;
    for (i = 0; i < fm->nheld; i++)
        if (fm->held[i] == note)
            break;
    if (i == fm->nheld)
        return 0;
    held_shift(fm, i + 1u);
    return 1;
}

static NPIQ_HOT NPIQ_NOINLINE void mono_on(npiq_fm *fm, uint32_t note, uint32_t vel, int32_t cents)
{
    npiq_fm_voice *v = &fm->v[0];
    int legato = fm->nheld > 0u && v->on && v->gate;
    held_remove(fm, note);
    if (fm->nheld == NPIQ_FM_MONO_STACK) {   /* full: the oldest goes */
        held_shift(fm, 1u);
        fm->dropped++;
    }
    fm->held[fm->nheld++] = (uint8_t)note;
    fm->count++;
    v->start = fm->count;
    npiq_fm_voice_note(v, &fm->prep, note, note_cents(fm, note, cents), vel, legato);
}

static NPIQ_HOT NPIQ_NOINLINE void mono_off(npiq_fm *fm, uint32_t note)
{
    npiq_fm_voice *v = &fm->v[0];
    uint32_t top = fm->nheld ? fm->held[fm->nheld - 1u] : 256u;
    if (!held_remove(fm, note)) {
        fm->stray++;
        return;
    }
    if (note != top)
        return;
    if (fm->nheld) {                     /* back to the last note still held */
        uint32_t back = fm->held[fm->nheld - 1u];
        /* back at the held note's TUNING pitch (a bounce's rise is its own note's, not remembered) */
        npiq_fm_voice_note(v, &fm->prep, back, note_cents(fm, back, 0), 127u, v->on && v->gate);
    } else {
        npiq_fm_voice_release(v);
    }
}

/* out of line (and run_all): make cost bounds the render as events x apply + segments x run_all (plan 04-02) */
static NPIQ_HOT NPIQ_NOINLINE void apply(npiq_fm *fm, const npiq_fm_event *e)
{
    switch (e->type) {
    case NPIQ_FM_EV_ON:
        if (e->note > 127u || e->vel == 0u || e->vel > 127u) {
            fm->refused++;
            return;
        }
        if (fm->mode == NPIQ_FM_MONO)
            mono_on(fm, e->note, e->vel, e->cents);
        else
            poly_on(fm, e->note, e->vel, e->cents);
        break;
    case NPIQ_FM_EV_OFF:
        if (e->note > 127u) {
            fm->refused++;
            return;
        }
        if (fm->mode == NPIQ_FM_MONO)
            mono_off(fm, e->note);
        else
            poly_off(fm, e->note);
        break;
    case NPIQ_FM_EV_ALL_OFF:
        npiq_fm_all_off(fm);
        break;
    default:
        fm->refused++;
        break;
    }
}

static NPIQ_HOT NPIQ_NOINLINE void run_all(npiq_fm *fm, uint32_t n, float *out)
{
    uint32_t i;
    for (i = 0; i < fm->nv; i++)
        npiq_fm_voice_run(&fm->v[i], &fm->s, n, out);
}

NPIQ_HOT void npiq_fm_render(npiq_fm *fm, const npiq_fm_event *ev, uint32_t nev, uint32_t n, float *out)
{
    uint32_t pos = 0, i;
    if (nev > NPIQ_FM_EV_MAX) {
        fm->refused += nev - NPIQ_FM_EV_MAX;
        nev = NPIQ_FM_EV_MAX;
    }
    for (i = 0; i < nev; i++) {
        uint32_t off = ev[i].offset;
        if (off >= n) {
            fm->refused++;
            continue;
        }
        if (off < pos) {
            fm->late++;
            off = pos;
        }
        if (off > pos) {
            run_all(fm, off - pos, out + pos);
            pos = off;
        }
        apply(fm, &ev[i]);
    }
    if (n > pos)
        run_all(fm, n - pos, out + pos);
}
