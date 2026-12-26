/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the KIT (kit.h, docs/KIT.md). Float only, no libm. */
#include "kit.h"
#include "../util/dspmath.h"

#define FS        44117.647f        /* 24 MHz / 544 */
#define INV_FS    (1.0f / FS)
#define MS        (FS / 1000.0f)    /* samples per ms */
#define FLOOR     1.0e-6f           /* a main envelope below this ends the voice: exact silence */
#define FLUSH     1.0e-20f          /* an envelope below this is 0 at the end of each chunk: never subnormal (RT-02) */
#define CHUNK     256u              /* frames between flushes. The fastest decay that reaches FLUSH (the kick's 10 ms
                                     * blip, -60 dB in 441 frames) falls < 2 decades in a chunk: 1e-20 -> 1e-22, far
                                     * above FLT_MIN 1.2e-38. 1e-20 is under the resolution of every sum it enters
                                     * (f0 >= 2e-5, phase, env2 >= 1e-6), so the flush changes no output bit */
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

NPIQ_INLINE npiq_kit_set set_clamped(uint32_t inst, npiq_kit_set s)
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
    npiq_kit_defaults(k->set);
    k->use = k->set;
    npiq_kit_reseed(k, seed);
}


void npiq_kit_defaults(npiq_kit_set *s)
{
    uint32_t i;
    for (i = 0; i < NPIQ_KIT_N; i++) {
        s[i].tune = 0;
        s[i].decay = inst_def[i].ddef;
        s[i].level = 100;
        s[i].pan = inst_def[i].pan;
        s[i].color = i == NPIQ_KIT_SNARE ? 60 : 40;
        s[i].pad = 0;
    }
}


int npiq_kit_set_inst(npiq_kit *k, uint32_t inst, const npiq_kit_set *s)
{
    if (inst >= NPIQ_KIT_N)
        return -1;
    k->set[inst] = set_clamped(inst, *s);
    return 0;
}

int npiq_kit_set_clamp(uint32_t inst, npiq_kit_set *s)
{
    npiq_kit_set c;
    int n;
    if (inst >= NPIQ_KIT_N)
        return -1;
    c = set_clamped(inst, *s);
    n = (c.tune != s->tune) + (c.decay != s->decay) + (c.level != s->level) + (c.pan != s->pan) + (c.color != s->color);
    s->tune = c.tune;               /* field by field: no struct copy (clang 4.0.1 makes some a memcpy call) */
    s->decay = c.decay;
    s->level = c.level;
    s->pan = c.pan;
    s->color = c.color;
    s->pad = 0;
    return n;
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

/* XIP (plan 06-01): called only at a transport change or a panic, through NPIQ_FAR; the RAM code it freed
 * holds the TAPE's wiring (bus_chunk, the loop word, the PUMP's fourth amount) */
void npiq_kit_silence(npiq_kit *k)
{
    uint32_t i;
    for (i = 0; i < NPIQ_KIT_N; i++) {             /* as the hat's choke: each sound fades out over FADE_N samples */
        npiq_kit_voice *o = &k->v[i];
        if (!o->on && o->tail_d == 0.0f)
            continue;
        o->on = 0;
        o->bursts = 0;
        o->tail = o->last;
        o->tail_d = 1.0f / (float)FADE_N;
        o->mix = o->tail_d;
        o->env = o->env2 = 0.0f;
        o->svf.ic1 = o->svf.ic2 = 0.0f;
    }
}

NPIQ_HOT void npiq_kit_choke(npiq_kit *k)
{
    if (k->v[NPIQ_KIT_OHAT].on) {
        npiq_kit_voice *o = &k->v[NPIQ_KIT_OHAT];   /* the open hat fades out over 32 samples */
        o->on = 0;
        o->tail = o->last;
        o->tail_d = 1.0f / (float)FADE_N;
        o->mix = o->tail_d;
        o->env = o->env2 = 0.0f;
        o->svf.ic1 = o->svf.ic2 = 0.0f;
    }
}

NPIQ_HOT void npiq_kit_trigger(npiq_kit *k, uint32_t inst, uint32_t vel, int32_t cents)
{
    if (inst == NPIQ_KIT_CHAT)
        npiq_kit_choke(k);
    npiq_kit_hit(k, inst, vel, cents);
}

NPIQ_HOT void npiq_kit_hit(npiq_kit *k, uint32_t inst, uint32_t vel, int32_t cents)
{
    npiq_kit_voice *v;
    npiq_kit_set s;
    float ratio, a, decay, mix;

    if (inst >= NPIQ_KIT_N)
        return;
    v = &k->v[inst];
    s = set_clamped(inst, k->use[inst]);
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

    /* by kind, as an if chain: a switch here became a jump table (tbh) that make cost cannot follow (plan 03-03) */
    if (inst == NPIQ_KIT_KICK || inst == NPIQ_KIT_LTOM || inst == NPIQ_KIT_HTOM) {
        /* kick: sine falling 4:1 to 50 Hz in 45 ms, an FM blip of 10 ms; toms: 1.7:1 to 92 / 148 Hz in 120 ms */
        int kick = inst == NPIQ_KIT_KICK;
        float fe = (kick ? 50.0f : (inst == NPIQ_KIT_LTOM ? 92.0f : 148.0f)) * ratio * INV_FS;
        v->f0 = clampf(fe, 0.0f, F_MAX);
        v->fd = clampf(fe * (kick ? 3.0f : 0.7f), 0.0f, F_MAX - v->f0);
        v->penv_k = npiq_decay60((kick ? 45.0f : 120.0f) * MS);
        v->f2 = kick ? 2.0f : 1.5f;           /* modulator ratio */
        v->index = mix * (kick ? 0.5f : 0.3f);
        v->env2 = 1.0f;
        v->env2_k = npiq_decay60((kick ? 10.0f : 25.0f) * MS);
    } else if (inst == NPIQ_KIT_SNARE) {      /* two sines 185 + 330 Hz, noise band-passed at 3.2 kHz */
        v->f0 = clampf(185.0f * ratio * INV_FS, 0.0f, F_MAX);
        v->f2 = clampf(330.0f * ratio * INV_FS, 0.0f, F_MAX);
        v->env2 = 1.0f;
        v->env2_k = npiq_decay60(decay * 0.5f);
        v->index = mix;                       /* noise share */
        svf_set(&v->svf, 3200.0f * ratio, 1.2f);
    } else if (inst == NPIQ_KIT_CHAT || inst == NPIQ_KIT_OHAT) {   /* 2-op FM at 5.4 kHz x 1.4831, high-pass 7 kHz */
        v->f0 = clampf(5400.0f * ratio * INV_FS, 0.0f, F_MAX);
        v->f2 = clampf(5400.0f * 1.4831f * ratio * INV_FS, 0.0f, F_MAX);
        v->index = 0.4f + 0.6f * mix;
        svf_set(&v->svf, 7000.0f * ratio, 1.4142f);
    } else if (inst == NPIQ_KIT_CLAP) {       /* noise band-passed at 0.7..1.8 kHz: 3 bursts 10 ms apart, a tail */
        svf_set(&v->svf, (700.0f + 1100.0f * mix) * ratio, 0.7f);
        v->bursts = 2;
        v->burst_n = 450;
        v->env_k = npiq_decay60(20.0f * MS);
        v->env2_k = npiq_decay60(decay);
    } else {                                  /* click: a 2.8 kHz sine and noise, gone in a few ms */
        v->f0 = clampf(2800.0f * ratio * INV_FS, 0.0f, F_MAX);
        v->index = mix * 0.6f;
    }
}

/* Each kind of voice has its own function, inlined into its own loop: no switch, so no jump table on the target (and
 * the cost tool can follow every path). The state that changes every sample lives in a local `hot` copy while a
 * voice renders a block, so the compiler can keep it in registers; the voice's settings are only read. Each sound
 * function returns the raw sound, |x| <= 1 after the clamp, with the envelopes stepped, and clears h->on when the
 * sound has died away. The arithmetic is the same, in the same order, as one frame at a time. */
typedef struct hot {
    float ph, ph2, penv, env, env2, ic1, ic2;
    npiq_rng noise;
    uint32_t burst_n, bursts, on;
} hot;

NPIQ_INLINE void hot_load(hot *h, const npiq_kit_voice *v)
{
    h->ph = v->ph;
    h->ph2 = v->ph2;
    h->penv = v->penv;
    h->env = v->env;
    h->env2 = v->env2;
    h->ic1 = v->svf.ic1;
    h->ic2 = v->svf.ic2;
    h->noise.s = v->noise.s;
    h->burst_n = v->burst_n;
    h->bursts = v->bursts;
    h->on = v->on;
}

NPIQ_INLINE void hot_store(npiq_kit_voice *v, const hot *h)
{
    v->ph = h->ph;
    v->ph2 = h->ph2;
    v->penv = h->penv;
    v->env = h->env;
    v->env2 = h->env2;
    v->svf.ic1 = h->ic1;
    v->svf.ic2 = h->ic2;
    v->noise.s = h->noise.s;
    v->burst_n = (uint16_t)h->burst_n;
    v->bursts = (uint8_t)h->bursts;
    v->on = (uint8_t)h->on;
}

/* the TPT SVF's sample (svf_tick) on the hot state: band-pass at unity gain, and the high-pass */
NPIQ_INLINE float hot_svf(hot *h, const npiq_svf *f, float x, float *high)
{
    float v3 = x - h->ic2, v1 = f->a1 * h->ic1 + f->a2 * v3, v2 = h->ic2 + f->a2 * h->ic1 + f->a3 * v3;
    h->ic1 = 2.0f * v1 - h->ic1;
    h->ic2 = 2.0f * v2 - h->ic2;
    *high = x - f->k * v1 - v2;
    return f->k * v1;
}

NPIQ_INLINE float flush(float x)
{
    return x < FLUSH ? 0.0f : x;
}

/* the main envelope's step, and the end: exact silence, and a filter that cannot go denormal (FTZ unverified) */
NPIQ_INLINE float voice_end(hot *h, const npiq_kit_voice *v, float x, int done)
{
    h->env *= v->env_k;
    if (h->env < FLOOR && done) {
        h->on = 0;
        h->env = 0.0f;
        h->env2 = 0.0f;
        h->ic1 = h->ic2 = 0.0f;
    }
    return clampf(x, -1.0f, 1.0f);
}

/* kick and toms: a sine with a falling pitch and an FM blip */
NPIQ_INLINE float voice_drum(hot *h, const npiq_kit_voice *v)
{
    float f = v->f0 + v->fd * h->penv;
    float m = npiq_sin_turn(h->ph2);
    float x = npiq_sin_turn(npiq_wrap1(h->ph + v->index * h->env2 * m));
    h->ph += f;
    if (h->ph >= 1.0f) h->ph -= 1.0f;
    h->ph2 += f * v->f2;
    if (h->ph2 >= 1.0f) h->ph2 -= 1.0f;
    h->penv *= v->penv_k;
    h->env2 *= v->env2_k;
    return voice_end(h, v, x * h->env, 1);
}

/* snare: two sines and band-passed noise */
NPIQ_INLINE float voice_snare(hot *h, const npiq_kit_voice *v)
{
    float hi, x;
    float n = hot_svf(h, &v->svf, npiq_rng_bipolar(&h->noise), &hi);
    float t = 0.5f * (npiq_sin_turn(h->ph) + npiq_sin_turn(h->ph2));
    h->ph += v->f0;
    if (h->ph >= 1.0f) h->ph -= 1.0f;
    h->ph2 += v->f2;
    if (h->ph2 >= 1.0f) h->ph2 -= 1.0f;
    x = (1.0f - v->index) * t * h->env2 + v->index * n * h->env;
    h->env2 *= v->env2_k;
    return voice_end(h, v, x, 1);
}

/* hats: 2-operator FM and a little noise, high-passed */
NPIQ_INLINE float voice_hat(hot *h, const npiq_kit_voice *v)
{
    float hi;
    float fm = npiq_sin_turn(npiq_wrap1(h->ph + v->index * npiq_sin_turn(h->ph2)));
    h->ph += v->f0;
    if (h->ph >= 1.0f) h->ph -= 1.0f;
    h->ph2 += v->f2;
    if (h->ph2 >= 1.0f) h->ph2 -= 1.0f;
    (void)hot_svf(h, &v->svf, 0.75f * fm + 0.25f * npiq_rng_bipolar(&h->noise), &hi);
    return voice_end(h, v, hi * h->env, 1);
}

/* clap: band-passed noise, three bursts and a tail */
NPIQ_INLINE float voice_clap(hot *h, const npiq_kit_voice *v)
{
    float hi, x;
    float n = hot_svf(h, &v->svf, npiq_rng_bipolar(&h->noise), &hi);
    if (h->bursts && --h->burst_n == 0) {
        h->env = 1.0f;
        h->burst_n = 450;
        if (--h->bursts == 0)
            h->env2 = 0.6f;                   /* the tail starts with the last burst */
    }
    x = n * (h->env + h->env2);
    h->env2 *= v->env2_k;
    if (h->env2 < FLOOR)
        h->env2 = 0.0f;
    return voice_end(h, v, x, h->bursts == 0 && h->env2 == 0.0f);
}

/* click: a sine and noise, a few ms */
NPIQ_INLINE float voice_click(hot *h, const npiq_kit_voice *v)
{
    float x = ((1.0f - v->index) * npiq_sin_turn(h->ph) + v->index * npiq_rng_bipolar(&h->noise)) * h->env;
    h->ph += v->f0;
    if (h->ph >= 1.0f) h->ph -= 1.0f;
    return voice_end(h, v, x, 1);
}

/* one voice over n frames, added into lr: its sound (while on), the crossfade from the previous sound (at most 32
 * frames after a retrigger or a choke), the pan. A whole voice at a time, in instrument order, adds into each frame
 * in the same order as one frame at a time would: the same result, bit for bit. */
NPIQ_INLINE void voice_block(npiq_kit_voice *restrict v, float (*sound)(hot *, const npiq_kit_voice *),
                             float *restrict lr, uint32_t n)
{
    hot h;
    uint32_t i;
    float last = v->last;
    hot_load(&h, v);
    for (i = 0; i < n && v->tail_d != 0.0f; i++) {   /* crossfade from the previous sound's last value: at most
                                                     * FADE_N frames a call, since triggers fall between calls */
        float out = h.on ? sound(&h, v) * v->amp : 0.0f;
        out = out * v->mix + v->tail * (1.0f - v->mix);
        v->mix += v->tail_d;
        if (v->mix >= 1.0f) {
            v->tail = 0.0f;
            v->tail_d = 0.0f;
        }
        last = out;
        lr[2u * i] += out * v->gl;
        lr[2u * i + 1u] += out * v->gr;
    }
    for (; i < n; i++) {
        float out;
        if (!h.on) {
            last = 0.0f;
            break;
        }
        out = sound(&h, v) * v->amp;
        last = out;
        lr[2u * i] += out * v->gl;
        lr[2u * i + 1u] += out * v->gr;
    }
    h.env = flush(h.env);                     /* the main envelope of a voice that has not ended (the clap's tail) */
    h.env2 = flush(h.env2);
    h.penv = flush(h.penv);
    hot_store(v, &h);
    v->last = last;
}

/* one voice over n frames, in chunks of at most CHUNK (the envelopes are flushed after each). One function a voice,
 * its index a constant (as when all eight were inlined into one render: the same code, no slower), out of line so
 * make cost estimates each on its own, per call and per block (docs/BUDGETS.md) */
#define VOICE_BLOCK(name, inst, sound)                                            \
    NPIQ_HOT NPIQ_NOINLINE void name(npiq_kit *k, float *restrict lr, uint32_t n) \
    {                                                                             \
        voice_block(&k->v[inst], sound, lr, n);                                   \
    }
VOICE_BLOCK(npiq_kit_kick, NPIQ_KIT_KICK, voice_drum)
VOICE_BLOCK(npiq_kit_snare, NPIQ_KIT_SNARE, voice_snare)
VOICE_BLOCK(npiq_kit_chat, NPIQ_KIT_CHAT, voice_hat)
VOICE_BLOCK(npiq_kit_ohat, NPIQ_KIT_OHAT, voice_hat)
VOICE_BLOCK(npiq_kit_clap, NPIQ_KIT_CLAP, voice_clap)
VOICE_BLOCK(npiq_kit_ltom, NPIQ_KIT_LTOM, voice_drum)
VOICE_BLOCK(npiq_kit_htom, NPIQ_KIT_HTOM, voice_drum)
VOICE_BLOCK(npiq_kit_click, NPIQ_KIT_CLICK, voice_click)

static void render_voice_chunk(npiq_kit *k, uint32_t inst, float *lr, uint32_t n);

NPIQ_HOT void npiq_kit_render_voice(npiq_kit *k, uint32_t inst, float *lr, uint32_t n)
{
    while (n) {                               /* chunks of at most CHUNK frames: the envelopes are flushed after each */
        uint32_t m = n < CHUNK ? n : CHUNK;
        render_voice_chunk(k, inst, lr, m);
        lr += 2u * m;
        n -= m;
    }
}

NPIQ_HOT static void render_voice_chunk(npiq_kit *k, uint32_t inst, float *lr, uint32_t n)
{
    if (inst == NPIQ_KIT_KICK)
        npiq_kit_kick(k, lr, n);
    else if (inst == NPIQ_KIT_SNARE)
        npiq_kit_snare(k, lr, n);
    else if (inst == NPIQ_KIT_CHAT)
        npiq_kit_chat(k, lr, n);
    else if (inst == NPIQ_KIT_OHAT)
        npiq_kit_ohat(k, lr, n);
    else if (inst == NPIQ_KIT_CLAP)
        npiq_kit_clap(k, lr, n);
    else if (inst == NPIQ_KIT_LTOM)
        npiq_kit_ltom(k, lr, n);
    else if (inst == NPIQ_KIT_HTOM)
        npiq_kit_htom(k, lr, n);
    else
        npiq_kit_click(k, lr, n);
}

/* (npiq_kit_render_voice's chain compiles to a jump table on the target: the engine calls each voice's function
 * itself; this one is for the host and the tests) */

/* every voice, one at a time in instrument order: each frame gets its voices added in the same order as one frame at
 * a time would, so the result is the same bit for bit */
NPIQ_HOT void npiq_kit_render_add(npiq_kit *k, float *lr, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < NPIQ_KIT_N; i++)
        npiq_kit_render_voice(k, i, lr, n);
}

NPIQ_HOT void npiq_kit_tick(npiq_kit *k, float *l, float *r)
{
    float lr[2];
    lr[0] = *l;
    lr[1] = *r;
    npiq_kit_render_add(k, lr, 1u);
    *l = lr[0];
    *r = lr[1];
}
