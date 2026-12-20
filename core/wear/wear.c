/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - WEAR on the master bus (see wear.h, docs/WEAR.md). Each stage is one function over a run of frames
 * within one tick (make cost estimates each on its own); the tick's control is one more. */
#include "wear.h"
#include "../util/dspmath.h"

typedef uint32_t wear_word __attribute__((__may_alias__));

/* the macro's stretches, percent: stage k ramps 0 -> 1 linearly from lo to hi (plan 05-02 AC-2) */
static const uint8_t stretch_lo[NPIQ_WEAR_STAGES] = { 0u, 15u, 30u, 45u, 55u, 65u };
static const float stretch_inv[NPIQ_WEAR_STAGES] = { 1.0f / 40.0f, 1.0f / 40.0f, 1.0f / 40.0f, 1.0f / 40.0f,
                                                      1.0f / 40.0f, 1.0f / 35.0f };

/* the saturation's make-up per dB of drive (0..18): RMS of a -12 dBFS sine over RMS of S(g x) / g, measured in double
 * on the plain curve (docs/WEAR.md "Saturation") */
static const float sat_makeup[19] = {
    1.006990f, 1.008815f, 1.011122f, 1.014040f, 1.017736f, 1.022425f, 1.028386f, 1.035985f, 1.045702f, 1.058182f,
    1.074295f, 1.095242f, 1.122720f, 1.159182f, 1.208301f, 1.275798f, 1.370132f, 1.489798f, 1.630788f
};

float npiq_wear_macro_amount(uint32_t stage, uint32_t macro)
{
    float a;
    if (stage >= NPIQ_WEAR_STAGES)
        return 0.0f;
    if (macro > NPIQ_WEAR_MAX)
        macro = NPIQ_WEAR_MAX;
    if (macro <= stretch_lo[stage])
        return 0.0f;
    a = (float)(macro - stretch_lo[stage]) * stretch_inv[stage];
    return a > 1.0f ? 1.0f : a;
}

void npiq_wear_init(npiq_wear *w)
{
    volatile wear_word *p = (volatile wear_word *)w;   /* volatile: not a memset call (core/ links no libc) */
    uint32_t i;
    for (i = 0; i < (uint32_t)(sizeof *w / 4u); i++)
        p[i] = 0u;
    /* every coefficient at identity */
    w->s_drive = w->s_drive_e = 1.0f;
    w->s_dry = w->s_dry_e = 1.0f;
    w->r_inc = 1.0f;
    w->w_d = w->w_d_e = NPIQ_WEAR_WOW_D0;
    w->c_gain = w->c_gain_e = 1.0f;
    w->n_rng = NPIQ_WEAR_SEED;
    w->n_crk_at = 0x80000000u;             /* no click (far from the frame count) */
}

NPIQ_HOT void npiq_wear_set(npiq_wear *w, const npiq_master_signal *b)
{
    uint32_t k, want = 0;
    for (k = 0; k < NPIQ_WEAR_STAGES; k++) {
        uint32_t s = b->stage[k];
        float t;
        if (s == NPIQ_WEAR_FOLLOW) {
            uint32_t mac = b->wear > NPIQ_WEAR_MAX ? NPIQ_WEAR_MAX : b->wear;
            t = 0.0f;
            if (mac > stretch_lo[k]) {
                t = (float)(mac - stretch_lo[k]) * stretch_inv[k];
                if (t > 1.0f)
                    t = 1.0f;
            }
        } else {
            t = (float)(s > NPIQ_WEAR_MAX ? NPIQ_WEAR_MAX : s) * 0.01f;
            if (t > 1.0f)
                t = 1.0f;
        }
        w->tgt[k] = t;
        want |= t != 0.0f;
    }
    w->want = want;
}

NPIQ_INLINE uint32_t lcg(uint32_t *s)
{
    *s = *s * 1664525u + 1013904223u;
    return *s;
}

/* one pole toward the target, a tick; snapped within NPIQ_WEAR_SNAP */
NPIQ_INLINE float ramp(float a, float t)
{
    float d = t - a;
    if (d < NPIQ_WEAR_SNAP && d > -NPIQ_WEAR_SNAP)
        return t;
    return a + NPIQ_WEAR_RAMP * d;
}

#define STEP (1.0f / (float)NPIQ_WEAR_TICK)

/* npiq_exp2 and npiq_sin_turn once each, called from the tick (RAM code, out of line: inlined at six and two call
 * sites they cost 1.7 KB of RAM code for nothing; a call a tick is nothing) */
static NPIQ_HOT NPIQ_NOINLINE float wexp2(float x)
{
    return npiq_exp2(x);
}

static NPIQ_HOT NPIQ_NOINLINE float wsin(float p)
{
    return npiq_sin_turn(p);
}

/* the tick: amounts, which stages run, their coefficients at the tick's end and the per-frame steps toward them */
static NPIQ_HOT NPIQ_NOINLINE void wear_tick(npiq_wear *w)
{
    uint32_t on = 0, was = w->on, k;
    float a;
    /* the stages that ran the last tick land exactly on that tick's end values (the summed steps drift by ulps) */
    if (was & (1u << NPIQ_WEAR_SAT)) {
        w->s_drive = w->s_drive_e;
        w->s_post = w->s_post_e;
        w->s_dry = w->s_dry_e;
    }
    if (was & (1u << NPIQ_WEAR_WOW)) {
        w->w_d = w->w_d_e;
        w->w_wet = w->w_wet_e;
    }
    if (was & (1u << NPIQ_WEAR_COMP))
        w->c_gain = w->c_gain_e;
    for (k = 0; k < NPIQ_WEAR_STAGES; k++) {
        float old = w->amt[k], t = w->tgt[k], now;
        now = (k == NPIQ_WEAR_RATE || k == NPIQ_WEAR_BITS) ? t : ramp(old, t);
        w->amt[k] = now;
        if (t != 0.0f || old != 0.0f || now != 0.0f)
            on |= 1u << k;
    }
    if (w->w_wet_e != 0.0f)                /* the wow's wet slews out after its amount */
        on |= 1u << NPIQ_WEAR_WOW;
    w->fresh = on & ~was;
    w->on = on;

    /* saturation */
    if (on & (1u << NPIQ_WEAR_SAT)) {
        float db, fr, mk, g, post;
        uint32_t i;
        a = w->amt[NPIQ_WEAR_SAT];
        db = NPIQ_WEAR_SAT_DB * a;
        i = (uint32_t)db;
        if (i > 17u)
            i = 17u;
        fr = db - (float)i;
        mk = sat_makeup[i] + fr * (sat_makeup[i + 1u] - sat_makeup[i]);
        g = wexp2(db * 0.166096405f);
        post = a * mk * wexp2(db * -0.166096405f);
        if (w->fresh & (1u << NPIQ_WEAR_SAT)) {   /* from identity */
            w->s_drive = 1.0f;
            w->s_post = 0.0f;
            w->s_dry = 1.0f;
        }
        if (a == 0.0f) {                   /* identity at the tick's end */
            g = 1.0f;
            post = 0.0f;
        }
        w->s_drive_e = g;
        w->s_post_e = post;
        w->s_dry_e = 1.0f - a;
        w->s_drive_i = (g - w->s_drive) * STEP;
        w->s_post_i = (post - w->s_post) * STEP;
        w->s_dry_i = (w->s_dry_e - w->s_dry) * STEP;
    }
    /* rate and bits: at the tick */
    if (on & (1u << NPIQ_WEAR_RATE))
        w->r_inc = wexp2(NPIQ_WEAR_RATE_L2 * w->amt[NPIQ_WEAR_RATE]);
    if (on & (1u << NPIQ_WEAR_BITS)) {
        float e = NPIQ_WEAR_BITS_TOP - 1.0f - NPIQ_WEAR_BITS_SPAN * w->amt[NPIQ_WEAR_BITS];
        w->b_iq = wexp2(e);
        w->b_q = wexp2(-e);
    }
    /* wow/flutter */
    if (on & (1u << NPIQ_WEAR_WOW)) {
        float d, wet, wt;
        if (w->fresh & (1u << NPIQ_WEAR_WOW)) {
            volatile wear_word *r = (volatile wear_word *)w->ring;   /* no stale audio; not a memset call */
            for (k = 0; k < NPIQ_WEAR_RING; k++)
                r[k] = 0u;
            w->w_fill = 0;
            w->w_d = w->w_d_e = NPIQ_WEAR_WOW_D0;
            w->w_wet = w->w_wet_e = 0.0f;
        }
        a = w->amt[NPIQ_WEAR_WOW];
        w->w_ph_wow = npiq_wrap1(w->w_ph_wow + NPIQ_WEAR_WOW_INC);
        w->w_ph_flut = npiq_wrap1(w->w_ph_flut + NPIQ_WEAR_FLUT_INC);
        d = NPIQ_WEAR_WOW_D0 + a * (NPIQ_WEAR_WOW_DEPTH * wsin(w->w_ph_wow)
                                    + NPIQ_WEAR_FLUT_DEPTH * wsin(w->w_ph_flut));
        wt = NPIQ_WEAR_FADE * a;
        if (wt > 1.0f)
            wt = 1.0f;
        if (w->w_fill < NPIQ_WEAR_RING / NPIQ_WEAR_TICK) {   /* the ring not yet full of this run's audio: dry */
            w->w_fill++;
            wt = 0.0f;
        }
        wet = w->w_wet;
        if (wt > wet + NPIQ_WEAR_WET_SLEW)
            wt = wet + NPIQ_WEAR_WET_SLEW;
        else if (wt < wet - NPIQ_WEAR_WET_SLEW)
            wt = wet - NPIQ_WEAR_WET_SLEW;
        if (wt < NPIQ_WEAR_SNAP)
            wt = 0.0f;
        w->w_d_e = d;
        w->w_wet_e = wt;
        w->w_d_i = (d - w->w_d) * STEP;
        w->w_wet_i = (wt - wet) * STEP;
    }
    /* noise/crackle */
    if (on & (1u << NPIQ_WEAR_NOISE)) {
        float fade;
        uint32_t r;
        if (w->fresh & (1u << NPIQ_WEAR_NOISE)) {
            w->n_lp[0] = w->n_lp[1] = 0.0f;
            w->n_crk_at = w->frame + 0x80000000u;
        }
        a = w->amt[NPIQ_WEAR_NOISE];
        fade = NPIQ_WEAR_FADE * a;
        if (fade > 1.0f)
            fade = 1.0f;
        w->n_lev = 3.0f * fade * wexp2(NPIQ_WEAR_HISS_L2 + NPIQ_WEAR_HISS_SPAN_L2 * a);
        /* a click in this tick? (one still sounding from the last tick plays out first) */
        if (w->frame - w->n_crk_at >= 3u) {
            r = lcg(&w->n_rng);
            if ((float)(r >> 8) * (1.0f / 16777216.0f) < NPIQ_WEAR_CRACKLE_P * a) {
                uint32_t q = lcg(&w->n_rng);
                w->n_crk_at = w->frame + (q & (NPIQ_WEAR_TICK - 1u));
                /* amplitude 0.02 .. 0.2, either sign */
                w->n_crk_amp = (0.02f + 0.18f * (float)((q >> 8) & 0xFFFFu) * (1.0f / 65536.0f))
                               * ((q & 0x80000000u) ? -1.0f : 1.0f);
            } else {
                w->n_crk_at = w->frame + 0x80000000u;
            }
        }
    }
    /* compressor: the gain at the tick's end from the detector now */
    if (on & (1u << NPIQ_WEAR_COMP)) {
        float lv, over, g, slope;
        if (w->fresh & (1u << NPIQ_WEAR_COMP)) {
            w->c_env = 0.0f;
            w->c_gain = 1.0f;
        }
        a = w->amt[NPIQ_WEAR_COMP];
        lv = npiq_log2(w->c_env);
        over = lv - NPIQ_WEAR_COMP_THR_L2 * a;
        slope = (NPIQ_WEAR_COMP_RATIO * a) / (1.0f + NPIQ_WEAR_COMP_RATIO * a);   /* 1 - 1/ratio */
        g = NPIQ_WEAR_COMP_MK_L2 * a;
        if (over > 0.0f)
            g -= over * slope;
        g = wexp2(g);
        if (a == 0.0f)
            g = 1.0f;
        w->c_gain_e = g;
        w->c_gain_i = (g - w->c_gain) * STEP;
    }
}

/* entry: NaN -> 0, +-Inf and anything huge -> +-NPIQ_WEAR_BIG (no state downstream holds a non-finite value) */
static NPIQ_HOT NPIQ_NOINLINE void wear_entry(float *x, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < 2u * n; i++) {
        float v = x[i];
        if (!(v == v))
            v = 0.0f;
        else if (v > NPIQ_WEAR_BIG)
            v = NPIQ_WEAR_BIG;
        else if (v < -NPIQ_WEAR_BIG)
            v = -NPIQ_WEAR_BIG;
        x[i] = v;
    }
}

NPIQ_INLINE float sat_plain(float u)
{
    if (u > NPIQ_WEAR_KNEE)
        return 1.0f;
    if (u < -NPIQ_WEAR_KNEE)
        return -1.0f;
    return u - (4.0f / 27.0f) * u * u * u;
}

/* the antiderivative of sat_plain: u^2/2 - u^4/27 inside the knee, |u| - 9/16 beyond */
NPIQ_INLINE float sat_F(float u)
{
    float au = u < 0.0f ? -u : u;
    if (au > NPIQ_WEAR_KNEE)
        return au - 0.5625f;
    return u * u * (0.5f - u * u * (1.0f / 27.0f));
}

/* first-order ADAA of sat_plain (Parker, Zavalishin, Le Bivic, "Reducing the aliasing of nonlinear waveshaping using
 * continuous-time convolution", DAFx-16): the mean of S over [u1, u]. Both inside the knee: the difference quotient
 * of F in closed form, (u + u1) (1/2 - (u^2 + u1^2) / 27), no division and no cancellation. Both beyond on one side:
 * +-1. A crossing: (F(u) - F(u1)) / (u - u1), or the curve at the midpoint when |u - u1| < NPIQ_WEAR_ADAA_EPS */
NPIQ_INLINE float sat_adaa(float u, float u1)
{
    float du;
    if (u <= NPIQ_WEAR_KNEE && u >= -NPIQ_WEAR_KNEE && u1 <= NPIQ_WEAR_KNEE && u1 >= -NPIQ_WEAR_KNEE)
        return (u + u1) * (0.5f - (u * u + u1 * u1) * (1.0f / 27.0f));
    if (u > NPIQ_WEAR_KNEE && u1 > NPIQ_WEAR_KNEE)
        return 1.0f;
    if (u < -NPIQ_WEAR_KNEE && u1 < -NPIQ_WEAR_KNEE)
        return -1.0f;
    du = u - u1;
    if (du < NPIQ_WEAR_ADAA_EPS && du > -NPIQ_WEAR_ADAA_EPS)
        return sat_plain(0.5f * (u + u1));
    {
        float y = (sat_F(u) - sat_F(u1)) / du;
        return y > 1.0f ? 1.0f : (y < -1.0f ? -1.0f : y);
    }
}

static NPIQ_HOT NPIQ_NOINLINE void wear_sat(npiq_wear *w, float *x, uint32_t n, uint32_t fresh)
{
    float g = w->s_drive, gi = w->s_drive_i, p = w->s_post, pi = w->s_post_i, d = w->s_dry, di = w->s_dry_i;
    float u0 = w->s_u[0], u1 = w->s_u[1];
    uint32_t i;
    if (fresh) {                           /* the history = this run's first input: no stale step */
        u0 = g * x[0];
        u1 = g * x[1];
    }
    for (i = 0; i < n; i++) {
        float xl = x[2u * i], xr = x[2u * i + 1u], ul, ur;
        g += gi;
        p += pi;
        d += di;
        ul = g * xl;
        ur = g * xr;
        x[2u * i] = d * xl + p * sat_adaa(ul, u0);
        x[2u * i + 1u] = d * xr + p * sat_adaa(ur, u1);
        u0 = ul;
        u1 = ur;
    }
    w->s_drive = g;
    w->s_post = p;
    w->s_dry = d;
    w->s_u[0] = u0;
    w->s_u[1] = u1;
}

static NPIQ_HOT NPIQ_NOINLINE void wear_rate(npiq_wear *w, float *x, uint32_t n, uint32_t fresh)
{
    float ph = w->r_ph, inc = w->r_inc, hl = w->r_hold[0], hr = w->r_hold[1];
    uint32_t i;
    if (fresh) {
        ph = 0.0f;
        hl = x[0];
        hr = x[1];
    }
    for (i = 0; i < n; i++) {
        ph += inc;
        if (ph >= 1.0f) {                  /* a new sample */
            ph -= 1.0f;
            hl = x[2u * i];
            hr = x[2u * i + 1u];
        }
        x[2u * i] = hl;
        x[2u * i + 1u] = hr;
    }
    w->r_ph = ph;
    w->r_hold[0] = hl;
    w->r_hold[1] = hr;
}

NPIQ_INLINE float quant(float v, float iq, float q)
{
    float s;
    if (v > NPIQ_WEAR_BITS_FS)
        v = NPIQ_WEAR_BITS_FS;
    else if (v < -NPIQ_WEAR_BITS_FS)
        v = -NPIQ_WEAR_BITS_FS;
    s = v * iq;                            /* mid-tread: round to the nearest level, half away from 0 */
    return (float)(int32_t)(s >= 0.0f ? s + 0.5f : s - 0.5f) * q;
}

static NPIQ_HOT NPIQ_NOINLINE void wear_bits(const npiq_wear *w, float *x, uint32_t n)
{
    float iq = w->b_iq, q = w->b_q;
    uint32_t i;
    for (i = 0; i < 2u * n; i++)
        x[i] = quant(x[i], iq, q);
}

NPIQ_INLINE int16_t ring_q(float v)
{
    float s = v * NPIQ_WEAR_RING_SCALE;
    if (s > 32767.0f)
        s = 32767.0f;
    else if (s < -32767.0f)
        s = -32767.0f;
    return (int16_t)(int32_t)(s >= 0.0f ? s + 0.5f : s - 0.5f);
}

static NPIQ_HOT NPIQ_NOINLINE void wear_wow(npiq_wear *w, float *x, uint32_t n)
{
    float d = w->w_d, di = w->w_d_i, wet = w->w_wet, wi = w->w_wet_i;
    uint32_t wr = w->w_wr, i;
    int16_t *r = w->ring;
    for (i = 0; i < n; i++) {
        float xl = x[2u * i], xr = x[2u * i + 1u], f, yl, yr;
        uint32_t di0, a0, a1;
        d += di;
        wet += wi;
        r[2u * (wr & (NPIQ_WEAR_RING - 1u))] = ring_q(xl);
        r[2u * (wr & (NPIQ_WEAR_RING - 1u)) + 1u] = ring_q(xr);
        di0 = (uint32_t)d;                 /* d in 1.7 .. 94.3: positive, the floor */
        f = d - (float)di0;
        a0 = (wr - di0) & (NPIQ_WEAR_RING - 1u);
        a1 = (wr - di0 - 1u) & (NPIQ_WEAR_RING - 1u);
        yl = ((float)r[2u * a0] + f * (float)(r[2u * a1] - r[2u * a0])) * NPIQ_WEAR_RING_INV;
        yr = ((float)r[2u * a0 + 1u] + f * (float)(r[2u * a1 + 1u] - r[2u * a0 + 1u])) * NPIQ_WEAR_RING_INV;
        x[2u * i] = xl + wet * (yl - xl);
        x[2u * i + 1u] = xr + wet * (yr - xr);
        wr++;
    }
    w->w_d = d;
    w->w_wet = wet;
    w->w_wr = wr;
}

static NPIQ_HOT NPIQ_NOINLINE void wear_noise(npiq_wear *w, float *x, uint32_t n)
{
    float lev = w->n_lev, pl = w->n_lp[0], pr = w->n_lp[1], ca = w->n_crk_amp;
    uint32_t s = w->n_rng, f = w->frame, at = w->n_crk_at, i;
    for (i = 0; i < n; i++) {
        float nl, nr, c = 0.0f;
        uint32_t k = f + i - at;
        s = s * 1664525u + 1013904223u;
        nl = (float)(int32_t)s * (1.0f / 2147483648.0f);
        s = s * 1664525u + 1013904223u;
        nr = (float)(int32_t)s * (1.0f / 2147483648.0f);
        pl += 0.5f * (nl - pl);
        pr += 0.5f * (nr - pr);
        if (k < 3u)                        /* the click: amp, amp/2, amp/4 */
            c = ca * (k == 0u ? 1.0f : (k == 1u ? 0.5f : 0.25f));
        x[2u * i] += lev * pl + c;
        x[2u * i + 1u] += lev * pr + c;
    }
    w->n_lp[0] = pl;
    w->n_lp[1] = pr;
    w->n_rng = s;
}

static NPIQ_HOT NPIQ_NOINLINE void wear_comp(npiq_wear *w, float *x, uint32_t n)
{
    float env = w->c_env, g = w->c_gain, gi = w->c_gain_i;
    uint32_t i;
    for (i = 0; i < n; i++) {
        float xl = x[2u * i], xr = x[2u * i + 1u];
        float al = xl < 0.0f ? -xl : xl, ar = xr < 0.0f ? -xr : xr;
        float p = al > ar ? al : ar;       /* stereo-linked */
        if (p > 2.0f)                      /* the detector sees at most +6 dBFS: a huge burst never holds the gain
                                            * down for seconds after it */
            p = 2.0f;
        env += (p > env ? NPIQ_WEAR_COMP_ATT : NPIQ_WEAR_COMP_REL) * (p - env);
        if (env < NPIQ_WEAR_COMP_FLOOR)
            env = 0.0f;
        g += gi;
        x[2u * i] = xl * g;
        x[2u * i + 1u] = xr * g;
    }
    w->c_env = env;
    w->c_gain = g;
}

NPIQ_HOT void npiq_wear_run(npiq_wear *w, float *x, uint32_t m)
{
    if (!w->want && !w->on) {              /* WEAR off: one compare */
        w->frame += m;
        return;
    }
    while (m > 0u) {
        uint32_t ph = w->frame & (NPIQ_WEAR_TICK - 1u), n = NPIQ_WEAR_TICK - ph, on, fr;
        if (ph == 0u)
            wear_tick(w);
        if (n > m)
            n = m;
        on = w->on;
        fr = ph == 0u ? w->fresh : 0u;
        if (on) {
            wear_entry(x, n);
            if (on & (1u << NPIQ_WEAR_SAT))
                wear_sat(w, x, n, fr & (1u << NPIQ_WEAR_SAT));
            if (on & (1u << NPIQ_WEAR_RATE))
                wear_rate(w, x, n, fr & (1u << NPIQ_WEAR_RATE));
            if (on & (1u << NPIQ_WEAR_BITS))
                wear_bits(w, x, n);
            if (on & (1u << NPIQ_WEAR_WOW))
                wear_wow(w, x, n);
            if (on & (1u << NPIQ_WEAR_NOISE))
                wear_noise(w, x, n);
            if (on & (1u << NPIQ_WEAR_COMP))
                wear_comp(w, x, n);
        }
        w->frame += n;
        x += 2u * n;
        m -= n;
    }
}
