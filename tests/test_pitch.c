/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - tests for core/pitch/: TUNING tables and note-to-frequency (plan 04-01 AC-1..AC-3), and the per-voice
 * pitch modulation: DRIFT, glide, vibrato (AC-4..AC-7). libm is used here, as the oracle; core/ has none. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "t.h"
#include "../core/npiq.h"
#include "../core/pitch/tuning.h"
#include "../core/pitch/pmod.h"

#define T_PI 3.14159265358979323846
static const double FS = (double)NPIQ_FS_NUM / (double)NPIQ_FS_DEN;

static double cents_of(double ratio)
{
    return 1200.0 * log2(ratio);
}

/* AC-1: every factory table is the intervals it names */
static void ideal_table(int id, double out[12])
{
    static const double just[12] = { 1.0, 16.0 / 15, 9.0 / 8, 6.0 / 5, 5.0 / 4, 4.0 / 3, 45.0 / 32, 3.0 / 2,
                                     8.0 / 5, 5.0 / 3, 9.0 / 5, 15.0 / 8 };
    int d, k;
    for (d = 0; d < 12; d++)
        out[d] = 0.0;
    if (id == NPIQ_TUNING_JUST) {
        for (d = 0; d < 12; d++)
            out[d] = cents_of(just[d]) - 100.0 * d;
    } else if (id == NPIQ_TUNING_PYTHAGOREAN || id == NPIQ_TUNING_MEANTONE) {
        double fifth = id == NPIQ_TUNING_PYTHAGOREAN ? cents_of(1.5) : cents_of(5.0) / 4.0;
        for (k = -3; k <= 8; k++) {
            int deg = ((7 * k) % 12 + 12) % 12;
            double c = fmod(fifth * k, 1200.0);
            if (c < 0)
                c += 1200.0;
            out[deg] = c - 100.0 * deg;
        }
    }
}

static void test_factory_tables(void)
{
    int id, d;
    for (id = 0; id < (int)NPIQ_TUNING_FACTORY; id++) {
        const npiq_tuning *t = npiq_tuning_get(NULL, (uint32_t)id);
        double want[12];
        ideal_table(id, want);
        T_CHECK(t->off[0] == 0, "table %d degree 0 = %d", id, t->off[0]);
        for (d = 0; d < 12; d++) {
            double got = t->off[d] / 100.0;
            T_CHECK(fabs(got - want[d]) <= 0.005 + 1e-9, "table %d degree %d: %.4f, want %.4f", id, d, got, want[d]);
        }
    }
    /* spot values written here, not derived from the ratio list above (audit) */
    {
        struct { int id, deg; double cents; } spot[] = {
            { NPIQ_TUNING_JUST, 4, -13.69 }, { NPIQ_TUNING_JUST, 7, 1.96 }, { NPIQ_TUNING_PYTHAGOREAN, 4, 7.82 },
            { NPIQ_TUNING_MEANTONE, 7, -3.42 }, { NPIQ_TUNING_MEANTONE, 4, -13.69 },
        };
        unsigned i;
        for (i = 0; i < sizeof spot / sizeof spot[0]; i++) {
            double got = npiq_tuning_get(NULL, (uint32_t)spot[i].id)->off[spot[i].deg] / 100.0;
            T_CHECK(fabs(got - spot[i].cents) <= 0.01, "spot %u: %.4f, want %.2f", i, got, spot[i].cents);
        }
    }
}

/* AC-2: a note maps to the right frequency, within 0.1 cent, in every table, reference and note */
static void test_note_to_freq(void)
{
    npiq_tuning_bank bank;
    uint32_t id, ref, note;
    int e;
    double worst = 0.0;
    unsigned clamped = 0;
    npiq_tuning_bank_init(&bank);
    /* user tables: something not zero */
    for (id = NPIQ_TUNING_FACTORY; id < NPIQ_TUNINGS; id++) {
        int16_t off[12];
        uint32_t d;
        for (d = 0; d < 12; d++)
            off[d] = (int16_t)(d ? (int)((d * 3371u + id * 977u) % 40001u) - 20000 : 0);
        T_CHECK(npiq_tuning_set_user(&bank, id, off) == 0, "user %u", (unsigned)id);
    }
    for (id = 0; id < NPIQ_TUNINGS; id++) {
        const npiq_tuning *t = npiq_tuning_get(&bank, id);
        for (ref = 0; ref < 12; ref++)
            for (note = 0; note < 128; note++)
                for (e = -2400; e <= 2400; e += 300) {
                    float extra = (float)e + (e % 600 ? 0.37f : 0.0f);
                    uint32_t deg = (note + 12 - ref) % 12;
                    double want_c = 100.0 * ((double)note - 69) + t->off[deg] / 100.0 + extra;
                    double want_hz = 440.0 * pow(2.0, want_c / 1200.0);
                    float c = npiq_pitch_cents(t, ref, note, extra);
                    float inc = npiq_pitch_inc(c);
                    if (want_hz > 0.45 * FS) {
                        T_CHECK(inc == NPIQ_PITCH_INC_MAX, "clamp: table %u note %u extra %g: %g", (unsigned)id,
                                (unsigned)note, extra, inc);
                        clamped++;
                    } else {
                        double err = fabs(cents_of((double)inc * FS / want_hz));
                        if (err > worst)
                            worst = err;
                        T_CHECK(err < 0.1, "table %u ref %u note %u extra %g: %.4f cents off", (unsigned)id,
                                (unsigned)ref, (unsigned)note, extra, err);
                    }
                    if (deg == 0)   /* the reference keeps its 12-TET pitch */
                        T_CHECK(c == (float)(100 * ((int)note - 69)) + extra, "reference moved: %g", c);
                }
    }
    /* 12-TET exactly 12-TET */
    for (note = 0; note < 128; note++) {
        double want_hz = 440.0 * pow(2.0, ((double)note - 69) / 12.0);
        double err = fabs(cents_of((double)npiq_pitch_inc(npiq_pitch_cents(npiq_tuning_get(&bank, 0), 0, note,
                                                                            0.0f)) * FS / want_hz));
        T_CHECK(err < 0.1, "12-TET note %u: %.4f cents", (unsigned)note, err);
    }
    T_CHECK(clamped > 0, "the clamp was never reached");
    T_CHECK(npiq_pitch_inc(-1.0e6f) == NPIQ_PITCH_INC_MIN && npiq_pitch_inc(1.0e6f) == NPIQ_PITCH_INC_MAX, "extreme cents");
    printf("    note to frequency: worst %.4f cents, %u clamped at 0.45 Fs\n", worst, clamped);
}

/* AC-3: user tables are safe to write */
static void test_user_tables(void)
{
    npiq_tuning_bank bank;
    int16_t off[12] = { 5, 20001, -20001, 32767, -32768, 100, 0, 0, 0, 0, 0, -20000 };
    const npiq_tuning *t;
    uint32_t d;
    npiq_tuning_bank_init(&bank);
    for (d = 0; d < NPIQ_TUNING_USER; d++) {
        uint32_t k;
        for (k = 0; k < 12; k++)
            T_CHECK(bank.user[d].off[k] == 0, "init user %u", (unsigned)d);
    }
    T_CHECK(npiq_tuning_set_user(&bank, 9, off) == 5, "changed count");
    t = npiq_tuning_get(&bank, 9);
    T_CHECK(t->off[0] == 0 && t->off[1] == 20000 && t->off[2] == -20000 && t->off[3] == 20000 &&
            t->off[4] == -20000 && t->off[5] == 100 && t->off[11] == -20000, "clamped values");
    for (d = 0; d < NPIQ_TUNING_FACTORY; d++) {
        const npiq_tuning before = *npiq_tuning_get(&bank, d);
        T_CHECK(npiq_tuning_set_user(&bank, d, off) == -1, "factory %u writable", (unsigned)d);
        T_CHECK(memcmp(&before, npiq_tuning_get(&bank, d), sizeof before) == 0, "factory %u changed", (unsigned)d);
    }
    T_CHECK(npiq_tuning_set_user(&bank, 16, off) == -1, "index 16 writable");
    T_CHECK(npiq_tuning_set_user(NULL, 9, off) == -1, "NULL bank");
    T_CHECK(npiq_tuning_get(&bank, 16) == npiq_tuning_get(&bank, 0), "index 16 is not 12-TET");
    T_CHECK(npiq_tuning_get(&bank, 0xFFFFFFFFu) == npiq_tuning_get(&bank, 0), "index max is not 12-TET");
    T_CHECK(npiq_tuning_get(NULL, 9) == npiq_tuning_get(NULL, 0), "no bank: user index is not 12-TET");
}

/* ---- pmod ------------------------------------------------------------------------------------------------- */

#define TEN_MIN ((uint32_t)(600.0 * FS))
#define BUF 4096u

static npiq_pmod_cfg cfg_of(unsigned ddepth, unsigned drate, unsigned glide, unsigned vdepth, unsigned vrate,
                            unsigned vdelay, uint32_t seed)
{
    npiq_pmod_cfg c;
    memset(&c, 0, sizeof c);
    c.drift_depth = (uint8_t)ddepth;
    c.drift_rate = (uint16_t)drate;
    c.glide_ms = (uint16_t)glide;
    c.vib_depth = (uint8_t)vdepth;
    c.vib_rate = (uint16_t)vrate;
    c.vib_delay_ms = (uint16_t)vdelay;
    c.seed = seed;
    return c;
}

/* the DRIFT at every tick over `ticks` ticks (the output at j = 0 is the tick's value), base pitch 0 */
static float *drift_ticks(unsigned depth, unsigned rate, uint32_t seed, uint32_t ticks)
{
    static float buf[BUF];
    npiq_pmod m;
    npiq_pmod_cfg c = cfg_of(depth, rate, 0, 0, 100, 0, seed);
    float *out = malloc(sizeof(float) * ticks);
    uint32_t t = 0;
    npiq_pmod_init(&m, &c, 0.0f);
    while (t < ticks) {
        uint32_t i, n = BUF / NPIQ_PMOD_TICK;
        if (n > ticks - t)
            n = ticks - t;
        npiq_pmod_run(&m, n * NPIQ_PMOD_TICK, buf);
        for (i = 0; i < n; i++)
            out[t + i] = buf[i * NPIQ_PMOD_TICK];
        t += n;
    }
    return out;
}

/* in-place radix-2 FFT (n a power of 2) */
static void fft(double *re, double *im, unsigned n)
{
    unsigned i, j, len;
    for (i = 1, j = 0; i < n; i++) {
        unsigned bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) {
            double t = re[i]; re[i] = re[j]; re[j] = t;
            t = im[i]; im[i] = im[j]; im[j] = t;
        }
    }
    for (len = 2; len <= n; len <<= 1) {
        double a = -2.0 * T_PI / len;
        for (i = 0; i < n; i += len)
            for (j = 0; j < len / 2; j++) {
                double wr = cos(a * j), wi = sin(a * j);
                double xr = re[i + j + len / 2] * wr - im[i + j + len / 2] * wi;
                double xi = re[i + j + len / 2] * wi + im[i + j + len / 2] * wr;
                re[i + j + len / 2] = re[i + j] - xr;
                im[i + j + len / 2] = im[i + j] - xi;
                re[i + j] += xr;
                im[i + j] += xi;
            }
    }
}

/* share of the power above f_cut: block-average to ~64 R, Welch with 1024-point Hann segments, 50 % overlap */
static double power_above(const float *x, uint32_t ticks, double rate_hz, double f_cut)
{
    double ft = FS / NPIQ_PMOD_TICK;
    unsigned mdec = (unsigned)(ft / (64.0 * rate_hz) + 0.5), seg = 1024, nd, s, k;
    double *d, re[1024], im[1024], hi = 0.0, all = 0.0, fd;
    if (mdec < 1)
        mdec = 1;
    fd = ft / mdec;
    nd = ticks / mdec;
    d = malloc(sizeof(double) * nd);
    for (s = 0; s < nd; s++) {
        double a = 0.0;
        for (k = 0; k < mdec; k++)
            a += x[s * mdec + k];
        d[s] = a / mdec;
    }
    if (nd < seg) {
        free(d);
        return -1.0;
    }
    for (s = 0; s + seg <= nd; s += seg / 2) {
        for (k = 0; k < seg; k++) {
            re[k] = d[s + k] * (0.5 - 0.5 * cos(2.0 * T_PI * k / seg));
            im[k] = 0.0;
        }
        fft(re, im, seg);
        for (k = 0; k <= seg / 2; k++) {
            double p = re[k] * re[k] + im[k] * im[k];
            all += p;
            if (k * fd / seg > f_cut)
                hi += p;
        }
    }
    free(d);
    return hi / all;
}

/* AC-4: DRIFT is a bounded, seeded, slow walk */
static void test_drift(void)
{
    static const unsigned depths[] = { 10, 50, 100 };
    static const unsigned rates[] = { 5, 30, 100, 1000 };
    static const uint32_t seeds[] = { 1u, 0xC0FFEEu, 0x6E706971u };
    uint32_t ticks = TEN_MIN / NPIQ_PMOD_TICK;
    unsigned di, ri, si;
    uint32_t t;
    /* depth 0: exactly 0 */
    {
        float *x = drift_ticks(0, 100, 7, ticks / 10);
        int nz = 0;
        for (t = 0; t < ticks / 10; t++)
            nz += x[t] != 0.0f;
        T_CHECK(nz == 0, "depth 0 moved %d ticks", nz);
        free(x);
    }
    for (di = 0; di < 3; di++)
        for (ri = 0; ri < 4; ri++)
            for (si = 0; si < 3; si++) {
                float *x = drift_ticks(depths[di], rates[ri], seeds[si], ticks);
                double ss = 0.0, mx = 0.0;
                for (t = 0; t < ticks; t++) {
                    double a = fabs(x[t]);
                    ss += (double)x[t] * x[t];
                    if (a > mx)
                        mx = a;
                }
                T_CHECK(mx <= depths[di], "D %u R %u: |drift| %.4f", depths[di], rates[ri], mx);
                T_CHECK(sqrt(ss / ticks) >= 0.25 * depths[di], "D %u R %u seed %u: RMS %.3f", depths[di],
                        rates[ri], (unsigned)seeds[si], sqrt(ss / ticks));
                if (di == 1 && si == 0) {
                    double share = power_above(x, ticks, rates[ri] * 0.01, 4.0 * rates[ri] * 0.01);
                    T_CHECK(share >= 0.0 && share < 0.05, "R %u: %.4f of the power above 4R", rates[ri], share);
                    printf("    drift R %.2f Hz: RMS %.3f of D, max %.3f, power above 4R %.4f\n", rates[ri] * 0.01,
                           sqrt(ss / ticks) / depths[di], mx / depths[di], share);
                }
                free(x);
            }
    /* same seed, same walk; different seeds, uncorrelated (R = 1 Hz, 10 minutes) */
    {
        float *a = drift_ticks(50, 100, 11, ticks), *b = drift_ticks(50, 100, 11, ticks),
              *c = drift_ticks(50, 100, 12345, ticks);
        double sab = 0, sa = 0, sc = 0, ma = 0, mc = 0, r;
        T_CHECK(memcmp(a, b, sizeof(float) * ticks) == 0, "same seed, different walk");
        for (t = 0; t < ticks; t++) {
            ma += a[t];
            mc += c[t];
        }
        ma /= ticks;
        mc /= ticks;
        for (t = 0; t < ticks; t++) {
            sab += (a[t] - ma) * (c[t] - mc);
            sa += (a[t] - ma) * (a[t] - ma);
            sc += (c[t] - mc) * (c[t] - mc);
        }
        r = sab / sqrt(sa * sc);
        T_CHECK(fabs(r) < 0.1, "seeds correlated: r = %.4f", r);
        printf("    drift seeds 11 / 12345 at 1 Hz: r = %.4f\n", r);
        free(a);
        free(b);
        free(c);
    }
}

/* run n samples of cents into out (n <= any) */
static void run_n(npiq_pmod *m, float *out, uint32_t n)
{
    while (n) {
        uint32_t k = n > BUF ? BUF : n;
        npiq_pmod_run(m, k, out);
        out += k;
        n -= k;
    }
}

/* AC-5: glide lands on time, linear, no overshoot; jumps are immediate */
static void test_glide(void)
{
    static const unsigned times[] = { 0, 1, 10, 31, 100, 2000, 10000 };
    static const unsigned offs[] = { 0, 1, 17, 31, 32, 45 };
    unsigned ti, oi;
    for (ti = 0; ti < sizeof times / sizeof times[0]; ti++)
        for (oi = 0; oi < sizeof offs / sizeof offs[0]; oi++) {
            npiq_pmod m;
            npiq_pmod_cfg c = cfg_of(0, 100, times[ti], 0, 100, 0, 1);
            uint32_t tsam = (uint32_t)(times[ti] * 0.001 * FS + 0.5), n = tsam + 4000, i, land = 0xFFFFFFFFu;
            float *out = malloc(sizeof(float) * n), prev;
            int mono = 1, over = 0, after = 1;
            npiq_pmod_init(&m, &c, 0.0f);
            run_n(&m, out, offs[oi]);
            npiq_pmod_note(&m, 0.0f, 0);
            npiq_pmod_note(&m, 1200.0f, 1);
            run_n(&m, out, n);
            prev = 0.0f;
            for (i = 0; i < n; i++) {
                if (out[i] < prev)
                    mono = 0;
                if (out[i] > 1200.0f || out[i] < 0.0f)
                    over = 1;
                if (land == 0xFFFFFFFFu && out[i] == 1200.0f)
                    land = i;
                if (land != 0xFFFFFFFFu && out[i] != 1200.0f)
                    after = 0;
                prev = out[i];
            }
            T_CHECK(land != 0xFFFFFFFFu, "T %u off %u: never landed", times[ti], offs[oi]);
            T_CHECK(labs((long)land - (long)tsam) <= 32, "T %u off %u: landed at %u, want %u +-32", times[ti],
                    offs[oi], (unsigned)land, (unsigned)tsam);
            T_CHECK(mono && !over && after, "T %u off %u: mono %d over %d after %d", times[ti], offs[oi], mono,
                    over, after);
            free(out);
        }
    /* a new target mid-glide starts from where the pitch is, same time */
    {
        npiq_pmod m;
        npiq_pmod_cfg c = cfg_of(0, 100, 1000, 0, 100, 0, 1);
        uint32_t tsam = (uint32_t)(FS + 0.5), half = tsam / 2, i, land = 0;
        float *out = malloc(sizeof(float) * (tsam * 3)), was;
        int mono = 1;
        npiq_pmod_init(&m, &c, 0.0f);
        npiq_pmod_note(&m, 1200.0f, 1);
        run_n(&m, out, half);
        was = out[half - 1];
        npiq_pmod_note(&m, -500.0f, 1);
        run_n(&m, out, tsam * 2);
        T_CHECK(fabs(out[0] - was) < 1200.0 / (tsam / 32.0) * 1.5, "retarget jumped: %g -> %g", was, out[0]);
        for (i = 1; i < tsam * 2; i++) {
            if (out[i] > out[i - 1])
                mono = 0;
            if (!land && out[i] == -500.0f)
                land = i;
        }
        T_CHECK(mono, "retarget not monotone");
        T_CHECK(labs((long)land - (long)tsam) <= 32, "retarget landed at %u, want %u", (unsigned)land,
                (unsigned)tsam);
        free(out);
    }
    /* a non-legato note is its target from its first sample, at any position in the tick */
    {
        unsigned oi2;
        for (oi2 = 0; oi2 < 40; oi2++) {
            npiq_pmod m;
            npiq_pmod_cfg c = cfg_of(0, 100, 2000, 0, 100, 0, 1);
            float out[64];
            unsigned i;
            npiq_pmod_init(&m, &c, 0.0f);
            run_n(&m, out, oi2);
            npiq_pmod_note(&m, 700.0f, 1);   /* gliding */
            run_n(&m, out, 50);
            npiq_pmod_note(&m, -300.0f, 0);
            run_n(&m, out, 64);
            for (i = 0; i < 64; i++)
                T_CHECK(out[i] == -300.0f, "off %u sample %u: %g", oi2, i, out[i]);
        }
    }
}

/* AC-6: vibrato after its delay */
static void test_vibrato(void)
{
    static const unsigned delays[] = { 0, 1, 600, 5000 };
    static const unsigned rates[] = { 10, 550, 1200 };
    unsigned di, ri;
    for (di = 0; di < 4; di++)
        for (ri = 0; ri < 3; ri++) {
            npiq_pmod m;
            npiq_pmod_cfg c = cfg_of(0, 100, 0, 100, rates[ri], delays[di], 1);
            uint32_t dsam = (uint32_t)(delays[di] * 0.001 * FS + 0.5), fade = (uint32_t)(0.2 * FS + 0.5);
            double rate = rates[ri] * 0.01, secs = 10.0 / rate + 0.5;
            uint32_t n = dsam + fade + (uint32_t)(secs * FS), i, first = 0xFFFFFFFFu, cross = 0, c0 = 0, c1 = 0;
            float *out = malloc(sizeof(float) * n), mx = 0.0f;
            npiq_pmod_init(&m, &c, 0.0f);
            run_n(&m, out, 13);
            npiq_pmod_note(&m, 0.0f, 0);
            run_n(&m, out, n);
            for (i = 0; i < n; i++) {
                if (out[i] != 0.0f && first == 0xFFFFFFFFu)
                    first = i;
                if (fabsf(out[i]) > mx)
                    mx = fabsf(out[i]);
                if (i > dsam + fade + 64 && (out[i - 1] < 0.0f) != (out[i] < 0.0f)) {
                    if (!cross)
                        c0 = i;
                    c1 = i;
                    cross++;
                }
            }
            T_CHECK(first >= dsam, "delay %u rate %u: moved at %u before %u", delays[di], rates[ri],
                    (unsigned)first, (unsigned)dsam);
            T_CHECK(first <= dsam + 33, "delay %u: started late at %u", delays[di], (unsigned)first);
            T_CHECK(mx <= 100.0f && mx >= 95.0f, "delay %u rate %u: peak %g", delays[di], rates[ri], mx);
            {   /* linear fade-in: the first quarter of the fade stays under a quarter of the depth (+ 1 tick) */
                float q = 0.0f;
                uint32_t e = first + fade / 4;
                for (i = first; i < e && i < n; i++)
                    if (fabsf(out[i]) > q)
                        q = fabsf(out[i]);
                T_CHECK(q <= 25.0f + 100.0f * 32.0f / fade + 0.01f, "delay %u rate %u: fade quarter %g",
                        delays[di], rates[ri], q);
            }
            if (cross > 2) {
                double f = (cross - 1) / 2.0 / ((c1 - c0) / FS);
                T_CHECK(fabs(f / rate - 1.0) < 0.01, "rate %u: measured %.4f Hz", rates[ri], f);
            }
            T_CHECK(cross > 2, "rate %u: %u crossings", rates[ri], (unsigned)cross);
            free(out);
        }
}

/* AC-7: block-size independence, the inc path against npiq_pitch_inc, and the settings' clamps */
static uint32_t rnd(uint32_t *s)
{
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return *s;
}

static void scripted(npiq_pmod *m, int inc, uint32_t block, uint32_t rseed, uint32_t total, float *out)
{
    static const uint32_t at[] = { 1000, 30011, 50000, 50001, 120777, 200000 };
    static const float to[] = { 1200.0f, -1200.0f, 300.0f, 1900.0f, -50.0f, 0.0f };
    static const int leg[] = { 1, 1, 0, 1, 0, 1 };
    uint32_t pos = 0, k = 0;
    while (pos < total) {
        uint32_t n = block ? block : 1u + rnd(&rseed) % 600u, lim = total - pos;
        if (k < 6 && at[k] - pos < n)
            n = at[k] - pos;
        if (n > lim)
            n = lim;
        if (k < 6 && pos == at[k]) {
            npiq_pmod_note(m, to[k], leg[k]);
            k++;
            continue;
        }
        if (inc)
            npiq_pmod_run_inc(m, n, out + pos);
        else
            npiq_pmod_run(m, n, out + pos);
        pos += n;
    }
}

static void test_blocks_and_inc(void)
{
    static const uint32_t blocks[] = { 1, 7, 64, 128, 256, 1000, 0 };
    uint32_t total = 300000, b, i;
    npiq_pmod_cfg c = cfg_of(60, 300, 10, 100, 1200, 0, 99);
    float *ref = malloc(sizeof(float) * total), *got = malloc(sizeof(float) * total);
    float *iref = malloc(sizeof(float) * total), *igot = malloc(sizeof(float) * total);
    double worst = 0.0;
    npiq_pmod m;
    npiq_pmod_init(&m, &c, 0.0f);
    scripted(&m, 0, 4096, 0, total, ref);
    npiq_pmod_init(&m, &c, 0.0f);
    scripted(&m, 1, 4096, 0, total, iref);
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        npiq_pmod_init(&m, &c, 0.0f);
        scripted(&m, 0, blocks[b], 77, total, got);
        T_CHECK(memcmp(ref, got, sizeof(float) * total) == 0, "cents differ at block %u", (unsigned)blocks[b]);
        npiq_pmod_init(&m, &c, 0.0f);
        scripted(&m, 1, blocks[b], 77, total, igot);
        T_CHECK(memcmp(iref, igot, sizeof(float) * total) == 0, "inc differs at block %u", (unsigned)blocks[b]);
    }
    for (i = 0; i < total; i++) {
        double e = fabs(cents_of((double)iref[i] / (double)npiq_pitch_inc(ref[i])));
        if (e > worst)
            worst = e;
    }
    T_CHECK(worst < 0.1, "inc path %.4f cents from npiq_pitch_inc", worst);
    printf("    inc path: worst %.4f cents (vibrato 100 ct at 12 Hz, 10 ms glides)\n", worst);
    /* n = 0 does nothing */
    {
        npiq_pmod a, z;
        npiq_pmod_init(&a, &c, 5.0f);
        z = a;
        npiq_pmod_run(&a, 0, NULL);
        npiq_pmod_run_inc(&a, 0, NULL);
        T_CHECK(memcmp(&a, &z, sizeof a) == 0, "n = 0 changed the state");
    }
    /* clamps */
    {
        npiq_pmod_cfg k = cfg_of(255, 0, 65535, 255, 0, 65535, 0);
        T_CHECK(npiq_pmod_cfg_clamp(&k) == 6, "clamp count");
        T_CHECK(k.drift_depth == 100 && k.drift_rate == 5 && k.glide_ms == 10000 && k.vib_depth == 100 &&
                k.vib_rate == 10 && k.vib_delay_ms == 5000, "clamped values");
        k = cfg_of(0, 2000, 0, 0, 5000, 0, 0);
        T_CHECK(npiq_pmod_cfg_clamp(&k) == 2 && k.drift_rate == 1000 && k.vib_rate == 1200, "upper rates");
    }
    free(ref);
    free(got);
    free(iref);
    free(igot);
}

/* npiq_pmod_hold (plan 04-02 Task 4): over any cuts inside a tick, notes (jumps and glides) anywhere, it returns what
 * npiq_pmod_run_inc puts in out[0] for the same cut at a boundary and first after a note (where the FM voice reads it),
 * and the state goes on the same (the in-tick ramp, inc, is the one thing it does not keep) */
static void test_hold(void)
{
    npiq_pmod_cfg c = cfg_of(60, 300, 40, 100, 600, 50, 7);
    npiq_pmod a, h;
    float buf[NPIQ_PMOD_TICK];
    uint32_t t, rng = 1u, bad = 0, badst = 0, read = 0, noted = 0;
    npiq_pmod_init(&a, &c, 0.0f);
    h = a;
    for (t = 0; t < 400000u;) {
        uint32_t k, room = NPIQ_PMOD_TICK - a.j;
        float x;
        rng = rng * 1664525u + 1013904223u;
        if ((rng >> 24) < 6u) {                      /* a note, sometimes legato */
            float tgt = (float)((int32_t)(rng >> 8 & 0xFFFu) - 2048);
            int leg = (int)(rng >> 20 & 1u);
            npiq_pmod_note(&a, tgt, leg);
            npiq_pmod_note(&h, tgt, leg);
            noted = 1;
        }
        k = 1u + (rng >> 12) % room;
        if (a.j == 0u || noted) {
            npiq_pmod_run_inc(&a, k, buf);
            x = npiq_pmod_hold(&h, k);
            read++;
            if (x != buf[0])
                bad++;
        } else {
            npiq_pmod_run_inc(&a, k, buf);
            (void)npiq_pmod_hold(&h, k);
        }
        noted = 0;
        if (a.j != h.j || a.since != h.since || a.a != h.a || a.b != h.b || a.inc_b != h.inc_b || a.base != h.base ||
            a.drift_b != h.drift_b || a.g_left != h.g_left || a.v_phase != h.v_phase)
            badst++;
        t += k;
    }
    T_CHECK(bad == 0 && read > 10000u, "npiq_pmod_hold differs from run_inc's first sample %u of %u times", bad, read);
    T_CHECK(badst == 0, "npiq_pmod_hold's state differs %u times", badst);
}

/* plan 07-01: the pitch offset. Clamped to +-NPIQ_PMOD_OFF_MAX; a change mid glide moves the glide's target, so it
 * lands on target + offset; a change with no glide moves the held pitch by the difference */
static void test_off(void)
{
    static float out[48000];
    npiq_pmod m;
    npiq_pmod_cfg c = cfg_of(0, 100, 100, 0, 100, 0, 1);
    c.off = 99;
    npiq_pmod_init(&m, &c, 0.0f);
    T_CHECK(m.off == (float)NPIQ_PMOD_OFF_MAX, "off clamped to +50 (%.1f)", m.off);
    c.off = -99;
    npiq_pmod_set(&m, &c);
    T_CHECK(m.off == -(float)NPIQ_PMOD_OFF_MAX, "off clamped to -50 (%.1f)", m.off);
    c.off = 0;
    npiq_pmod_init(&m, &c, 0.0f);
    npiq_pmod_note(&m, 0.0f, 0);
    npiq_pmod_note(&m, 1200.0f, 1);          /* a 100 ms glide up an octave */
    run_n(&m, out, 2000u);
    c.off = 30;
    npiq_pmod_set(&m, &c);                   /* mid glide */
    run_n(&m, out, 48000u);
    T_CHECK(out[47999] == 1230.0f, "the glide lands on its target + 30 (%.3f)", out[47999]);
    c.off = -20;
    npiq_pmod_set(&m, &c);
    run_n(&m, out, 64u);
    T_CHECK(out[63] == 1180.0f, "held: moved by the difference (%.3f)", out[63]);
}

int main(void)
{
    T_RUN(test_factory_tables);
    T_RUN(test_note_to_freq);
    T_RUN(test_user_tables);
    T_RUN(test_drift);
    T_RUN(test_glide);
    T_RUN(test_vibrato);
    T_RUN(test_blocks_and_inc);
    T_RUN(test_hold);
    T_RUN(test_off);
    return T_EXIT();
}
