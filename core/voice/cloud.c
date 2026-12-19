/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the CLOUD voice and its pool (docs/CLOUD.md). */
#include "cloud.h"
#include "fm.h"            /* npiq_fm_vel: the velocity curve, shared */
#include "../npiq.h"
#include "../util/dspmath.h"
#include "../util/hot.h"

#define FS        ((float)NPIQ_FS_NUM / (float)NPIQ_FS_DEN)   /* 44 117.647 Hz */
#define TICK      NPIQ_PMOD_TICK
#define TICK_INV  (1.0f / (float)NPIQ_PMOD_TICK)
#define LOG2_M60  (-9.9657843f)       /* log2(0.001): -60 dB */
#define FLOOR_M60 0.001f
#define XF_STEP   (1.0f / (float)NPIQ_CLOUD_XFADE)
#define FLUSH     1e-20f              /* state below this in size goes to 0 (the KIT's rule, plan 03-02 RT-02) */
#define LOG2_KR   5.3219281f          /* log2(2 / NPIQ_CLOUD_K_MIN) = log2(40) */

/* the oscillators' sum is scaled by 1 / sqrt(n): n free-running oscillators add in power, so the level holds as n
 * changes (in phase they add in amplitude: n / sqrt(n) = sqrt(n) times one, plan 04-04 AC-1) */
static const float cl_mix_gain[NPIQ_CLOUD_OSC_MAX] = { 1.0f, 0.70710678f };

void npiq_cloud_patch_init(npiq_cloud_patch *p)
{
    /* volatile: the stores would become a memset call (core/ links no libc) */
    volatile uint8_t *b = (volatile uint8_t *)p;
    uint32_t i;
    for (i = 0; i < sizeof *p; i++)
        b[i] = 0;
    p->osc = 1u;
    p->width = 50u;
    p->cutoff = 127u;
    p->level = NPIQ_CLOUD_LEVEL_MAX;
    p->amp.sustain = 99u;
    p->amp.release = 300u;
    p->flt.sustain = 99u;
    p->pmod.drift_rate = NPIQ_PMOD_DRIFT_RATE_MIN;
    p->pmod.vib_rate = NPIQ_PMOD_VIB_RATE_MIN;
}

static int cl_env_clamp(npiq_cloud_env_set *e)
{
    int n = 0;
    if (e->attack > NPIQ_CLOUD_TIME_MAX) { e->attack = NPIQ_CLOUD_TIME_MAX; n++; }
    if (e->decay > NPIQ_CLOUD_TIME_MAX) { e->decay = NPIQ_CLOUD_TIME_MAX; n++; }
    if (e->release > NPIQ_CLOUD_TIME_MAX) { e->release = NPIQ_CLOUD_TIME_MAX; n++; }
    if (e->sustain > 99u) { e->sustain = 99u; n++; }
    return n;
}

int npiq_cloud_patch_clamp(npiq_cloud_patch *p)
{
    int n = cl_env_clamp(&p->amp) + cl_env_clamp(&p->flt);
#define HI(f, hi) do { if (p->f > (hi)) { p->f = (hi); n++; } } while (0)
#define LO(f, lo) do { if (p->f < (lo)) { p->f = (lo); n++; } } while (0)
    HI(tune, NPIQ_CLOUD_TUNE_MAX);
    LO(tune, -NPIQ_CLOUD_TUNE_MAX);
    HI(wave, NPIQ_CLOUD_PULSE);
    HI(width, NPIQ_CLOUD_WIDTH_MAX);
    LO(width, NPIQ_CLOUD_WIDTH_MIN);
    HI(osc, NPIQ_CLOUD_OSC_MAX);
    LO(osc, 1u);
    HI(spread, NPIQ_CLOUD_SPREAD_MAX);
    HI(cutoff, 127u);
    HI(reso, NPIQ_CLOUD_RESO_MAX);
    HI(fenv, NPIQ_CLOUD_FENV_MAX);
    LO(fenv, -NPIQ_CLOUD_FENV_MAX);
    HI(key, NPIQ_CLOUD_KEY_MAX);
    HI(level, NPIQ_CLOUD_LEVEL_MAX);
    HI(vel_sens, NPIQ_CLOUD_VEL_MAX);
    HI(table, NPIQ_TUNINGS - 1u);
    HI(ref, NPIQ_TUNING_DEGREES - 1u);
    HI(phase_reset, 1u);
#undef HI
#undef LO
    return n + NPIQ_FAR(npiq_pmod_cfg_clamp)(&p->pmod);
}

NPIQ_HOT float npiq_cloud_spread(uint32_t n, uint32_t i, float s)
{
    if (n <= 1u)
        return 0.0f;
    return -0.5f * s + s * (float)i / (float)(n - 1u);
}

/* the level curve: 0.75 dB a step, 99 = 1, 0 = silence (the FM's) */
static NPIQ_HOT float cl_level_amp(uint32_t l)
{
    return l ? npiq_exp2(((float)l - 99.0f) * 0.125f) : 0.0f;
}

static NPIQ_HOT float cl_ms_samples(uint32_t ms)
{
    float s = (float)ms * (0.001f * FS);
    return s < 1.0f ? 1.0f : s;
}

static NPIQ_HOT uint32_t cl_lim(uint32_t x, uint32_t hi)
{
    return x <= hi ? x : hi;
}

static NPIQ_HOT void cl_prep_env(npiq_cloud_prep_env *o, const npiq_cloud_env_set *s)
{
    uint32_t sl = cl_lim(s->sustain, 99u);
    float l2 = sl ? ((float)sl - 99.0f) * 0.125f : LOG2_M60;
    o->att0 = s->attack == 0u;
    o->att = 1.0f / cl_ms_samples(cl_lim(s->attack, NPIQ_CLOUD_TIME_MAX));
    o->sus = cl_level_amp(sl);
    o->sfl = sl ? o->sus : FLOOR_M60;
    o->kd = l2 / cl_ms_samples(cl_lim(s->decay, NPIQ_CLOUD_TIME_MAX));
    o->fd = npiq_exp2(o->kd * (float)TICK);
    o->kr = LOG2_M60 / cl_ms_samples(cl_lim(s->release, NPIQ_CLOUD_TIME_MAX));
    o->fr = npiq_exp2(o->kr * (float)TICK);
}

typedef char cl_spread_max_same[NPIQ_PITCH_SPREAD_MAX == NPIQ_CLOUD_SPREAD_MAX ? 1 : -1];

/* each oscillator's place: spread sp over n, plus the patch's tune (one source for the patch and the PITCH block) */
static NPIQ_HOT void cl_prep_spread(npiq_cloud_prep *d, uint32_t n, float sp, int32_t tune)
{
    uint32_t i;
    for (i = 0; i < NPIQ_CLOUD_OSC_MAX; i++)
        d->sc[i] = (i < n ? npiq_cloud_spread(n, i, sp) : 0.0f) + (float)tune;
}

NPIQ_HOT void npiq_cloud_prepare(npiq_cloud_prep *d, const npiq_cloud_patch *p)
{
    uint32_t n = p->osc < 1u ? 1u : cl_lim(p->osc, NPIQ_CLOUD_OSC_MAX);
    int32_t tune = p->tune, fenv = p->fenv;
    float sp = (float)cl_lim(p->spread, NPIQ_CLOUD_SPREAD_MAX);
    uint32_t w = p->width < NPIQ_CLOUD_WIDTH_MIN ? NPIQ_CLOUD_WIDTH_MIN : cl_lim(p->width, NPIQ_CLOUD_WIDTH_MAX);
    if (tune > NPIQ_CLOUD_TUNE_MAX) tune = NPIQ_CLOUD_TUNE_MAX;
    if (tune < -NPIQ_CLOUD_TUNE_MAX) tune = -NPIQ_CLOUD_TUNE_MAX;
    if (fenv > NPIQ_CLOUD_FENV_MAX) fenv = NPIQ_CLOUD_FENV_MAX;
    if (fenv < -NPIQ_CLOUD_FENV_MAX) fenv = -NPIQ_CLOUD_FENV_MAX;
    cl_prep_env(&d->ea, &p->amp);
    cl_prep_env(&d->ef, &p->flt);
    cl_prep_spread(d, n, sp, tune);
    d->n = n;
    d->amp = cl_level_amp(cl_lim(p->level, NPIQ_CLOUD_LEVEL_MAX)) * cl_mix_gain[n - 1u];
    d->fc = ((float)cl_lim(p->cutoff, 127u) - 69.0f) * 100.0f;
    d->key = (float)cl_lim(p->key, NPIQ_CLOUD_KEY_MAX) * 0.01f;
    d->fe = (float)fenv * 100.0f;
    /* k from 2 (reso 0) to NPIQ_CLOUD_K_MIN (reso 99), even steps in log k */
    d->k = 2.0f * npiq_exp2(-(float)cl_lim(p->reso, NPIQ_CLOUD_RESO_MAX) * (LOG2_KR / 99.0f));
    d->w = (float)w * 0.01f;
    d->depth = (float)cl_lim(p->pmod.drift_depth, NPIQ_PMOD_DRIFT_DEPTH_MAX);
    d->wave = p->wave == NPIQ_CLOUD_PULSE;
    d->vs = cl_lim(p->vel_sens, NPIQ_CLOUD_VEL_MAX);
    d->phase_reset = p->phase_reset != 0u;
}

/* ---- the filter ------------------------------------------------------------------------------------------------- */

NPIQ_HOT void npiq_cloud_svf_set(npiq_cloud_svf *f, float x, float k)
{
    float g;
    if (x < NPIQ_CLOUD_FC_MIN_HZ / FS)
        x = NPIQ_CLOUD_FC_MIN_HZ / FS;
    if (x > NPIQ_PITCH_INC_MAX)
        x = NPIQ_PITCH_INC_MAX;
    g = npiq_tan_pi(x);   /* the bilinear transform's prewarp: the analog cutoff lands on fc exactly */
    f->a1 = 1.0f / (1.0f + g * (g + k));
    f->a2 = g * f->a1;
    f->a3 = g * f->a2;
    /* no subnormal state, ever (once a tick: FTZ on the pi32v2 is unverified) */
    if (f->ic1 < FLUSH && f->ic1 > -FLUSH)
        f->ic1 = 0.0f;
    if (f->ic2 < FLUSH && f->ic2 > -FLUSH)
        f->ic2 = 0.0f;
}

/* Simper's form of the TPT SVF (cloud.h), the low-pass output, times the amplitude ramp */
NPIQ_HOT NPIQ_NOINLINE float npiq_cloud_svf_run(npiq_cloud_svf *f, const float *restrict in, uint32_t n, float *m,
                                                float dm, float *restrict out)
{
    float ic1 = f->ic1, ic2 = f->ic2, a1 = f->a1, a2 = f->a2, a3 = f->a3, g = *m, z = 0.0f;
    uint32_t i;
    for (i = 0; i < n; i++) {
        float v3 = in[i] - ic2;
        float v1 = a1 * ic1 + a2 * v3;
        float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        z = v2 * g;
        out[i] += z;
        g += dm;
    }
    f->ic1 = ic1;
    f->ic2 = ic2;
    *m = g;
    return z;
}

/* ---- envelopes (the FM voice's, plan 04-02: by formula on the tick) ------------------------------------------- */

/* the envelope after n samples from the value s (0 < n < TICK: a note or release inside a tick); moves the stage on */
static NPIQ_HOT float cl_env_next(npiq_cloud_env *o, float s, uint32_t n)
{
    float x;
    uint32_t st = o->st;
    if (st & NPIQ_CLOUD_ENV_ATT) {
        x = s + (float)n * o->att;
        if (x >= 1.0f) {
            x = 1.0f;
            o->st = NPIQ_CLOUD_ENV_DEC;
        }
    } else if (st & NPIQ_CLOUD_ENV_DEC) {
        x = s * npiq_exp2(o->kd * (float)n);
        if (x <= o->sfl) {
            x = o->sus;
            o->st = o->sus > 0.0f ? NPIQ_CLOUD_ENV_SUS : NPIQ_CLOUD_ENV_OFF;
        }
    } else if (st & NPIQ_CLOUD_ENV_REL) {
        x = s * npiq_exp2(o->kr * (float)n);
        if (x < FLOOR_M60) {
            x = 0.0f;
            o->st = NPIQ_CLOUD_ENV_OFF;
        }
    } else {
        x = (st & NPIQ_CLOUD_ENV_SUS) ? o->sus : 0.0f;
    }
    if (x < FLUSH)
        x = 0.0f;
    return x;
}

/* cl_env_next over a whole tick (the decay and release take their tick factors, no npiq_exp2) */
static NPIQ_HOT float cl_env_next_tick(npiq_cloud_env *o, float s)
{
    float x;
    uint32_t st = o->st;
    if (st & NPIQ_CLOUD_ENV_ATT) {
        x = s + (float)TICK * o->att;
        if (x >= 1.0f) {
            x = 1.0f;
            o->st = NPIQ_CLOUD_ENV_DEC;
        }
    } else if (st & NPIQ_CLOUD_ENV_DEC) {
        x = s * o->fd;
        if (x <= o->sfl) {
            x = o->sus;
            o->st = o->sus > 0.0f ? NPIQ_CLOUD_ENV_SUS : NPIQ_CLOUD_ENV_OFF;
        }
    } else if (st & NPIQ_CLOUD_ENV_REL) {
        x = s * o->fr;
        if (x < FLOOR_M60) {
            x = 0.0f;
            o->st = NPIQ_CLOUD_ENV_OFF;
        }
    } else {
        x = (st & NPIQ_CLOUD_ENV_SUS) ? o->sus : 0.0f;
    }
    if (x < FLUSH)
        x = 0.0f;
    return x;
}

/* a new ramp from the value s now to the next tick boundary, r samples away (0: the boundary is now) */
static NPIQ_HOT void cl_env_ramp(npiq_cloud_env *o, float s, uint32_t r)
{
    o->e0 = s;
    if (r) {
        float x = cl_env_next(o, s, r);
        o->de = (x - s) * (1.0f / (float)r);
        o->eb = x;
    } else {
        o->de = 0.0f;
        o->eb = s;
    }
}

/* an envelope's start at a note: its settings, then the ramp from 0 (attack) or full (attack 0) */
static NPIQ_HOT NPIQ_NOINLINE void cl_env_start(npiq_cloud_env *o, const npiq_cloud_prep_env *s, uint32_t r)
{
    o->att = s->att;
    o->sus = s->sus;
    o->sfl = s->sfl;
    o->kd = s->kd;
    o->fd = s->fd;
    o->kr = s->kr;
    o->fr = s->fr;
    if (s->att0) {
        o->st = NPIQ_CLOUD_ENV_DEC;
        cl_env_ramp(o, 1.0f, r);   /* full at the note's own sample */
    } else {
        o->st = NPIQ_CLOUD_ENV_ATT;
        cl_env_ramp(o, 0.0f, r);
    }
}

/* an envelope's tick at a boundary: it snaps to the boundary value and ramps to the next; returns that value */
static NPIQ_HOT float cl_env_tick1(npiq_cloud_env *o)
{
    float e = o->eb, x;
    o->e0 = e;
    x = cl_env_next_tick(o, e);
    o->de = (x - e) * TICK_INV;
    o->eb = x;
    return e;
}

NPIQ_HOT float npiq_cloud_env_now(const npiq_cloud_voice *v, uint32_t e)
{
    const npiq_cloud_env *o = e ? &v->ef : &v->ea;
    /* at a boundary the ramp has reached eb (the tick's work, at the next sample, starts from it) */
    return v->pm.j ? o->e0 + (float)(v->pm.j - v->j0) * o->de : o->eb;
}

/* ---- the voice ------------------------------------------------------------------------------------------------- */

/* soft limit of the DRIFT walk (RMS 0.5): pmod.c's soft1, the same curve, so |DRIFT| <= depth (docs/PITCH.md) */
static NPIQ_HOT float cl_soft1(float x)
{
    if (x >= 1.0f)
        return 1.0f;
    if (x <= -1.0f)
        return -1.0f;
    return x * (1.5f - 0.5f * x * x);
}

static NPIQ_HOT void cl_voice_init(npiq_cloud_voice *v, const npiq_cloud_patch *p, uint32_t seed)
{
    npiq_pmod_cfg c = p->pmod;
    uint32_t i;
    c.seed = seed;
    c.drift_depth = 0;   /* the oscillators drift, each its own walk; the note's pitch does not */
    for (i = 0; i < NPIQ_CLOUD_OSC_MAX; i++) {
        npiq_cloud_osc *o = &v->o[i];
        npiq_rng_seed(&o->rng, seed ^ (0x9E3779B9u * (i + 1u)));
        o->p = npiq_rng_unit(&o->rng);   /* free-running phases from the seed (docs/CLOUD.md) */
        o->c = o->sc = o->d = o->y1 = o->y2 = 0.0f;
        o->r = 1.0f;
        o->lf = (float)npiq_cloud_saw_len[0];
        o->t = &npiq_cloud_saw_data[npiq_cloud_saw_off[0]];
    }
    {
        /* volatile: the stores would become a memset call */
        volatile npiq_cloud_env *e[2];
        uint32_t k;
        e[0] = &v->ea;
        e[1] = &v->ef;
        for (k = 0; k < 2u; k++) {
            e[k]->e0 = e[k]->de = e[k]->eb = e[k]->att = e[k]->kd = e[k]->fd = 0.0f;
            e[k]->kr = e[k]->fr = e[k]->sus = e[k]->sfl = 0.0f;
            e[k]->st = NPIQ_CLOUD_ENV_OFF;
        }
    }
    v->f.ic1 = v->f.ic2 = 0.0f;
    npiq_cloud_svf_set(&v->f, 0.45f, 2.0f);
    NPIQ_CLOUD_FAR(npiq_pmod_init)(&v->pm, &c, 0.0f);
    v->g = v->m = v->dm = 0.0f;
    v->fc = v->fe = 0.0f;
    v->k = 2.0f;
    v->w = 0.5f;
    v->last = v->tail = 0.0f;
    v->mix = 1.0f;
    v->xn = 0;
    v->n = 1;
    v->kind = 0;
    v->on = v->gate = v->played = 0;
    v->note = 0;
    v->start = 0;
    v->j0 = 0;
    v->fresh = 0;
    v->depth = (float)cl_lim(p->pmod.drift_depth, NPIQ_PMOD_DRIFT_DEPTH_MAX);
}

/* A note at `cents`, velocity 1..127, before the voice's next sample. The old sound (if any) fades out under the new
 * one; the oscillators' phases run on (unless the patch resets them); the filter's state carries on; the pitch glides
 * from the voice's own last pitch when the patch has a glide time (per voice, plan 04-04 AC-4). */
static NPIQ_HOT NPIQ_NOINLINE void cl_voice_note(npiq_cloud_voice *v, const npiq_cloud_prep *d, uint32_t note, float cents, uint32_t vel)
{
    uint32_t r, i;
    float g = d->amp, vel1;
    if (v->on || v->xn || v->last != 0.0f) {
        v->tail = v->last;
        v->mix = 0.0f;
        v->xn = NPIQ_CLOUD_XFADE;
    }
    NPIQ_CLOUD_FAR(npiq_pmod_note)(&v->pm, cents, (int)v->played);
    v->n = d->n;
    v->kind = d->wave;
    v->w = d->w;
    v->k = d->k;
    v->fc = d->fc + d->key * cents;
    v->fe = d->fe;
    for (i = 0; i < NPIQ_CLOUD_OSC_MAX; i++) {
        v->o[i].sc = d->sc[i];
        if (d->phase_reset)
            v->o[i].p = 0.0f;
    }
    /* velocity: npiq_fm_vel[vel] to the power vs, by up to three multiplies (the FM's curve) */
    vel1 = npiq_fm_vel[vel > 127u ? 127u : vel];
    if (d->vs & 1u) g *= vel1;
    vel1 *= vel1;
    if (d->vs & 2u) g *= vel1;
    vel1 *= vel1;
    if (d->vs & 4u) g *= vel1;
    v->g = g;
    r = (TICK - v->pm.j) & (TICK - 1u);   /* samples to the next tick boundary */
    cl_env_start(&v->ea, &d->ea, r);
    cl_env_start(&v->ef, &d->ef, r);
    v->m = g * v->ea.e0;
    v->dm = g * v->ea.de;
    v->j0 = v->pm.j;
    v->fresh = 1;
    v->note = note;
    v->on = v->gate = v->played = 1;
}

static NPIQ_HOT NPIQ_NOINLINE void cl_voice_release(npiq_cloud_voice *v)
{
    uint32_t r = (TICK - v->pm.j) & (TICK - 1u);
    float ea = npiq_cloud_env_now(v, 0), ef = npiq_cloud_env_now(v, 1);
    v->gate = 0;
    if (!v->on)
        return;
    if (v->ea.st != NPIQ_CLOUD_ENV_OFF)
        v->ea.st = NPIQ_CLOUD_ENV_REL;
    if (v->ef.st != NPIQ_CLOUD_ENV_OFF)
        v->ef.st = NPIQ_CLOUD_ENV_REL;
    cl_env_ramp(&v->ea, ea, r);
    cl_env_ramp(&v->ef, ef, r);
    v->m = v->g * ea;
    v->dm = v->g * v->ea.de;
    v->j0 = v->pm.j;
}

static NPIQ_HOT void cl_voice_kill(npiq_cloud_voice *v)
{
    if (v->on || v->xn) {
        v->tail = v->last;
        v->mix = 0.0f;
        v->xn = NPIQ_CLOUD_XFADE;
    }
    v->on = 0;
    v->gate = 0;
}

/* the envelopes' tick, at a boundary; a voice whose amplitude envelope is done turns off, its filter state to 0 */
static NPIQ_HOT NPIQ_NOINLINE void cl_env_tick(npiq_cloud_voice *v)
{
    float e = cl_env_tick1(&v->ea);
    cl_env_tick1(&v->ef);
    v->m = v->g * e;
    v->dm = v->g * v->ea.de;
    v->j0 = 0;
    if (v->ea.st == NPIQ_CLOUD_ENV_OFF && e == 0.0f) {
        v->on = 0;
        v->last = 0.0f;   /* its ramp ended at 0: an idle voice starts its next note with no crossfade */
        v->f.ic1 = v->f.ic2 = 0.0f;
    }
}

/* every oscillator's DRIFT walk, once a tick: npiq_pmod's walk (white noise through two one-poles at the patch's
 * rate, soft-limited to the depth), with the voice's pmod coefficients and the oscillator's own noise */
static NPIQ_HOT NPIQ_NOINLINE void cl_drift_tick(npiq_cloud_voice *v)
{
    float k = v->pm.d_k, s = v->pm.d_s, depth = v->depth;
    uint32_t i;
    for (i = 0; i < v->n; i++) {
        npiq_cloud_osc *o = &v->o[i];
        o->y1 += k * (s * npiq_rng_bipolar(&o->rng) - o->y1);
        o->y2 += k * (o->y1 - o->y2);
        o->d = depth * cl_soft1(o->y2);
        if (o->y1 < FLUSH && o->y1 > -FLUSH) o->y1 = 0.0f;
        if (o->y2 < FLUSH && o->y2 > -FLUSH) o->y2 = 0.0f;
    }
}

/* every oscillator's phase step for the tick (or from a note's sample): the voice's step times 2^((spread + tune +
 * DRIFT) / 1200), held for the tick, at most NPIQ_PITCH_INC_MAX; then the table for that step */
static NPIQ_HOT NPIQ_NOINLINE void cl_osc_steps(npiq_cloud_voice *v, float inc)
{
    uint32_t i;
    for (i = 0; i < v->n; i++) {
        npiq_cloud_osc *o = &v->o[i];
        float c;
        o->r = npiq_exp2((o->sc + o->d) * (1.0f / 1200.0f));
        c = inc * o->r;
        if (c > NPIQ_PITCH_INC_MAX)
            c = NPIQ_PITCH_INC_MAX;
        o->c = c;
        {
            /* table t serves [2^-(t+2), 2^-(t+1)): t = -E - 2 for c = 1.m x 2^E, from the float's exponent */
            union { float f; uint32_t u; } b;
            int32_t t;
            b.f = c;
            t = -((int32_t)((b.u >> 23) & 0xFFu) - 127) - 2;
            if (t < 0) t = 0;
            if (t > (int32_t)NPIQ_CLOUD_TABLES - 1) t = (int32_t)NPIQ_CLOUD_TABLES - 1;
            o->t = &npiq_cloud_saw_data[npiq_cloud_saw_off[t]];
            o->lf = (float)npiq_cloud_saw_len[t];
        }
    }
}

/* the filter for the tick (or from a note's sample): cutoff = the note's (patch + keytrack) + the filter envelope's
 * value now x its reach, in cents; coefficients once a tick */
static NPIQ_HOT NPIQ_NOINLINE void cl_flt_tick(npiq_cloud_voice *v)
{
    npiq_cloud_svf_set(&v->f, NPIQ_CLOUD_FAR(npiq_pitch_inc)(v->fc + v->fe * v->ef.e0), v->k);
}

/* ---- the oscillators, one at a time ----------------------------------------------------------------------------
 * A kernel runs one oscillator over a tick segment of k samples (k <= TICK): its phase steps by c and wraps into
 * [0, 1); its value goes into y (set: the first oscillator) or is added (add: the others). One loop a kernel, out of
 * line: make cost bounds each on its own (tools/cost/cloud_cost.py).
 *
 * Table: the band-limited saw at phase p, linear between the table's points. Pulse = saw(p) - saw(p + width): two
 * saws' steps of -2 apart by the width, so the pulse is band-limited too and has no DC (values -2w and 2 - 2w).
 * PolyBLEP was measured against the tables and removed at the 04-04 checkpoint (docs/CLOUD.md, "Aliasing"). */

NPIQ_INLINE float cl_tab_saw(const float *t, float lf, float p)
{
    float x = p * lf;
    int32_t i = (int32_t)x;
    float f = x - (float)i;
    return t[i] + f * (t[i + 1] - t[i]);
}

#define OSC_KERNEL(NAME, VALUE, STORE)                                                              \
    static NPIQ_HOT NPIQ_NOINLINE void NAME(npiq_cloud_osc *o, float w, float *restrict y, uint32_t k) \
    {                                                                                               \
        const float *t = o->t;                                                                      \
        float p = o->p, c = o->c, lf = o->lf, z, q;                                                 \
        uint32_t i;                                                                                 \
        (void)w; (void)q;                                                                           \
        for (i = 0; i < k; i++) {                                                                   \
            p += c;                                                                                 \
            if (p >= 1.0f)                                                                          \
                p -= 1.0f;                                                                          \
            VALUE;                                                                                  \
            STORE;                                                                                  \
        }                                                                                           \
        o->p = p;                                                                                   \
    }

#define PULSE_Q q = p + w; if (q >= 1.0f) q -= 1.0f
OSC_KERNEL(cl_tab_saw_set, z = cl_tab_saw(t, lf, p), y[i] = z)
OSC_KERNEL(cl_tab_saw_add, z = cl_tab_saw(t, lf, p), y[i] += z)
OSC_KERNEL(cl_tab_pulse_set, PULSE_Q; z = cl_tab_saw(t, lf, p) - cl_tab_saw(t, lf, q), y[i] = z)
OSC_KERNEL(cl_tab_pulse_add, PULSE_Q; z = cl_tab_saw(t, lf, p) - cl_tab_saw(t, lf, q), y[i] += z)
#undef PULSE_Q

/* the dispatch: bit tests, not a switch (a jump table, which make cost would count whole) */
static NPIQ_HOT NPIQ_NOINLINE void cl_osc_set(npiq_cloud_osc *o, uint32_t kind, float w, float *restrict y, uint32_t k)
{
    if (kind & 1u) cl_tab_pulse_set(o, w, y, k); else cl_tab_saw_set(o, w, y, k);
}

static NPIQ_HOT NPIQ_NOINLINE void cl_osc_add(npiq_cloud_osc *o, uint32_t kind, float w, float *restrict y, uint32_t k)
{
    if (kind & 1u) cl_tab_pulse_add(o, w, y, k); else cl_tab_saw_add(o, w, y, k);
}

/* the voice's oscillators summed into y (k samples) */
static NPIQ_HOT NPIQ_NOINLINE void cl_osc_all(npiq_cloud_voice *v, float *restrict y, uint32_t k)
{
    uint32_t i;
    cl_osc_set(&v->o[0], v->kind, v->w, y, k);
    for (i = 1; i < v->n; i++)
        cl_osc_add(&v->o[i], v->kind, v->w, y, k);
}

/* the old sound's tail alone (a stopped voice still fading) */
static NPIQ_HOT NPIQ_NOINLINE void cl_tail_run(npiq_cloud_voice *v, uint32_t n, float *out)
{
    float mix = v->mix, tail = v->tail, y = v->last;
    uint32_t i, k = n < v->xn ? n : v->xn;   /* the fade's samples in this call (plan 04-04 cost round: state in
                                              * registers, one bound) */
    for (i = 0; i < k; i++) {
        mix += XF_STEP;
        y = tail * (1.0f - mix);
        out[i] += y;
    }
    v->mix = mix;
    v->xn -= k;
    v->last = v->xn ? y : 0.0f;
}

/* the crossfade's buffer cleared (volatile: the loop would become a memset call, which core/ cannot link) */
static NPIQ_HOT NPIQ_NOINLINE void cl_z_zero(float *z, uint32_t k)
{
    volatile float *w = z;
    uint32_t i;
    for (i = 0; i < k; i++)
        w[i] = 0.0f;
}

/* the voice's samples into out under a crossfade: the old sound's last value fading, the new one rising */
static NPIQ_HOT NPIQ_NOINLINE void cl_out_fade(npiq_cloud_voice *v, const float *restrict z, uint32_t k,
                                              float *restrict out)
{
    float mix = v->mix, tail = v->tail, x = v->last;
    uint32_t i;
    if (k > v->xn)
        k = v->xn;
    for (i = 0; i < k; i++) {
        mix += XF_STEP;
        x = z[i] * mix + tail * (1.0f - mix);
        out[i] += x;
    }
    v->mix = mix;
    v->xn -= k;
    v->last = x;
}

/* a segment under a crossfade (k <= xn: cl_voice_run ends the segment where the fade ends): filtered into the scratch,
 * then faded into out */
static NPIQ_HOT NPIQ_NOINLINE void cl_seg_fade(npiq_cloud_voice *v, npiq_cloud_scratch *s, uint32_t k, float *out)
{
    cl_z_zero(s->z, k);
    npiq_cloud_svf_run(&v->f, s->y, k, &v->m, v->dm, s->z);
    cl_out_fade(v, s->z, k, out);
}

/* One loop, over tick segments (at most n / TICK + 1, and one more an event); everything inside is a call (make cost
 * composes them). */
static NPIQ_HOT NPIQ_NOINLINE void cl_voice_run(npiq_cloud_voice *v, npiq_cloud_scratch *s, uint32_t n, float *out)
{
    if (!v->on) {
        if (v->xn)
            cl_tail_run(v, n, out);
        return;
    }
    while (n) {
        uint32_t j = v->pm.j, k = TICK - j;
        float inc;
        if (k > n)
            k = n;
        if (v->xn && k > v->xn)
            k = v->xn;   /* a crossfade ends: the segment too */
        if (j == 0) {
            cl_env_tick(v);
            if (!v->on) {
                if (v->xn)
                    cl_tail_run(v, n, out);
                return;
            }
            cl_drift_tick(v);
        }
        /* the note's pitch once a tick (npiq_pmod_hold), the oscillators' steps and the filter from the tick's first
         * sample or the note's: no cut of the render moves them */
        inc = NPIQ_CLOUD_FAR(npiq_pmod_hold)(&v->pm, k);
        if (j == 0u || v->fresh) {
            cl_osc_steps(v, inc);
            cl_flt_tick(v);
            v->fresh = 0;
        }
        cl_osc_all(v, s->y, k);
        if (v->xn)
            cl_seg_fade(v, s, k, out);
        else
            v->last = npiq_cloud_svf_run(&v->f, s->y, k, &v->m, v->dm, out);
        out += k;
        n -= k;
    }
}

/* ---- the pool -------------------------------------------------------------------------------------------- */

NPIQ_HOT void npiq_cloud_init(npiq_cloud *cl, uint32_t nv, const npiq_cloud_patch *p, const npiq_tuning_bank *bank,
                     uint32_t seed)
{
    uint32_t i;
    if (nv < 1u) nv = 1u;
    if (nv > NPIQ_CLOUD_VOICES_MAX) nv = NPIQ_CLOUD_VOICES_MAX;
    for (i = 0; i < NPIQ_CLOUD_VOICES_MAX; i++)
        cl_voice_init(&cl->v[i], p, seed ^ (0x85EBCA6Bu * (i + 1u)));
    {
        volatile float *sy = cl->s.y, *sz = cl->s.z;
        for (i = 0; i < NPIQ_PMOD_TICK; i++)
            sy[i] = sz[i] = 0.0f;
    }
    cl->patch = p;
    npiq_cloud_prepare(&cl->prep, p);
    cl->bank = bank;
    cl->tp = 0;
    cl->table = p->table;
    cl->ref = p->ref;
    cl->nv = nv;
    cl->count = 0;
    cl->refused = cl->stray = cl->late = cl->stolen = 0;
}


NPIQ_HOT void npiq_cloud_all_off(npiq_cloud *cl)
{
    uint32_t i;
    for (i = 0; i < cl->nv; i++)
        cl_voice_kill(&cl->v[i]);
}

/* the pitch in force: the patch's, or the PITCH block's over it (plan 04-07). Pitch modulation and DRIFT at once; the
 * TUNING and the spread from each voice's next note (the prepared spread is read there). */
static NPIQ_HOT NPIQ_NOINLINE void cl_pitch_apply(npiq_cloud *cl)
{
    const npiq_cloud_patch *p = cl->patch;
    const npiq_track_pitch *tp = cl->tp;
    npiq_pmod_cfg c = npiq_vpitch_cfg(tp, &p->pmod);
    uint32_t i, own = tp && tp->own;
    int32_t tune = p->tune;
    if (tune > NPIQ_CLOUD_TUNE_MAX) tune = NPIQ_CLOUD_TUNE_MAX;
    if (tune < -NPIQ_CLOUD_TUNE_MAX) tune = -NPIQ_CLOUD_TUNE_MAX;
    cl->table = own ? tp->table : p->table;
    cl->ref = own ? tp->ref : p->ref;
    cl_prep_spread(&cl->prep, cl->prep.n,
                   (float)cl_lim(own ? tp->spread : p->spread, NPIQ_CLOUD_SPREAD_MAX), tune);
    cl->prep.depth = (float)cl_lim(c.drift_depth, NPIQ_PMOD_DRIFT_DEPTH_MAX);
    c.drift_depth = 0;   /* the oscillators drift, each its own walk; the note's pitch does not */
    for (i = 0; i < cl->nv; i++) {
        NPIQ_CLOUD_FAR(npiq_pmod_set)(&cl->v[i].pm, &c);
        cl->v[i].depth = cl->prep.depth;   /* DRIFT acts at once, as the rest of the pitch modulation */
    }
}

NPIQ_HOT void npiq_cloud_set_pitch(npiq_cloud *cl, const npiq_track_pitch *tp)
{
    cl->tp = tp;
    cl_pitch_apply(cl);
}

NPIQ_HOT void npiq_cloud_set_patch(npiq_cloud *cl, const npiq_cloud_patch *p)
{
    cl->patch = p;
    npiq_cloud_prepare(&cl->prep, p);
    cl_pitch_apply(cl);
}

/* the note's pitch: TUNING in force + the event's cents (RICOCHET rise), within MIDI 0..127 (plan 04-07 AC-2) */
static NPIQ_HOT float cl_note_cents(const npiq_cloud *cl, uint32_t note, int32_t cents)
{
    return npiq_vpitch_clamp(NPIQ_CLOUD_FAR(npiq_pitch_cents)(NPIQ_CLOUD_FAR(npiq_tuning_get)(cl->bank, cl->table),
                                                             cl->ref, note, (float)cents));
}

/* The voice for a note-on: the one already playing the note; else an idle one; else the quietest in release (by its
 * amplitude envelope now: with releases up to 10 s nearly every note-on steals one); else the oldest held note
 * (plan 04-04 AC-4). Each search is its own loop over the voices. */
static NPIQ_HOT NPIQ_NOINLINE npiq_cloud_voice *cl_pick(npiq_cloud *cl, uint32_t note)
{
    uint32_t i, best = cl->nv, age = 0;
    float low = 2.0f;
    for (i = 0; i < cl->nv; i++)
        if ((cl->v[i].on || cl->v[i].xn) && cl->v[i].note == note && cl->v[i].start != 0u)
            return &cl->v[i];
    for (i = 0; i < cl->nv; i++)
        if (!cl->v[i].on)
            return &cl->v[i];
    cl->stolen++;
    for (i = 0; i < cl->nv; i++)
        if (!cl->v[i].gate) {
            float e = npiq_cloud_env_now(&cl->v[i], 0);
            if (e < low) {
                low = e;
                best = i;
            }
        }
    if (best < cl->nv)
        return &cl->v[best];
    best = 0;
    for (i = 0; i < cl->nv; i++) {
        uint32_t a = cl->count - cl->v[i].start;
        if (a >= age) {
            age = a;
            best = i;
        }
    }
    return &cl->v[best];
}

static NPIQ_HOT NPIQ_NOINLINE void cl_note_on(npiq_cloud *cl, uint32_t note, uint32_t vel, int32_t cents)
{
    npiq_cloud_voice *v = cl_pick(cl, note);
    cl->count++;
    v->start = cl->count;
    cl_voice_note(v, &cl->prep, note, cl_note_cents(cl, note, cents), vel);
}

static NPIQ_HOT NPIQ_NOINLINE void cl_note_off(npiq_cloud *cl, uint32_t note)
{
    uint32_t i;
    for (i = 0; i < cl->nv; i++)
        if (cl->v[i].on && cl->v[i].gate && cl->v[i].note == note) {
            cl_voice_release(&cl->v[i]);
            return;
        }
    cl->stray++;
}

/* out of line (and cl_run_all): make cost bounds the render as events x cl_apply + segments x cl_run_all */
static NPIQ_HOT NPIQ_NOINLINE void cl_apply(npiq_cloud *cl, const npiq_cloud_event *e)
{
    if (e->type == NPIQ_CLOUD_EV_ON) {
        if (e->note > 127u || e->vel == 0u || e->vel > 127u)
            cl->refused++;
        else
            cl_note_on(cl, e->note, e->vel, e->cents);
    } else if (e->type == NPIQ_CLOUD_EV_OFF) {
        if (e->note > 127u)
            cl->refused++;
        else
            cl_note_off(cl, e->note);
    } else if (e->type == NPIQ_CLOUD_EV_ALL_OFF) {
        npiq_cloud_all_off(cl);
    } else {
        cl->refused++;
    }
}

static NPIQ_HOT NPIQ_NOINLINE void cl_run_all(npiq_cloud *cl, uint32_t n, float *out)
{
    uint32_t i;
    for (i = 0; i < cl->nv; i++)
        cl_voice_run(&cl->v[i], &cl->s, n, out);
}

NPIQ_HOT void npiq_cloud_render(npiq_cloud *cl, const npiq_cloud_event *ev, uint32_t nev, uint32_t n, float *out)
{
    uint32_t pos = 0, i;
    if (nev > NPIQ_CLOUD_EV_MAX) {
        cl->refused += nev - NPIQ_CLOUD_EV_MAX;
        nev = NPIQ_CLOUD_EV_MAX;
    }
    for (i = 0; i < nev; i++) {
        uint32_t off = ev[i].offset;
        if (off >= n) {
            cl->refused++;
            continue;
        }
        if (off < pos) {
            cl->late++;
            off = pos;
        }
        if (off > pos) {
            cl_run_all(cl, off - pos, out + pos);
            pos = off;
        }
        cl_apply(cl, &ev[i]);
    }
    if (n > pos)
        cl_run_all(cl, n - pos, out + pos);
}
