/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - per-voice pitch modulation: DRIFT, glide, vibrato (docs/PITCH.md). */
#include "pmod.h"
#include "tuning.h"
#include "../npiq.h"
#include "../util/dspmath.h"
#include "../util/hot.h"

#define FS          ((float)NPIQ_FS_NUM / (float)NPIQ_FS_DEN)   /* 44 117.647 Hz */
#define TICK        NPIQ_PMOD_TICK
#define TICK_INV    (1.0f / (float)NPIQ_PMOD_TICK)
#define SINCE_MAX   0xFFFFFF00u
#define TWO_PI      6.2831853f

NPIQ_HOT int npiq_pmod_cfg_clamp(npiq_pmod_cfg *c)
{
    int n = 0;
#define CLAMP(f, lo, hi) do { if (c->f < (lo)) { c->f = (lo); n++; } else if (c->f > (hi)) { c->f = (hi); n++; } } while (0)
    CLAMP(drift_rate, NPIQ_PMOD_DRIFT_RATE_MIN, NPIQ_PMOD_DRIFT_RATE_MAX);
    CLAMP(vib_rate, NPIQ_PMOD_VIB_RATE_MIN, NPIQ_PMOD_VIB_RATE_MAX);
    if (c->glide_ms > NPIQ_PMOD_GLIDE_MAX) { c->glide_ms = NPIQ_PMOD_GLIDE_MAX; n++; }
    if (c->vib_delay_ms > NPIQ_PMOD_VIB_DELAY_MAX) { c->vib_delay_ms = NPIQ_PMOD_VIB_DELAY_MAX; n++; }
    if (c->drift_depth > NPIQ_PMOD_DRIFT_DEPTH_MAX) { c->drift_depth = NPIQ_PMOD_DRIFT_DEPTH_MAX; n++; }
    if (c->vib_depth > NPIQ_PMOD_VIB_DEPTH_MAX) { c->vib_depth = NPIQ_PMOD_VIB_DEPTH_MAX; n++; }
    CLAMP(off, -NPIQ_PMOD_OFF_MAX, NPIQ_PMOD_OFF_MAX);
#undef CLAMP
    return n;
}

/* sqrt(x) for x > 0, settings path only: an exponent-halving guess and four Newton steps (relative error < 1e-7
 * for the range used here). */
static NPIQ_HOT float sqrt_pos(float x)
{
    union { float f; uint32_t u; } g;
    int i;
    g.f = x;
    g.u = (g.u >> 1) + 0x1FC00000u;
    for (i = 0; i < 4; i++)
        g.f = 0.5f * (g.f + x / g.f);
    return g.f;
}

NPIQ_HOT void npiq_pmod_set(npiq_pmod *m, const npiq_pmod_cfg *cfg)
{
    npiq_pmod_cfg c = *cfg;
    float w, k, p;
    npiq_pmod_cfg_clamp(&c);
    /* DRIFT: white noise u (uniform, variance 1/3) times s through two one-poles y += k (x - y), corner R.
     * k = 1 - exp(-w), w = 2 pi R TICK / Fs <= 0.0456: the series to w^3 (error w^4 / 24 < 2e-7).
     * Stationary variance of the cascade, per unit input variance: k^4 (1 + p^2) / (1 - p^2)^3 with p = 1 - k
     * = k (1 + p^2) / (2 - k)^3. s makes the variance of y2 0.25 (RMS 0.5): s = sqrt(0.75 (2 - k)^3 / (k (1 + p^2))). */
    w = TWO_PI * ((float)c.drift_rate * 0.01f) * (float)TICK / FS;
    k = w - w * w * 0.5f + w * w * w * (1.0f / 6.0f);
    p = 1.0f - k;
    m->d_k = k;
    m->d_s = sqrt_pos(0.75f * (2.0f - k) * (2.0f - k) * (2.0f - k) / (k * (1.0f + p * p)));
    m->d_depth = (float)c.drift_depth;
    m->v_depth = (float)c.vib_depth;
    m->v_inc = ((float)c.vib_rate * 0.01f) * (float)TICK / FS;
    m->v_fade_inv = 1.0f / ((float)NPIQ_PMOD_VIB_FADE_MS * 0.001f * FS);
    m->v_delay = (uint32_t)((float)c.vib_delay_ms * 0.001f * FS + 0.5f);
    {
        /* the pitch offset (plan 07-01): a new note carries it already (the engine adds the TRACK's cents to the
         * event, core/engine.c route_put); a change moves the sounding note's pitch and glide target by the
         * difference, so it follows from the next tick, and neither the tick nor the note-on gains an add (the FM
         * pool's waiver) */
        float o = (float)c.off;
        if (o != m->off) {
            float d = o - m->off;
            m->base += d;
            m->target += d;
            m->off = o;
        }
    }
    m->g_samples = (float)c.glide_ms * 0.001f * FS;
}

NPIQ_HOT void npiq_pmod_init(npiq_pmod *m, const npiq_pmod_cfg *c, float cents)
{
    m->off = 0.0f;                      /* npiq_pmod_set moves base and target by an offset's change */
    m->base = m->target = 0.0f;
    npiq_pmod_set(m, c);
    npiq_rng_seed(&m->rng, c->seed);
    m->y1 = m->y2 = 0.0f;
    m->drift_b = 0.0f;
    m->base = m->target = cents;
    m->g_step = 0.0f;
    m->g_left = 0;
    m->v_phase = 0.0f;
    m->since = 0;
    m->v_start = 0xFFFFFFFFu;   /* no vibrato until a note arms it (since + TICK never reaches it) */
    m->a = m->b = cents;
    m->inc = m->inc_b = npiq_pitch_inc(cents);
    m->ratio = 1.0f;
    m->j = 0;
}

/* soft limit of the walk (RMS 0.5): 1.5 x - 0.5 x^3 on [-1, 1], +-1 outside. |result| <= 1, so |DRIFT| <= depth */
static NPIQ_HOT float soft1(float x)
{
    if (x >= 1.0f)
        return 1.0f;
    if (x <= -1.0f)
        return -1.0f;
    return x * (1.5f - 0.5f * x * x);
}

/* the control tick, run at a boundary (j == 0): b becomes the value at the next boundary */
static NPIQ_HOT void tick(npiq_pmod *m)
{
    uint32_t since_b;
    float v = 0.0f;
    m->a = m->b;
    since_b = m->since + TICK;
    /* DRIFT */
    m->y1 += m->d_k * (m->d_s * npiq_rng_bipolar(&m->rng) - m->y1);
    m->y2 += m->d_k * (m->y1 - m->y2);
    m->drift_b = m->d_depth * soft1(m->y2);
    /* glide: linear in cents, landing assigned */
    if (m->g_left) {
        m->g_left--;
        if (m->g_left) {
            float x = m->base + m->g_step;
            /* never past the target (float rounding) */
            if ((m->g_step > 0.0f && x > m->target) || (m->g_step < 0.0f && x < m->target))
                x = m->target;
            m->base = x;
        } else {
            m->base = m->target;
        }
    }
    /* vibrato */
    if (since_b > m->v_start) {
        float fade = (float)(since_b - m->v_start) * m->v_fade_inv;
        if (fade > 1.0f)
            fade = 1.0f;
        m->v_phase = npiq_wrap1(m->v_phase + m->v_inc);
        v = m->v_depth * fade * npiq_sin_turn(m->v_phase);
        /* npiq_sin_turn is within 0.001 of sin: keep the swing within its depth */
        if (v > m->v_depth)
            v = m->v_depth;
        else if (v < -m->v_depth)
            v = -m->v_depth;
    }
    m->b = m->base + m->drift_b + v;
}

NPIQ_HOT void npiq_pmod_note(npiq_pmod *m, float target, int legato)
{
    uint32_t r = (TICK - m->j) & (TICK - 1u);   /* samples to the next tick (0: it runs at the next sample) */
    int32_t n = 0;
    m->target = target;
    m->since = 0;
    m->v_phase = 0.0f;
    /* the vibrato starts at the first tick boundary at or after its delay: boundaries fall at since = r + TICK i */
    if (m->v_delay <= r)
        m->v_start = r;
    else
        m->v_start = r + ((m->v_delay - r + TICK - 1u) / TICK) * TICK;
    if (legato) {
        /* the glide lands at the boundary r + TICK n: n = round((T - r) / TICK); when that rounds to 0, one tick
         * (landing at r + TICK) if it is closer to T than a jump (landing at 0) */
        float t = (m->g_samples - (float)r) * TICK_INV;
        n = t > 0.5f ? (int32_t)(t + 0.5f) : 0;
        if (n == 0 && 2.0f * m->g_samples > (float)(r + TICK))
            n = 1;
    }
    if (n > 0) {
        /* glide from where the pitch is: the ramp holds the current value until the next tick (so the pitch never
         * moves away from the new target), the vibrato's current swing folds into the start */
        float cur = m->a + (m->b - m->a) * ((float)m->j * TICK_INV);
        m->a = m->b = cur;
        m->base = cur - m->drift_b;
        m->inc = m->inc_b = npiq_pitch_inc(cur);
        m->ratio = 1.0f;
        m->g_left = (uint32_t)n;
        m->g_step = (target - m->base) / (float)n;
        return;
    }
    /* jump: the pitch is the target from the next sample, the ramp restarts flat */
    m->g_left = 0;
    m->base = target;
    m->b = m->a = target + m->drift_b;
    m->inc = m->inc_b = npiq_pitch_inc(m->b);
    m->ratio = 1.0f;
}

/* the sample counters after k samples of a tick */
static NPIQ_HOT void advance(npiq_pmod *m, uint32_t k)
{
    m->j = (m->j + k) & (TICK - 1u);
    m->since = m->since < SINCE_MAX - k ? m->since + k : SINCE_MAX;
}

/* Both run functions: an outer loop over ticks (at most n / TICK + 1 entries), an inner loop over the samples of
 * one tick, so the tick's work is counted once a tick (make cost). */
void npiq_pmod_run(npiq_pmod *m, uint32_t n, float *out)
{
    while (n) {
        uint32_t k = TICK - m->j, i;
        float a, d;
        if (k > n)
            k = n;
        if (m->j == 0)
            tick(m);
        a = m->a;
        d = m->b - m->a;
        for (i = 0; i < k; i++)
            out[i] = a + d * ((float)(m->j + i) * TICK_INV);
        advance(m, k);
        out += k;
        n -= k;
    }
}

void npiq_pmod_run_inc(npiq_pmod *m, uint32_t n, float *out)
{
    while (n) {
        uint32_t k = TICK - m->j, i;
        float inc, r;
        if (k > n)
            k = n;
        if (m->j == 0) {
            float ia = m->inc_b;
            tick(m);
            m->inc_b = npiq_pitch_inc(m->b);
            m->inc = ia;
            /* a geometric ramp: the frequency of a linear ramp in cents, exactly */
            m->ratio = npiq_exp2((m->b - m->a) * (1.0f / (1200.0f * (float)TICK)));
        }
        inc = m->inc;
        r = m->ratio;
        for (i = 0; i < k; i++) {
            out[i] = inc > NPIQ_PITCH_INC_MAX ? NPIQ_PITCH_INC_MAX : inc;
            inc *= r;
        }
        m->inc = inc;
        advance(m, k);
        out += k;
        n -= k;
    }
}

/* the tick of npiq_pmod_hold: run_inc's, without the in-tick ratio (out of line: make cost counts it once a tick) */
static NPIQ_HOT NPIQ_NOINLINE void hold_tick(npiq_pmod *m)
{
    float ia = m->inc_b;
    tick(m);
    m->inc_b = npiq_pitch_inc(m->b);
    m->inc = ia;
}

NPIQ_HOT float npiq_pmod_hold(npiq_pmod *m, uint32_t k)
{
    float inc;
    if (m->j == 0)
        hold_tick(m);
    inc = m->inc;
    advance(m, k);
    return inc > NPIQ_PITCH_INC_MAX ? NPIQ_PITCH_INC_MAX : inc;
}
