/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the reverb (plan 05-03 Task 2: AC-3, AC-4 for the reverb). Numbers fixed in the plan before measuring;
 * the damp's top is 8 kHz, 0 = open (D-tone, docs/FX.md). */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/fx/fx.h"

#define FS (24000000.0 / 544.0)
#define PI 3.14159265358979323846
#define NMAX (12u * 44118u)
#define INC120 (12000u * 17u)

static npiq_fx X, Y;
static int16_t eline[NPIQ_ECHO_LEN], rline[NPIQ_REV_LEN], eline2[NPIQ_ECHO_LEN], rline2[NPIQ_REV_LEN];
static float se[NMAX], sr[NMAX], x[2u * NMAX], y[2u * NMAX];
static double e[NMAX], band[NMAX];

static npiq_fx_signal rblk(uint32_t decay, uint32_t damp, uint32_t ret)
{
    npiq_fx_signal b;
    b.echo_time = b.echo_sync = b.echo_fb = b.echo_tone = b.echo_ret = 0u;
    b.rev_decay = (uint8_t)decay;
    b.rev_damp = (uint8_t)damp;
    b.rev_ret = (uint8_t)ret;
    return b;
}

static void setup(npiq_fx *f, int16_t *el, int16_t *rl, npiq_fx_signal b)
{
    npiq_fx_init(f);
    (void)npiq_fx_attach(f, el, NPIQ_ECHO_LEN, rl, NPIQ_REV_LEN);
    f->tempo_now = INC120;
    npiq_fx_set(f, &b, 1u);
}

static void zero(float *v, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        v[i] = 0.0f;
}

static void run(npiq_fx *f, float *out, uint32_t n, uint32_t block)
{
    uint32_t done = 0;
    while (done < n) {
        uint32_t m = n - done < block ? n - done : block;
        npiq_fx_run(f, out + 2u * done, se + done, sr + done, m);
        done += m;
    }
}

/* the asked T60 of a decay value: 0.3 x (8 / 0.3)^(decay / 100) */
static double t60_of(uint32_t d)
{
    return 0.3 * pow(8.0 / 0.3, d / 100.0);
}

/* T60 from the Schroeder curve of h (n samples, from frame `from`) over -5 .. -35 dB, by a least-squares line */
static double t60_measure(const double *h, uint32_t from, uint32_t n)
{
    double tot = 0.0, sx = 0, sy = 0, sxx = 0, sxy = 0, cnt = 0;
    uint32_t i;
    for (i = n; i-- > from;) {
        tot += h[i] * h[i];
        e[i] = tot;
    }
    for (i = from; i < n; i++) {
        double db = 10.0 * log10(e[i] / tot + 1e-300);
        if (db <= -5.0 && db >= -35.0) {
            double t = (double)i / FS;
            sx += t;
            sy += db;
            sxx += t * t;
            sxy += t * db;
            cnt += 1.0;
        }
    }
    if (cnt < 10.0)
        return -1.0;
    return -60.0 / ((cnt * sxy - sx * sy) / (cnt * sxx - sx * sx));
}

/* the reverb's response to an excitation: an impulse (exc 0), or BURST frames of noise at +-0.5 (exc 1: the
 * interrupted-noise method, so the decay is measured well above the int16 lines' last steps) */
#define BURST 8820u
static void excite(uint32_t decay, uint32_t damp, uint32_t n, int exc)
{
    uint32_t i, s = 99u;
    for (i = 0; i < n; i++) {
        s = s * 1664525u + 1013904223u;
        se[i] = 0.0f;
        sr[i] = exc && i < BURST ? (float)((int32_t)(s >> 8) - 0x800000) / 16777216.0f : 0.0f;
    }
    if (!exc)
        sr[0] = 1.0f;
    zero(x, 2u * n);
    setup(&X, eline, rline, rblk(decay, damp, 100u));
    run(&X, x, n, 256u);
}

static void test_t60(void)
{
    static const uint32_t ds[] = { 0u, 37u, 70u, 100u };   /* 0.30, 1.01, 3.01, 8.00 s */
    uint32_t k, i;
    for (k = 0; k < 4u; k++) {
        double want = t60_of(ds[k]), got;
        uint32_t n = (uint32_t)(want * 1.1 * FS) + 4410u;
        n = n > NMAX ? NMAX : n;
        n = n + BURST > NMAX ? NMAX : n + BURST;
        excite(ds[k], 0u, n, 1);
        for (i = 0; i < n; i++)
            band[i] = (double)x[2u * i] + (double)x[2u * i + 1u];
        got = t60_measure(band, BURST + 200u, n);
        T_CHECK(fabs(got / want - 1.0) <= 0.15, "decay %u: T60 %.3f s, asked %.3f (+-15 %%)", ds[k], got, want);
        printf("    decay %3u: T60 asked %.3f s, measured %.3f s (%+.1f %%)\n", ds[k], want, got,
               100.0 * (got / want - 1.0));
    }
}

/* a band of h by a biquad bandpass (RBJ, constant 0 dB peak), in double: the test's own filter */
static void bandpass(const double *in, double *out, uint32_t n, double f0, double q)
{
    double w = 2.0 * PI * f0 / FS, al = sin(w) / (2.0 * q), a0 = 1.0 + al;
    double b0 = al / a0, b2 = -al / a0, a1 = -2.0 * cos(w) / a0, a2 = (1.0 - al) / a0;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    uint32_t i;
    for (i = 0; i < n; i++) {
        double v = b0 * in[i] + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = in[i];
        y2 = y1;
        y1 = v;
        out[i] = v;
    }
}

static double hbuf[NMAX];

static void test_damp(void)
{
    uint32_t n = (uint32_t)(3.2 * FS), i, dm;
    for (dm = 0; dm < 2u; dm++) {
        double lo, hi;
        excite(70u, dm ? 60u : 0u, n, 1);
        for (i = 0; i < n; i++)
            hbuf[i] = (double)x[2u * i] + (double)x[2u * i + 1u];
        bandpass(hbuf, band, n, 500.0, 2.0);
        lo = t60_measure(band, BURST + 400u, n);
        bandpass(hbuf, band, n, 8000.0, 2.0);
        hi = t60_measure(band, BURST + 400u, n);
        if (dm)
            T_CHECK(hi < 0.8 * lo, "damp 60: T60 at 8 kHz %.2f s < 500 Hz %.2f s", hi, lo);
        else
            T_CHECK(fabs(hi / lo - 1.0) < 0.15, "damp 0: T60 at 8 kHz %.2f s ~ 500 Hz %.2f s", hi, lo);
        printf("    damp %2u: T60 500 Hz %.2f s, 8 kHz %.2f s\n", dm ? 60u : 0u, lo, hi);
    }
}

static void test_density_and_width(void)
{
    uint32_t n = (uint32_t)(1.2 * FS), i, w, worst = 100000u;
    double sl = 0, srr = 0, slr = 0, rho;
    excite(70u, 30u, n, 0);
    for (w = 0; w < 45u; w++) {   /* 10 ms windows from 50 ms to 500 ms */
        uint32_t a = (uint32_t)((0.05 + 0.01 * w) * FS), b = (uint32_t)((0.06 + 0.01 * w) * FS), c = 0;
        double pk = 0.0;
        for (i = a; i < b; i++) {
            double v = fabs((double)x[2u * i]);
            pk = v > pk ? v : pk;
        }
        for (i = a; i < b; i++)
            c += fabs((double)x[2u * i]) >= pk * 1e-3;
        worst = c < worst ? c : worst;
    }
    T_CHECK(worst >= 10u, "density: >= 10 samples above -60 dB in every 10 ms window after 50 ms (worst %u)", worst);
    for (i = (uint32_t)(0.05 * FS); i < n; i++) {
        double l = x[2u * i], r = x[2u * i + 1u];
        sl += l * l;
        srr += r * r;
        slr += l * r;
    }
    rho = slr / sqrt(sl * srr);
    T_CHECK(fabs(rho) <= 0.5, "L/R correlation over the tail %.3f (|rho| <= 0.5)", rho);
    printf("    density: worst window %u samples; L/R correlation %.3f\n", worst, rho);
}

static void test_stable(void)
{
    uint32_t n = 60u * 44118u, call, i, bad = 0, s = 1u, wi = 0;
    float pk = 0.0f;
    static float o[2u * 256u], in_e[256], in_r[256];
    double win = 0.0, prev = 1e300;
    uint32_t grows = 0;
    setup(&X, eline, rline, rblk(100u, 0u, 100u));
    for (call = 0; call * 256u < n + 20u * 44118u; call++) {
        uint32_t at = call * 256u;
        for (i = 0; i < 256u; i++) {
            s = s * 1664525u + 1013904223u;
            in_e[i] = 0.0f;
            in_r[i] = at < n ? (float)((int32_t)(s >> 8) - 0x800000) / 8388608.0f : 0.0f;   /* full scale, then 0 */
        }
        for (i = 0; i < 512u; i++)
            o[i] = 0.0f;
        npiq_fx_run(&X, o, in_e, in_r, 256u);
        for (i = 0; i < 512u; i++) {
            float v = fabsf(o[i]);
            bad += !isfinite(o[i]);
            pk = v > pk ? v : pk;
            if (at >= n)
                win += (double)o[i] * o[i];
        }
        if (at >= n && ++wi == 86u) {   /* ~0.5 s windows after the input stops */
            grows += win > prev;
            prev = win;
            win = 0.0;
            wi = 0;
        }
    }
    T_CHECK(bad == 0u, "decay 100, full-scale noise for 60 s: no NaN/Inf (%u)", bad);
    T_CHECK(pk < 4.0f, "bounded (peak %.3f)", pk);
    T_CHECK(grows == 0u, "after it stops, the energy never grows (%u windows grew)", grows);
    T_CHECK(X.rev.quiet >= NPIQ_REV_QUIET, "and 20 s later the lines hold exact zeros (no limit cycle)");
    printf("    60 s full-scale noise at decay 100: peak %.3f\n", pk);
}

static void test_blocks(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 128u, 1000u };
    uint32_t n = 70000u, i, k, ok;
    uint32_t s = 7u;
    for (i = 0; i < n; i++) {
        s = s * 1664525u + 1013904223u;
        se[i] = 0.0f;
        sr[i] = (i % 9000u) < 900u ? (float)((int32_t)(s >> 8) - 0x800000) / 16777216.0f : 0.0f;
    }
    zero(x, 2u * n);
    setup(&X, eline, rline, rblk(60u, 40u, 100u));
    run(&X, x, n, 256u);
    for (k = 0; k < 5u; k++) {
        zero(y, 2u * n);
        setup(&Y, eline2, rline2, rblk(60u, 40u, 100u));
        run(&Y, y, n, blocks[k]);
        ok = memcmp(x, y, sizeof(float) * 2u * n) == 0;
        T_CHECK(ok, "block %u: bit for bit the 256-frame render", blocks[k]);
    }
}

static void test_skip(void)
{
    uint32_t n = 44118u, i, rest = 0;
    /* the return down: the tail stops being heard, the lines run on until quiet, then the reverb is skipped */
    for (i = 0; i < n; i++)
        se[i] = sr[i] = 0.0f;
    sr[0] = 1.0f;
    zero(x, 2u * n);
    setup(&X, eline, rline, rblk(20u, 0u, 100u));
    run(&X, x, 4410u, 256u);
    {
        npiq_fx_signal b = rblk(20u, 0u, 0u);
        npiq_fx_set(&X, &b, 0u);
    }
    for (i = 0; i < 400u && X.on; i++)
        npiq_fx_run(&X, x + 2u * 4410u, se + 4410u, sr + 4410u, 1024u);
    T_CHECK(X.on == 0u && X.rev.quiet >= NPIQ_REV_QUIET, "the tail runs out, then the reverb is skipped (%u calls)", i);
    for (i = 0; i < NPIQ_REV_LEN; i++)
        rest += rline[i] != 0;
    T_CHECK(rest == 0u, "its lines all zero when skipped (%u)", rest);
}

int main(void)
{
    T_RUN(test_t60);
    T_RUN(test_damp);
    T_RUN(test_density_and_width);
    T_RUN(test_stable);
    T_RUN(test_blocks);
    T_RUN(test_skip);
    return T_EXIT();
}
