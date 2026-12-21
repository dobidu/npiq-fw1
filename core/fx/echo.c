/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the tape echo (see echo.h, docs/FX.md "Echo"). One function over a run of half-rate samples within a
 * tick; the tick's control is in fx.c. */
#include "echo.h"
#include "fx.h"

/* the loop's soft clip: c S(v / c), S(u) = u - (4/27) u^3 within +-1.5, +-1 beyond (WEAR's curve, plain: the loop's
 * aliasing is reported in docs/FX.md; |result| <= c for any finite v) */
NPIQ_INLINE float fx_echo_clip(float v)
{
    float u = v * (1.0f / NPIQ_ECHO_CEIL);
    if (u > 1.5f)
        return NPIQ_ECHO_CEIL;
    if (u < -1.5f)
        return -NPIQ_ECHO_CEIL;
    return NPIQ_ECHO_CEIL * (u - (4.0f / 27.0f) * u * u * u);
}

/* a float into the line: +-2.0 full range, truncated toward zero (a decaying loop reaches 0 exactly, never a limit
 * cycle of one step) */
NPIQ_INLINE int16_t fx_line_q(float v)
{
    float s = v * NPIQ_FX_SCALE;
    if (s > 32767.0f)
        s = 32767.0f;
    else if (s < -32767.0f)
        s = -32767.0f;
    return (int16_t)(int32_t)s;
}

NPIQ_HOT void npiq_echo_run(npiq_echo *e, const float *in, float *outl, float *outr, uint32_t k)
{
    int16_t *L = e->line;
    uint32_t wr = e->wr, quiet = e->quiet, i;
    float d = e->d, di = e->d_i, lp = e->lp, c = e->lp_c, hx = e->hx, hy = e->hy;
    float fb = e->fb, fbi = e->fb_i, r = e->ret, ri = e->ret_i;
    for (i = 0; i < k; i++) {
        uint32_t n0, i0, i1;
        float f, y, h, v;
        int16_t q;
        d += di;
        fb += fbi;
        r += ri;
        n0 = (uint32_t)d;                  /* d within the guards: positive, below LEN */
        f = d - (float)n0;
        i0 = wr >= n0 ? wr - n0 : wr + NPIQ_ECHO_LEN - n0;
        i1 = i0 == 0u ? NPIQ_ECHO_LEN - 1u : i0 - 1u;
        y = ((float)L[i0] + f * (float)(L[i1] - L[i0])) * NPIQ_FX_INV;
        lp += c * (y - lp);                /* tone */
        h = lp - hx + NPIQ_ECHO_DC_R * hy; /* DC blocker */
        hx = lp;
        hy = h;
        v = in[i] + fx_echo_clip(fb * h);
        q = fx_line_q(v);
        L[wr] = q;
        quiet = q != 0 ? 0u : (quiet < NPIQ_ECHO_LEN ? quiet + 1u : quiet);
        wr = wr + 1u == NPIQ_ECHO_LEN ? 0u : wr + 1u;
        outl[i] = outr[i] = r * y;
    }
    e->wr = wr;
    e->quiet = quiet;
    e->d = d;
    e->lp = lp;
    e->hx = hx;
    e->hy = hy;
    e->fb = fb;
    e->ret = r;
}
