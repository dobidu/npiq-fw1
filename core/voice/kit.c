/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the KIT (kit.h, docs/KIT.md). Float only, no libm. */
#include "kit.h"
#include "../util/dspmath.h"

#define FS        44117.647f        /* 24 MHz / 544 */
#define INV_FS    (1.0f / FS)
#define MS        (FS / 1000.0f)    /* samples per ms */
#define FLOOR     1.0e-6f           /* an envelope below this is 0: no denormals (pi32v2 FTZ unverified) */
#define FADE_N    32u               /* retrigger and choke crossfade, samples */
#define F_MAX     0.45f             /* highest oscillator or filter frequency, turns per sample */

/* per instrument: the decay range (ms), its default, and the ceiling (peak at level 100 and velocity 127). The
 * ceilings sum to NPIQ_KIT_PEAK: 8 hits on one sample cannot clip (docs/KIT.md, "Headroom"). */
static const struct {
    uint16_t dmin, dmax, ddef;
    int8_t pan;
    float ceil;
} inst_def[NPIQ_KIT_N] = {
    { 50u, 2000u, 450u,    0, 0.25f },   /* kick */
    { 40u, 1000u, 200u,    0, 0.15f },   /* snare */
    { 10u,  300u,  45u,   15, 0.07f },   /* closed hat */
    { 50u, 2000u, 450u,   15, 0.07f },   /* open hat */
    { 50u, 1500u, 250u,  -10, 0.11f },   /* clap */
    { 50u, 2000u, 350u,  -25, 0.10f },   /* low tom */
    { 50u, 2000u, 300u,   25, 0.10f },   /* high tom */
    {  1u,   30u,   5u,   30, 0.05f },   /* click */
};

float npiq_kit_ceiling(uint32_t inst)
{
    return inst < NPIQ_KIT_N ? inst_def[inst].ceil : 0.0f;
}

NPIQ_INLINE int32_t clampi(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

NPIQ_INLINE float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static npiq_kit_set set_clamped(uint32_t inst, npiq_kit_set s)
{
    s.tune = (int16_t)clampi(s.tune, -1200, 1200);
    s.decay = (uint16_t)clampi(s.decay, inst_def[inst].dmin, inst_def[inst].dmax);
    s.level = (uint8_t)clampi(s.level, 0, 100);
    s.pan = (int8_t)clampi(s.pan, -100, 100);
    s.color = (uint8_t)clampi(s.color, 0, 100);
    s.pad = 0;
    return s;
}

void npiq_kit_init(npiq_kit *k, uint32_t seed)
{
    uint32_t i;
    volatile uint8_t *p = (volatile uint8_t *)k;   /* no memset: core/ links no libc (init only) */
    for (i = 0; i < (uint32_t)sizeof *k; i++)
        p[i] = 0;
    for (i = 0; i < NPIQ_KIT_N; i++) {
        k->set[i].tune = 0;
        k->set[i].decay = inst_def[i].ddef;
        k->set[i].level = 100;
        k->set[i].pan = inst_def[i].pan;
        k->set[i].color = i == NPIQ_KIT_SNARE ? 60 : 40;
        npiq_rng_seed(&k->v[i].noise, seed ^ (0x9E3779B9u * (i + 1u)));
    }
}

int npiq_kit_set_inst(npiq_kit *k, uint32_t inst, const npiq_kit_set *s)
{
    if (inst >= NPIQ_KIT_N)
        return -1;
    k->set[inst] = set_clamped(inst, *s);
    return 0;
}

/* TPT state-variable filter (A. Simper, "Linear trapezoidal integrated state variable filter", Cytomic, 2013; the
 * same filter as Zavalishin, "The Art of VA Filter Design" 2.1.0, ch. 4). g = tan(pi fc / Fs) from the fast sine:
 * sin(pi w) / cos(pi w), cos(pi w) = sin(pi (1/2 - w)); about 0.1 % off, set once per hit. k = 1/Q. */
NPIQ_INLINE void svf_set(npiq_svf *f, float fc_hz, float k)
{
    float w = clampf(fc_hz * INV_FS, 0.001f, F_MAX), g = npiq_sin_pi(w) / npiq_sin_pi(0.5f - w);
    f->k = k;
    f->a1 = 1.0f / (1.0f + g * (g + k));
    f->a2 = g * f->a1;
    f->a3 = g * f->a2;
}

/* one sample: band-pass scaled to unity gain at fc (k x band), or high-pass */
NPIQ_INLINE float svf_tick(npiq_svf *f, float x, float *high)
{
    float v3 = x - f->ic2, v1 = f->a1 * f->ic1 + f->a2 * v3, v2 = f->ic2 + f->a2 * f->ic1 + f->a3 * v3;
    f->ic1 = 2.0f * v1 - f->ic1;
    f->ic2 = 2.0f * v2 - f->ic2;
    *high = x - f->k * v1 - v2;
    return f->k * v1;
}

void npiq_kit_trigger(npiq_kit *k, uint32_t inst, uint32_t vel, int32_t cents)
{
    npiq_kit_voice *v;
    npiq_kit_set s;
    float ratio, a, decay, mix;

    if (inst >= NPIQ_KIT_N)
        return;
    v = &k->v[inst];
    s = set_clamped(inst, k->set[inst]);
    vel = vel < 1u ? 1u : (vel > 127u ? 127u : vel);
    ratio = npiq_exp2((float)clampi((int32_t)s.tune + clampi(cents, -2400, 2400), -2400, 2400) * (1.0f / 1200.0f));
    a = (float)vel * (1.0f / 127.0f);
    decay = (float)s.decay * MS;
    mix = (float)s.color * 0.01f;

    /* the sound already playing fades from its last value while the new one comes in */
    if (v->on || v->tail_d != 0.0f) {
        v->tail = v->last;
        v->tail_d = 1.0f / (float)FADE_N;
        v->mix = v->tail_d;
    }
    v->on = 1;
    v->amp = a * a * (float)s.level * 0.01f * inst_def[inst].ceil;
    v->gl = s.pan > 0 ? 1.0f - (float)s.pan * 0.01f : 1.0f;
    v->gr = s.pan < 0 ? 1.0f + (float)s.pan * 0.01f : 1.0f;
    v->env = 1.0f;
    v->env_k = npiq_decay60(decay);
    v->ph = 0.0f;
    v->ph2 = 0.0f;
    v->bursts = 0;
    v->burst_n = 0;
    v->env2 = 0.0f;
    v->penv = 1.0f;

    switch (inst) {
    case NPIQ_KIT_KICK:                       /* sine falling 4:1 to 50 Hz in 45 ms, an FM blip of 10 ms */
    case NPIQ_KIT_LTOM:
    case NPIQ_KIT_HTOM: {                     /* sine falling 1.7:1 to 92 / 148 Hz in 120 ms, a softer blip */
        int kick = inst == NPIQ_KIT_KICK;
        float fe = (kick ? 50.0f : (inst == NPIQ_KIT_LTOM ? 92.0f : 148.0f)) * ratio * INV_FS;
        v->f0 = clampf(fe, 0.0f, F_MAX);
        v->fd = clampf(fe * (kick ? 3.0f : 0.7f), 0.0f, F_MAX - v->f0);
        v->penv_k = npiq_decay60((kick ? 45.0f : 120.0f) * MS);
        v->f2 = kick ? 2.0f : 1.5f;           /* modulator ratio */
        v->index = mix * (kick ? 0.5f : 0.3f);
        v->env2 = 1.0f;
        v->env2_k = npiq_decay60((kick ? 10.0f : 25.0f) * MS);
        break;
    }
    case NPIQ_KIT_SNARE:                      /* two sines 185 + 330 Hz, noise band-passed at 3.2 kHz */
        v->f0 = clampf(185.0f * ratio * INV_FS, 0.0f, F_MAX);
        v->f2 = clampf(330.0f * ratio * INV_FS, 0.0f, F_MAX);
        v->env2 = 1.0f;
        v->env2_k = npiq_decay60(decay * 0.5f);
        v->index = mix;                       /* noise share */
        svf_set(&v->svf, 3200.0f * ratio, 1.2f);
        break;
    case NPIQ_KIT_CHAT:                       /* 2-operator FM at 5.4 kHz x 1.4831, high-passed at 7 kHz */
    case NPIQ_KIT_OHAT:
        if (inst == NPIQ_KIT_CHAT && k->v[NPIQ_KIT_OHAT].on) {
            npiq_kit_voice *o = &k->v[NPIQ_KIT_OHAT];   /* choke: the open hat fades out over 32 samples */
            o->on = 0;
            o->tail = o->last;
            o->tail_d = 1.0f / (float)FADE_N;
            o->mix = o->tail_d;
            o->env = o->env2 = 0.0f;
            o->svf.ic1 = o->svf.ic2 = 0.0f;
        }
        v->f0 = clampf(5400.0f * ratio * INV_FS, 0.0f, F_MAX);
        v->f2 = clampf(5400.0f * 1.4831f * ratio * INV_FS, 0.0f, F_MAX);
        v->index = 0.4f + 0.6f * mix;
        svf_set(&v->svf, 7000.0f * ratio, 1.4142f);
        break;
    case NPIQ_KIT_CLAP:                       /* noise band-passed at 0.7..1.8 kHz: 3 bursts 10 ms apart, a tail */
        svf_set(&v->svf, (700.0f + 1100.0f * mix) * ratio, 0.7f);
        v->bursts = 2;
        v->burst_n = 450;
        v->env_k = npiq_decay60(20.0f * MS);
        v->env2_k = npiq_decay60(decay);
        break;
    default:                                  /* click: a 2.8 kHz sine and noise, gone in a few ms */
        v->f0 = clampf(2800.0f * ratio * INV_FS, 0.0f, F_MAX);
        v->index = mix * 0.6f;
        break;
    }
}

/* one voice's raw sound (|x| <= 1 after the clamp), its envelopes stepped; sets v->on = 0 when it has died away */
NPIQ_INLINE float voice_sound(npiq_kit_voice *v, uint32_t inst)
{
    float x, hi;
    switch (inst) {
    case NPIQ_KIT_KICK:
    case NPIQ_KIT_LTOM:
    case NPIQ_KIT_HTOM: {
        float f = v->f0 + v->fd * v->penv;
        float m = npiq_sin_turn(v->ph2);
        x = npiq_sin_turn(npiq_wrap1(v->ph + v->index * v->env2 * m));
        v->ph += f;
        if (v->ph >= 1.0f) v->ph -= 1.0f;
        v->ph2 += f * v->f2;
        if (v->ph2 >= 1.0f) v->ph2 -= 1.0f;
        v->penv *= v->penv_k;
        v->env2 *= v->env2_k;
        x *= v->env;
        break;
    }
    case NPIQ_KIT_SNARE: {
        float n = svf_tick(&v->svf, npiq_rng_bipolar(&v->noise), &hi);
        float t = 0.5f * (npiq_sin_turn(v->ph) + npiq_sin_turn(v->ph2));
        v->ph += v->f0;
        if (v->ph >= 1.0f) v->ph -= 1.0f;
        v->ph2 += v->f2;
        if (v->ph2 >= 1.0f) v->ph2 -= 1.0f;
        x = (1.0f - v->index) * t * v->env2 + v->index * n * v->env;
        v->env2 *= v->env2_k;
        break;
    }
    case NPIQ_KIT_CHAT:
    case NPIQ_KIT_OHAT: {
        float fm = npiq_sin_turn(npiq_wrap1(v->ph + v->index * npiq_sin_turn(v->ph2)));
        v->ph += v->f0;
        if (v->ph >= 1.0f) v->ph -= 1.0f;
        v->ph2 += v->f2;
        if (v->ph2 >= 1.0f) v->ph2 -= 1.0f;
        (void)svf_tick(&v->svf, 0.75f * fm + 0.25f * npiq_rng_bipolar(&v->noise), &hi);
        x = hi * v->env;
        break;
    }
    case NPIQ_KIT_CLAP: {
        float n = svf_tick(&v->svf, npiq_rng_bipolar(&v->noise), &hi);
        if (v->bursts && --v->burst_n == 0) {
            v->env = 1.0f;
            v->burst_n = 450;
            if (--v->bursts == 0)
                v->env2 = 0.6f;               /* the tail starts with the last burst */
        }
        x = n * (v->env + v->env2);
        v->env2 *= v->env2_k;
        if (v->env2 < FLOOR)
            v->env2 = 0.0f;
        break;
    }
    default: {
        x = ((1.0f - v->index) * npiq_sin_turn(v->ph) + v->index * npiq_rng_bipolar(&v->noise)) * v->env;
        v->ph += v->f0;
        if (v->ph >= 1.0f) v->ph -= 1.0f;
        break;
    }
    }
    v->env *= v->env_k;
    if (v->env < FLOOR && v->bursts == 0 && (inst != NPIQ_KIT_CLAP || v->env2 == 0.0f)) {
        v->on = 0;                            /* died away: exact silence, and the filter cannot go denormal */
        v->env = 0.0f;
        v->env2 = 0.0f;
        v->svf.ic1 = v->svf.ic2 = 0.0f;
    }
    return clampf(x, -1.0f, 1.0f);
}

NPIQ_HOT void npiq_kit_tick(npiq_kit *k, float *l, float *r)
{
    uint32_t i;
    for (i = 0; i < NPIQ_KIT_N; i++) {
        npiq_kit_voice *v = &k->v[i];
        float out;
        if (!v->on && v->tail_d == 0.0f) {
            v->last = 0.0f;
            continue;
        }
        out = v->on ? voice_sound(v, i) * v->amp : 0.0f;
        if (v->tail_d != 0.0f) {              /* crossfade from the previous sound's last value */
            out = out * v->mix + v->tail * (1.0f - v->mix);
            v->mix += v->tail_d;
            if (v->mix >= 1.0f) {
                v->tail = 0.0f;
                v->tail_d = 0.0f;
            }
        }
        v->last = out;
        *l += out * v->gl;
        *r += out * v->gr;
    }
}

NPIQ_HOT void npiq_kit_render_add(npiq_kit *k, float *lr, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        npiq_kit_tick(k, &lr[2u * i], &lr[2u * i + 1u]);
}
