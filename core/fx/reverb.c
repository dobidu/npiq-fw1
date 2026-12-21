/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the reverb (see reverb.h, docs/FX.md "Reverb"). One function over a run of half-rate samples within a
 * tick; the tick's control is in fx.c. */
#include "reverb.h"
#include "fx.h"
#include "../util/dspmath.h"

static const uint16_t fx_rev_len[4] = { NPIQ_REV_L0, NPIQ_REV_L1, NPIQ_REV_L2, NPIQ_REV_L3 };

/* the gains for a decay: g_i = 2^(-3 log2(10) len_i / (T60 Fs/2)), 1/T60 = (1/0.3) x 2^(log2(0.3/8) x decay/100).
 * Four exp2 and no division; called at a change only (from fx.c) */
NPIQ_HOT void npiq_reverb_decay(npiq_reverb *r, uint32_t decay)
{
    float it60 = NPIQ_REV_IT60_0 * npiq_exp2(NPIQ_REV_IT60_L2 * 0.01f * (float)(decay > 100u ? 100u : decay));
    uint32_t i;
    for (i = 0; i < 4u; i++)
        r->g[i] = npiq_exp2(NPIQ_REV_G_L2 * (float)fx_rev_len[i] * it60);
}

/* +-2.0 full range. Rounded to the nearest step above NPIQ_REV_ROUND steps (no bias: truncation would take half a step
 * off every pass, and a long T60 would come out short at low levels); truncated toward zero below it, so the tail
 * still reaches 0 exactly, never a limit cycle */
NPIQ_INLINE int16_t fx_rev_q(float v)
{
    float s = v * NPIQ_FX_SCALE;
    if (s > 32767.0f)
        s = 32767.0f;
    else if (s < -32767.0f)
        s = -32767.0f;
    if (s > NPIQ_REV_ROUND)
        s += 0.5f;
    else if (s < -NPIQ_REV_ROUND)
        s -= 0.5f;
    return (int16_t)(int32_t)s;
}

NPIQ_HOT void npiq_reverb_run(npiq_reverb *r, const float *in, float *outl, float *outr, uint32_t k)
{
    int16_t *B = r->buf;
    uint32_t w = r->w, quiet = r->quiet, i;
    float l0 = r->lp[0], l1 = r->lp[1], l2 = r->lp[2], l3 = r->lp[3];
    float g0 = r->g[0], g1 = r->g[1], g2 = r->g[2], g3 = r->g[3], dc = r->damp_c;
    float rt = r->ret, ri = r->ret_i;
    for (i = 0; i < k; i++) {
        float x = in[i], a, v, o0, o1, o2, o3, v0, v1, v2, v3, h0, h1, h2, h3;
        int16_t q, nz;
        rt += ri;
        /* the diffusers: Schroeder allpasses, v = x - a d, y = d + a v */
        a = (float)B[NPIQ_REV_D1_AT + ((w - NPIQ_REV_D1_LEN) & (NPIQ_REV_D1_RING - 1u))] * NPIQ_FX_INV;
        v = x - NPIQ_REV_DIFF * a;
        q = fx_rev_q(v);
        nz = q;
        B[NPIQ_REV_D1_AT + (w & (NPIQ_REV_D1_RING - 1u))] = q;
        x = a + NPIQ_REV_DIFF * v;
        a = (float)B[NPIQ_REV_D2_AT + ((w - NPIQ_REV_D2_LEN) & (NPIQ_REV_D2_RING - 1u))] * NPIQ_FX_INV;
        v = x - NPIQ_REV_DIFF * a;
        q = fx_rev_q(v);
        nz |= q;
        B[NPIQ_REV_D2_AT + (w & (NPIQ_REV_D2_RING - 1u))] = q;
        x = (a + NPIQ_REV_DIFF * v) * NPIQ_REV_IN;
        /* the lines' outputs, damped and scaled */
        o0 = (float)B[NPIQ_REV_AT0 + ((w - NPIQ_REV_L0) & (NPIQ_REV_R0 - 1u))] * NPIQ_FX_INV;
        o1 = (float)B[NPIQ_REV_AT1 + ((w - NPIQ_REV_L1) & (NPIQ_REV_R1 - 1u))] * NPIQ_FX_INV;
        o2 = (float)B[NPIQ_REV_AT2 + ((w - NPIQ_REV_L2) & (NPIQ_REV_R2 - 1u))] * NPIQ_FX_INV;
        o3 = (float)B[NPIQ_REV_AT3 + ((w - NPIQ_REV_L3) & (NPIQ_REV_R3 - 1u))] * NPIQ_FX_INV;
        l0 += dc * (o0 - l0);
        l1 += dc * (o1 - l1);
        l2 += dc * (o2 - l2);
        l3 += dc * (o3 - l3);
        v0 = g0 * l0;
        v1 = g1 * l1;
        v2 = g2 * l2;
        v3 = g3 * l3;
        /* the Hadamard matrix / 2 */
        h0 = 0.5f * (v0 + v1 + v2 + v3);
        h1 = 0.5f * (v0 - v1 + v2 - v3);
        h2 = 0.5f * (v0 + v1 - v2 - v3);
        h3 = 0.5f * (v0 - v1 - v2 + v3);
        q = fx_rev_q(h0 + x);
        nz |= q;
        B[NPIQ_REV_AT0 + (w & (NPIQ_REV_R0 - 1u))] = q;
        q = fx_rev_q(h1 + x);
        nz |= q;
        B[NPIQ_REV_AT1 + (w & (NPIQ_REV_R1 - 1u))] = q;
        q = fx_rev_q(h2 + x);
        nz |= q;
        B[NPIQ_REV_AT2 + (w & (NPIQ_REV_R2 - 1u))] = q;
        q = fx_rev_q(h3 + x);
        nz |= q;
        B[NPIQ_REV_AT3 + (w & (NPIQ_REV_R3 - 1u))] = q;
        quiet = nz != 0 ? 0u : (quiet < NPIQ_REV_QUIET ? quiet + 1u : quiet);
        w++;
        /* stereo: two orthogonal sign patterns of the outputs */
        outl[i] += rt * 0.5f * (o0 - o1 + o2 - o3);
        outr[i] += rt * 0.5f * (o0 + o1 - o2 - o3);
    }
    r->w = w;
    r->quiet = quiet;
    r->lp[0] = l0;
    r->lp[1] = l1;
    r->lp[2] = l2;
    r->lp[3] = l3;
    r->ret = rt;
}
