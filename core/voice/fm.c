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
    return n + npiq_pmod_cfg_clamp(&p->pmod);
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

/* an operator's envelope after n samples from the value s (n <= TICK); moves the stage on */
static NPIQ_HOT float env_next(npiq_fm_opv *o, float s, uint32_t n)
{
    float x;
    switch (o->st) {
    case NPIQ_FM_ENV_ATT:
        x = s + (float)n * o->att;
        if (x >= 1.0f) {
            x = 1.0f;
            o->st = NPIQ_FM_ENV_DEC;
        }
        break;
    case NPIQ_FM_ENV_DEC:
        x = s * (n == TICK ? o->fd : npiq_exp2(o->kd * (float)n));
        if (x <= o->sfl) {
            x = o->sus;
            o->st = o->sus > 0.0f ? NPIQ_FM_ENV_SUS : NPIQ_FM_ENV_OFF;
        }
        break;
    case NPIQ_FM_ENV_SUS:
        x = o->sus;
        break;
    case NPIQ_FM_ENV_REL:
        x = s * (n == TICK ? o->fr : npiq_exp2(o->kr * (float)n));
        if (x < FLOOR_M60) {
            x = 0.0f;
            o->st = NPIQ_FM_ENV_OFF;
        }
        break;
    default:
        x = 0.0f;
        break;
    }
    if (x < 1e-20f)   /* no denormals, ever */
        x = 0.0f;
    return x;
}

/* a new ramp from the value s now to the next tick boundary, r samples away (0: the boundary is now) */
static NPIQ_HOT void env_ramp(npiq_fm_opv *o, float s, uint32_t r)
{
    o->e0 = o->e = s;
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

void npiq_fm_voice_init(npiq_fm_voice *v, const npiq_fm_patch *p, uint32_t seed)
{
    npiq_pmod_cfg c = p->pmod;
    uint32_t k;
    c.seed = seed;
    for (k = 0; k < NPIQ_FM_OPS; k++) {
        volatile npiq_fm_opv *o = &v->op[k];   /* volatile: the stores would become a memset call */
        o->p = o->r = o->c = o->g = o->e0 = o->e = o->de = o->eb = o->m = o->d = 0.0f;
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
 * a note then costs a copy, one exp2 an operator (velocity) and the pitch's own (plan 04-02, make cost) */
static void band_table(npiq_fm_prep *d);

void npiq_fm_prepare(npiq_fm_prep *d, const npiq_fm_patch *p)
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
        /* gain: level x role; velocity at the note: gain_dB = -(s/7) 40 (127 - vel) / 126, as octaves of amplitude
         * (1 dB = 1 / 6.0206 octave) a velocity step */
        amp = level_amp(s->level <= NPIQ_FM_LEVEL_MAX ? s->level : NPIQ_FM_LEVEL_MAX);
        if (k == 3u)
            o->amp = amp;                                  /* operator 4: role4 applies after the feedback tap */
        else
            o->amp = (d->car & (1u << k)) ? amp * carg : amp * (NPIQ_FM_INDEX_MAX * SINE_N);
        o->vk = -((float)vs * (1.0f / 7.0f)) * 40.0f * (1.0f / 126.0f) * (1.0f / 6.0205999f);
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

static float band_of(uint32_t alg, uint32_t car, const float *f, const float *beta, float bfb, float s)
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

static void band_table(npiq_fm_prep *d)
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

static NPIQ_HOT void band_cap(npiq_fm_voice *v, const npiq_fm_prep *d, float cents)
{
    float lim = BAND_LIMIT / npiq_pitch_inc(cents), s;
    uint32_t lo = 0, hi = NPIQ_FM_BAND_STEPS, k;
    if (d->band[NPIQ_FM_BAND_STEPS] <= lim)
        return;
    while (hi - lo > 1u) {                       /* band[lo] <= lim < band[hi] (or lo = 0: no modulation fits) */
        uint32_t mid = (lo + hi) >> 1;
        if (d->band[mid] <= lim)
            lo = mid;
        else
            hi = mid;
    }
    s = (float)lo * (1.0f / (float)NPIQ_FM_BAND_STEPS);
    for (k = 0; k < 3u; k++)
        if (!(v->car & (1u << k)))
            v->op[k].g *= s;
    if (!(v->car & 0x8u))
        v->role4 *= s;
    v->fbc *= s;
    for (k = 0; k < NPIQ_FM_OPS; k++) {          /* the multipliers env_ramp set from g */
        v->op[k].m = v->op[k].g * v->op[k].e;
        v->op[k].d = v->op[k].g * v->op[k].de;
    }
}

NPIQ_HOT void npiq_fm_voice_note(npiq_fm_voice *v, const npiq_fm_prep *d, uint32_t note, float cents, uint32_t vel,
                                 int legato)
{
    uint32_t k, r;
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
    r = (TICK - v->pm.j) & (TICK - 1u);   /* samples to the next tick boundary */
    for (k = 0; k < NPIQ_FM_OPS; k++) {
        const npiq_fm_prep_op *s = &d->op[k];
        npiq_fm_opv *o = &v->op[k];
        o->r = s->r;
        o->g = s->amp * npiq_exp2(s->vk * (float)(127u - vel));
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
    if (d->bandlimit)
        band_cap(v, d, cents);
    v->j0 = v->pm.j;
    v->note = note;
    v->on = 1;
    v->gate = 1;
}

NPIQ_HOT void npiq_fm_voice_release(npiq_fm_voice *v)
{
    uint32_t k, r = (TICK - v->pm.j) & (TICK - 1u);
    v->gate = 0;
    if (!v->on)
        return;
    for (k = 0; k < NPIQ_FM_OPS; k++) {
        npiq_fm_opv *o = &v->op[k];
        if (o->st != NPIQ_FM_ENV_OFF)
            o->st = NPIQ_FM_ENV_REL;
        env_ramp(o, o->e, r);
    }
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

/* the control tick, at a boundary: every envelope snaps to its boundary value and ramps to the next; phases are
 * wrapped; a voice whose carriers are all silent and done turns off */
static NPIQ_HOT NPIQ_NOINLINE void env_tick(npiq_fm_voice *v)
{
    uint32_t k, live = 0;
    for (k = 0; k < NPIQ_FM_OPS; k++) {
        npiq_fm_opv *o = &v->op[k];
        float x;
        o->e0 = o->e = o->eb;
        if ((v->car & (1u << k)) && (o->st != NPIQ_FM_ENV_OFF || o->e != 0.0f))
            live = 1;
        x = env_next(o, o->e, TICK);
        o->de = (x - o->e) * TICK_INV;
        o->eb = x;
        o->m = o->g * o->e;
        o->d = o->g * o->de;
        o->p -= (float)(int32_t)(o->p * (1.0f / SINE_N)) * SINE_N;
    }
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

/* no modulation: x + (-0.0f) is x for every x, so the compiler drops the add (x + 0.0f is not: -0 + 0 = +0) */
#define NONE (-0.0f)

/* One algorithm's samples for one tick segment, k of them into y: the graph is the four expressions (modulation of
 * operators 3, 2, 1 and the output); operator 4 always comes first (all edges go from a higher operator to a lower
 * one). One function an algorithm, out of line: make cost bounds each on its own (tools/cost/fm_cost.py). */
#define FM_ALG(NAME, M3, M2, M1, OUT)                                                             \
    static NPIQ_HOT NPIQ_NOINLINE void NAME(npiq_fm_voice *v, float *y, uint32_t k)              \
    {                                                                                             \
        float p1 = v->op[0].p, p2 = v->op[1].p, p3 = v->op[2].p, p4 = v->op[3].p;                 \
        float c1 = v->op[0].c, c2 = v->op[1].c, c3 = v->op[2].c, c4 = v->op[3].c;                 \
        float m1 = v->op[0].m, m2 = v->op[1].m, m3 = v->op[2].m, m4 = v->op[3].m;                 \
        float d1 = v->op[0].d, d2 = v->op[1].d, d3 = v->op[2].d, d4 = v->op[3].d;                 \
        float f1 = v->f1, f2 = v->f2, fbc = v->fbc, role4 = v->role4;                             \
        uint32_t i;                                                                               \
        for (i = 0; i < k; i++) {                                                                 \
            float o1, o2, o3, o4, u;                                                              \
            p1 += c1;                                                                             \
            p2 += c2;                                                                             \
            p3 += c3;                                                                             \
            p4 += c4;                                                                             \
            u = m4 * fm_sin(p4 + fbc * (f1 + f2));                                                \
            f2 = f1;                                                                              \
            f1 = u;                                                                               \
            o4 = u * role4;                                                                       \
            o3 = m3 * fm_sin(p3 + (M3));                                                          \
            o2 = m2 * fm_sin(p2 + (M2));                                                          \
            o1 = m1 * fm_sin(p1 + (M1));                                                          \
            y[i] = (OUT);                                                                         \
            m1 += d1;                                                                             \
            m2 += d2;                                                                             \
            m3 += d3;                                                                             \
            m4 += d4;                                                                             \
        }                                                                                         \
        v->op[0].p = p1; v->op[1].p = p2; v->op[2].p = p3; v->op[3].p = p4;                       \
        v->op[0].m = m1; v->op[1].m = m2; v->op[2].m = m3; v->op[3].m = m4;                       \
        v->f1 = f1; v->f2 = f2;                                                                   \
    }

FM_ALG(alg0, o4, o3, o2, o1)
FM_ALG(alg1, NONE, o4 + o3, o2, o1)
FM_ALG(alg2, o4, NONE, o3 + o2, o1)
FM_ALG(alg3, NONE, o3, o2 + o4, o1)
FM_ALG(alg4, o4, NONE, o2, o1 + o3)
FM_ALG(alg5, o4, o4, o4, o1 + o2 + o3)
FM_ALG(alg6, o4, NONE, NONE, o1 + o2 + o3)
FM_ALG(alg7, NONE, NONE, NONE, o1 + o2 + o3 + o4)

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

/* the voice's samples added into out */
static NPIQ_HOT NPIQ_NOINLINE void out_add(const float *y, uint32_t k, float *out)
{
    uint32_t i;
    for (i = 0; i < k; i++)
        out[i] += y[i];
}

/* Its one loop is over tick segments (at most n / TICK + 1); everything inside is a call (make cost composes them,
 * tools/cost/fm_cost.py). */
NPIQ_HOT NPIQ_NOINLINE void npiq_fm_voice_run(npiq_fm_voice *v, npiq_fm_scratch *s, uint32_t n, float *out)
{
    if (!v->on) {
        if (v->xn)
            tail_run(v, n, out);
        return;
    }
    while (n) {
        uint32_t j = v->pm.j, k = TICK - j, f = 0;
        if (k > n)
            k = n;
        if (j == 0) {
            env_tick(v);
            if (!v->on) {
                if (v->xn)
                    tail_run(v, n, out);
                return;
            }
        }
        npiq_pmod_run_inc(&v->pm, k, s->inc);
        /* the operators' phase steps hold for a tick: the pitch at the tick's first sample (or the note's, after a
         * note), so no cut of the render moves them. The pitch modulation's own ramp inside the tick is dropped:
         * the frequency steps every 32 samples, the phase stays continuous */
        if (j == 0u || v->fresh) {
            float in = s->inc[0] * SINE_N;
            v->op[0].c = in * v->op[0].r;
            v->op[1].c = in * v->op[1].r;
            v->op[2].c = in * v->op[2].r;
            v->op[3].c = in * v->op[3].r;
            v->fresh = 0;
        }
        switch (v->alg) {
        case 0: alg0(v, s->y, k); break;
        case 1: alg1(v, s->y, k); break;
        case 2: alg2(v, s->y, k); break;
        case 3: alg3(v, s->y, k); break;
        case 4: alg4(v, s->y, k); break;
        case 5: alg5(v, s->y, k); break;
        case 6: alg6(v, s->y, k); break;
        default: alg7(v, s->y, k); break;
        }
        /* the envelopes after the segment, by formula (block-size independent) */
        j = v->pm.j;
        if (j) {
            float t = (float)(j - v->j0);
            v->op[0].e = v->op[0].e0 + t * v->op[0].de;
            v->op[1].e = v->op[1].e0 + t * v->op[1].de;
            v->op[2].e = v->op[2].e0 + t * v->op[2].de;
            v->op[3].e = v->op[3].e0 + t * v->op[3].de;
        } else {
            v->op[0].e = v->op[0].eb;
            v->op[1].e = v->op[1].eb;
            v->op[2].e = v->op[2].eb;
            v->op[3].e = v->op[3].eb;
        }
        if (v->xn)
            f = out_fade(v, s->y, k, out);
        if (f < k) {
            out_add(s->y + f, k - f, out + f);
            v->last = s->y[k - 1u];
        }
        out += k;
        n -= k;
    }
}

/* ---- the pool -------------------------------------------------------------------------------------------- */

void npiq_fm_init(npiq_fm *fm, uint32_t nv, const npiq_fm_patch *p, const npiq_tuning_bank *bank, uint32_t seed)
{
    uint32_t i;
    if (nv < 1u) nv = 1u;
    if (nv > NPIQ_FM_VOICES_MAX) nv = NPIQ_FM_VOICES_MAX;
    for (i = 0; i < NPIQ_FM_VOICES_MAX; i++)
        npiq_fm_voice_init(&fm->v[i], p, seed ^ (0x9E3779B9u * (i + 1u)));
    {
        /* volatile: these loops would become memset calls (core/ links no libc) */
        volatile float *si = fm->s.inc, *sy = fm->s.y;
        volatile uint8_t *h = fm->held;
        for (i = 0; i < NPIQ_PMOD_TICK; i++)
            si[i] = sy[i] = 0.0f;
        for (i = 0; i < NPIQ_FM_MONO_STACK; i++)
            h[i] = 0;
    }
    fm->patch = p;
    npiq_fm_prepare(&fm->prep, p);
    fm->bank = bank;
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

NPIQ_HOT void npiq_fm_set_patch(npiq_fm *fm, const npiq_fm_patch *p)
{
    uint32_t i;
    fm->patch = p;
    npiq_fm_prepare(&fm->prep, p);
    for (i = 0; i < fm->nv; i++)
        npiq_pmod_set(&fm->v[i].pm, &p->pmod);
    if (p->mode != fm->mode) {
        npiq_fm_all_off(fm);
        fm->mode = p->mode;
    }
}

static NPIQ_HOT float note_cents(const npiq_fm *fm, uint32_t note)
{
    const npiq_fm_patch *p = fm->patch;
    return npiq_pitch_cents(npiq_tuning_get(fm->bank, p->table), p->ref, note, 0.0f);
}

static NPIQ_HOT NPIQ_NOINLINE void poly_on(npiq_fm *fm, uint32_t note, uint32_t vel)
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
    npiq_fm_voice_note(v, &fm->prep, note, note_cents(fm, note), vel, 0);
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
static NPIQ_HOT void held_shift(npiq_fm *fm, uint32_t from)
{
    volatile uint8_t *h = fm->held;
    uint32_t j;
    for (j = from; j < fm->nheld; j++)
        h[j - 1u] = h[j];
    fm->nheld--;
}

/* mono: remove note from the held stack; returns 1 if it was there */
static NPIQ_HOT uint32_t held_remove(npiq_fm *fm, uint32_t note)
{
    uint32_t i;
    for (i = 0; i < fm->nheld; i++)
        if (fm->held[i] == note) {
            held_shift(fm, i + 1u);
            return 1;
        }
    return 0;
}

static NPIQ_HOT NPIQ_NOINLINE void mono_on(npiq_fm *fm, uint32_t note, uint32_t vel)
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
    npiq_fm_voice_note(v, &fm->prep, note, note_cents(fm, note), vel, legato);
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
        npiq_fm_voice_note(v, &fm->prep, back, note_cents(fm, back), 127u, v->on && v->gate);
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
            mono_on(fm, e->note, e->vel);
        else
            poly_on(fm, e->note, e->vel);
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
