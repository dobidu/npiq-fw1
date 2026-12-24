/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the FX block, the attach, the half-rate converters and the tape echo (plan 05-03 Task 1: AC-1, AC-2,
 * AC-4 for the echo). Numbers fixed in the plan before measuring; the deviations recorded in docs/FX.md (D-tone: the
 * tone's top is 8 kHz, 0 = open; D-step: the glide's step bound is 1.5x the sine's own largest step + 1e-3). */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/budget.h"
#include "../core/seq/demo.h"
#include "../core/fx/fx_tables.h"
#include "../core/fx/echo.h"

#define SEED 0x6B697431u
#define FS (24000000.0 / 544.0)
#define FSH (FS / 2.0)
#define PI 3.14159265358979323846
#define NMAX (64u * 44118u)            /* 64 s */
#define INC120 (12000u * 17u)          /* the clock's increment at 120 BPM */

static npiq_fx X, Y;
static int16_t eline[NPIQ_ECHO_LEN], rline[NPIQ_REV_LEN], eline2[NPIQ_ECHO_LEN], rline2[NPIQ_REV_LEN];
static float se[NMAX], sr[NMAX], xa[2u * 400000u], xb[2u * 400000u];
static float big[2u * 1024u];
static npiq_engine E, F, G, H;
static npiq_pattern P;
static int16_t ee[NPIQ_ECHO_LEN], er[NPIQ_REV_LEN], fe[NPIQ_ECHO_LEN], fr_[NPIQ_REV_LEN];
static int32_t buf[2u * 1024u], buf2[2u * 1024u], buf3[2u * 1024u], buf4[2u * 1024u];

static npiq_fx_signal blk(uint32_t time, uint32_t sync, uint32_t fb, uint32_t tone, uint32_t ret, uint32_t decay,
                          uint32_t damp, uint32_t rret)
{
    npiq_fx_signal b;
    b.echo_time = (uint8_t)time;
    b.echo_sync = (uint8_t)sync;
    b.echo_fb = (uint8_t)fb;
    b.echo_tone = (uint8_t)tone;
    b.echo_ret = (uint8_t)ret;
    b.rev_decay = (uint8_t)decay;
    b.rev_damp = (uint8_t)damp;
    b.rev_ret = (uint8_t)rret;
    return b;
}

static void zx(uint32_t n)
{
    uint32_t i;
    n = n > 400000u ? 400000u : n;
    for (i = 0; i < 2u * n; i++)
        xa[i] = 0.0f;
}

static void setup(npiq_fx *f, int16_t *el, int16_t *rl, npiq_fx_signal b, uint32_t inc)
{
    npiq_fx_init(f);
    (void)npiq_fx_attach(f, el, NPIQ_ECHO_LEN, rl, NPIQ_REV_LEN);
    f->tempo_now = inc;
    npiq_fx_set(f, &b, 1u);
}

/* n frames in calls of block frames (0: random 1..512), from frame at of the sends */
static uint32_t rng_s = 1u;
static uint32_t rnd(void)
{
    rng_s = rng_s * 1664525u + 1013904223u;
    return rng_s >> 8;
}

static void run(npiq_fx *f, float *x, uint32_t at, uint32_t n, uint32_t block)
{
    uint32_t done = 0;
    while (done < n) {
        uint32_t m = block ? block : 1u + rnd() % 512u;
        if (m > n - done)
            m = n - done;
        npiq_fx_run(f, x + 2u * done, se + at + done, sr + at + done, m);
        done += m;
    }
}

static void clear_sends(uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        se[i] = sr[i] = 0.0f;
}

/* the time an echo lands: the target plus the wow at that moment (half-rate samples) */
static double landing_h(double target_h)
{
    double t = target_h, w = 0.0;
    int k;
    for (k = 0; k < 4; k++) {   /* t = target + wow(t) */
        double ticks = floor(2.0 * t / 32.0) + 1.0;
        w = -NPIQ_ECHO_WOW_A * sin(2.0 * PI * ticks * (double)NPIQ_ECHO_WOW_INC);   /* npiq_sin_turn: -sin */
        t = target_h + w;
    }
    return t;
}

/* the first moment of the left output over [a, b): the echo's delay at DC (Fs samples) */
static double moment(const float *x, uint32_t a, uint32_t b)
{
    double s = 0.0, s1 = 0.0;
    uint32_t i;
    for (i = a; i < b; i++) {
        s += x[2u * i];
        s1 += (double)i * x[2u * i];
    }
    return s != 0.0 ? s1 / s : -1.0;
}

static float peak(const float *x, uint32_t a, uint32_t b)
{
    float p = 0.0f;
    uint32_t i;
    for (i = a; i < b; i++) {
        float v = fabsf(x[2u * i]);
        p = v > p ? v : p;
    }
    return p;
}

/* ---- AC-1: the block, the attach ---- */

static void test_block(void)
{
    npiq_fx_signal b;
    npiq_pattern_init(&P);
    b = P.fx;
    T_CHECK(sizeof(npiq_fx_signal) == 8u && sizeof(npiq_pattern) == 2792u, "8 B block, pattern 2 792 B (+ PUMP, plan 05-04)");
    T_CHECK(b.echo_time == 0u && b.echo_sync == 0u && b.echo_fb == 0u && b.echo_tone == 0u && b.echo_ret == 0u &&
                b.rev_decay == 0u && b.rev_damp == 0u && b.rev_ret == 0u,
            "zeroed by default: no FX");
    b = blk(255u, 13u, 121u, 101u, 101u, 101u, 101u, 255u);
    T_CHECK(npiq_pattern_fx_set(&P, &b) == 7, "seven fields clamped (time has no clamp)");
    T_CHECK(P.fx.echo_time == 255u && P.fx.echo_sync == 12u && P.fx.echo_fb == 120u && P.fx.echo_tone == 100u &&
                P.fx.echo_ret == 100u && P.fx.rev_decay == 100u && P.fx.rev_damp == 100u && P.fx.rev_ret == 100u,
            "held at their maxima");
    b = blk(10u, 3u, 120u, 0u, 100u, 50u, 0u, 1u);
    T_CHECK(npiq_pattern_fx_set(&P, &b) == 0, "in range");
    T_CHECK(sizeof(npiq_fx) + 8u <= 360u, "FX state %u B + 8 B block <= 360 B (S2)", (unsigned)sizeof(npiq_fx));
    T_CHECK(sizeof(npiq_engine) <= 24576u + T_ENGINE_HOST_SLACK, "sizeof(npiq_engine) %u <= 24 576 (+ host slack)", (unsigned)sizeof(npiq_engine));
    T_CHECK(NPIQ_ECHO_LEN * 2u <= NPIQ_RAM_ECHO && NPIQ_REV_LEN * 2u <= NPIQ_RAM_REVERB, "lines within the RAM lines");
    printf("    FX state %u B, engine %u B on the host (%u left of 24 576 + the host slack; the target's: make target)\n", (unsigned)sizeof(npiq_fx),
           (unsigned)sizeof(npiq_engine), 24576u + (unsigned)T_ENGINE_HOST_SLACK - (unsigned)sizeof(npiq_engine));
}

static void fill_noise(uint32_t n, float amp)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        se[i] = amp * ((float)(rnd() & 0xFFFFu) / 32768.0f - 1.0f);
        sr[i] = amp * ((float)(rnd() & 0xFFFFu) / 32768.0f - 1.0f);
    }
}

static void test_off(void)
{
    uint32_t i, n = 20000u, same = 1;
    npiq_fx_signal z = blk(0, 0, 0, 0, 0, 0, 0, 0), on = blk(100u, 0, 50u, 0, 100u, 50u, 0, 100u);
    fill_noise(n, 0.5f);
    for (i = 0; i < 2u * n; i++)
        xa[i] = xb[i] = (float)(i % 97u) * 0.01f;
    /* a zeroed block: nothing runs, whatever the sends */
    setup(&X, eline, rline, z, INC120);
    run(&X, xa, 0, n, 256u);
    for (i = 0; i < 2u * n; i++)
        same &= memcmp(&xa[i], &xb[i], sizeof(float)) == 0;
    T_CHECK(same && X.on == 0u && X.frame == n, "zeroed block: the bus untouched bit for bit, nothing ran");
    /* no lines: the returns at 100 % and still off */
    npiq_fx_init(&X);
    T_CHECK(npiq_fx_attach(&X, NULL, 0u, NULL, 0u) == 0u, "no buffers: nothing attached");
    X.tempo_now = INC120;
    npiq_fx_set(&X, &on, 1u);
    run(&X, xa, 0, n, 256u);
    for (i = 0; i < 2u * n; i++)
        same &= memcmp(&xa[i], &xb[i], sizeof(float)) == 0;
    T_CHECK(same && X.on == 0u, "no lines: off, the bus untouched");
    npiq_fx_init(&X);
    T_CHECK(npiq_fx_attach(&X, eline, NPIQ_ECHO_LEN - 1u, rline, NPIQ_REV_LEN - 1u) == 0u, "short buffers: refused");
    T_CHECK(npiq_fx_attach(&X, eline, NPIQ_ECHO_LEN, NULL, 0u) == 1u, "the echo alone");
    T_CHECK(npiq_fx_attach(&X, NULL, 0u, rline, NPIQ_REV_LEN) == 2u, "the reverb alone");
    T_CHECK(npiq_fx_attach(&X, eline, NPIQ_ECHO_LEN, rline, NPIQ_REV_LEN) == 3u, "both");
    /* attach zeroes the lines */
    for (i = 0; i < NPIQ_ECHO_LEN; i++)
        eline[i] = 7;
    (void)npiq_fx_attach(&X, eline, NPIQ_ECHO_LEN, rline, NPIQ_REV_LEN);
    same = 1;
    for (i = 0; i < NPIQ_ECHO_LEN; i++)
        same &= eline[i] == 0;
    T_CHECK(same, "attach clears the echo's line");
}

/* ---- AC-2: the echo ---- */

static void test_time(void)
{
    static const uint32_t times[] = { 0u, 20u, 64u, 128u, 150u, 200u, 255u };
    uint32_t k, c;
    double worst = 0.0, conv = 0.0;
    for (k = 0; k < sizeof times / sizeof times[0]; k++) {
        double tgt = (double)npiq_fx_echo_target(times[k], 0u, INC120, &c);
        double want = 2.0 * landing_h(tgt), got, ms = 1000.0 * tgt / FSH;
        uint32_t n = (uint32_t)(2.0 * tgt) + 600u;
        clear_sends(n);
        se[0] = 0.5f;
        zx(n);
        setup(&X, eline, rline, blk(times[k], 0u, 0u, 0u, 100u, 0u, 0u, 0u), INC120);
        run(&X, xa, 0, n, 256u);
        got = moment(xa, (uint32_t)want - 300u, (uint32_t)want + 300u);
        T_CHECK(c == 0u, "time %u in range", times[k]);
        T_CHECK(fabs(got - want) <= 2.0, "time %u (%.1f ms): lands at %.2f, want %.2f (+-2 at Fs)", times[k], ms, got,
                want);
        worst = fabs(got - want) > worst ? fabs(got - want) : worst;
        conv = got - want;
        if (k == 0)
            T_CHECK(fabs(ms - 20.0) < 0.01, "time 0 = 20 ms (%.3f)", ms);
        if (k == sizeof times / sizeof times[0] - 1u)
            T_CHECK(fabs(ms - 1000.0) < 0.1, "time 255 = 1 000 ms (%.3f)", ms);
    }
    printf("    echo time: worst %.3f Fs samples off (last %.3f); converters' round trip taken off: %.3f Fs\n", worst,
           conv, 2.0 * NPIQ_HB_DELAY_H);
}

/* AC-2 (plan 05-07): the half sample given back on the head keeps the line's lower guard. At the shortest time
 * (time 0 = 20 ms, the wow on, every block size) the head never clamps and stays at the target minus the wow's depth
 * and the half sample; a base forced onto the guard is clamped there and counted (the compensation comes before the
 * clamp) */
static void test_short_guard(void)
{
    uint32_t c, i, done = 0;
    float dmin = 1e30f, want;
    want = npiq_fx_echo_target(0u, 0u, INC120, &c) - NPIQ_HB_DELAY_H - NPIQ_ECHO_WOW_A - NPIQ_ECHO_ADAA_DELAY;
    clear_sends(132000u);
    for (i = 0; i < 132000u; i++)
        se[i] = 0.25f * (float)sin(2.0 * PI * 440.0 * (double)i / FS);
    setup(&X, eline, rline, blk(0u, 0u, 100u, 0u, 100u, 0u, 0u, 0u), INC120);
    while (done < 132000u) {               /* 3 s: the wow's 0.5 Hz swept more than once */
        uint32_t m = 1u + rnd() % 512u;
        if (m > 132000u - done)
            m = 132000u - done;
        npiq_fx_run(&X, xa, se + done, sr + done, m);
        dmin = X.echo.d < dmin ? X.echo.d : dmin;
        done += m;
    }
    T_CHECK(X.head_clamps == 0u && dmin >= NPIQ_ECHO_GUARD, "time 0, the wow on: no clamp (%u), the head at least %.3f",
            X.head_clamps, (double)dmin);
    T_CHECK(fabs((double)(dmin - want)) < 0.1, "the head's low point %.3f = target - wow - 1/2 = %.3f", (double)dmin,
            (double)want);
    X.echo.base = X.echo.tgt = NPIQ_ECHO_GUARD;   /* forced onto the guard: minus the half sample it would pass it */
    X.echo.wow = 0.25f;                    /* the wow at its low point (fx_sin is -sin: -1 at 0.25) */
    for (i = 0; i < 4u * NPIQ_FX_TICK; i++)
        npiq_fx_run(&X, xa, se, sr, 1u);
    T_CHECK(X.head_clamps > 0u && X.echo.d >= NPIQ_ECHO_GUARD, "a base on the guard: clamped (%u) at %.3f",
            X.head_clamps, (double)X.echo.d);
}

static void test_sync(void)
{
    /* at 120 BPM: 1/16 = 125 ms, 1/8 = 250, 1/8D = 375, 1/4T = 333.3, 1/4 = 500, 1/4D = 750, 1/2 = 1 000; 1 bar
     * clamped */
    static const uint32_t s[] = { 3u, 6u, 7u, 8u, 9u, 10u, 11u };
    static const double ms[] = { 125.0, 250.0, 375.0, 1000.0 / 3.0, 500.0, 750.0, 1000.0 };
    uint32_t k, c;
    double t;
    for (k = 0; k < 7u; k++) {
        t = (double)npiq_fx_echo_target(0u, s[k], INC120, &c);
        T_CHECK(c == 0u && fabs(t - ms[k] * FSH / 1000.0) <= 0.05, "sync %u at 120 BPM: %.3f ms, want %.3f", s[k],
                1000.0 * t / FSH, ms[k]);
    }
    t = (double)npiq_fx_echo_target(0u, 12u, INC120, &c);
    T_CHECK(c == 1u && t < (double)NPIQ_ECHO_LEN, "1 bar at 120 BPM (2 s) clamped to the line (%.1f)", t);
    t = (double)npiq_fx_echo_target(0u, 1u, 40000u * 17u, &c);
    T_CHECK(c == 1u && fabs(t - (double)NPIQ_ECHO_MIN_H) < 1e-3, "1/32 at 400 BPM (18.75 ms) clamped to 20 ms");
    /* measured through the engine's clock increment: 1/16 at 120 BPM lands at 125 ms */
    {
        uint32_t n = 6200u;
        double want = 2.0 * landing_h((double)npiq_fx_echo_target(0u, 3u, INC120, &c)), got;
        clear_sends(n);
        se[0] = 0.5f;
        zx(n);
        setup(&X, eline, rline, blk(0u, 3u, 0u, 0u, 100u, 0u, 0u, 0u), INC120);
        run(&X, xa, 0, n, 256u);
        got = moment(xa, (uint32_t)want - 300u, (uint32_t)want + 300u);
        T_CHECK(fabs(got - want) <= 2.0 && fabs(got / FS * 1000.0 - 125.0) < 0.35, "1/16 at 120 BPM lands at %.3f ms",
                got / FS * 1000.0);
        /* the tempo changes: the synced time follows at the next tick */
        X.tempo_now = 6000u * 17u;
        run(&X, xa, n, 64u, 64u);
        T_CHECK(fabsf(X.echo.tgt - (npiq_fx_echo_target(0u, 3u, 6000u * 17u, &c) - NPIQ_HB_DELAY_H)) < 1e-3f,
                "60 BPM: the target follows (250 ms)");
        setup(&X, eline, rline, blk(0u, 12u, 0u, 0u, 100u, 0u, 0u, 0u), INC120);
        clear_sends(64u);
        run(&X, xa, 0, 64u, 64u);
        T_CHECK(X.time_clamps == 1u, "a clamped synced time counted once (%u)", X.time_clamps);
    }
}

static void burst(uint32_t at, uint32_t len, double f, double amp)
{
    uint32_t i;
    for (i = 0; i < len; i++)
        se[at + i] = (float)(amp * sin(2.0 * PI * f * (double)i / FS));
}

/* ---- plan 05-07: the loop clip's first-order ADAA ---- */

static double S_ref(double u) { return u > 1.5 ? 1.0 : (u < -1.5 ? -1.0 : u - 4.0 / 27.0 * u * u * u); }
static double F_ref(double u) { double a = fabs(u); return a > 1.5 ? a - 0.5625 : u * u / 2.0 - u * u * u * u / 27.0; }

static void test_adaa_clip(void)
{
    static const float us[] = { 0.0f, 1e-4f, 0.3f, -0.7f, 1.0f, 1.49f, -1.49f };
    const float c = NPIQ_ECHO_CEIL, k = 1.5f;
    float kup = nextafterf(k, 2.0f), kdn = nextafterf(k, 0.0f), y;
    uint32_t i, j, bad = 0, over = 0;
    double worst = 0.0;
    T_CHECK(fabs(F_ref(1.5) - 0.9375) < 1e-12 && fabs((1.5 - 0.5625) - 0.9375) < 1e-12, "F continuous at the knee");
    for (i = 0; i < sizeof us / sizeof us[0]; i++) {      /* u = u1: the mean is the curve itself */
        y = fx_echo_clip(us[i], us[i]);
        T_CHECK(fabs(y - c * S_ref(us[i])) < 1e-6, "u = u1 = %g: c S(u) (%g)", us[i], y);
    }
    for (i = 0; i < 7u; i++)                               /* inside the knee: the closed-form quotient vs double */
        for (j = 0; j < 7u; j++)
            if (us[i] != us[j]) {
                double want = c * (F_ref(us[i]) - F_ref(us[j])) / ((double)us[i] - us[j]);
                double e = fabs(fx_echo_clip(us[i], us[j]) - want);
                worst = e > worst ? e : worst;
            }
    T_CHECK(worst < 2e-7, "inside the knee: the mean of S within 2e-7 of double (%.2g)", worst);
    /* the knee, +-1 ulp: the crossings fall back to the midpoint, finite and at the ceiling */
    y = fx_echo_clip(kup, kdn);
    T_CHECK(y == y && fabsf(y - c) < 1e-6f, "1.5 + ulp over 1.5 - ulp: the midpoint branch (%.9g)", y);
    y = fx_echo_clip(kdn, kup);
    T_CHECK(y == y && fabsf(y - c) < 1e-6f, "1.5 - ulp over 1.5 + ulp (%.9g)", y);
    y = fx_echo_clip(kup, k);
    T_CHECK(y == y && fabsf(y - c) < 1e-6f, "1.5 + ulp over 1.5 (%.9g)", y);
    y = fx_echo_clip(-kup, -kdn);
    T_CHECK(y == y && fabsf(y + c) < 1e-6f, "the same below (%.9g)", y);
    /* a wide crossing: the division branch */
    y = fx_echo_clip(2.0f, 1.0f);
    T_CHECK(fabs(y - c * (F_ref(2.0) - F_ref(1.0))) < 1e-6, "2 over 1: (F(2) - F(1)) / 1 (%.7g)", y);
    T_CHECK(fx_echo_clip(3.0f, 2.0f) == c && fx_echo_clip(-3.0f, -1e6f) == -c, "beyond on one side: +-c");
    /* any finite pair: finite and within +-c */
    for (i = 0; i < 200000u; i++) {
        float a = (float)((rand() / (double)RAND_MAX * 2.0 - 1.0) * (i % 3u == 0u ? 1e6 : i % 3u == 1u ? 2.0 : 1.6));
        float b = i & 1u ? a + (float)((rand() / (double)RAND_MAX - 0.5) * 2e-3) : (float)((rand() / (double)RAND_MAX * 2.0 - 1.0) * 1.6);
        y = fx_echo_clip(a, b);
        bad += !(y == y);
        over += y > c || y < -c;
    }
    T_CHECK(bad == 0u && over == 0u, "200 000 pairs: finite (%u bad), within the ceiling (%u over)", bad, over);
}



/* the loop's period, at the run level (no wow, no converters): the read delay d fixed at an integer. A plain loop
 * (S without ADAA, in double, the same tone bypass and DC blocker) takes exactly d a pass; the run with ADAA1 must
 * take d + 1/2, so fx.c's d - NPIQ_ECHO_ADAA_DELAY gives a period of exactly the target. Each repeat's centre of
 * energy over a window; the DC blocker's bias is the same in both and cancels */
static int16_t kline[NPIQ_ECHO_LEN];
static float kin[8000], kl[8000], kr[8000];
static double kref[8000], kbuf[8000];

/* each repeat's phase at w (rad a sample) over its window: the loop's delay a pass is the phase step / w, exact for
 * a linear-phase part like ADAA1's (u + u1) / 2; the DC blocker's phase is the same in both loops and cancels */
static void phases(const float *xf, const double *xd, double w, double *ph)
{
    uint32_t r, i;
    for (r = 0; r < 4u; r++) {
        double re = 0.0, im = 0.0;
        uint32_t mid = 1000u + r * 1000u;
        for (i = mid - 400u; i < mid + 400u; i++) {
            double v = xf ? (double)xf[i] : xd[i];
            re += v * cos(w * (double)i);
            im -= v * sin(w * (double)i);
        }
        ph[r] = atan2(im, re);
    }
}

static void test_repeat_spacing(void)
{
    static const float fbs[] = { 0.5f, 0.9f };
    uint32_t k, r, i;
    for (k = 0; k < 2u; k++) {
        npiq_echo e;
        double c[4], cr[4], hx = 0.0, hy = 0.0;
        memset(&e, 0, sizeof e);
        memset(kline, 0, sizeof kline);
        memset(kin, 0, sizeof kin);
        e.line = kline;
        e.d = 1000.0f;
        e.lp_c = 1.0f;                     /* the tone bypassed */
        e.fb = fbs[k];
        e.ret = 1.0f;
        kin[0] = 0.5f;
        npiq_echo_run(&e, kin, kl, kr, 8000u);
        for (i = 0; i < 8000u; i++) {      /* the reference: plain S, double, no quantising */
            double y = i >= 1000u ? kbuf[i - 1000u] : 0.0, h = y - hx + NPIQ_ECHO_DC_R * hy, u;
            hx = y;
            hy = h;
            u = fbs[k] * h / NPIQ_ECHO_CEIL;
            u = u > 1.5 ? 1.0 : (u < -1.5 ? -1.0 : u - 4.0 / 27.0 * u * u * u);
            kbuf[i] = (i == 0u ? 0.5 : 0.0) + NPIQ_ECHO_CEIL * u;
            kref[i] = y;
        }
        {
            double w = 2.0 * PI * 1000.0 / FSH;
            phases(kl, NULL, w, c);
            phases(NULL, kref, w, cr);
            for (r = 1; r < 4u; r++) {
                double dp = (c[r] - c[r - 1u]) - (cr[r] - cr[r - 1u]), extra;
                while (dp > PI) dp -= 2.0 * PI;
                while (dp < -PI) dp += 2.0 * PI;
                extra = -dp / w;
                T_CHECK(fabs(extra - 0.5) < 0.05, "feedback %.0f %%: pass %u takes %.4f more than the plain loop at 1 kHz (1/2 +- 0.05: the line quantises, the reference does not)",
                        100.0 * fbs[k], r, extra);
            }
        }
    }
    {   /* fx.c takes the half sample off the head: d = base + wow - 1/2 at the end of a tick */
        clear_sends(64u);
        zx(64u);
        setup(&X, eline, rline, blk(150u, 0u, 50u, 0u, 100u, 0u, 0u, 0u), INC120);
        run(&X, xa, 0, 64u, 64u);
        {
            double want = (double)X.echo.base - NPIQ_ECHO_WOW_A * sin(2.0 * PI * (double)X.echo.wow) - 0.5;
            T_CHECK(fabs((double)X.echo.d - want) < 0.05, "the head runs half a sample early (d %.3f, base + wow - 1/2 %.3f)",
                    (double)X.echo.d, want);
        }
    }
}

static void test_feedback(void)
{
    static const uint32_t fbs[] = { 30u, 50u, 80u, 95u };
    uint32_t k, r, c;
    for (k = 0; k < 4u; k++) {
        double d = 2.0 * (double)npiq_fx_echo_target(150u, 0u, INC120, &c);   /* ~200 ms */
        uint32_t n = (uint32_t)(5.5 * d);
        float p[5];
        clear_sends(n);
        burst(0u, 882u, 1000.0, 0.25);
        zx(n);
        setup(&X, eline, rline, blk(150u, 0u, fbs[k], 0u, 100u, 0u, 0u, 0u), INC120);
        run(&X, xa, 0, n, 256u);
        for (r = 1; r <= 5u; r++)
            p[r - 1u] = peak(xa, (uint32_t)(r * d) - 200u, (uint32_t)(r * d) + 1200u);
        for (r = 1; r < 5u; r++) {
            double db = 20.0 * log10((double)p[r] / (double)p[r - 1u]), want = 20.0 * log10(fbs[k] / 100.0);
            T_CHECK(fabs(db - want) <= 1.0, "feedback %u %%: repeat %u falls %.2f dB, want %.2f +-1", fbs[k], r + 1u,
                    db, want);
        }
    }
}

static void test_runaway(void)
{
    uint32_t n = 60u * 44118u, i, bad = 0, call;
    float pk = 0.0f, last_pk = 0.0f;
    double dc = 0.0;
    static float x[2u * 256u];
    clear_sends(n);
    burst(0u, 4410u, 440.0, 0.5);
    for (i = 0; i < 4410u; i++)
        se[i] += 0.3f;                     /* a DC offset in the burst: the loop's DC blocker must take it out */
    setup(&X, eline, rline, blk(120u, 0u, 120u, 0u, 100u, 0u, 0u, 0u), INC120);
    for (call = 0; call * 256u < n; call++) {
        uint32_t at = call * 256u, m = n - at < 256u ? n - at : 256u;
        for (i = 0; i < 2u * m; i++)
            x[i] = 0.0f;
        npiq_fx_run(&X, x, se + at, sr + at, m);
        for (i = 0; i < 2u * m; i++) {
            float v = fabsf(x[i]);
            bad += !isfinite(x[i]);
            pk = v > pk ? v : pk;
            if (at >= n - 44118u) {
                last_pk = v > last_pk ? v : last_pk;
                if ((i & 1u) == 0u)
                    dc += x[i];
            }
        }
    }
    dc /= 44118.0;
    T_CHECK(bad == 0u, "120 %% for 60 s: no NaN/Inf (%u)", bad);
    T_CHECK(pk <= 1.0f, "peak %.4f <= 1.0", pk);
    T_CHECK(last_pk > 0.1f, "still oscillating in the last second (%.3f)", last_pk);
    T_CHECK(fabs(dc) < 0.01, "DC in the last second %.2e < -40 dBFS", dc);
    printf("    120 %% feedback, 60 s: peak %.4f, last second peak %.3f, DC %.2e\n", pk, last_pk, dc);
}

/* the one-pole's -3 dB point at Fs/2 from its coefficient */
static double f3(double c)
{
    double a = 1.0 - c, cw = (1.0 + a * a - 2.0 * c * c) / (2.0 * a);
    return acos(cw) / (2.0 * PI) * FSH;
}

static void test_tone(void)
{
    uint32_t k, mono = 1;
    T_CHECK(npiq_fx_tone_c[0] == 1.0f && npiq_fx_damp_c[0] == 1.0f, "0 = open (bypass)");
    T_CHECK(fabs(f3(npiq_fx_tone_c[1]) / 8000.0 - 1.0) <= 0.10, "tone 1: %.0f Hz (8 kHz +-10 %%)",
            f3(npiq_fx_tone_c[1]));
    T_CHECK(fabs(f3(npiq_fx_tone_c[100]) / 1500.0 - 1.0) <= 0.10, "tone 100: %.0f Hz (1.5 kHz +-10 %%)",
            f3(npiq_fx_tone_c[100]));
    T_CHECK(fabs(f3(npiq_fx_damp_c[1]) / 8000.0 - 1.0) <= 0.10, "damp 1: %.0f Hz", f3(npiq_fx_damp_c[1]));
    T_CHECK(fabs(f3(npiq_fx_damp_c[100]) / 2000.0 - 1.0) <= 0.10, "damp 100: %.0f Hz", f3(npiq_fx_damp_c[100]));
    for (k = 2; k <= 100u; k++)
        mono &= npiq_fx_tone_c[k] < npiq_fx_tone_c[k - 1u] && npiq_fx_damp_c[k] < npiq_fx_damp_c[k - 1u];
    T_CHECK(mono, "monotonic");
    /* measured: a 3 kHz tone through the loop's lowpass falls by the table's amount at the second repeat (against
     * the same loop open, which takes off the read's linear interpolation) */
    {
        uint32_t c, n, k2;
        double d = 2.0 * (double)npiq_fx_echo_target(100u, 0u, INC120, &c), r[2], want;
        double a = 1.0 - npiq_fx_tone_c[60], w = 2.0 * PI * 3000.0 / FSH;
        n = (uint32_t)(2.6 * d);
        for (k2 = 0; k2 < 2u; k2++) {
            clear_sends(n);
            burst(0u, 1764u, 3000.0, 0.25);
            zx(n);
            setup(&X, eline, rline, blk(100u, 0u, 100u, k2 ? 60u : 0u, 100u, 0u, 0u, 0u), INC120);
            run(&X, xa, 0, n, 256u);
            r[k2] = peak(xa, (uint32_t)(2.0 * d) + 600u, (uint32_t)(2.0 * d) + 1500u) /
                    peak(xa, (uint32_t)d + 600u, (uint32_t)d + 1500u);
        }
        want = npiq_fx_tone_c[60] / sqrt(1.0 - 2.0 * a * cos(w) + a * a);
        T_CHECK(fabs(20.0 * log10(r[1] / r[0]) - 20.0 * log10(want)) < 0.5, "tone 60 at 3 kHz: %.2f dB, want %.2f",
                20.0 * log10(r[1] / r[0]), 20.0 * log10(want));
    }
}

static void test_wow(void)
{
    uint32_t n = 4u * 44118u + 22059u, i, c, ncross = 0;
    double last = -1.0, dmax = -1.0, dmin = 1.0;
    static double cross[12000];
    for (i = 0; i < n; i++)
        se[i] = (float)(0.25 * sin(2.0 * PI * 1000.0 * (double)i / FS));
    zx(400000u);
    setup(&X, eline, rline, blk(100u, 0u, 0u, 0u, 100u, 0u, 0u, 0u), INC120);
    (void)c;
    run(&X, xa, 0, n, 256u);
    for (i = 22059u; i < n; i++) {
        float a = xa[2u * (i - 1u)], b = xa[2u * i];
        if (a < 0.0f && b >= 0.0f && ncross < 12000u) {
            double t = (double)(i - 1u) + (double)a / (double)(a - b);
            cross[ncross++] = t;
            last = t;
        }
    }
    (void)last;
    for (i = 10u; i < ncross; i++) {
        double f = 10.0 * FS / (cross[i] - cross[i - 10u]), dev = f / 1000.0 - 1.0;
        dmax = dev > dmax ? dev : dmax;
        dmin = dev < dmin ? dev : dmin;
    }
    T_CHECK(fabs(dmax - 0.002) <= 0.000578 && fabs(dmin + 0.002) <= 0.000578,
            "wow: +%.4f %% / %.4f %% (+-0.2 %% +-1 ct)", 100.0 * dmax, 100.0 * dmin);
    printf("    wow: pitch +%.4f %% / %.4f %%\n", 100.0 * dmax, 100.0 * dmin);
}

static void test_glide(void)
{
    uint32_t n = 3u * 44118u, i, t, c, ok = 1, sw = 44118u + 5u;
    double own = 0.25 * 2.0 * PI * 1000.0 / FS, step = 0.0;
    float gap;
    for (i = 0; i < n; i++)
        se[i] = (float)(0.25 * sin(2.0 * PI * 1000.0 * (double)i / FS));
    zx(400000u);
    setup(&X, eline, rline, blk(80u, 0u, 0u, 0u, 100u, 0u, 0u, 0u), INC120);
    run(&X, xa, 0, sw, 256u);
    {
        npiq_fx_signal b = blk(200u, 0u, 0u, 0u, 100u, 0u, 0u, 0u);
        npiq_fx_set(&X, &b, 0u);
    }
    (void)c;
    for (t = sw; t < n;) {
        float before = X.echo.base;
        uint32_t m = 32u - (X.frame & 31u);
        if (m > n - t)
            m = n - t;
        npiq_fx_run(&X, xa + 2u * t, se + t, sr + t, m);
        gap = X.echo.tgt - before;   /* the target taken at this tick */
        {
            float mv = X.echo.base - before, lim = fabsf(gap) / 32.0f;
            lim = lim > 8.0f ? 8.0f : lim;
            ok &= fabsf(mv) <= lim + 1e-3f || (fabsf(gap) < 0.0625f && X.echo.base == X.echo.tgt);
        }
        t += m;
    }
    T_CHECK(ok, "the head moves at most 1/32 of the gap a tick, at most 8 samples");
    T_CHECK(X.echo.base == X.echo.tgt, "and reaches the target");
    for (i = 44118u + 1u; i < n; i++) {
        double s = fabs((double)xa[2u * i] - (double)xa[2u * (i - 1u)]);
        step = s > step ? s : step;
    }
    T_CHECK(step <= 1.5 * own + 1e-3, "no step %.5f > 1.5 x the sine's own %.5f + 1e-3 while gliding (D-step)", step,
            own);
}

/* the return at 0 with the loop ringing: it runs on unheard; raised again, the oscillation is back. Once the line is
 * quiet the echo is skipped, and a skipped echo's line is all zeros */
static void test_unheard(void)
{
    uint32_t n = 44118u, i, c, heard = 1, clean = 1, k;
    double d = 2.0 * (double)npiq_fx_echo_target(100u, 0u, INC120, &c);
    clear_sends(4u * n);
    burst(0u, 2205u, 440.0, 0.4);
    zx(400000u);
    setup(&X, eline, rline, blk(100u, 0u, 110u, 0u, 100u, 0u, 0u, 0u), INC120);
    run(&X, xa, 0, n, 256u);
    {
        npiq_fx_signal b = blk(100u, 0u, 110u, 0u, 0u, 0u, 0u, 0u);
        npiq_fx_set(&X, &b, 0u);
    }
    run(&X, xa + 2u * n, n, n, 256u);
    T_CHECK((X.on & 1u) && X.echo.ret == 0.0f && (X.open & 1u) == 0u,
            "return 0, the loop at 110 %%: the echo runs on, input closed, unheard");
    for (i = n + n / 2u; i < 2u * n; i++)
        heard &= xa[2u * i] == 0.0f;
    T_CHECK(heard, "and nothing reaches the bus");
    {
        npiq_fx_signal b = blk(100u, 0u, 110u, 0u, 100u, 0u, 0u, 0u);
        npiq_fx_set(&X, &b, 0u);
    }
    run(&X, xa + 4u * n, 2u * n, (uint32_t)d + 2000u, 256u);
    T_CHECK(peak(xa, 2u * n + 2000u, 2u * n + (uint32_t)d + 2000u) > 0.3f, "raised again: the oscillation is back");
    /* feedback 0, return 0: the line runs out, then the echo is skipped with a clean line */
    {
        npiq_fx_signal b = blk(100u, 0u, 0u, 0u, 0u, 0u, 0u, 0u);
        npiq_fx_set(&X, &b, 0u);
    }
    for (k = 0; k < 400u && X.on; k++)
        npiq_fx_run(&X, xa, se + 3u * n, sr + 3u * n, 256u);
    for (i = 0; i < NPIQ_ECHO_LEN; i++)
        clean &= eline[i] == 0;
    T_CHECK(X.on == 0u && clean, "then skipped, its line all zeros (%u calls)", k);
}

/* ---- AC-4: block independence, entry sanitising, panic ---- */

#define BI_N 90000u
static const uint32_t bi_at[] = { 5003u, 20011u, 41000u, 60007u };

static void bi_render(npiq_fx *f, int16_t *el, int16_t *rl, float *x, uint32_t block)
{
    uint32_t done = 0, k = 0;
    setup(f, el, rl, blk(60u, 0u, 70u, 30u, 100u, 60u, 40u, 80u), INC120);
    for (done = 0; done < 2u * BI_N; done++)
        x[done] = 0.0f;
    done = 0;
    while (done < BI_N) {
        uint32_t m = block ? block : 1u + rnd() % 512u;
        if (k < 4u && done == bi_at[k]) {
            npiq_fx_signal b;
            if (k == 0u)
                b = blk(140u, 0u, 115u, 0u, 100u, 90u, 0u, 100u);
            else if (k == 1u)
                b = blk(0u, 5u, 100u, 80u, 0u, 20u, 100u, 30u);   /* echo return 0: the loop runs on unheard */
            else if (k == 2u)
                b = blk(0u, 5u, 60u, 80u, 70u, 20u, 100u, 0u);
            else
                b = blk(0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u);
            npiq_fx_set(f, &b, 0u);
            if (k == 2u)
                f->tempo_now = 9000u * 17u;
            k++;
        }
        if (k < 4u && m > bi_at[k] - done)
            m = bi_at[k] - done;
        if (m > BI_N - done)
            m = BI_N - done;
        npiq_fx_run(f, x + 2u * done, se + done, sr + done, m);
        done += m;
    }
}

static void test_blocks(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 128u, 1000u, 0u };
    uint32_t k, i;
    clear_sends(BI_N);
    for (i = 0; i < BI_N; i += 3000u)
        burst(i, 700u, 300.0 + (double)(i % 7000u), 0.4);
    for (i = 0; i < BI_N; i++)
        sr[i] = se[(i * 7u) % BI_N];
    bi_render(&X, eline, rline, xa, 256u);
    for (k = 0; k < sizeof blocks / sizeof blocks[0]; k++) {
        bi_render(&Y, eline2, rline2, xb, blocks[k]);
        T_CHECK(memcmp(xa, xb, sizeof(float) * 2u * BI_N) == 0, "block %u: bit for bit the 256-frame render",
                blocks[k]);
    }
}

static void test_nan(void)
{
    uint32_t n = 3u * 44118u, i, bad = 0, c;
    double d = 2.0 * (double)npiq_fx_echo_target(100u, 0u, INC120, &c);
    union {
        uint32_t u;
        float f;
    } q;
    q.u = 0x7FC00000u;
    clear_sends(n);
    burst(0u, 2000u, 500.0, 0.3);
    for (i = 3000u; i < 3200u; i++)
        se[i] = sr[i] = (i & 1u) ? q.f : 1e30f;
    for (i = 3200u; i < 3300u; i++)
        se[i] = sr[i] = -INFINITY;
    burst(44118u, 500u, 700.0, 0.3);
    for (i = 44118u; i < 44618u; i++)
        sr[i] = se[i];
    zx(400000u);
    setup(&X, eline, rline, blk(100u, 0u, 90u, 0u, 100u, 60u, 0u, 100u), INC120);
    run(&X, xa, 0, n, 256u);
    for (i = 0; i < 2u * n; i++)
        bad += !isfinite(xa[i]);
    T_CHECK(bad == 0u, "NaN, 1e30 and -Inf in the sends: every output finite (%u bad)", bad);
    T_CHECK(isfinite(X.echo.lp) && isfinite(X.echo.hx) && isfinite(X.echo.hy) && isfinite(X.rev.lp[0]),
            "states finite");
    T_CHECK(peak(xa, 44118u + (uint32_t)d, 44118u + (uint32_t)d + 1000u) > 0.05f, "and the echo comes back");
}

static void test_panic(void)
{
    uint32_t n = 44118u, i, c, calls = 0, worst = 0, fade_ok = 1, silent = 1, t, clean = 1;
    float env;
    static float x[2u * 256u];
    clear_sends(4u * n);
    burst(0u, 4410u, 440.0, 0.4);
    setup(&X, eline, rline, blk(90u, 0u, 100u, 0u, 100u, 80u, 0u, 100u), INC120);
    zx(400000u);
    run(&X, xa, 0, n + 13u, 256u);
    env = peak(xa, n - 2000u, n + 13u);
    T_CHECK(env > 0.05f && X.on == 3u, "ringing before the panic (%.3f)", env);
    npiq_fx_panic(&X);
    T_CHECK(X.state == NPIQ_FX_FADING, "fading");
    /* the fade: 32 frames, falling */
    for (i = 0; i < 64u; i++)
        x[i] = 0.0f;
    npiq_fx_run(&X, x, se + n + 13u, sr + n + 13u, 32u);
    for (i = 0; i < 32u; i++)
        fade_ok &= fabsf(x[2u * i]) <= env * (32.0f - (float)i) / 32.0f + 1e-6f;
    T_CHECK(fade_ok, "the returns fade over 32 frames");
    /* then muted, cleared in pieces; a return raised and sends meanwhile ignored. Calls end on ticks, so the call
     * that finishes the clear runs nothing after it */
    t = n + 45u;
    {
        npiq_fx_signal b = blk(90u, 0u, 0u, 0u, 100u, 80u, 0u, 100u);
        npiq_fx_set(&X, &b, 0u);
    }
    for (i = t; i < t + 60000u; i++)
        se[i] = sr[i] = 0.3f;
    while (X.state != NPIQ_FX_NORMAL || calls < 2u) {
        uint32_t before = X.state == NPIQ_FX_CLEARING ? X.clear : 0u, after, j, m = 32u - (X.frame & 31u);
        for (j = 0; j < 64u; j++)
            x[j] = 0.0f;
        npiq_fx_run(&X, x, se + t, sr + t, m);
        after = X.state == NPIQ_FX_FADING ? 0u : X.clear;   /* the tick that ends the clear counts too */
        if (after > before && after - before > worst)
            worst = after - before;
        for (j = 0; j < 2u * m; j++)
            silent &= x[j] == 0.0f;
        t += m;
        calls++;
        if (calls > 20000u)
            break;
    }
    T_CHECK(X.state == NPIQ_FX_NORMAL, "clean after %u ticks (%.2f s)", calls, calls * 32.0 / FS);
    T_CHECK(worst <= NPIQ_FX_CLEAR, "at most %u B cleared a tick: <= 512 B in a 256-frame call", worst * 2u);
    T_CHECK(silent, "muted until clean: sends and the raised return ignored");
    for (i = 0; i < NPIQ_ECHO_LEN; i++)
        clean &= eline[i] == 0;
    for (i = 0; i < NPIQ_REV_LEN; i++)
        clean &= rline[i] == 0;
    T_CHECK(clean, "every line sample zero");
    T_CHECK(X.echo.cu == 0.0f && X.echo.lp == 0.0f, "the loop's states back to 0, the clip's ADAA history too (%g)",
            (double)X.echo.cu);
    /* then the raised return: a fresh echo, nothing of the old */
    {
        double d = 2.0 * (double)npiq_fx_echo_target(90u, 0u, INC120, &c);
        uint32_t m = (uint32_t)d + 3000u, early = 1;
        clear_sends(t + m);
        se[t] = 0.5f;
        zx(m);
        run(&X, xa, t, m, 256u);
        for (i = 0; i < (uint32_t)d - 400u; i++)
            early &= xa[2u * i] == 0.0f;
        T_CHECK(early, "silence until the new echo (the reverb's return is fresh too: no old tail)");
        T_CHECK(peak(xa, (uint32_t)d - 100u, (uint32_t)d + 100u) > 0.1f, "the new echo");
    }
}

/* ---- the engine ---- */

static void fx_on(npiq_pattern *p)
{
    npiq_fx_signal b = blk(0u, 6u, 60u, 20u, 100u, 50u, 30u, 60u);
    (void)npiq_pattern_fx_set(p, &b);
}

static void start(npiq_engine *e, const npiq_pattern *p, int16_t *el, int16_t *rl)
{
    npiq_init_instrument(e, SEED, NPIQ_DEMO_BEAT_BPM100, p);
    if (el)
        (void)npiq_engine_fx_attach(e, el, NPIQ_ECHO_LEN, rl, NPIQ_REV_LEN);
    npiq_fm_patch_select(e, 4u);
    npiq_cloud_patch_select(e, 1u);
    npiq_transport(e, 1u);
}

static void test_engine(void)
{
    uint32_t k, i, diff = 0, tail = 0, same = 1;
    /* a zeroed block with the mix demo's sends: nothing runs */
    npiq_pattern_mix_demo(&P);
    start(&E, &P, ee, er);
    start(&F, &P, NULL, NULL);
    for (k = 0; k < 200u; k++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        same &= memcmp(buf, buf2, sizeof buf) == 0;
    }
    T_CHECK(same && E.fx.on == 0u && E.fx_applies == 0u, "zeroed FX block: attached or not, the same output");
    /* the FX block in the pattern: in force at init */
    fx_on(&P);
    start(&E, &P, ee, er);
    start(&F, &P, NULL, NULL);
    T_CHECK(E.fx.want == 1u && F.fx.want == 0u, "returns on with lines; off without");
    for (k = 0; k < 400u; k++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        diff += memcmp(buf, buf2, sizeof buf) != 0;
    }
    T_CHECK(diff > 0u && E.fx.on == 3u, "the returns sound (%u blocks differ)", diff);
    /* stop keeps the tail */
    npiq_transport(&E, 0u);
    npiq_transport(&F, 0u);
    for (k = 0; k < 600u; k++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        if (k >= 60u && k < 120u)
            for (i = 0; i < 512u; i++)
                tail += buf[i] != buf2[i];
    }
    T_CHECK(tail > 0u && E.fx.state == NPIQ_FX_NORMAL, "stopped: the tail sounds on (%u samples differ)", tail);
    /* the edit taken once, at a call */
    (void)npiq_edit_sync(&E);
    {
        npiq_pattern *p = npiq_edit_begin(&E);
        npiq_fx_signal b = blk(0u, 9u, 30u, 0u, 50u, 10u, 0u, 20u);
        T_CHECK(p != NULL, "editable");
        if (p) {
            (void)npiq_pattern_fx_set(p, &b);
            T_CHECK(npiq_edit_publish(&E) == 0, "published");
        }
    }
    npiq_render(&E, buf, 7u, NPIQ_MASTER_UNITY);
    T_CHECK(E.fx_applies == 1u && E.fx.blk.echo_sync == 9u, "the edit taken once");
    for (k = 0; k < 20u; k++)
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    T_CHECK(E.fx_applies == 1u, "an unchanged block applies nothing");
    /* panic: fade, clear, clean */
    npiq_panic(&E);
    for (k = 0; k < 200u; k++)
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    T_CHECK(E.fx.state == NPIQ_FX_NORMAL && E.fx.clear == NPIQ_ECHO_LEN + NPIQ_REV_LEN, "panic: cleared");
    /* the returns land before WEAR: once the voices are silent (the same engines without FX give exact zeros, with
     * WEAR's saturation or not), the FX tail still sounds and WEAR's saturation changes it */
    {
        uint32_t wdiff = 0, found = 0;
        npiq_master_signal m;
        npiq_pattern Q, R;
        npiq_fx_signal b = blk(120u, 0u, 100u, 0u, 100u, 0u, 0u, 0u);
        npiq_pattern_mix_demo(&R);
        (void)npiq_pattern_fx_set(&R, &b);
        Q = R;
        m.wear = 0u;
        for (k = 0; k < NPIQ_WEAR_STAGES; k++)
            m.stage[k] = 0u;
        m.stage[NPIQ_WEAR_SAT] = 100u;
        m.pad = 0u;
        (void)npiq_pattern_master_set(&Q, &m);
        start(&E, &R, ee, er);
        start(&F, &Q, fe, fr_);
        start(&G, &R, NULL, NULL);
        start(&H, &Q, NULL, NULL);
        for (k = 0; k < 200u; k++) {
            npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
            npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
            npiq_render(&G, buf3, 256u, NPIQ_MASTER_UNITY);
            npiq_render(&H, buf4, 256u, NPIQ_MASTER_UNITY);
        }
        npiq_transport(&E, 0u);
        npiq_transport(&F, 0u);
        npiq_transport(&G, 0u);
        npiq_transport(&H, 0u);
        for (k = 0; k < 4000u && !found; k++) {
            uint32_t z = 1;
            npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
            npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
            npiq_render(&G, buf3, 256u, NPIQ_MASTER_UNITY);
            npiq_render(&H, buf4, 256u, NPIQ_MASTER_UNITY);
            for (i = 0; i < 512u; i++)
                z &= buf3[i] == 0 && buf4[i] == 0;
            if (z && k > 100u) {
                found = 1;
                for (i = 0; i < 512u; i++)
                    wdiff += buf[i] != buf2[i] && buf[i] != 0;
            }
        }
        T_CHECK(found, "the voices fall silent after the stop (%u blocks)", k);
        T_CHECK(wdiff > 0u, "then WEAR's saturation shapes the FX tail (%u samples differ)", wdiff);
    }
    (void)big;
}

int main(void)
{
    T_RUN(test_block);
    T_RUN(test_off);
    T_RUN(test_time);
    T_RUN(test_short_guard);
    T_RUN(test_sync);
    T_RUN(test_feedback);
    T_RUN(test_adaa_clip);
    T_RUN(test_repeat_spacing);
    T_RUN(test_runaway);
    T_RUN(test_tone);
    T_RUN(test_wow);
    T_RUN(test_glide);
    T_RUN(test_unheard);
    T_RUN(test_blocks);
    T_RUN(test_nan);
    T_RUN(test_panic);
    T_RUN(test_engine);
    return T_EXIT();
}
