/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - WEAR on the master bus (plan 05-02 AC-1 .. AC-4): the master block (default, clamp), the macro's
 * stretches, each stage measured alone against the plan's numbers (saturation, rate, bits, wow/flutter,
 * noise/crackle, compressor), the control tick (a change acts at the next tick of the frame count), block
 * independence with changes at call boundaries, ramp out and skip, turn-on from cleared state, entry sanitising
 * (NaN, Inf, huge), random blocks stay finite, npiq_log2 against libm, and the engine: the take, the keep across
 * panic / stop / patch, WEAR before the limiter and MASTER. The goldens (old ones unchanged, wear_beat at every block
 * size) are in the Makefile. Host only. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/seq/demo.h"
#include "../core/util/dspmath.h"

#define SEED 0x6B697431u
#define FS (24000000.0 / 544.0)
#define PI 3.14159265358979323846
#define NMAX 524288u

static npiq_wear W, V;
static npiq_engine E, F;
static npiq_pattern P;
static float xa[2u * NMAX], xb[2u * NMAX], x0[2u * NMAX];
static int32_t buf[2u * 4096u], buf2[2u * 4096u];

static npiq_master_signal blk(uint32_t macro, int s0, int s1, int s2, int s3, int s4, int s5)
{
    npiq_master_signal b;
    int s[6];
    uint32_t k;
    s[0] = s0; s[1] = s1; s[2] = s2; s[3] = s3; s[4] = s4; s[5] = s5;
    b.wear = (uint8_t)macro;
    for (k = 0; k < 6u; k++)
        b.stage[k] = (uint8_t)(s[k] < 0 ? NPIQ_WEAR_FOLLOW : (uint32_t)s[k]);
    b.pad = 0;
    return b;
}

/* one stage alone at a percent (the others held at 0) */
static npiq_master_signal alone(uint32_t stage, uint32_t pct)
{
    npiq_master_signal b = blk(0u, 0, 0, 0, 0, 0, 0);
    b.stage[stage] = (uint8_t)pct;
    return b;
}

static void sine(float *x, uint32_t n, double f, double amp, uint32_t at)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        double v = amp * sin(2.0 * PI * f * (double)(at + i) / FS);
        x[2u * i] = (float)v;
        x[2u * i + 1u] = (float)v;
    }
}

static void run(npiq_wear *w, float *x, uint32_t n, uint32_t block)
{
    while (n > 0u) {
        uint32_t m = n < block ? n : block;
        npiq_wear_run(w, x, m);
        x += 2u * m;
        n -= m;
    }
}

/* the amplitude of frequency f in the left channel of x[0..n), Hann window (sidelobes far below -100 dB 1 kHz away) */
static double amp_at(const float *x, uint32_t n, double f)
{
    double re = 0.0, im = 0.0, ws = 0.0;
    uint32_t i;
    for (i = 0; i < n; i++) {
        double w = 0.5 - 0.5 * cos(2.0 * PI * (double)i / (double)n);
        re += w * x[2u * i] * cos(2.0 * PI * f * (double)i / FS);
        im += w * x[2u * i] * sin(2.0 * PI * f * (double)i / FS);
        ws += w;
    }
    return 2.0 * sqrt(re * re + im * im) / ws;
}

static double db(double v) { return 20.0 * log10(v); }

static uint32_t rnd(void) { return (uint32_t)rand(); }
static float frand(double a) { return (float)(((double)rnd() / RAND_MAX * 2.0 - 1.0) * a); }

/* ---- AC-1: the master block ---- */

static void test_block_default_and_clamp(void)
{
    npiq_master_signal b;
    uint32_t k;
    npiq_pattern_init(&P);
    T_CHECK(P.master.wear == 0u, "macro 0 by default");
    for (k = 0; k < 6u; k++)
        T_CHECK(P.master.stage[k] == NPIQ_WEAR_FOLLOW, "stage %u follows the macro by default", k);
    T_CHECK(sizeof(npiq_master_signal) == 8u && sizeof(npiq_pattern) == 2792u, "8 B block, pattern 2 792 B (plan 05-04: + the PUMP block)");
    b = blk(200u, 150, 101, NPIQ_WEAR_FOLLOW, 100, 0, 254);
    b.pad = 9u;
    T_CHECK(npiq_pattern_master_set(&P, &b) == 4, "four fields clamped (macro, 150, 101, 254)");
    T_CHECK(P.master.wear == 100u && P.master.stage[0] == 100u && P.master.stage[1] == 100u, "held at 100");
    T_CHECK(P.master.stage[2] == NPIQ_WEAR_FOLLOW && P.master.stage[3] == 100u && P.master.stage[4] == 0u,
            "FOLLOW kept, in-range values kept");
    T_CHECK(P.master.stage[5] == 100u && P.master.pad == 0u, "254 held at 100, pad zeroed");
    b = blk(60u, -1, -1, -1, -1, -1, -1);
    T_CHECK(npiq_pattern_master_set(&P, &b) == 0, "in range");
    /* WEAR off: a default block, a zeroed block */
    npiq_wear_init(&W);
    npiq_pattern_init(&P);
    npiq_wear_set(&W, &P.master);
    T_CHECK(W.want == 0u, "default block: WEAR off");
    memset(&b, 0, sizeof b);
    npiq_wear_set(&W, &b);
    T_CHECK(W.want == 0u, "zeroed block: WEAR off");
}

/* ---- AC-2: the macro ---- */

static void test_macro(void)
{
    static const uint32_t lo[6] = { 0u, 15u, 30u, 45u, 55u, 65u }, hi[6] = { 40u, 55u, 70u, 85u, 95u, 100u };
    uint32_t k, m;
    for (k = 0; k < 6u; k++) {
        float prev = 0.0f;
        for (m = 0; m <= 100u; m++) {
            float a = npiq_wear_macro_amount(k, m);
            T_CHECK(a >= prev, "stage %u monotonic at %u", k, m);
            T_CHECK(a >= 0.0f && a <= 1.0f, "in 0..1");
            if (m <= lo[k])
                T_CHECK(a == 0.0f, "stage %u is 0 at %u (below its stretch)", k, m);
            if (m >= hi[k])
                T_CHECK(a == 1.0f, "stage %u is 1 at %u (above its stretch)", k, m);
            if (m > lo[k] && m < hi[k]) {
                double want = (double)(m - lo[k]) / (double)(hi[k] - lo[k]);
                T_CHECK(fabs(a - want) < 1e-6, "stage %u at %u: %f, want %f (linear)", k, m, a, want);
            }
            prev = a;
        }
    }
    T_CHECK(npiq_wear_macro_amount(0u, 1u) > 0.0f && npiq_wear_macro_amount(1u, 15u) == 0.0f,
            "saturation enters first");
    T_CHECK(npiq_wear_macro_amount(5u, 65u) == 0.0f && npiq_wear_macro_amount(4u, 65u) > 0.0f,
            "the compressor enters last");
    /* set: the macro, an override, FOLLOW */
    {
        npiq_master_signal b = blk(35u, -1, 30, -1, -1, -1, -1);
        npiq_wear_init(&W);
        npiq_wear_set(&W, &b);
        T_CHECK(fabsf(W.tgt[0] - 35.0f / 40.0f) < 1e-6f && fabsf(W.tgt[1] - 0.3f) < 1e-6f, "macro and override");
        T_CHECK(fabsf(W.tgt[2] - 5.0f / 40.0f) < 1e-6f && W.tgt[3] == 0.0f && W.tgt[5] == 0.0f, "stretches");
        T_CHECK(W.want == 1u, "on");
        b = blk(100u, -1, -1, -1, -1, -1, -1);
        npiq_wear_set(&W, &b);
        for (k = 0; k < 6u; k++)
            T_CHECK(W.tgt[k] == 1.0f, "macro 100: stage %u at 1", k);
        b = blk(100u, 0, 0, 0, 0, 0, 0);
        npiq_wear_set(&W, &b);
        T_CHECK(W.want == 0u, "every stage held at 0: off whatever the macro");
    }
}

/* ---- AC-2, AC-4: skip, identity, the tick ---- */

static void test_off_identity(void)
{
    uint32_t i;
    for (i = 0; i < 2u * 4096u; i++)
        xa[i] = x0[i] = frand(3.0);
    xa[17] = x0[17] = (float)NAN;          /* even a NaN passes untouched while WEAR is off */
    npiq_wear_init(&W);
    run(&W, xa, 4096u, 100u);
    T_CHECK(memcmp(xa, x0, 2u * 4096u * sizeof(float)) == 0, "WEAR off: the bus bit for bit");
    T_CHECK(W.frame == 4096u && W.on == 0u, "the frame count runs while off");
}

static void test_tick(void)
{
    npiq_master_signal b = alone(NPIQ_WEAR_SAT, 100u);
    uint32_t i;
    npiq_wear_init(&W);
    sine(xa, 64u, 1000.0, 0.5, 0u);
    memcpy(x0, xa, 64u * 2u * sizeof(float));
    run(&W, xa, 5u, 5u);                   /* frames 0..4 off */
    npiq_wear_set(&W, &b);                 /* set at frame 5 */
    run(&W, xa + 10, 59u, 59u);
    for (i = 0; i < 2u * 32u; i++)
        T_CHECK(xa[i] == x0[i], "frames before the next tick untouched (%u)", i / 2u);
    T_CHECK(W.on == (1u << NPIQ_WEAR_SAT), "one stage on: on = its bit only (%x)", W.on);
    for (i = 2u * 33u; i < 2u * 64u; i++)
        if (xa[i] != x0[i])
            break;
    T_CHECK(i < 2u * 64u, "the tick at frame 32 starts it");
}

/* each stage alone: only its bit is on, and after it is set back to 0 the chain ramps out, then skips: bit for bit */
static void test_stage_skip(void)
{
    uint32_t k, i;
    for (k = 0; k < 6u; k++) {
        npiq_master_signal on = alone(k, 100u), off = alone(k, 0u);
        npiq_wear_init(&W);
        npiq_wear_set(&W, &on);
        sine(xa, 8192u, 440.0, 0.25, 0u);
        run(&W, xa, 8192u, 256u);
        T_CHECK(W.on == (1u << k), "stage %u alone: on = %x", k, W.on);
        npiq_wear_set(&W, &off);
        sine(xa, 32768u, 440.0, 0.25, 8192u);
        run(&W, xa, 30000u, 256u);
        T_CHECK(W.on == 0u && W.want == 0u, "stage %u ramped out and skipped (on %x)", k, W.on);
        sine(xa, 2768u, 440.0, 0.25, 38192u);
        memcpy(x0, xa, 2768u * 2u * sizeof(float));
        run(&W, xa, 2768u, 256u);
        for (i = 0; i < 2u * 2768u; i++)
            if (xa[i] != x0[i])
                break;
        T_CHECK(i == 2u * 2768u, "stage %u at 0: the bus bit for bit", k);
    }
}

/* ---- AC-3: each stage measured ---- */

static double sat_h3(uint32_t pct, double *level_db)
{
    npiq_master_signal b = alone(NPIQ_WEAR_SAT, pct);
    const uint32_t n = 65536u, settle = 8192u;
    npiq_wear_init(&W);
    npiq_wear_set(&W, &b);
    sine(xa, settle + n, 1000.0, 0.25118864, 0u);   /* -12 dBFS */
    run(&W, xa, settle + n, 256u);
    *level_db = db(amp_at(xa + 2u * settle, n, 1000.0) / 0.25118864);
    return db(amp_at(xa + 2u * settle, n, 3000.0) / amp_at(xa + 2u * settle, n, 1000.0));
}

static void test_saturation(void)
{
    double lv, h;
    uint32_t i;
    h = sat_h3(10u, &lv);
    T_CHECK(h <= -60.0, "saturation 10 %%: 3rd harmonic %.1f dBc (<= -60)", h);
    T_CHECK(fabs(lv) <= 1.0, "level %.2f dB (+-1)", lv);
    h = sat_h3(50u, &lv);
    T_CHECK(fabs(lv) <= 1.0, "saturation 50 %%: level %.2f dB (+-1), h3 %.1f dBc", lv, h);
    h = sat_h3(100u, &lv);
    T_CHECK(h >= -30.0, "saturation 100 %%: 3rd harmonic %.1f dBc (>= -30)", h);
    T_CHECK(fabs(lv) <= 1.0, "level %.2f dB (+-1)", lv);
    T_CHECK(fabsf(W.s_drive_e - 7.9432823f) < 0.08f, "drive +18 dB (%f)", W.s_drive_e);
    printf("     saturation: 3rd harmonic of -12 dBFS 1 kHz at 100 %% %.1f dBc\n", h);
    /* bounded at 100 % for any finite input */
    {
        npiq_master_signal b = alone(NPIQ_WEAR_SAT, 100u);
        float top = 0.0f;
        npiq_wear_init(&W);
        npiq_wear_set(&W, &b);
        for (i = 0; i < 2u * 100000u; i++) {
            uint32_t r = rnd() % 4u;
            xa[i] = r == 0u ? frand(1e30) : r == 1u ? frand(1.0) : r == 2u ? frand(3.0) : 1.5f + frand(1e-4);
        }
        run(&W, xa, 100000u, 97u);
        for (i = 2u * 8192u; i < 2u * 100000u; i++)
            top = fabsf(xa[i]) > top ? fabsf(xa[i]) : top;
        T_CHECK(top <= 1.0f, "|y| <= 1 at 100 %% (%g)", (double)top);
    }
    /* the ADAA at the knee: every frame crosses u = 1.5 by a tiny random step, where F's difference quotient loses
     * its digits; the output stays within 1e-3 of the exact mean of S over [u1, u] (in double) */
    {
        npiq_master_signal b = alone(NPIQ_WEAR_SAT, 100u);
        double worst = 0.0;
        float g, u1;
        npiq_wear_init(&W);
        npiq_wear_set(&W, &b);
        for (i = 0; i < 8192u; i++)
            xa[2u * i] = xa[2u * i + 1u] = 0.0f;
        run(&W, xa, 8192u, 256u);
        g = W.s_drive;
        T_CHECK(W.s_drive_i == 0.0f, "settled");
        for (i = 0; i < 20000u; i++) {
            float d = 1e-7f + (float)rnd() / (float)RAND_MAX * 4e-4f;
            xa[2u * i] = xa[2u * i + 1u] = (1.5f + ((i & 1u) ? d : -d)) / g;
        }
        u1 = W.s_u[0];
        run(&W, xa + 0, 0u, 1u);
        memcpy(x0, xa, 2u * 20000u * sizeof(float));
        run(&W, xa, 20000u, 256u);
        for (i = 0; i < 20000u; i++) {
            float u = g * x0[2u * i];
            double a = u1, c = u, want;
            if (a == c)
                want = c > 1.5 ? 1.0 : c - 4.0 / 27.0 * c * c * c;
            else {
                double fa = fabs(a) > 1.5 ? fabs(a) - 0.5625 : a * a * (0.5 - a * a / 27.0);
                double fc = fabs(c) > 1.5 ? fabs(c) - 0.5625 : c * c * (0.5 - c * c / 27.0);
                want = (fc - fa) / (c - a);
            }
            if (i > 0u) {
                double e = fabs(xa[2u * i] / W.s_post - want);
                worst = e > worst ? e : worst;
            }
            u1 = u;
        }
        T_CHECK(worst < 1e-3, "ADAA across the knee within 1e-3 of the exact mean (%g)", worst);
    }
}

static void test_rate(void)
{
    npiq_master_signal b = alone(NPIQ_WEAR_RATE, 100u);
    const uint32_t n = 441176u;
    uint32_t i, changes = 0;
    double r;
    npiq_wear_init(&W);
    npiq_wear_set(&W, &b);
    for (i = 0; i < 2u * n; i++)
        xa[i] = frand(1.0);
    run(&W, xa, n, 256u);
    for (i = 1; i < n; i++)
        changes += xa[2u * i] != xa[2u * i - 2u];
    r = changes / ((double)n / FS);
    T_CHECK(fabs(r - 2000.0) <= 20.0, "rate 100 %%: held at %.1f Hz (2 kHz +-1 %%)", r);
    /* 50 %: Fs (2000 / Fs)^0.5 */
    b = alone(NPIQ_WEAR_RATE, 50u);
    npiq_wear_init(&W);
    npiq_wear_set(&W, &b);
    for (i = 0; i < 2u * n; i++)
        xa[i] = frand(1.0);
    run(&W, xa, n, 333u);
    for (changes = 0, i = 1; i < n; i++)
        changes += xa[2u * i] != xa[2u * i - 2u];
    r = changes / ((double)n / FS);
    T_CHECK(fabs(r / (FS * sqrt(2000.0 / FS)) - 1.0) <= 0.01, "rate 50 %%: %.1f Hz", r);
    /* the images of a 1 kHz sine at 2 kHz: 3 kHz = rate + 1 kHz */
    b = alone(NPIQ_WEAR_RATE, 100u);
    npiq_wear_init(&W);
    npiq_wear_set(&W, &b);
    sine(xa, 65536u + 4096u, 1000.0, 0.5, 0u);
    run(&W, xa, 65536u + 4096u, 256u);
    {
        double a1 = amp_at(xa + 8192, 65536u, 1000.0), a3 = amp_at(xa + 8192, 65536u, W.r_inc * FS + 1000.0);
        T_CHECK(db(a3 / a1) > -20.0, "the image at rate + 1 kHz: %.1f dBc", db(a3 / a1));
    }
}

static void test_bits(void)
{
    npiq_master_signal b = alone(NPIQ_WEAR_BITS, 100u);
    const uint32_t n = 100000u;
    float lv[64];
    uint32_t i, k, nl = 0, over = 0;
    npiq_wear_init(&W);
    npiq_wear_set(&W, &b);
    for (i = 0; i < n; i++)
        xa[2u * i] = xa[2u * i + 1u] = -1.0f + 2.0f * (float)i / (float)(n - 1u);
    run(&W, xa, n, 256u);
    for (i = 64u; i < n; i++) {             /* the first tick is still off */
        for (k = 0; k < nl; k++)
            if (lv[k] == xa[2u * i])
                break;
        if (k == nl) {
            if (nl < 64u)
                lv[nl++] = xa[2u * i];
            else
                over = 1;
        }
    }
    T_CHECK(!over && nl <= 17u, "bits 100 %%: %u levels on a full-scale ramp (<= 2^4 + 1)", nl);
    T_CHECK(nl >= 15u, "and close to 17 (%u)", nl);
    /* 50 %: 14 bits, error <= half a step */
    b = alone(NPIQ_WEAR_BITS, 50u);
    npiq_wear_init(&W);
    npiq_wear_set(&W, &b);
    for (i = 0; i < 2u * n; i++)
        xa[i] = x0[i] = frand(1.0);
    run(&W, xa, n, 256u);
    {
        double q = pow(2.0, 1.0 - 14.0), worst = 0.0;
        for (i = 64u; i < 2u * n; i++)
            worst = fabs(xa[i] - x0[i]) > worst ? fabs(xa[i] - x0[i]) : worst;
        T_CHECK(worst <= q / 2.0 * 1.0001 && worst > q / 4.0, "bits 50 %%: error %g, half step %g", worst, q / 2.0);
    }
}

static void test_wow(void)
{
    npiq_master_signal b = alone(NPIQ_WEAR_WOW, 100u);
    const uint32_t ticks = 30000u;          /* 21.8 s */
    double dmin = 1e9, dmax = -1e9, slope = 0.0, prev = 0.0;
    uint32_t t;
    npiq_wear_init(&W);
    npiq_wear_set(&W, &b);
    for (t = 0; t < ticks; t++) {
        double d;
        sine(xa, 32u, 1000.0, 0.25, 32u * t);
        run(&W, xa, 32u, 32u);
        d = W.w_d;
        if (t > 100u) {
            dmin = d < dmin ? d : dmin;
            dmax = d > dmax ? d : dmax;
            slope = fabs(d - prev) / 32.0 > slope ? fabs(d - prev) / 32.0 : slope;
        }
        prev = d;
    }
    T_CHECK(dmin >= 1.0 && dmax <= (double)NPIQ_WEAR_RING - 2.0, "the read stays in the ring (%.2f .. %.2f)", dmin,
            dmax);
    T_CHECK(fabs((dmax - dmin) / 2.0 - (1.0e-3 + 0.05e-3) * FS) < 0.03 * (1.05e-3 * FS),
            "depth +-%.2f frames (wow 1.0 ms + flutter 0.05 ms)", (dmax - dmin) / 2.0);
    /* the pitch swing: the delay's slope, wow 2 pi 0.6 x 1 ms (0.38 %) plus flutter 2 pi 7 x 0.05 ms (0.22 %) */
    {
        double want = 2.0 * PI * 0.6 * 1.0e-3 + 2.0 * PI * 7.0 * 0.05e-3;
        T_CHECK(fabs(slope / want - 1.0) < 0.1, "pitch swing +-%.3f %% (want %.3f %%: +-6.5 ct wow, +-3.8 ct flutter)",
                slope * 100.0, want * 100.0);
        printf("     wow/flutter: pitch swing +-%.3f %% (%.1f ct)\n", slope * 100.0, 1200.0 * log2(1.0 + slope));
    }
    T_CHECK(W.w_wet_e == 1.0f, "fully wet at 100 %%");
    /* the wow alone, apart from the flutter: half a period of 0.6 Hz moves the delay about 2 x 1 ms */
    T_CHECK(W.w_wr == 32u * ticks, "the ring written every frame while on");
}

static void test_noise(void)
{
    static const uint32_t pct[3] = { 10u, 50u, 100u };
    uint32_t p, i;
    for (p = 0; p < 3u; p++) {
        npiq_master_signal b = alone(NPIQ_WEAR_NOISE, pct[p]);
        const uint32_t n = 441176u;         /* 10 s */
        double want = -72.0 + 36.0 * pct[p] / 100.0, lin = pow(10.0, want / 20.0), ss = 0.0, rms;
        uint32_t cnt = 0, clicks = 0, t;
        npiq_wear_init(&W);
        npiq_wear_set(&W, &b);
        for (t = 0; t < n / 32u; t++) {     /* a tick at a time: count the clicks scheduled */
            uint32_t at;
            for (i = 0; i < 64u; i++)
                xa[2u * 32u * t + i] = 0.0f;
            npiq_wear_run(&W, xa + 2u * 32u * t, 32u);
            at = W.n_crk_at - (W.frame - 32u);
            clicks += at < 32u;
        }
        for (i = 2u * 8192u; i < 2u * 32u * (n / 32u); i++)
            if (fabs(xa[i]) < 3.2 * lin) {  /* the hiss peaks at 3 sigma; the clicks left out */
                ss += (double)xa[i] * xa[i];
                cnt++;
            }
        rms = db(sqrt(ss / cnt));
        T_CHECK(fabs(rms - want) <= 2.0, "hiss at %u %%: %.1f dBFS (want %.1f +-2)", pct[p], rms, want);
        {
            double rate = clicks / ((double)n / FS), wr = 20.0 * pct[p] / 100.0;
            T_CHECK(fabs(rate - wr) <= 0.2 * wr + (pct[p] == 10u ? 0.6 : 0.0), "crackle at %u %%: %.1f/s (want %.1f)",
                    pct[p], rate, wr);
        }
    }
    /* seeded at init: the same samples */
    {
        npiq_master_signal b = alone(NPIQ_WEAR_NOISE, 100u);
        npiq_wear_init(&W);
        npiq_wear_init(&V);
        npiq_wear_set(&W, &b);
        npiq_wear_set(&V, &b);
        memset(xa, 0, 2u * 50000u * sizeof(float));
        memset(xb, 0, 2u * 50000u * sizeof(float));
        run(&W, xa, 50000u, 256u);
        run(&V, xb, 50000u, 77u);
        T_CHECK(memcmp(xa, xb, 2u * 50000u * sizeof(float)) == 0, "the same init: the same noise");
        T_CHECK(W.n_rng != NPIQ_WEAR_SEED, "the noise ran");
    }
}

static void test_comp(void)
{
    npiq_master_signal b = alone(NPIQ_WEAR_COMP, 100u);
    const uint32_t n = 88235u;              /* 2 s at -6 dBFS after 1 s at -40 */
    double pk = 0.0;
    uint32_t i;
    npiq_wear_init(&W);
    npiq_wear_set(&W, &b);
    sine(xa, 44117u, 1000.0, 0.01, 0u);
    sine(xa + 2u * 44117u, n, 1000.0, 0.5, 44117u);
    run(&W, xa, 44117u + n, 256u);
    for (i = 44117u + n - 4411u; i < 44117u + n; i++)
        pk = fabs(xa[2u * i]) > pk ? fabs(xa[2u * i]) : pk;
    T_CHECK(fabs(db(pk) - -10.2) <= 1.0, "compressor 100 %%: -6 dBFS settles at %.2f dBFS (-10.2 +-1)", db(pk));
    /* 50 %: threshold -12, ratio 5.5, make-up 6 dB: -12 + 6 / 5.5 + 6 = -4.91 dBFS */
    b = alone(NPIQ_WEAR_COMP, 50u);
    npiq_wear_init(&W);
    npiq_wear_set(&W, &b);
    sine(xa, 44117u + n, 1000.0, 0.5, 0u);
    run(&W, xa, 44117u + n, 256u);
    for (pk = 0.0, i = 44117u + n - 4411u; i < 44117u + n; i++)
        pk = fabs(xa[2u * i]) > pk ? fabs(xa[2u * i]) : pk;
    T_CHECK(fabs(db(pk) - -4.91) <= 1.0, "compressor 50 %%: %.2f dBFS (-4.91 +-1)", db(pk));
    /* the detector: attack 1 ms and release 100 ms time constants (+-20 %), a step of DC */
    {
        uint32_t ta = 0, tr = 0;
        b = alone(NPIQ_WEAR_COMP, 100u);
        npiq_wear_init(&W);
        npiq_wear_set(&W, &b);
        for (i = 0; i < 64u; i++)
            xa[i] = 0.0f;
        run(&W, xa, 32u, 32u);
        for (i = 0; i < 20000u; i++) {
            xa[0] = xa[1] = 0.5f;
            npiq_wear_run(&W, xa, 1u);
            if (!ta && W.c_env >= 0.5f * (1.0f - 0.36787944f))
                ta = i + 1u;
        }
        for (i = 0; i < 40000u; i++) {
            xa[0] = xa[1] = 0.0f;
            npiq_wear_run(&W, xa, 1u);
            if (!tr && W.c_env <= 0.5f * 0.36787944f)
                tr = i + 1u;
        }
        T_CHECK(fabs(ta / (1e-3 * FS) - 1.0) <= 0.2, "attack %.2f ms (1 ms +-20 %%)", ta / FS * 1e3);
        T_CHECK(fabs(tr / (0.1 * FS) - 1.0) <= 0.2, "release %.1f ms (100 ms +-20 %%)", tr / FS * 1e3);
        for (i = 0; i < 400000u; i++) {
            xa[0] = xa[1] = 0.0f;
            npiq_wear_run(&W, xa, 1u);
        }
        T_CHECK(W.c_env == 0.0f, "the detector snaps to 0 (no subnormals)");
    }
}

/* ---- AC-4 ---- */

static void test_log2(void)
{
    double worst = 0.0;
    uint32_t i;
    for (i = 0; i < 200000u; i++) {
        double x = pow(10.0, -29.9 + 59.8 * (double)i / 199999.0);
        double e = fabs((double)npiq_log2((float)x) - log2((double)(float)x));
        worst = e > worst ? e : worst;
    }
    T_CHECK(worst < 1e-4, "npiq_log2 within 1e-4 of libm over 1e-30 .. 1e30 (%.2e)", worst);
    T_CHECK(npiq_log2(0.0f) == -100.0f && npiq_log2(-1.0f) == -100.0f && npiq_log2((float)NAN) == -100.0f,
            "0, negative, NaN: -100");
    T_CHECK(npiq_log2(1e-31f) == -100.0f && npiq_log2(1e-40f) == -100.0f, "below 1e-30 and subnormal: -100");
    T_CHECK(npiq_log2((float)INFINITY) == 128.0f, "Inf: 128");
    T_CHECK(npiq_log2(1.0f) == 0.0f && npiq_log2(2.0f) == 1.0f && npiq_log2(0.5f) == -1.0f, "exact at powers of 2");
    printf("     npiq_log2: worst error %.2e\n", worst);
}

/* the same changes at the same frames, rendered in different call sizes: bit for bit */
static void render_changes(npiq_wear *w, float *x, uint32_t n, uint32_t block, int random)
{
    static const uint32_t at[6] = { 3001u, 20017u, 40000u, 61111u, 90005u, 130013u };
    npiq_master_signal c[6];
    uint32_t done = 0, k = 0;
    c[0] = blk(100u, -1, 30, -1, -1, -1, -1);
    c[1] = blk(20u, -1, -1, -1, 100, -1, -1);
    c[2] = blk(0u, -1, -1, -1, -1, -1, -1);
    c[3] = blk(66u, -1, -1, 75, -1, -1, 100);
    c[4] = blk(100u, -1, -1, -1, -1, -1, -1);
    c[5] = blk(0u, 0, 0, 0, 0, 0, 0);
    npiq_wear_init(w);
    {
        npiq_master_signal s = blk(60u, -1, -1, -1, -1, -1, -1);
        npiq_wear_set(w, &s);
    }
    while (done < n) {
        uint32_t m = random ? 1u + rnd() % 512u : block;
        if (m > n - done)
            m = n - done;
        if (k < 6u && done < at[k] && m > at[k] - done)
            m = at[k] - done;
        if (k < 6u && done == at[k])
            npiq_wear_set(w, &c[k++]);
        npiq_wear_run(w, x + 2u * done, m);
        done += m;
    }
}

static void test_blocks(void)
{
    static const uint32_t bs[6] = { 7u, 64u, 128u, 256u, 1000u, 4096u };
    const uint32_t n = 160000u;
    uint32_t i, b;
    for (i = 0; i < n; i++) {
        float v = (float)(0.4 * sin(2.0 * PI * 220.0 * i / FS) + 0.3 * sin(2.0 * PI * 3100.0 * i / FS));
        x0[2u * i] = v;
        x0[2u * i + 1u] = -0.7f * v;
    }
    memcpy(xa, x0, 2u * n * sizeof(float));
    render_changes(&W, xa, n, 1u, 0);
    for (b = 0; b < 7u; b++) {
        memcpy(xb, x0, 2u * n * sizeof(float));
        render_changes(&V, xb, n, b < 6u ? bs[b] : 0u, b == 6u);
        T_CHECK(memcmp(xa, xb, 2u * n * sizeof(float)) == 0, "block %s%u = block 1, bit for bit",
                b == 6u ? "random " : "", b < 6u ? bs[b] : 0u);
    }
    T_CHECK(W.on == 0u && W.want == 0u, "ends off");
}

/* ramp out: the last frame processed is within 1e-3 of the dry bus, so the skip adds no step */
static void test_ramp_out(void)
{
    npiq_master_signal on = blk(60u, -1, -1, -1, -1, -1, -1), off = blk(0u, -1, -1, -1, -1, -1, -1);
    uint32_t i, last = 0;
    double e = 1.0, worst = 0.0;
    npiq_wear_init(&W);
    npiq_wear_set(&W, &on);
    sine(xa, 20000u, 1000.0, 0.25118864, 0u);
    run(&W, xa, 20000u, 256u);
    npiq_wear_set(&W, &off);
    for (i = 0; i < 40000u; i++) {
        float x;
        sine(xa, 1u, 1000.0, 0.25118864, 20000u + i);
        x = xa[0];
        npiq_wear_run(&W, xa, 1u);
        if (W.on != 0u) {
            e = fabs(xa[0] - x);
            last = i;
        }
    }
    T_CHECK(last > 0u && last < 39000u, "WEAR off after %u frames", last);
    T_CHECK(e <= 1e-3, "the last frame processed %.2e from the dry bus (<= 1e-3: no step at the skip)", e);
    /* no zipper: during the ramp out the frame-to-frame change of y - x stays within what the stages do at full
     * (the coefficients move across each tick, never in a step) */
    {
        double full = 0.0;
        npiq_wear_init(&W);
        on = blk(0u, 100, 0, 0, 100, 0, 100);
        npiq_wear_set(&W, &on);
        sine(xa, 40000u, 1000.0, 0.25118864, 0u);
        memcpy(x0, xa, 2u * 40000u * sizeof(float));
        run(&W, xa, 40000u, 256u);
        for (i = 20001u; i < 40000u; i++) {
            double d = fabs((xa[2u * i] - x0[2u * i]) - (xa[2u * i - 2u] - x0[2u * i - 2u]));
            full = d > full ? d : full;
        }
        npiq_wear_set(&W, &off);
        sine(xa, 20000u, 1000.0, 0.25118864, 40000u);
        memcpy(x0, xa, 2u * 20000u * sizeof(float));
        run(&W, xa, 20000u, 256u);
        for (i = 1; i < 20000u; i++) {
            double d = fabs((xa[2u * i] - x0[2u * i]) - (xa[2u * i - 2u] - x0[2u * i - 2u]));
            worst = d > worst ? d : worst;
        }
        printf("     ramp out (saturation, wow, compressor at 100 %%): largest frame-to-frame change of y - x %.3e, "
               "at full %.3e\n", worst, full);
        T_CHECK(worst <= 1.1 * full, "no zipper in the ramp out (%.3e against %.3e at full)", worst, full);
    }
}

/* turn-on from cleared state: no stale audio in the ring, the detector at 0, the S&H at the current input */
static void test_turn_on(void)
{
    npiq_master_signal on = alone(NPIQ_WEAR_WOW, 100u), off = alone(NPIQ_WEAR_WOW, 0u);
    uint32_t i;
    float top = 0.0f;
    npiq_wear_init(&W);
    npiq_wear_set(&W, &on);
    sine(xa, 20000u, 300.0, 0.9, 0u);
    run(&W, xa, 20000u, 256u);
    npiq_wear_set(&W, &off);
    sine(xa, 20000u, 300.0, 0.9, 20000u);
    run(&W, xa, 20000u, 256u);
    T_CHECK(W.on == 0u, "off");
    npiq_wear_set(&W, &on);                /* back on, on silence: the old audio never comes out */
    memset(xa, 0, 2u * 20000u * sizeof(float));
    run(&W, xa, 20000u, 256u);
    for (i = 0; i < 2u * 20000u; i++)
        top = fabsf(xa[i]) > top ? fabsf(xa[i]) : top;
    T_CHECK(top == 0.0f, "wow back on over silence: silence (%g)", (double)top);
    /* the compressor's detector and gain start cleared */
    on = alone(NPIQ_WEAR_COMP, 100u);
    off = alone(NPIQ_WEAR_COMP, 0u);
    npiq_wear_init(&W);
    npiq_wear_set(&W, &on);
    sine(xa, 20000u, 1000.0, 0.9, 0u);
    run(&W, xa, 20000u, 256u);
    npiq_wear_set(&W, &off);
    run(&W, xa, 20000u, 256u);
    T_CHECK(W.c_env > 0.1f && W.on == 0u, "off with the detector left high (%f)", W.c_env);
    npiq_wear_set(&W, &on);
    for (i = 0; i < 64u; i++)
        xa[i] = 0.001f;
    run(&W, xa, 32u, 32u);
    T_CHECK(W.c_env < 0.01f, "back on: the detector from 0 (%f)", W.c_env);
    T_CHECK(fabsf(xa[62] / 0.001f - W.c_gain_e) < 1e-3f && fabsf(W.c_gain_e - 1.1764f) < 0.01f,
            "the gain from 1: the first tick's make-up only (%g)", (double)(xa[62] / 0.001f));
    /* the S&H holds the current input at turn-on */
    on = alone(NPIQ_WEAR_RATE, 100u);
    npiq_wear_init(&W);
    for (i = 0; i < 64u; i++)
        xa[i] = 0.25f;
    xa[0] = 0.5f;
    xa[1] = -0.5f;
    npiq_wear_set(&W, &on);
    run(&W, xa, 32u, 32u);
    T_CHECK(xa[0] == 0.5f && xa[1] == -0.5f && xa[2] == 0.5f, "the first held sample is the current input");
}

static int finite_state(const npiq_wear *w)
{
    const float f[] = { w->tgt[0], w->tgt[1], w->tgt[2], w->tgt[3], w->tgt[4], w->tgt[5], w->amt[0], w->amt[1],
                        w->amt[2], w->amt[3], w->amt[4], w->amt[5], w->s_drive, w->s_drive_i, w->s_post, w->s_post_i,
                        w->s_dry, w->s_dry_i, w->s_drive_e, w->s_post_e, w->s_dry_e, w->s_u[0], w->s_u[1], w->r_inc,
                        w->r_ph, w->r_hold[0], w->r_hold[1], w->b_iq, w->b_q, w->w_d, w->w_d_i, w->w_wet, w->w_wet_i,
                        w->w_ph_wow, w->w_ph_flut, w->w_d_e, w->w_wet_e, w->n_lev, w->n_lp[0], w->n_lp[1],
                        w->n_crk_amp, w->c_env, w->c_gain, w->c_gain_i, w->c_gain_e };
    uint32_t i;
    for (i = 0; i < (uint32_t)(sizeof f / sizeof f[0]); i++)
        if (!isfinite(f[i]))
            return 0;
    return 1;
}

static void test_sanitise(void)
{
    npiq_master_signal b = blk(100u, -1, -1, -1, -1, -1, -1);
    uint32_t i, bad = 0;
    float top = 0.0f;
    npiq_wear_init(&W);
    npiq_wear_set(&W, &b);
    sine(xa, 30000u, 500.0, 0.5, 0u);
    for (i = 10000u; i < 10100u; i++)
        xa[2u * i] = (float)NAN;
    xa[2u * 10200u + 1u] = (float)INFINITY;
    xa[2u * 10300u] = -(float)INFINITY;
    xa[2u * 10400u] = 1e35f;
    run(&W, xa, 30000u, 256u);
    for (i = 0; i < 2u * 30000u; i++) {
        bad += !isfinite(xa[i]);
        top = fabsf(xa[i]) > top ? fabsf(xa[i]) : top;
    }
    T_CHECK(bad == 0u, "NaN, Inf, huge in: nothing non-finite out (%u)", bad);
    T_CHECK(top <= 32.0f, "bounded (%g)", (double)top);
    T_CHECK(finite_state(&W), "every state finite");
    {
        double a = amp_at(xa + 2u * 25000u, 4096u, 500.0);
        T_CHECK(a > 0.05, "the sine comes back after the burst (%.3f)", a);
    }
}

static void test_random(void)
{
    uint32_t c, i, bad = 0;
    double dmin = 1e9, dmax = 0.0;
    npiq_wear_init(&W);
    for (c = 0; c < 10000u; c++) {
        uint32_t m = 1u + rnd() % 300u;
        if (c == 0u || rnd() % 8u == 0u) {   /* the noise always on: every frame goes through the chain (WEAR off
                                              * passes the bus untouched, NaN included: test_off_identity) */
            npiq_master_signal b = blk(rnd() % 101u, -1, -1, -1, -1, -1, -1);
            for (i = 0; i < 6u; i++)
                if (rnd() % 3u == 0u)
                    b.stage[i] = (uint8_t)(rnd() % 101u);
            b.stage[NPIQ_WEAR_NOISE] = (uint8_t)(1u + rnd() % 100u);
            npiq_wear_set(&W, &b);
        }
        for (i = 0; i < 2u * m; i++) {
            uint32_t r = rnd() % 64u;
            xa[i] = r == 0u ? (float)NAN : r == 1u ? frand(1e33) : frand(1.5);
        }
        npiq_wear_run(&W, xa, m);
        for (i = 0; i < 2u * m; i++)
            bad += !isfinite(xa[i]);
        if (W.on & (1u << NPIQ_WEAR_WOW)) {
            dmin = W.w_d < dmin ? W.w_d : dmin;
            dmax = W.w_d > dmax ? W.w_d : dmax;
        }
        if (!finite_state(&W))
            bad++;
    }
    T_CHECK(bad == 0u, "10 000 random blocks: outputs and state finite (%u bad)", bad);
    T_CHECK(dmin >= 1.0 && dmax <= 126.0, "the wow read in the ring (%.2f .. %.2f)", dmin, dmax);
}

/* ---- the engine ---- */

static void start(npiq_engine *e, const npiq_pattern *p)
{
    npiq_init_instrument(e, SEED, NPIQ_DEMO_BEAT_BPM100, p);
    npiq_fm_patch_select(e, 4u);
    npiq_cloud_patch_select(e, 1u);
    npiq_transport(e, 1u);
}

static void publish(npiq_engine *e, void (*edit)(npiq_pattern *))
{
    npiq_pattern *p;
    (void)npiq_edit_sync(e);
    p = npiq_edit_begin(e);
    T_CHECK(p != NULL, "editable");
    if (!p)
        return;
    edit(p);
    T_CHECK(npiq_edit_publish(e) == 0, "published");
}

static void test_engine_take_and_keep(void)
{
    float amt[6];
    uint32_t k, fr, on;
    npiq_pattern_wear_demo(&P);
    start(&E, &P);
    T_CHECK(E.wear.want == 1u && E.wear_applies == 0u, "the pattern's WEAR in force at init, no apply counted");
    T_CHECK(fabsf(E.wear.tgt[0] - 1.0f) < 1e-6f && fabsf(E.wear.tgt[3] - 15.0f / 40.0f) < 1e-6f,
            "macro 60: saturation 1, wow 0.375");
    for (k = 0; k < 40u; k++)
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    T_CHECK(E.wear.frame == 40u * 256u, "the frame count");
    publish(&E, npiq_pattern_wear_edit);
    npiq_render(&E, buf, 7u, NPIQ_MASTER_UNITY);
    T_CHECK(E.wear_applies == 1u && fabsf(E.wear.tgt[1] - 0.3f) < 1e-6f && E.wear.tgt[5] == 1.0f,
            "the edit taken once (rate held at 0.3, the compressor at 1)");
    for (k = 0; k < 20u; k++)
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    T_CHECK(E.wear_applies == 1u, "an unchanged block applies nothing");
    for (k = 0; k < 6u; k++)
        amt[k] = E.wear.amt[k];
    on = E.wear.on;
    fr = E.wear.frame;
    npiq_panic(&E);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    npiq_transport(&E, 1u);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    npiq_transport(&E, 0u);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    npiq_fm_patch_select(&E, 2u);
    npiq_cloud_patch_select(&E, 3u);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    for (k = 0; k < 6u; k++)
        T_CHECK(E.wear.amt[k] == amt[k], "panic, stop, patch keep stage %u's amount", k);
    T_CHECK(E.wear.on == on && E.wear.frame == fr + 4u * 256u && E.wear_applies == 1u,
            "and its stages, its frame count; nothing taken");
    T_CHECK(E.wear.c_env > 0.0f || E.wear.n_rng != NPIQ_WEAR_SEED, "its state runs on");
    /* init clears it */
    npiq_pattern_demo_beat(&P);
    start(&E, &P);
    npiq_wear_init(&W);
    T_CHECK(E.wear.frame == 0u && E.wear.want == 0u && E.wear.on == 0u && E.wear.n_rng == W.n_rng &&
            E.wear.c_env == 0.0f, "init clears WEAR");
}

static void loud_wear(npiq_pattern *p)
{
    npiq_master_signal b = blk(0u, 0, 0, 0, 100, 100, 0);   /* wow and noise/crackle: they add to the bus */
    uint32_t t, k;
    for (k = 0; k < 16u; k += 4u) {
        p->trk[0].step[k].on = 1u;
        p->trk[0].step[k].kit = 0xFFu;
        p->trk[0].step[k].vel = 127u;
    }
    for (t = 0; t < NPIQ_MIX_TRACKS; t++) {
        npiq_track_signal s;
        memset(&s, 0, sizeof s);
        s.gain2 = 12;
        s.pan = 63;
        (void)npiq_pattern_signal_set(p, t, &s);
    }
    (void)npiq_pattern_master_set(p, &b);
}

/* WEAR is before the limiter (its make-up and clicks never pass the threshold) and MASTER is last */
static void test_engine_order(void)
{
    uint32_t c, i, over = 0, half = 0, loud = 0;
    int32_t top = (int32_t)(NPIQ_LIM_THR * 8388607.0 + 0.5), top2 = (int32_t)(NPIQ_LIM_THR * 0.5 * 8388607.0 + 1.0);
    npiq_pattern_demo_beat(&P);
    loud_wear(&P);
    start(&E, &P);
    start(&F, &P);
    for (c = 0; c < 400u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY / 2u);
        for (i = 0; i < 512u; i++) {
            over += buf[i] > top || buf[i] < -top;
            half += buf2[i] > top2 || buf2[i] < -top2;
            loud += buf[i] > top - 1000 || buf[i] < -(top - 1000);
        }
    }
    T_CHECK(loud > 20u, "the loud bus drives the limiter (%u frames near the threshold)", loud);
    T_CHECK(over == 0u, "nothing over the threshold, crackle included: WEAR is before the limiter (%u)", over);
    T_CHECK(half == 0u, "MASTER 1/2 after both (%u over half)", half);
    T_CHECK(E.wear.on == ((1u << NPIQ_WEAR_WOW) | (1u << NPIQ_WEAR_NOISE)), "wow and noise on (%x)", E.wear.on);
}

int main(void)
{
    srand(5022u);
    T_RUN(test_block_default_and_clamp);
    T_RUN(test_macro);
    T_RUN(test_off_identity);
    T_RUN(test_tick);
    T_RUN(test_stage_skip);
    T_RUN(test_saturation);
    T_RUN(test_rate);
    T_RUN(test_bits);
    T_RUN(test_wow);
    T_RUN(test_noise);
    T_RUN(test_comp);
    T_RUN(test_log2);
    T_RUN(test_blocks);
    T_RUN(test_ramp_out);
    T_RUN(test_turn_on);
    T_RUN(test_sanitise);
    T_RUN(test_random);
    T_RUN(test_engine_take_and_keep);
    T_RUN(test_engine_order);
    return T_EXIT();
}
