/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the FX driver (see fx.h, docs/FX.md): attach, the block, the tick's control, the half-rate pairs. */
#include "fx.h"
#include "fx_tables.h"
#include "../budget.h"
#include "../util/dspmath.h"

/* the lines fit their RAM lines (core/budget.h) */
typedef char npiq_fx_echo_fits[NPIQ_ECHO_LEN * 2u <= NPIQ_RAM_ECHO ? 1 : -1];
typedef char npiq_fx_rev_fits[NPIQ_REV_LEN * 2u <= NPIQ_RAM_REVERB ? 1 : -1];
typedef char npiq_fx_sync_same[NPIQ_FX_SYNC_N == NPIQ_FX_SYNC_MAX ? 1 : -1];

typedef uint32_t fx_word __attribute__((__may_alias__));

/* the sync table in clock ticks (384 a quarter note): 1/32, 1/16T, 1/16, 1/16D, 1/8T, 1/8, 1/8D, 1/4T, 1/4, 1/4D,
 * 1/2, 1 bar */
static const uint16_t fx_sync_ticks[NPIQ_FX_SYNC_N] = { 48u, 64u, 96u, 144u, 128u, 192u, 288u, 256u, 384u, 576u,
                                                     768u, 1536u };

/* the read delay's limits: the head stays within the guards with the wow on top */
#define ECHO_MAX_H ((float)NPIQ_ECHO_LEN - NPIQ_ECHO_GUARD - NPIQ_ECHO_WOW_A - 1.0f)

NPIQ_HOT float npiq_fx_echo_target(uint32_t time, uint32_t sync, uint32_t tempo_inc, uint32_t *clamped)
{
    float d;
    *clamped = 0;
    if (sync == 0u || sync > NPIQ_FX_SYNC_N || tempo_inc == 0u)
        d = NPIQ_ECHO_MIN_H * npiq_exp2(NPIQ_ECHO_T_L2 * (float)(time > 255u ? 255u : time));
    else   /* samples a tick at Fs: 11 718 750 / inc (core/clock/clock.h); half that at Fs/2. One division, at a
            * change of the block or the tempo only */
        d = (float)fx_sync_ticks[sync - 1u] * 5859375.0f / (float)tempo_inc;
    if (d < NPIQ_ECHO_MIN_H) {
        d = NPIQ_ECHO_MIN_H;
        *clamped = 1;
    } else if (d > ECHO_MAX_H) {
        d = ECHO_MAX_H;
        *clamped = 1;
    }
    return d;
}

static void fx_zero_words(void *p, uint32_t bytes)
{
    volatile fx_word *w = (volatile fx_word *)p;   /* volatile: not a memset call (core/ links no libc) */
    uint32_t i;
    for (i = 0; i < bytes / 4u; i++)
        w[i] = 0u;
}

void npiq_fx_init(npiq_fx *f)
{
    fx_zero_words(f, (uint32_t)sizeof *f);
    f->echo.lp_c = 1.0f;
    f->rev.damp_c = 1.0f;
    f->echo.quiet = NPIQ_ECHO_LEN;
    f->rev.quiet = NPIQ_REV_QUIET;
}

uint32_t npiq_fx_attach(npiq_fx *f, int16_t *echo, uint32_t echo_len, int16_t *rev, uint32_t rev_len)
{
    uint32_t got = 0, i;
    f->echo.line = 0;
    f->rev.buf = 0;
    if (echo != 0 && echo_len >= NPIQ_ECHO_LEN) {
        volatile int16_t *b = echo;
        for (i = 0; i < NPIQ_ECHO_LEN; i++)
            b[i] = 0;
        f->echo.line = echo;
        f->echo.wr = 0;
        f->echo.quiet = NPIQ_ECHO_LEN;
        got |= 1u;
    }
    if (rev != 0 && rev_len >= NPIQ_REV_LEN) {
        volatile int16_t *b = rev;
        for (i = 0; i < NPIQ_REV_LEN; i++)
            b[i] = 0;
        f->rev.buf = rev;
        f->rev.quiet = NPIQ_REV_QUIET;
        got |= 2u;
    }
    return got;
}

NPIQ_HOT void npiq_fx_set(npiq_fx *f, const npiq_fx_signal *b, uint32_t at_once)
{
    volatile fx_word *d = (volatile fx_word *)&f->blk;
    const fx_word *s = (const fx_word *)b;
    d[0] = s[0];
    d[1] = s[1];
    f->dirty = at_once ? 2u : 1u;
    f->want = (b->echo_ret != 0u && f->echo.line != 0) || (b->rev_ret != 0u && f->rev.buf != 0);
}

NPIQ_HOT void npiq_fx_panic(npiq_fx *f)
{
    if (f->on && f->state == NPIQ_FX_NORMAL) {
        f->state = NPIQ_FX_FADING;
        f->fade = NPIQ_FX_TICK;
    }
}

/* one pole toward the target a tick, the step a half-rate sample across it; within the snap: the target, exactly */
NPIQ_INLINE float fx_ramp_step(float *v, float tgt, uint32_t jump)
{
    float d = tgt - *v;
    if (jump || (d < 2.0f * NPIQ_FX_SNAP && d > -2.0f * NPIQ_FX_SNAP)) {
        *v = tgt;
        return 0.0f;
    }
    return NPIQ_FX_RAMP * d * (1.0f / (float)NPIQ_FX_HTICK);
}

NPIQ_INLINE float fx_flush(float v)
{
    return (v < NPIQ_FX_FLOOR && v > -NPIQ_FX_FLOOR) ? 0.0f : v;
}

static NPIQ_HOT NPIQ_NOINLINE void fx_hb_flush(float *s, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        s[i] = fx_flush(s[i]);
}

static NPIQ_HOT NPIQ_NOINLINE float fx_sin(float p)
{
    return npiq_sin_turn(p);
}

/* the lines cleared after a panic, NPIQ_FX_CLEAR samples a tick; returns 1 when clean */
static NPIQ_HOT NPIQ_NOINLINE uint32_t fx_clear(npiq_fx *f)
{
    uint32_t i, at = f->clear;
    for (i = 0; i < NPIQ_FX_CLEAR; i++, at++) {
        if (at < NPIQ_ECHO_LEN) {
            if (f->echo.line)
                f->echo.line[at] = 0;
        } else if (at < NPIQ_ECHO_LEN + NPIQ_REV_LEN) {
            if (f->rev.buf)
                f->rev.buf[at - NPIQ_ECHO_LEN] = 0;
        } else {
            break;
        }
    }
    f->clear = at;
    return at >= NPIQ_ECHO_LEN + NPIQ_REV_LEN;
}

/* every float state back to 0 (a turn-on, the end of a clear) */
NPIQ_INLINE void fx_echo_reset(npiq_echo *e)
{
    e->lp = e->hx = e->hy = e->cu = 0.0f;
}

NPIQ_INLINE void fx_rev_reset(npiq_reverb *r)
{
    r->lp[0] = r->lp[1] = r->lp[2] = r->lp[3] = 0.0f;
}

NPIQ_INLINE void fx_hb_reset(float *s)
{
    volatile float *v = s;                 /* volatile: not a memset call */
    v[0] = v[1] = v[2] = v[3] = v[4] = v[5] = 0.0f;
}

/* the tick: the block applied, which effects run and take input, the per-sample steps */
static NPIQ_HOT NPIQ_NOINLINE void fx_tick(npiq_fx *f)
{
    uint32_t was = f->on, wasopen = f->open, on = 0, open = 0, jump = f->dirty == 2u, c;
    npiq_echo *e = &f->echo;
    npiq_reverb *r = &f->rev;

    if (f->state == NPIQ_FX_FADING && f->fade == 0u) {
        f->state = NPIQ_FX_CLEARING;
        f->clear = 0;
    }
    if (f->state == NPIQ_FX_CLEARING) {    /* muted, nothing runs, sends ignored */
        f->on = f->open = 0;
        if (fx_clear(f)) {
            f->state = NPIQ_FX_NORMAL;
            fx_echo_reset(e);
            fx_rev_reset(r);
            e->quiet = NPIQ_ECHO_LEN;
            r->quiet = NPIQ_REV_QUIET;
            e->ret = r->ret = 0.0f;
            e->ret_i = r->ret_i = 0.0f;
        }
        return;
    }
    /* the block, at a tick */
    if (f->dirty) {
        const npiq_fx_signal *b = &f->blk;
        e->ret_tgt = (float)(b->echo_ret > 100u ? 100u : b->echo_ret) * 0.01f;
        r->ret_tgt = (float)(b->rev_ret > 100u ? 100u : b->rev_ret) * 0.01f;
        e->fb_tgt = (float)(b->echo_fb > NPIQ_ECHO_FB_MAX ? NPIQ_ECHO_FB_MAX : b->echo_fb) * 0.01f;
        e->lp_c = npiq_fx_tone_c[b->echo_tone > 100u ? 100u : b->echo_tone];
        r->damp_c = npiq_fx_damp_c[b->rev_damp > 100u ? 100u : b->rev_damp];
        npiq_reverb_decay(r, b->rev_decay);
    }
    if (f->dirty || (f->blk.echo_sync != 0u && f->tempo_now != f->tempo)) {
        e->tgt = npiq_fx_echo_target(f->blk.echo_time, f->blk.echo_sync, f->tempo_now, &c) - NPIQ_HB_DELAY_H;
        f->tempo = f->tempo_now;
        f->time_clamps = f->time_clamps + c;
    }
    f->dirty = 0;

    /* the run rule (fx.h) */
    if (e->line) {
        if (e->ret_tgt > 0.0f || e->ret > 0.0f)
            open |= 1u;
        if ((open & 1u) || e->quiet < NPIQ_ECHO_LEN)
            on |= 1u;
    }
    if (r->buf) {
        if (r->ret_tgt > 0.0f || r->ret > 0.0f)
            open |= 2u;
        if ((open & 2u) || r->quiet < NPIQ_REV_QUIET)
            on |= 2u;
    }
    if (f->state == NPIQ_FX_FADING)        /* the fade plays what runs; nothing new comes in */
        open = 0;
    f->on = on;
    f->open = open;

    if ((on & 1u) && !(was & 1u))          /* turned on: clean (the line is all zeros), the head at its target */
        fx_echo_reset(e);
    if ((open & 1u) && !(wasopen & 1u))
        fx_hb_reset(f->dec_e.s);              /* the decimator from silence (its sections and odd sample) */
    if ((on & 2u) && !(was & 2u))
        fx_rev_reset(r);
    if ((open & 2u) && !(wasopen & 2u))
        fx_hb_reset(f->dec_r.s);
    if (on && !was) {
        fx_hb_reset(f->up_l.s);
        fx_hb_reset(f->up_r.s);
    }

    if (on & 1u) {
        float gap, d_end;
        e->fb_i = fx_ramp_step(&e->fb, e->fb_tgt, jump);
        e->ret_i = fx_ramp_step(&e->ret, e->ret_tgt, jump);
        if (!(was & 1u) || jump) {
            e->base = e->tgt;
        } else {
            gap = e->tgt - e->base;
            if (gap < 0.0625f && gap > -0.0625f) {   /* within 1/16 sample: there (a float near 22 000 has a
                                                       * step of 0.002: 1/32 of a small gap would stall) */
                e->base = e->tgt;
            } else {
                gap *= NPIQ_ECHO_SLEW;
                if (gap > NPIQ_ECHO_SLEW_MAX)
                    gap = NPIQ_ECHO_SLEW_MAX;
                else if (gap < -NPIQ_ECHO_SLEW_MAX)
                    gap = -NPIQ_ECHO_SLEW_MAX;
                e->base += gap;
            }
        }
        e->wow = npiq_wrap1(e->wow + NPIQ_ECHO_WOW_INC);
        d_end = e->base + NPIQ_ECHO_WOW_A * fx_sin(e->wow) - NPIQ_ECHO_ADAA_DELAY;   /* ADAA1's half sample */
        if (d_end < NPIQ_ECHO_GUARD) {
            d_end = NPIQ_ECHO_GUARD;
            f->head_clamps = f->head_clamps + 1u;
        } else if (d_end > (float)NPIQ_ECHO_LEN - NPIQ_ECHO_GUARD) {
            d_end = (float)NPIQ_ECHO_LEN - NPIQ_ECHO_GUARD;
            f->head_clamps = f->head_clamps + 1u;
        }
        if (!(was & 1u))
            e->d = d_end;
        e->d_i = (d_end - e->d) * (1.0f / (float)NPIQ_FX_HTICK);
        e->lp = fx_flush(e->lp);
        e->hx = fx_flush(e->hx);
        e->hy = fx_flush(e->hy);
        e->cu = fx_flush(e->cu);
    } else {
        e->fb = e->fb_tgt;                 /* skipped: in force at once when it runs again */
        e->ret = e->ret_i = 0.0f;
        e->d_i = 0.0f;
    }
    if (on & 2u) {
        r->ret_i = fx_ramp_step(&r->ret, r->ret_tgt, jump);
        r->lp[0] = fx_flush(r->lp[0]);
        r->lp[1] = fx_flush(r->lp[1]);
        r->lp[2] = fx_flush(r->lp[2]);
        r->lp[3] = fx_flush(r->lp[3]);
    } else {
        r->ret = r->ret_i = 0.0f;
    }
    if (on) {
        fx_hb_flush(f->dec_e.s, 6u);
        fx_hb_flush(f->dec_r.s, 6u);
        fx_hb_flush(f->up_l.s, 6u);
        fx_hb_flush(f->up_r.s, 6u);
    }
}

/* a send sample at the entry: NaN -> 0, beyond +-NPIQ_FX_BIG clamped */
NPIQ_INLINE float fx_san(float v)
{
    if (!(v == v))
        return 0.0f;
    return v > NPIQ_FX_BIG ? NPIQ_FX_BIG : (v < -NPIQ_FX_BIG ? -NPIQ_FX_BIG : v);
}

/* the sends of n frames (within a tick) to half rate: the open effects' decimators; returns the half-rate count */
static NPIQ_HOT NPIQ_NOINLINE uint32_t fx_down(npiq_fx *f, const float *se, const float *sr, uint32_t n, float *he,
                                               float *hr)
{
    uint32_t i, k = 0, fr = f->frame, open = f->open;
    for (i = 0; i < n; i++) {
        float a = (open & 1u) ? fx_san(se[i]) : 0.0f, b = (open & 2u) ? fx_san(sr[i]) : 0.0f;
        if ((fr + i) & 1u) {
            f->dec_e.s[NPIQ_HB_ODD] = a;
            f->dec_r.s[NPIQ_HB_ODD] = b;
        } else {
            he[k] = (open & 1u) ? npiq_hb_down(&f->dec_e, a) : 0.0f;
            hr[k] = (open & 2u) ? npiq_hb_down(&f->dec_r, b) : 0.0f;
            k++;
        }
    }
    return k;
}

/* the returns (half rate) back to Fs, added into the bus; the panic's fade per frame */
static NPIQ_HOT NPIQ_NOINLINE void fx_up(npiq_fx *f, float *x, const float *ul, const float *ur, uint32_t n)
{
    uint32_t i, k = 0, fr = f->frame, fading = f->state == NPIQ_FX_FADING;
    for (i = 0; i < n; i++) {
        float ol, orr;
        if ((fr + i) & 1u) {
            ol = f->up_l.s[NPIQ_HB_ODD];
            orr = f->up_r.s[NPIQ_HB_ODD];
        } else {
            ol = npiq_hb_up(&f->up_l, ul[k]);
            orr = npiq_hb_up(&f->up_r, ur[k]);
            k++;
        }
        if (fading) {
            float g = (float)f->fade * (1.0f / (float)NPIQ_FX_TICK);
            if (f->fade > 0u)
                f->fade--;
            ol *= g;
            orr *= g;
        }
        x[2u * i] += ol;
        x[2u * i + 1u] += orr;
    }
}

/* n frames within one tick */
static NPIQ_HOT NPIQ_NOINLINE void fx_frames(npiq_fx *f, float *x, const float *se, const float *sr, uint32_t n)
{
    float he[NPIQ_FX_HTICK], hr[NPIQ_FX_HTICK], ul[NPIQ_FX_HTICK], ur[NPIQ_FX_HTICK];
    uint32_t k = fx_down(f, se, sr, n, he, hr), i;
    if (f->on & 1u) {
        npiq_echo_run(&f->echo, he, ul, ur, k);   /* sets both (the echo sits in the centre) */
    } else {
        volatile float *a = ul, *b = ur;   /* volatile: not a memset call */
        for (i = 0; i < k; i++)
            a[i] = b[i] = 0.0f;
    }
    if (f->on & 2u)
        npiq_reverb_run(&f->rev, hr, ul, ur, k);
    fx_up(f, x, ul, ur, n);
}

NPIQ_HOT void npiq_fx_run(npiq_fx *f, float *x, const float *send_e, const float *send_r, uint32_t m)
{
    if (!f->want && !f->on && f->state == NPIQ_FX_NORMAL && !f->dirty) {   /* off: one compare */
        f->frame += m;
        return;
    }
    while (m > 0u) {
        uint32_t ph = f->frame & (NPIQ_FX_TICK - 1u), n = NPIQ_FX_TICK - ph;
        if (ph == 0u)
            fx_tick(f);
        if (n > m)
            n = m;
        if (f->on)
            fx_frames(f, x, send_e, send_r, n);
        f->frame += n;
        x += 2u * n;
        send_e += n;
        send_r += n;
        m -= n;
    }
}
