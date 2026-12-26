/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the mix bus (see mix.h, docs/MIX.md). */
#include "mix.h"
#include "mix_tables.h"

/* the send gain per % (0.01; 100 x 0.01f rounds to exactly 1.0f) */
#define SEND_PER_PCT 0.01f
/* 1 / NPIQ_MIX_RAMP: a power of two, so the step is exact to the float's rounding (no division) */
#define RAMP_INV (1.0f / (float)NPIQ_MIX_RAMP)

NPIQ_HOT void npiq_mix_gains(const npiq_track_signal *b, float g[NPIQ_MIX_GAINS])
{
    int32_t g2 = b->gain2, p = b->pan;
    uint32_t e = b->echo, r = b->reverb;
    float lev;
    /* the indices clamped here too: the UI clamps (npiq_pattern_signal_set), the render never reads past a table */
    g2 = g2 < NPIQ_SIGNAL_GAIN2_OFF ? NPIQ_SIGNAL_GAIN2_OFF : (g2 > NPIQ_SIGNAL_GAIN2_MAX ? NPIQ_SIGNAL_GAIN2_MAX : g2);
    if (b->mute)                         /* plan 07-01: a muted TRACK takes the off level (dry and sends exactly 0) */
        g2 = NPIQ_SIGNAL_GAIN2_OFF;
    p = p < NPIQ_SIGNAL_PAN_MIN ? NPIQ_SIGNAL_PAN_MIN : (p > NPIQ_SIGNAL_PAN_MAX ? NPIQ_SIGNAL_PAN_MAX : p);
    e = e > NPIQ_SIGNAL_SEND_MAX ? NPIQ_SIGNAL_SEND_MAX : e;
    r = r > NPIQ_SIGNAL_SEND_MAX ? NPIQ_SIGNAL_SEND_MAX : r;
    lev = npiq_mix_level_tab[g2 + 128];
    g[NPIQ_MIX_L] = lev * npiq_mix_pan_tab[p + 64][0];   /* 1 x 1 = 1 exactly at the defaults */
    g[NPIQ_MIX_R] = lev * npiq_mix_pan_tab[p + 64][1];
    g[NPIQ_MIX_ECHO] = lev * ((float)e * SEND_PER_PCT);  /* post-level, pre-pan */
    g[NPIQ_MIX_REV] = lev * ((float)r * SEND_PER_PCT);
}

NPIQ_HOT void npiq_mix_set(npiq_mix_ch *c, const npiq_track_signal *b, uint32_t now)
{
    float t[NPIQ_MIX_GAINS];
    uint32_t k, moved = 0;
    npiq_mix_gains(b, t);
    for (k = 0; k < NPIQ_MIX_GAINS; k++)
        moved |= t[k] != c->tgt[k];
    if (now) {
        for (k = 0; k < NPIQ_MIX_GAINS; k++) {
            c->g[k] = c->tgt[k] = t[k];
            c->step[k] = 0.0f;
        }
        c->left = 0;
        return;
    }
    if (!moved)                            /* heading there already (or there): nothing changes */
        return;
    for (k = 0; k < NPIQ_MIX_GAINS; k++) {   /* from the gain reached, mid-ramp or not */
        c->tgt[k] = t[k];
        c->step[k] = (t[k] - c->g[k]) * RAMP_INV;
    }
    c->left = NPIQ_MIX_RAMP;
}

NPIQ_HOT uint32_t npiq_mix_sends(const npiq_mix_ch *c)
{
    return c->g[NPIQ_MIX_ECHO] != 0.0f || c->g[NPIQ_MIX_REV] != 0.0f || c->tgt[NPIQ_MIX_ECHO] != 0.0f ||
           c->tgt[NPIQ_MIX_REV] != 0.0f;
}

/* one sample of ramp: each gain is the target minus the steps still to go (not a running sum: no error builds up
 * over the ramp, so every step is the same to the float's rounding), and the last lands exactly on the target */
NPIQ_INLINE void ramp_one(npiq_mix_ch *c)
{
    float k = (float)--c->left;
    c->g[NPIQ_MIX_L] = c->tgt[NPIQ_MIX_L] - c->step[NPIQ_MIX_L] * k;
    c->g[NPIQ_MIX_R] = c->tgt[NPIQ_MIX_R] - c->step[NPIQ_MIX_R] * k;
    c->g[NPIQ_MIX_ECHO] = c->tgt[NPIQ_MIX_ECHO] - c->step[NPIQ_MIX_ECHO] * k;
    c->g[NPIQ_MIX_REV] = c->tgt[NPIQ_MIX_REV] - c->step[NPIQ_MIX_REV] * k;
}

NPIQ_HOT void npiq_mix_stereo(npiq_mix_ch *c, float *mix, uint32_t m, uint32_t sends, float *se, float *sr)
{
    uint32_t i = 0;
    float gl, gr, ge, gv;
    for (; i < m && c->left != 0u; i++) {  /* the ramp, a sample at a time (at most NPIQ_MIX_RAMP samples) */
        float l = mix[2u * i], r = mix[2u * i + 1u];
        ramp_one(c);
        if (sends) {
            float s = (l + r) * 0.5f;
            se[i] = s * c->g[NPIQ_MIX_ECHO];   /* the first TRACK on the send buses: it sets them */
            sr[i] = s * c->g[NPIQ_MIX_REV];
        }
        mix[2u * i] = l * c->g[NPIQ_MIX_L];
        mix[2u * i + 1u] = r * c->g[NPIQ_MIX_R];
    }
    gl = c->g[NPIQ_MIX_L];
    gr = c->g[NPIQ_MIX_R];
    if (sends) {
        ge = c->g[NPIQ_MIX_ECHO];
        gv = c->g[NPIQ_MIX_REV];
        for (; i < m; i++) {
            float l = mix[2u * i], r = mix[2u * i + 1u], s = (l + r) * 0.5f;
            se[i] = s * ge;
            sr[i] = s * gv;
            mix[2u * i] = l * gl;          /* x 1.0f at the defaults: exact */
            mix[2u * i + 1u] = r * gr;
        }
        return;
    }
    for (; i < m; i++) {
        mix[2u * i] *= gl;
        mix[2u * i + 1u] *= gr;
    }
}

NPIQ_HOT void npiq_mix_mono(npiq_mix_ch *c, float *o, float *mix, uint32_t m, uint32_t sends, float *se, float *sr)
{
    uint32_t i = 0;
    float gl, gr, ge, gv;
    for (; i < m && c->left != 0u; i++) {
        float y = o[i];
        ramp_one(c);
        if (sends) {
            se[i] += y * c->g[NPIQ_MIX_ECHO];
            sr[i] += y * c->g[NPIQ_MIX_REV];
        }
        mix[2u * i] += y * c->g[NPIQ_MIX_L];
        mix[2u * i + 1u] += y * c->g[NPIQ_MIX_R];
        o[i] = 0.0f;
    }
    gl = c->g[NPIQ_MIX_L];
    gr = c->g[NPIQ_MIX_R];
    if (sends) {
        ge = c->g[NPIQ_MIX_ECHO];
        gv = c->g[NPIQ_MIX_REV];
        for (; i < m; i++) {
            float y = o[i];
            se[i] += y * ge;
            sr[i] += y * gv;
            mix[2u * i] += y * gl;
            mix[2u * i + 1u] += y * gr;
            o[i] = 0.0f;
        }
        return;
    }
    for (; i < m; i++) {
        float y = o[i];
        mix[2u * i] += y * gl;             /* y x 1.0f at the defaults: the sum before 05-01, bit for bit */
        mix[2u * i + 1u] += y * gr;
        o[i] = 0.0f;
    }
}

NPIQ_HOT void npiq_mix_skip(npiq_mix_ch *c, uint32_t m)
{
    if (c->left == 0u)
        return;
    c->left = c->left > m ? c->left - m + 1u : 1u;   /* ramp_one takes the last one: the same arithmetic */
    ramp_one(c);
}
