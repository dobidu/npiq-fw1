/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the WEAR saturation options of plan 05-07 (docs/ALIASING.md "Phase 5"), written only to be costed:
 * compiled for the target by make alias-phase5 and read by tools/alias/wear_options.py through tools/cost/'s static
 * model, the same way make cost reads core/wear/wear.c's wear_sat. Not linked into anything, not core/.
 *
 *   opt_c   the stage as built (a copy of wear_sat: the calibration, it must cost what make cost gives wear_sat)
 *   opt_a   second-order ADAA on the same cubic (closed form inside the knee, divided differences across it)
 *   opt_ad  opt_a with the dry delayed one sample (dry and wet aligned)
 *   opt_b   the whole stage (ADAA1, crossfade inside) at 2 Fs through core/fx/halfrate.h's half-band
 *
 * The Python models (tools/alias/wear_options.py) compute the same operations in the same order. */
#include <stdint.h>

#include "../../core/fx/halfrate.h"
#include "../../core/wear/wear.h"

typedef struct wopt {
    float g, gi, p, pi, d, di;
    float u[2], v[2], dl[2];
    npiq_hb_int up[2];
    npiq_hb_dec dn[2];
} wopt;

#define KNEE NPIQ_WEAR_KNEE
#define EPS1 NPIQ_WEAR_ADAA_EPS
#define EPS2 WOPT_EPS2
#ifndef WOPT_EPS2
#define WOPT_EPS2 3e-2f   /* the float32 scan of wear_options.py chose 0.03 (docs/ALIASING.md "Phase 5") */
#endif

static inline __attribute__((always_inline)) float s_plain(float u)
{
    if (u > KNEE)
        return 1.0f;
    if (u < -KNEE)
        return -1.0f;
    return u - (4.0f / 27.0f) * u * u * u;
}

static inline __attribute__((always_inline)) float s_F1(float u)
{
    float au = u < 0.0f ? -u : u;
    if (au > KNEE)
        return au - 0.5625f;
    return u * u * (0.5f - u * u * (1.0f / 27.0f));
}

/* F2 = the antiderivative of F1: u^3/6 - u^5/135 inside the knee; beyond, +-(u^2/2 - 9/16 |u| + 9/40) */
static inline __attribute__((always_inline)) float s_F2(float u)
{
    float au = u < 0.0f ? -u : u, r;
    if (au <= KNEE)
        return u * u * u * ((1.0f / 6.0f) - u * u * (1.0f / 135.0f));
    r = au * (0.5f * au - 0.5625f) + 0.225f;
    return u < 0.0f ? -r : r;
}

static inline __attribute__((always_inline)) float adaa1(float u, float u1)
{
    float du;
    if (u <= KNEE && u >= -KNEE && u1 <= KNEE && u1 >= -KNEE)
        return (u + u1) * (0.5f - (u * u + u1 * u1) * (1.0f / 27.0f));
    if (u > KNEE && u1 > KNEE)
        return 1.0f;
    if (u < -KNEE && u1 < -KNEE)
        return -1.0f;
    du = u - u1;
    if (du < EPS1 && du > -EPS1)
        return s_plain(0.5f * (u + u1));
    {
        float y = (s_F1(u) - s_F1(u1)) / du;
        return y > 1.0f ? 1.0f : (y < -1.0f ? -1.0f : y);
    }
}

/* (F2(a) - F2(b)) / (a - b): closed form when both are inside the knee or beyond it on one side */
static inline __attribute__((always_inline)) float dd1(float a, float b)
{
    float d = a - b;
    if (a <= KNEE && a >= -KNEE && b <= KNEE && b >= -KNEE) {
        float a2 = a * a, b2 = b * b, ab = a * b;
        return (a2 + ab + b2) * (1.0f / 6.0f) - (a2 * a2 + ab * (a2 + b2) + a2 * b2 + b2 * b2) * (1.0f / 135.0f);
    }
    if (a > KNEE && b > KNEE)
        return 0.5f * (a + b) - 0.5625f;
    if (a < -KNEE && b < -KNEE)
        return -0.5f * (a + b) - 0.5625f;
    if (d < EPS2 && d > -EPS2)
        return s_F1(0.5f * (a + b));
    return (s_F2(a) - s_F2(b)) / d;
}

/* second-order ADAA (Bilbao, Esqueda, Parker, Valimaki, IEEE SPL 24(7), 2017): 2 x the second divided difference
 * of F2 over (a, b, c), the mean of S under the linear B-spline on those knots; inside the knee its closed form
 * 2 (h1 / 6 - h3 / 135), h_k the complete homogeneous symmetric polynomials (no division) */
static inline __attribute__((always_inline)) float adaa2(float a, float b, float c)
{
    float d, y;
    if (a <= KNEE && a >= -KNEE && b <= KNEE && b >= -KNEE && c <= KNEE && c >= -KNEE) {
        float s = a + b, h1 = s + c, a2 = a * a, b2 = b * b;
        float h2 = a2 + a * b + b2 + c * h1, h3 = s * (a2 + b2) + c * h2;
        return h1 * (2.0f / 6.0f) - h3 * (2.0f / 135.0f);
    }
    if (a > KNEE && b > KNEE && c > KNEE)
        return 1.0f;
    if (a < -KNEE && b < -KNEE && c < -KNEE)
        return -1.0f;
    d = a - c;
    if (d < EPS2 && d > -EPS2) {
        float m = 0.5f * (a + c), e = m - b;
        if (e < EPS2 && e > -EPS2)
            return s_plain(0.5f * (m + b));
        y = 2.0f * (s_F1(m) + (s_F2(b) - s_F2(m)) / e) / e;
    } else {
        y = 2.0f * (dd1(a, b) - dd1(b, c)) / d;
    }
    return y > 1.0f ? 1.0f : (y < -1.0f ? -1.0f : y);
}

void opt_c(wopt *w, float *x, uint32_t n)
{
    float g = w->g, gi = w->gi, p = w->p, pi = w->pi, d = w->d, di = w->di, u0 = w->u[0], u1 = w->u[1];
    uint32_t i;
    for (i = 0; i < n; i++) {
        float xl = x[2u * i], xr = x[2u * i + 1u], ul, ur;
        g += gi;
        p += pi;
        d += di;
        ul = g * xl;
        ur = g * xr;
        x[2u * i] = d * xl + p * adaa1(ul, u0);
        x[2u * i + 1u] = d * xr + p * adaa1(ur, u1);
        u0 = ul;
        u1 = ur;
    }
    w->g = g, w->p = p, w->d = d, w->u[0] = u0, w->u[1] = u1;
}

void opt_a(wopt *w, float *x, uint32_t n)
{
    float g = w->g, gi = w->gi, p = w->p, pi = w->pi, d = w->d, di = w->di;
    float u0 = w->u[0], u1 = w->u[1], v0 = w->v[0], v1 = w->v[1];
    uint32_t i;
    for (i = 0; i < n; i++) {
        float xl = x[2u * i], xr = x[2u * i + 1u], ul, ur;
        g += gi;
        p += pi;
        d += di;
        ul = g * xl;
        ur = g * xr;
        x[2u * i] = d * xl + p * adaa2(ul, u0, v0);
        x[2u * i + 1u] = d * xr + p * adaa2(ur, u1, v1);
        v0 = u0, v1 = u1, u0 = ul, u1 = ur;
    }
    w->g = g, w->p = p, w->d = d, w->u[0] = u0, w->u[1] = u1, w->v[0] = v0, w->v[1] = v1;
}

void opt_ad(wopt *w, float *x, uint32_t n)
{
    float g = w->g, gi = w->gi, p = w->p, pi = w->pi, d = w->d, di = w->di;
    float u0 = w->u[0], u1 = w->u[1], v0 = w->v[0], v1 = w->v[1], l0 = w->dl[0], l1 = w->dl[1];
    uint32_t i;
    for (i = 0; i < n; i++) {
        float xl = x[2u * i], xr = x[2u * i + 1u], ul, ur;
        g += gi;
        p += pi;
        d += di;
        ul = g * xl;
        ur = g * xr;
        x[2u * i] = d * l0 + p * adaa2(ul, u0, v0);
        x[2u * i + 1u] = d * l1 + p * adaa2(ur, u1, v1);
        l0 = xl, l1 = xr, v0 = u0, v1 = u1, u0 = ul, u1 = ur;
    }
    w->g = g, w->p = p, w->d = d, w->u[0] = u0, w->u[1] = u1, w->v[0] = v0, w->v[1] = v1;
    w->dl[0] = l0, w->dl[1] = l1;
}

/* one channel at 2 Fs: the even sample, then the odd one; the ramps step half as far a sample */
static inline __attribute__((always_inline)) float b_one(wopt *w, uint32_t c, float x, float g, float hg, float p,
                                                          float hp, float d, float hd)
{
    float e = npiq_hb_up(&w->up[c], x), o = w->up[c].s[NPIQ_HB_ODD], ue, uo, ye, yo, y;
    ue = (g - hg) * e;
    uo = g * o;
    ye = (d - hd) * e + (p - hp) * adaa1(ue, w->u[c]);
    yo = d * o + p * adaa1(uo, ue);
    w->u[c] = uo;
    y = npiq_hb_down(&w->dn[c], ye);
    w->dn[c].s[NPIQ_HB_ODD] = yo;
    return y;
}

void opt_b(wopt *w, float *x, uint32_t n)
{
    float g = w->g, gi = w->gi, p = w->p, pi = w->pi, d = w->d, di = w->di;
    uint32_t i;
    for (i = 0; i < n; i++) {
        g += gi;
        p += pi;
        d += di;
        x[2u * i] = b_one(w, 0u, x[2u * i], g, 0.5f * gi, p, 0.5f * pi, d, 0.5f * di);
        x[2u * i + 1u] = b_one(w, 1u, x[2u * i + 1u], g, 0.5f * gi, p, 0.5f * pi, d, 0.5f * di);
    }
    w->g = g, w->p = p, w->d = d;
}
