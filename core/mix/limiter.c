/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the master limiter (see limiter.h, docs/MIX.md "Limiter"). */
#include "limiter.h"

void npiq_limit_init(npiq_limiter *l)
{
    l->d = 0.0f;
    l->hold = 0;
    l->off = 0;
}

NPIQ_HOT void npiq_limit(npiq_limiter *l, float *x, uint32_t m)
{
    float d = l->d;
    uint32_t i, hold = l->hold;
    if (l->off)
        return;
    for (i = 0; i < m; i++) {
        float xl = x[2u * i], xr = x[2u * i + 1u], yl, yr, g;
        /* an Inf or a huge value taken as NPIQ_LIM_BIG: the gain stays a normal float (NaN fails both tests) */
        if (xl > NPIQ_LIM_BIG) xl = NPIQ_LIM_BIG; else if (xl < -NPIQ_LIM_BIG) xl = -NPIQ_LIM_BIG;
        if (xr > NPIQ_LIM_BIG) xr = NPIQ_LIM_BIG; else if (xr < -NPIQ_LIM_BIG) xr = -NPIQ_LIM_BIG;
        if (hold)                          /* the peak hold: no release step for NPIQ_LIM_HOLD frames after an attack */
            hold--;
        else if (d > 0.0f) {               /* release toward 1, one pole; snapped to exactly 1 at the end */
            d *= NPIQ_LIM_REL;
            if (d < NPIQ_LIM_SNAP)
                d = 0.0f;
        }
        g = 1.0f - d;                      /* 1.0f exactly at rest */
        {
            float al = xl < 0.0f ? -xl : xl, ar = xr < 0.0f ? -xr : xr;
            float p = al > ar ? al : ar;   /* stereo-linked: the louder side sets the gain for both */
            if (p * g > NPIQ_LIM_THR) {    /* attack, instantaneous: min(release gain, threshold / peak) */
                g = NPIQ_LIM_THR / p;
                d = 1.0f - g;
                if (d > NPIQ_LIM_DMAX)     /* the gain never 0 (limiter.h); the output still clamps at thr below */
                    d = NPIQ_LIM_DMAX;
                hold = NPIQ_LIM_HOLD;      /* re-armed by every attack, counted from the next frame */
            }
        }
        yl = xl * g;
        yr = xr * g;
        /* the rounding of x x (thr / p) can land one ulp above thr: held at thr exactly (plan 05-01 audit M2).
         * Below the threshold (g = 1) nothing here moves a sample */
        if (yl > NPIQ_LIM_THR)
            yl = NPIQ_LIM_THR;
        else if (yl < -NPIQ_LIM_THR)
            yl = -NPIQ_LIM_THR;
        if (yr > NPIQ_LIM_THR)
            yr = NPIQ_LIM_THR;
        else if (yr < -NPIQ_LIM_THR)
            yr = -NPIQ_LIM_THR;
        x[2u * i] = yl;
        x[2u * i + 1u] = yr;
    }
    l->d = d;
    l->hold = hold;
}
