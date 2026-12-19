/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - tests for the CLOUD voice and its pool (plan 04-04, AC-1, AC-2, AC-4, AC-5; docs/CLOUD.md).
 *
 * Usage: test_cloud [hash-file]   (writes the hash of a fixed render there, for the gcc = clang check) */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "t.h"
#include "../core/npiq.h"
#include "../core/util/dspmath.h"
#include "../core/voice/cloud.h"
#include "../core/voice/cloud_patches.h"
#include "../core/voice/fm.h"

#define FS_D ((double)NPIQ_FS_NUM / (double)NPIQ_FS_DEN)
#define MAXN 600000u
#define PI_D 3.14159265358979323846

static float buf[MAXN], buf2[MAXN];

static npiq_cloud_event ev_on(uint32_t off, uint32_t note, uint32_t vel)
{
    npiq_cloud_event e;
    memset(&e, 0, sizeof e);
    e.offset = (uint16_t)off;
    e.type = NPIQ_CLOUD_EV_ON;
    e.note = (uint8_t)note;
    e.vel = (uint8_t)vel;
    return e;
}

static npiq_cloud_event ev_off(uint32_t off, uint32_t note)
{
    npiq_cloud_event e = ev_on(off, note, 0);
    e.type = NPIQ_CLOUD_EV_OFF;
    return e;
}

/* a plain test patch: N oscillators, filter open, sustain full, no DRIFT */
static npiq_cloud_patch plain(uint32_t n, uint32_t wave)
{
    npiq_cloud_patch p;
    npiq_cloud_patch_init(&p);
    p.osc = (uint8_t)n;
    p.wave = (uint8_t)wave;
    p.amp.release = 50;
    p.pmod.drift_rate = 30;
    p.pmod.vib_rate = 450;
    return p;
}

/* render n samples into out (cleared first) in blocks of `block`, events at the first call */
static void render(npiq_cloud *cl, const npiq_cloud_event *ev, uint32_t nev, uint32_t n, uint32_t block, float *out)
{
    uint32_t pos = 0;
    memset(out, 0, n * sizeof *out);
    while (pos < n) {
        uint32_t k = n - pos < block ? n - pos : block;
        npiq_cloud_render(cl, pos == 0 ? ev : NULL, pos == 0 ? nev : 0, k, out + pos);
        pos += k;
    }
}

/* the mean frequency of x[a..b) from its rising zero crossings (linear interpolation) */
static double freq_of(const float *x, uint32_t a, uint32_t b)
{
    double first = -1.0, last = -1.0;
    uint32_t i, c = 0;
    for (i = a + 1; i < b; i++)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) {
            double t = (double)(i - 1) + (double)(-x[i - 1]) / (double)(x[i] - x[i - 1]);
            if (first < 0.0)
                first = t;
            last = t;
            c++;
        }
    return c > 2 ? (double)(c - 1) / ((last - first) / FS_D) : 0.0;
}

static uint32_t hash_f(const float *x, uint32_t n)
{
    uint32_t h = 2166136261u, i;
    for (i = 0; i < n; i++) {
        uint32_t u;
        memcpy(&u, &x[i], 4);
        h = (h ^ u) * 16777619u;
    }
    return h;
}

/* ---- dspmath and tables ---------------------------------------------------------------------------------------- */

/* the prewarp's tan without libm: relative error < 1e-5 over [0, 0.49] (written in dspmath.h) */
static void test_tan(void)
{
    double worst = 0.0;
    uint32_t i;
    for (i = 0; i <= 4900; i++) {
        double x = (double)i / 10000.0, want = tan(PI_D * x);
        double got = (double)npiq_tan_pi((float)x);
        double e = want > 0.0 ? fabs(got - want) / want : fabs(got);
        if (e > worst)
            worst = e;
    }
    T_CHECK(worst < 1e-5, "tan_pi relative error %.3g", worst);
    T_CHECK(npiq_tan_pi(-1.0f) == 0.0f && npiq_tan_pi(0.7f) == npiq_tan_pi(0.49f), "clamp");
    printf("     tan_pi: worst relative error %.3g over [0, 0.49]\n", worst);
}

/* the saw tables: their layout, their harmonic counts, and their values against the series */
static void test_tables(void)
{
    uint32_t t, o = 0;
    for (t = 0; t < NPIQ_CLOUD_TABLES; t++) {
        const float *s = &npiq_cloud_saw_data[npiq_cloud_saw_off[t]];
        uint32_t L = npiq_cloud_saw_len[t], K = npiq_cloud_saw_k[t], i;
        double worst = 0.0;
        T_CHECK(npiq_cloud_saw_off[t] == o, "table %u offset", t);
        T_CHECK((L & (L - 1u)) == 0 && L >= 64u, "table %u length %u", t, L);
        T_CHECK(K == (uint32_t)((1.0 - 16000.0 / FS_D) * pow(2.0, t + 1.0)), "table %u harmonics %u", t, K);
        T_CHECK(s[L] == s[0], "table %u guard point", t);
        for (i = 0; i < L; i += L / 32u) {
            double p = (double)i / L, v = 0.0;
            uint32_t h;
            for (h = 1; h <= K; h++)
                v += sin(2.0 * PI_D * h * p) / h;
            v *= -2.0 / PI_D;
            if (fabs(v - s[i]) > worst)
                worst = fabs(v - s[i]);
        }
        T_CHECK(worst < 1e-6, "table %u error %.3g", t, worst);
        o += L + 1u;
    }
    T_CHECK(o == NPIQ_CLOUD_SAW_FLOATS, "%u floats", o);
}

/* ---- AC-1: unison ------------------------------------------------------------------------------------------------ */

static void test_spread(void)
{
    T_CHECK(npiq_cloud_spread(1, 0, 50.0f) == 0.0f, "one oscillator");
    T_CHECK(npiq_cloud_spread(4, 0, 60.0f) == -30.0f && npiq_cloud_spread(4, 1, 60.0f) == -10.0f &&
            npiq_cloud_spread(4, 2, 60.0f) == 10.0f && npiq_cloud_spread(4, 3, 60.0f) == 30.0f, "4 at 60");
    T_CHECK(npiq_cloud_spread(3, 1, 50.0f) == 0.0f && npiq_cloud_spread(2, 1, 100.0f) == 50.0f, "3, 2");
}

/* Each oscillator's fundamental at its place in the spread (one oscillator, the spread's offset as the patch's tune),
 * the centre on TUNING's pitch, within 1 cent, tables 0..3 and a user table; and the voice itself takes its offsets
 * from npiq_cloud_spread */
static void test_unison_pitch(void)
{
    static npiq_cloud cl;
    static npiq_tuning_bank bank;
    static const uint32_t notes[] = { 36, 48, 60, 67, 72, 84, 96 };
    int16_t off[NPIQ_TUNING_DEGREES] = { 0 };
    uint32_t tbl, ni, i;
    double worst = 0.0;
    npiq_tuning_bank_init(&bank);
    off[4] = 3700;   /* +37 cents on the 5th degree */
    T_CHECK(npiq_tuning_set_user(&bank, 8, off) == 0, "user table");
    for (tbl = 0; tbl < 5; tbl++) {
            for (ni = 0; ni < sizeof notes / sizeof notes[0]; ni++)
                for (i = 0; i < 4; i++) {
                    uint32_t table = tbl < 4 ? tbl : 8u, note = notes[ni] + (tbl == 4 ? 4u : 0u);
                    float sp = npiq_cloud_spread(4, i, 60.0f);
                    npiq_cloud_patch p = plain(1, NPIQ_CLOUD_SAW);
                    npiq_cloud_event e = ev_on(0, note, 127);
                    double want, got, err;
                    p.table = (uint8_t)table;
                    p.ref = 2;
                    p.tune = (int16_t)sp;
                    npiq_cloud_init(&cl, 1, &p, &bank, 7);
                    render(&cl, &e, 1, 30000, 256, buf);
                    want = 440.0 * pow(2.0, (npiq_pitch_cents(npiq_tuning_get(&bank, table), 2, note, 0.0f) + sp)
                                                / 1200.0);
                    got = freq_of(buf, 4000, 30000);
                    err = fabs(1200.0 * log2(got / want));
                    if (err > worst)
                        worst = err;
                    T_CHECK(err <= 1.0, "table %u note %u osc %u: %.3f cents off", table, note, i, err);
                }
    }
    printf("     unison pitch: worst %.4f cents (tables 0-3 and a user table, notes 36..100)\n", worst);
    /* the table for a step c: t = floor(-log2 c) - 1, in [0, NPIQ_CLOUD_TABLES - 1] (its range [2^-(t+2), 2^-(t+1))) */
    for (ni = 0; ni < 128; ni += 5) {
        npiq_cloud_patch p = plain(1, NPIQ_CLOUD_SAW);
        npiq_cloud_event e = ev_on(0, ni, 127);
        double c;
        int t;
        npiq_cloud_init(&cl, 1, &p, NULL, 7);
        render(&cl, &e, 1, 40, 40, buf);
        c = cl.v[0].o[0].c;
        t = (int)floor(-log2(c)) - 1;
        if (t < 0) t = 0;
        if (t > (int)NPIQ_CLOUD_TABLES - 1) t = (int)NPIQ_CLOUD_TABLES - 1;
        T_CHECK(cl.v[0].o[0].t == &npiq_cloud_saw_data[npiq_cloud_saw_off[t]] &&
                cl.v[0].o[0].lf == (float)npiq_cloud_saw_len[t], "note %u (step %g): not table %d", ni, c, t);
        T_CHECK(c <= NPIQ_PITCH_INC_MAX, "note %u: step %g over the clamp", ni, c);
    }
    /* the voice's own oscillators: steps in the ratio 2^(spread / 1200) to the first's, centred on the note */
    {
        npiq_cloud_patch p = plain(NPIQ_CLOUD_OSC_MAX, NPIQ_CLOUD_SAW);
        npiq_cloud_event e = ev_on(0, 60, 127);
        float c0;
        p.spread = 60;
        npiq_cloud_init(&cl, 1, &p, NULL, 7);
        render(&cl, &e, 1, 64, 64, buf);
        c0 = npiq_pitch_inc(npiq_pitch_cents(npiq_tuning_get(NULL, 0), 0, 60, 0.0f));
        for (i = 0; i < NPIQ_CLOUD_OSC_MAX; i++) {
            double r = (double)cl.v[0].o[i].c / (double)c0;
            double cents = 1200.0 * log2(r);
            T_CHECK(fabs(cents - npiq_cloud_spread(NPIQ_CLOUD_OSC_MAX, i, 60.0f)) < 0.01, "osc %u at %.4f cents", i, cents);
        }
    }
}

/* S = 0, N oscillators in phase (phase_reset): the output is one oscillator's x N x (1 / sqrt N) / 1 */
static void test_in_phase(void)
{
    static npiq_cloud cl;
    uint32_t n, wave, i;
    for (wave = 0; wave < 2; wave++)
        for (n = 2; n <= NPIQ_CLOUD_OSC_MAX; n++) {
            npiq_cloud_patch p1 = plain(1, wave), pn = plain(n, wave);
            npiq_cloud_event e = ev_on(5, 57, 100);
            static const float g[] = { 1.0f, 0.70710678f, 0.57735027f, 0.5f };
            double worst = 0.0;
            p1.phase_reset = pn.phase_reset = 1;
            p1.cutoff = pn.cutoff = 90;
            p1.reso = pn.reso = 40;
            npiq_cloud_init(&cl, 1, &p1, NULL, 3);
            render(&cl, &e, 1, 20000, 256, buf);
            npiq_cloud_init(&cl, 1, &pn, NULL, 3);
            render(&cl, &e, 1, 20000, 256, buf2);
            for (i = 0; i < 20000; i++) {
                double want = (double)buf[i] * n * g[n - 1];
                if (fabs(buf2[i] - want) > worst)
                    worst = fabs(buf2[i] - want);
            }
            T_CHECK(worst < 2e-5, "wave %u n %u in phase: %.3g from n x one", wave, n, worst);
        }
}

/* ---- AC-2: DRIFT ------------------------------------------------------------------------------------------------- */

static void test_drift(void)
{
    static npiq_cloud cl;
    static float d[NPIQ_CLOUD_OSC_MAX][14000];
    npiq_cloud_patch p = plain(NPIQ_CLOUD_OSC_MAX, NPIQ_CLOUD_SAW);
    npiq_cloud_event e = ev_on(0, 60, 100);
    uint32_t t, i, j, nt = 0;
    double worst = 0.0, rms = 0.0;
    p.spread = 20;
    p.pmod.drift_depth = 30;
    p.pmod.drift_rate = 300;   /* 3 Hz: 30 corner periods in 10 s, so the correlation estimate is meaningful */
    npiq_cloud_init(&cl, 1, &p, NULL, 21);
    npiq_cloud_render(&cl, &e, 1, 32, buf);
    for (t = 0; t < 13786; t++) {   /* 10 s of ticks */
        memset(buf, 0, 32 * sizeof *buf);
        npiq_cloud_render(&cl, NULL, 0, 32, buf);
        for (i = 0; i < NPIQ_CLOUD_OSC_MAX; i++) {
            d[i][nt] = cl.v[0].o[i].d;
            if (fabsf(d[i][nt]) > worst)
                worst = fabsf(d[i][nt]);
            rms += (double)d[i][nt] * d[i][nt];
        }
        nt++;
    }
    rms = sqrt(rms / ((double)NPIQ_CLOUD_OSC_MAX * nt));
    T_CHECK(worst <= 30.0, "|DRIFT| %.3f over its depth 30", worst);
    T_CHECK(rms > 6.0 && rms < 24.0, "DRIFT RMS %.2f (the walk's 0.5 x depth = 15)", rms);
    /* pairwise correlation: independent walks, |r| < 0.35 over 30 corner periods (written in docs/CLOUD.md) */
    for (i = 0; i < NPIQ_CLOUD_OSC_MAX; i++)
        for (j = i + 1; j < NPIQ_CLOUD_OSC_MAX; j++) {
            double sa = 0, sb = 0, sab = 0, saa = 0, sbb = 0, r;
            for (t = 0; t < nt; t++) {
                sa += d[i][t]; sb += d[j][t];
                sab += (double)d[i][t] * d[j][t]; saa += (double)d[i][t] * d[i][t]; sbb += (double)d[j][t] * d[j][t];
            }
            r = (sab - sa * sb / nt) / sqrt((saa - sa * sa / nt) * (sbb - sb * sb / nt));
            T_CHECK(fabs(r) < 0.35, "oscillators %u and %u correlate: r = %.3f", i, j, r);
            printf("     DRIFT r(%u,%u) = %+.3f\n", i, j, r);
        }
    printf("     DRIFT: peak %.2f of 30 cents, RMS %.2f\n", worst, rms);
    /* the same seed renders the same; another seed another */
    {
        uint32_t h1, h2, h3;
        npiq_cloud_init(&cl, 1, &p, NULL, 21);
        render(&cl, &e, 1, 44100, 256, buf);
        h1 = hash_f(buf, 44100);
        npiq_cloud_init(&cl, 1, &p, NULL, 21);
        render(&cl, &e, 1, 44100, 256, buf);
        h2 = hash_f(buf, 44100);
        npiq_cloud_init(&cl, 1, &p, NULL, 22);
        render(&cl, &e, 1, 44100, 256, buf);
        h3 = hash_f(buf, 44100);
        T_CHECK(h1 == h2 && h1 != h3, "seed: %08x %08x %08x", h1, h2, h3);
    }
    /* DRIFT 0: every oscillator's DRIFT is exactly 0, its step exactly the spread's */
    {
        npiq_cloud_patch q = p;
        q.pmod.drift_depth = 0;
        npiq_cloud_init(&cl, 1, &q, NULL, 21);
        render(&cl, &e, 1, 44100, 256, buf);
        for (i = 0; i < NPIQ_CLOUD_OSC_MAX; i++)
            T_CHECK(cl.v[0].o[i].d == 0.0f &&
                    cl.v[0].o[i].r == npiq_exp2(npiq_cloud_spread(NPIQ_CLOUD_OSC_MAX, i, 20.0f) / 1200.0f),
                    "osc %u: DRIFT %g, ratio %g", i, cl.v[0].o[i].d, cl.v[0].o[i].r);
    }
}

/* ---- AC-4: filter and envelopes ---------------------------------------------------------------------------------- */

/* the TPT low-pass against its analytic response: |H| = 1 / sqrt((1 - W^2)^2 + (k W)^2), W = tan(pi f / Fs) /
 * tan(pi fc / Fs) (the bilinear transform of 1 / (s^2 + k s + 1)); at 5 cutoffs, k = 2, 1, 0.05; from the impulse
 * response's DFT. Tolerance 0.01 dB + the prewarp's error (dspmath.h, < 1e-5 relative in g: ~1e-4 dB) */
static void test_svf_response(void)
{
    static const double fcs[] = { 100.0, 500.0, 2000.0, 8000.0, 16000.0 }, ks[] = { 2.0, 1.0, 0.05 };
    static const double fr[] = { 0.25, 0.5, 0.9, 1.0, 1.1, 2.0, 4.0 };
    const uint32_t N = 1u << 18;
    double worst = 0.0, peak = 0.0;
    uint32_t c, kk, q, i;
    for (c = 0; c < 5; c++)
        for (kk = 0; kk < 3; kk++) {
            npiq_cloud_svf f;
            float m = 1.0f;
            memset(&f, 0, sizeof f);
            npiq_cloud_svf_set(&f, (float)(fcs[c] / FS_D), (float)ks[kk]);
            memset(buf, 0, N * sizeof *buf);
            memset(buf2, 0, N * sizeof *buf2);
            buf[0] = 1.0f;
            npiq_cloud_svf_run(&f, buf, N, &m, 0.0f, buf2);
            for (q = 0; q < 7; q++) {
                double fq = fcs[c] * fr[q], re = 0.0, im = 0.0, w, W, want, got, db;
                if (fq >= 0.45 * FS_D)
                    continue;
                w = 2.0 * PI_D * fq / FS_D;
                for (i = 0; i < N; i++) {
                    re += buf2[i] * cos(w * i);
                    im -= buf2[i] * sin(w * i);
                }
                W = tan(PI_D * fq / FS_D) / tan(PI_D * fcs[c] / FS_D);
                want = 1.0 / sqrt((1.0 - W * W) * (1.0 - W * W) + ks[kk] * ks[kk] * W * W);
                got = sqrt(re * re + im * im);
                db = fabs(20.0 * log10(got / want));
                if (db > worst)
                    worst = db;
                if (got > peak)
                    peak = got;
                T_CHECK(db < 0.01, "fc %.0f k %.2f f %.0f: %.4f dB from the analytic response", fcs[c], ks[kk], fq,
                        db);
            }
        }
    printf("     svf: worst %.5f dB from analytic over 5 cutoffs x 3 k; peak gain %.2f (%.1f dB)\n", worst, peak,
           20.0 * log10(peak));
    /* the cutoff's clamp: [20 Hz, 0.45 Fs] */
    {
        npiq_cloud_svf a, b;
        memset(&a, 0, sizeof a);
        memset(&b, 0, sizeof b);
        npiq_cloud_svf_set(&a, 0.6f, 1.0f);
        npiq_cloud_svf_set(&b, NPIQ_PITCH_INC_MAX, 1.0f);
        T_CHECK(a.a1 == b.a1 && a.a2 == b.a2 && a.a3 == b.a3, "top clamp");
        npiq_cloud_svf_set(&a, 0.0f, 1.0f);
        npiq_cloud_svf_set(&b, NPIQ_CLOUD_FC_MIN_HZ / ((float)NPIQ_FS_NUM / (float)NPIQ_FS_DEN), 1.0f);
        T_CHECK(a.a1 == b.a1 && a.a2 == b.a2 && a.a3 == b.a3, "bottom clamp");
    }
}

/* every float of a voice's state, checked: none subnormal or not finite */
static int voice_state_ok(const npiq_cloud_voice *v)
{
    const float x[] = { v->ea.e0, v->ea.de, v->ea.eb, v->ef.e0, v->ef.de, v->ef.eb, v->f.ic1, v->f.ic2, v->f.a1,
                        v->f.a2, v->f.a3, v->m, v->dm, v->last, v->tail, v->mix };
    uint32_t i;
    for (i = 0; i < sizeof x / sizeof x[0]; i++)
        if (fpclassify(x[i]) == FP_SUBNORMAL || !isfinite(x[i]))
            return 0;
    for (i = 0; i < NPIQ_CLOUD_OSC_MAX; i++) {
        const float y[] = { v->o[i].p, v->o[i].c, v->o[i].d, v->o[i].y1, v->o[i].y2, v->o[i].r };
        uint32_t j;
        for (j = 0; j < sizeof y / sizeof y[0]; j++)
            if (fpclassify(y[j]) == FP_SUBNORMAL || !isfinite(y[j]))
                return 0;
    }
    return 1;
}

/* At maximum resonance: 60 s of noise through the filter stays bounded; then 60 s of silence leaves no subnormal state
 * (checked every tick), the filter alone and in a voice (every voice of pulses, their release, then silence) */
static void test_svf_bounded(void)
{
    static npiq_cloud cl;
    npiq_rng r;
    uint32_t t, i, c, bad = 0;
    double peak = 0.0;
    npiq_rng_seed(&r, 5);
    for (c = 0; c < 3; c++) {
        static const float fx[] = { 200.0f, 2000.0f, 12000.0f };
        npiq_cloud_svf f;
        float m = 1.0f, x[32], y[32];
        memset(&f, 0, sizeof f);
        for (t = 0; t < 2u * 82720u; t++) {   /* 2 x 60 s of ticks */
            npiq_cloud_svf_set(&f, fx[c] / (float)FS_D, NPIQ_CLOUD_K_MIN);
            for (i = 0; i < 32; i++) {
                x[i] = t < 82720u ? npiq_rng_bipolar(&r) : 0.0f;
                y[i] = 0.0f;
            }
            m = 1.0f;
            npiq_cloud_svf_run(&f, x, 32, &m, 0.0f, y);
            for (i = 0; i < 32; i++) {
                if (!isfinite(y[i]))
                    bad++;
                if (fabsf(y[i]) > peak)
                    peak = fabsf(y[i]);
            }
            if (fpclassify(f.ic1) == FP_SUBNORMAL || fpclassify(f.ic2) == FP_SUBNORMAL)
                bad++;
        }
        T_CHECK(f.ic1 == 0.0f && f.ic2 == 0.0f, "fc %.0f: state %g %g after 60 s of silence", fx[c], f.ic1, f.ic2);
    }
    T_CHECK(bad == 0, "%u non-finite or subnormal", bad);
    T_CHECK(peak < 200.0, "peak %.1f for noise of +-1 at Q 20", peak);
    printf("     svf at Q 20: 60 s of noise, peak %.1f; 60 s of silence, state 0, none subnormal\n", peak);
    /* the voice: 4 voices of resonant pulses with DRIFT and a moving filter for 60 s, released, 60 s of silence */
    {
        npiq_cloud_patch p = plain(NPIQ_CLOUD_OSC_MAX, NPIQ_CLOUD_PULSE);
        npiq_cloud_event e[NPIQ_CLOUD_VOICES_MAX];
        uint32_t v;
        p.spread = 30;
        p.reso = NPIQ_CLOUD_RESO_MAX;
        p.cutoff = 70;
        p.fenv = 48;
        p.flt.attack = 3000; p.flt.decay = 5000; p.flt.sustain = 20; p.flt.release = 8000;
        p.amp.attack = 500; p.amp.release = 10000;
        p.pmod.drift_depth = 40;
        p.pmod.drift_rate = 200;
        npiq_cloud_init(&cl, NPIQ_CLOUD_VOICES_MAX, &p, NULL, 9);
        for (i = 0; i < NPIQ_CLOUD_VOICES_MAX; i++)
            e[i] = ev_on(i, 36u + 7u * i, 127);
        bad = 0;
        peak = 0.0;
        for (t = 0; t < 2u * 82720u; t++) {
            uint32_t ne = 0;
            npiq_cloud_event o[NPIQ_CLOUD_VOICES_MAX];
            if (t == 82720u)
                for (i = 0; i < NPIQ_CLOUD_VOICES_MAX; i++)
                    o[ne++] = ev_off(i, 36u + 7u * i);
            memset(buf, 0, 32 * sizeof *buf);
            npiq_cloud_render(&cl, t == 0 ? e : o, t == 0 ? NPIQ_CLOUD_VOICES_MAX : ne, 32, buf);
            for (i = 0; i < 32; i++) {
                if (!isfinite(buf[i]))
                    bad++;
                if (fabsf(buf[i]) > peak)
                    peak = fabsf(buf[i]);
            }
            for (v = 0; v < NPIQ_CLOUD_VOICES_MAX; v++)
                if (!voice_state_ok(&cl.v[v]))
                    bad++;
        }
        T_CHECK(bad == 0, "voice: %u non-finite or subnormal (sample or state word)", bad);
        for (v = 0; v < NPIQ_CLOUD_VOICES_MAX; v++)
            T_CHECK(!cl.v[v].on && cl.v[v].f.ic1 == 0.0f && cl.v[v].f.ic2 == 0.0f && cl.v[v].m == 0.0f,
                    "voice %u not at rest after its release", v);
        for (i = 0; i < 32; i++)
            T_CHECK(buf[i] == 0.0f, "silence not exact");
        printf("     voice at Q 20, %u voices: 60 s peak %.2f, then exact silence, no subnormal state\n",
               NPIQ_CLOUD_VOICES_MAX, peak);
    }
}

/* attack 0: the first non-zero sample is the note's own (every offset in a block) */
static void test_onset(void)
{
    static npiq_cloud cl;
    uint32_t off;
    for (off = 0; off < 256; off += 13) {
            npiq_cloud_patch p = plain(2, NPIQ_CLOUD_SAW);
            npiq_cloud_event e = ev_on(off, 64, 100);
            uint32_t i, first = 999;
            p.phase_reset = 1;
            p.amp.attack = 0;
            npiq_cloud_init(&cl, 1, &p, NULL, 1);
            memset(buf, 0, 512 * sizeof *buf);
            npiq_cloud_render(&cl, NULL, 0, 100, buf);   /* the tick phase moves on: notes land mid-tick */
            memset(buf, 0, 512 * sizeof *buf);
            npiq_cloud_render(&cl, &e, 1, 256, buf);
            for (i = 0; i < 256; i++)
                if (buf[i] != 0.0f) {
                    first = i;
                    break;
                }
            T_CHECK(first == off, "note at %u, first sound at %u", off, first);
        }
}

/* the largest step between neighbouring samples in x[a..b) */
static double max_step(const float *x, uint32_t a, uint32_t b)
{
    double m = 0.0;
    uint32_t i;
    for (i = a + 1; i < b; i++)
        if (fabs((double)x[i] - x[i - 1]) > m)
            m = fabs((double)x[i] - x[i - 1]);
    return m;
}

/* a steal, a retrigger and all_off are de-clicked: no step near them larger than 1.5 x the sound's own largest step
 * (a filtered sound: cutoff 300 Hz), and all_off reaches exact silence in NPIQ_CLOUD_XFADE samples */
static void test_declick(void)
{
    static npiq_cloud cl;
    npiq_cloud_patch p = plain(2, NPIQ_CLOUD_SAW);
    npiq_cloud_event e[2];
    double own, at;
    uint32_t i, kind;
    p.cutoff = 62;
    p.amp.attack = 200;
    for (kind = 0; kind < 3; kind++) {
        npiq_cloud_init(&cl, 1, &p, NULL, 4);
        e[0] = ev_on(0, 48, 127);
        render(&cl, e, 1, 22050, 256, buf);
        own = max_step(buf, 11025, 22050);
        memset(buf2, 0, 4096 * sizeof *buf2);
        buf2[0] = buf[22049];
        if (kind == 0)
            e[1] = ev_on(17, 55, 127);           /* a steal (one voice) */
        else if (kind == 1)
            e[1] = ev_on(17, 48, 127);           /* a retrigger */
        else
            e[1].type = NPIQ_CLOUD_EV_ALL_OFF, e[1].offset = 17;
        npiq_cloud_render(&cl, &e[1], 1, 4095, buf2 + 1);
        at = max_step(buf2, 0, 120);
        T_CHECK(at <= 1.5 * own, "kind %u: step %.4g near the event, the sound's own %.4g", kind, at, own);
        if (kind == 2)
            for (i = 18 + NPIQ_CLOUD_XFADE; i < 4096; i++)
                T_CHECK(buf2[i] == 0.0f, "all_off: sample %u is %g", i, buf2[i]);
    }
}

/* phases run free: a retrigger and a steal take each oscillator on from where it was (phase_reset off); with
 * phase_reset every oscillator starts at 0 */
static void test_phase(void)
{
    static npiq_cloud cl;
    npiq_cloud_patch p = plain(NPIQ_CLOUD_OSC_MAX, NPIQ_CLOUD_SAW);
    npiq_cloud_event e = ev_on(0, 60, 100);
    float before[NPIQ_CLOUD_OSC_MAX];
    uint32_t i, k;
    npiq_cloud_init(&cl, 1, &p, NULL, 12);
    T_CHECK(cl.v[0].o[0].p != cl.v[0].o[1].p && cl.v[0].o[0].p != 0.0f, "start phases from the seed");
    render(&cl, &e, 1, 5000, 256, buf);
    for (k = 0; k < 2; k++) {
        e = ev_on(0, k ? 67u : 60u, 100);   /* a retrigger, then a steal (one voice) */
        for (i = 0; i < NPIQ_CLOUD_OSC_MAX; i++)
            before[i] = cl.v[0].o[i].p;
        npiq_cloud_render(&cl, &e, 1, 1, buf);
        for (i = 0; i < NPIQ_CLOUD_OSC_MAX; i++) {
            float want = before[i] + cl.v[0].o[i].c;
            if (want >= 1.0f)
                want -= 1.0f;
            T_CHECK(cl.v[0].o[i].p == want, "%s: osc %u phase %g, want %g", k ? "steal" : "retrigger", i,
                    cl.v[0].o[i].p, want);
        }
    }
    p.phase_reset = 1;
    npiq_cloud_set_patch(&cl, &p);
    e = ev_on(0, 62, 100);
    npiq_cloud_render(&cl, &e, 1, 1, buf);
    for (i = 0; i < NPIQ_CLOUD_OSC_MAX; i++)
        T_CHECK(cl.v[0].o[i].p == cl.v[0].o[i].c, "phase_reset: osc %u at %g", i, cl.v[0].o[i].p);
}

/* stealing (NPIQ_CLOUD_VOICES_MAX = 2): a voice in release before the oldest held note; among released voices the
 * quietest; with every voice held, the oldest note; a repeated note its own voice */
static void test_steal(void)
{
    static npiq_cloud cl;
    npiq_cloud_patch p = plain(1, NPIQ_CLOUD_SAW);
    npiq_cloud_event e[2];
    p.amp.release = 4000;
    /* v0 holds 60 (older), v1 released 61: a new note takes v1 */
    npiq_cloud_init(&cl, 2, &p, NULL, 1);
    e[0] = ev_on(0, 60, 100);
    e[1] = ev_on(1, 61, 100);
    render(&cl, e, 2, 1000, 256, buf);
    e[0] = ev_off(0, 61);
    render(&cl, e, 1, 1000, 256, buf);
    e[0] = ev_on(0, 70, 100);
    render(&cl, e, 1, 64, 64, buf);
    T_CHECK(cl.v[1].note == 70 && cl.v[0].note == 60, "released before the oldest held: notes %u %u",
            cl.v[0].note, cl.v[1].note);
    /* both released, v1 (the younger note) first: it is the quieter, so it goes first */
    npiq_cloud_init(&cl, 2, &p, NULL, 1);
    e[0] = ev_on(0, 60, 100);
    e[1] = ev_on(1, 61, 100);
    render(&cl, e, 2, 1000, 256, buf);
    e[0] = ev_off(0, 61);
    render(&cl, e, 1, 20000, 256, buf);
    e[0] = ev_off(0, 60);
    render(&cl, e, 1, 100, 100, buf);
    e[0] = ev_on(0, 70, 100);
    render(&cl, e, 1, 64, 64, buf);
    T_CHECK(cl.v[1].note == 70 && cl.v[0].note == 60, "the quietest released voice: notes %u %u", cl.v[0].note,
            cl.v[1].note);
    e[0] = ev_on(0, 71, 100);                    /* takes the other released one */
    render(&cl, e, 1, 64, 64, buf);
    T_CHECK(cl.v[0].note == 71, "the other released voice");
    e[0] = ev_on(0, 72, 100);                    /* all held: the oldest note (70) */
    render(&cl, e, 1, 64, 64, buf);
    T_CHECK(cl.v[1].note == 72 && cl.v[0].note == 71, "the oldest held note: notes %u %u", cl.v[0].note,
            cl.v[1].note);
    T_CHECK(cl.stolen == 3, "stolen %u", cl.stolen);
    e[0] = ev_on(0, 72, 100);                    /* the same note again: its own voice */
    render(&cl, e, 1, 64, 64, buf);
    T_CHECK(cl.v[1].note == 72 && cl.v[0].note == 71 && cl.stolen == 3, "a repeated note takes its own voice");
}

/* velocity through npiq_fm_vel: gain = level x 1 / sqrt(n) x vel^vs */
static void test_velocity(void)
{
    static npiq_cloud cl;
    uint32_t vs, vel;
    for (vs = 0; vs <= NPIQ_CLOUD_VEL_MAX; vs++)
        for (vel = 1; vel <= 127; vel += 21) {
            npiq_cloud_patch p = plain(2, NPIQ_CLOUD_SAW);
            npiq_cloud_event e = ev_on(0, 60, vel);
            double want = 0.70710678 * pow((double)npiq_fm_vel[vel], (double)vs);
            p.vel_sens = (uint8_t)vs;
            npiq_cloud_init(&cl, 1, &p, NULL, 1);
            npiq_cloud_render(&cl, &e, 1, 1, buf);
            T_CHECK(fabs(cl.v[0].g - want) < 1e-6 * want + 1e-12, "vs %u vel %u: %g, want %g", vs, vel, cl.v[0].g,
                    want);
        }
}

/* glide per voice: a voice's next note glides from its own last pitch, over the patch's glide time */
static void test_glide(void)
{
    static npiq_cloud cl;
    npiq_cloud_patch p = plain(1, NPIQ_CLOUD_SAW);
    npiq_cloud_event e;
    float c60 = npiq_pitch_cents(npiq_tuning_get(NULL, 0), 0, 60, 0.0f);
    float c72 = npiq_pitch_cents(npiq_tuning_get(NULL, 0), 0, 72, 0.0f);
    p.pmod.glide_ms = 200;
    npiq_cloud_init(&cl, 2, &p, NULL, 1);
    e = ev_on(0, 60, 100);
    render(&cl, &e, 1, 4410, 256, buf);
    T_CHECK(fabsf(cl.v[0].pm.b - c60) < 0.01f, "the first note jumps: %.2f", cl.v[0].pm.b);
    e = ev_off(0, 60);
    render(&cl, &e, 1, 44100, 256, buf);   /* released and silent: voice 0 is idle again */
    e = ev_on(0, 72, 100);
    render(&cl, &e, 1, 4410, 256, buf);    /* 100 ms of the 200 ms glide */
    T_CHECK(cl.v[0].note == 72 && cl.v[0].pm.b > c60 + 400.0f && cl.v[0].pm.b < c72 - 400.0f,
            "mid-glide at %.1f cents (60: %.1f, 72: %.1f)", cl.v[0].pm.b, c60, c72);
    render(&cl, NULL, 0, 8820, 256, buf);
    T_CHECK(fabsf(cl.v[0].pm.b - c72) < 0.01f, "the glide lands: %.2f", cl.v[0].pm.b);
    T_CHECK(!cl.v[1].played, "the other voice never played");
}

/* ---- AC-5: the render contract ----------------------------------------------------------------------------------- */

typedef struct { uint32_t at; npiq_cloud_event e; } tl_ev;

static uint32_t timeline(tl_ev *tl, uint32_t seed)
{
    uint32_t n = 0, at = 17, i, held[16], nh = 0;
    srand(seed);
    for (i = 0; i < 70; i++) {
        at += 150u + (uint32_t)rand() % 4000u;
        if (i == 50) {
            tl[n].at = at;
            memset(&tl[n].e, 0, sizeof tl[n].e);
            tl[n].e.type = NPIQ_CLOUD_EV_ALL_OFF;
            nh = 0;
        } else if (nh && (rand() % 3 == 0 || nh >= 8u)) {
            uint32_t w = (uint32_t)rand() % nh;
            tl[n].at = at;
            tl[n].e = ev_off(0, held[w]);
            held[w] = held[--nh];
        } else {
            uint32_t note = 36u + (uint32_t)rand() % 48u;
            tl[n].at = at;
            tl[n].e = ev_on(0, note, 1u + (uint32_t)rand() % 127u);
            held[nh++] = note;
        }
        n++;
    }
    return n;
}

/* the timeline rendered in blocks of `size` (0: random sizes 1..700 from rseed), events at their samples */
static void render_timeline(npiq_cloud *cl, const tl_ev *tl, uint32_t ntl, uint32_t n, uint32_t size, uint32_t rseed,
                            float *out)
{
    uint32_t pos = 0, t = 0;
    srand(rseed);
    memset(out, 0, n * sizeof *out);
    while (pos < n) {
        uint32_t k = size ? size : 1u + (uint32_t)rand() % 700u, ne = 0;
        npiq_cloud_event ev[NPIQ_CLOUD_EV_MAX];
        if (k > n - pos)
            k = n - pos;
        while (t < ntl && tl[t].at < pos + k && ne < NPIQ_CLOUD_EV_MAX) {
            ev[ne] = tl[t].e;
            ev[ne].offset = (uint16_t)(tl[t].at - pos);
            ne++;
            t++;
        }
        if (t < ntl && tl[t].at < pos + k)
            k = tl[t].at - pos;
        npiq_cloud_render(cl, ev, ne, k, out + pos);
        pos += k;
    }
}

static uint32_t hash_out;

static void test_blocks(void)
{
    static tl_ev tl[80];
    static npiq_cloud cl;
    static const uint32_t sizes[] = { 1, 7, 64, 128, 1000, 0 };
    uint32_t nv, wave, si;
    for (wave = 0; wave < 2; wave++)
            for (nv = 1; nv <= NPIQ_CLOUD_VOICES_MAX; nv++) {
                npiq_cloud_patch p = plain(NPIQ_CLOUD_OSC_MAX, wave);
                uint32_t ntl = timeline(tl, 5u + nv + 10u * wave), n;
                p.spread = 25;
                p.cutoff = 80;
                p.reso = 60;
                p.fenv = 30;
                p.key = 50;
                p.amp.attack = 30; p.amp.decay = 400; p.amp.sustain = 70; p.amp.release = 600;
                p.flt.attack = 300; p.flt.decay = 800; p.flt.sustain = 30; p.flt.release = 900;
                p.pmod.drift_depth = 20;
                p.pmod.drift_rate = 80;
                p.pmod.glide_ms = 120;
                p.pmod.vib_depth = 15;
                p.pmod.vib_delay_ms = 200;
                p.vel_sens = 3;
                n = tl[ntl - 1].at + 30000u;
                if (n > MAXN) n = MAXN;
                npiq_cloud_init(&cl, nv, &p, NULL, 77);
                render_timeline(&cl, tl, ntl, n, 256, 1, buf);
                if (wave == 0 && nv == 1)
                    hash_out = hash_f(buf, n);
                for (si = 0; si < 6; si++) {
                    npiq_cloud_init(&cl, nv, &p, NULL, 77);
                    render_timeline(&cl, tl, ntl, n, sizes[si], 3u + si, buf2);
                    T_CHECK(memcmp(buf, buf2, n * sizeof *buf) == 0, "wave %u voices %u size %u: differs", wave,
                            nv, sizes[si]);
                }
            }
}

/* n = 0 changes nothing; invalid events are counted and not applied; an idle pool adds nothing */
static void test_contract(void)
{
    static npiq_cloud a, b;
    npiq_cloud_patch p = plain(2, NPIQ_CLOUD_SAW);
    npiq_cloud_event e[NPIQ_CLOUD_EV_MAX + 3];
    uint32_t i;
    npiq_cloud_init(&a, 2, &p, NULL, 1);
    e[0] = ev_on(0, 60, 100);
    render(&a, e, 1, 1000, 256, buf);
    b = a;
    npiq_cloud_render(&a, NULL, 0, 0, buf);
    T_CHECK(memcmp(&a, &b, sizeof a) == 0, "n = 0 changed the pool");
    /* invalid */
    e[0] = ev_on(0, 128, 100);
    e[1] = ev_on(0, 60, 0);
    e[2] = ev_on(0, 60, 128);
    e[3] = ev_on(99, 60, 100);        /* offset >= n */
    e[4] = ev_off(0, 200);
    e[5] = ev_on(0, 61, 100);
    e[5].type = 7;
    npiq_cloud_render(&a, e, 6, 50, buf);
    T_CHECK(a.refused == 6 && a.v[0].note == 60 && a.v[1].played == 0, "refused %u", a.refused);
    e[0] = ev_off(0, 77);
    npiq_cloud_render(&a, e, 1, 50, buf);
    T_CHECK(a.stray == 1, "stray %u", a.stray);
    e[0] = ev_on(30, 62, 100);
    e[1] = ev_off(10, 62);            /* out of order: applied at 30 */
    npiq_cloud_render(&a, e, 2, 50, buf);
    T_CHECK(a.late == 1 && !a.v[1].gate, "late %u", a.late);
    for (i = 0; i < NPIQ_CLOUD_EV_MAX + 3; i++)
        e[i] = ev_off(i, 90);
    a.refused = a.stray = 0;
    npiq_cloud_render(&a, e, NPIQ_CLOUD_EV_MAX + 3, 50, buf);
    T_CHECK(a.refused == 3 && a.stray == NPIQ_CLOUD_EV_MAX, "beyond EV_MAX: refused %u stray %u", a.refused, a.stray);
    /* idle: adds nothing (the buffer keeps its values) */
    npiq_cloud_init(&a, NPIQ_CLOUD_VOICES_MAX, &p, NULL, 1);
    for (i = 0; i < 300; i++)
        buf[i] = (float)i;
    npiq_cloud_render(&a, NULL, 0, 300, buf);
    for (i = 0; i < 300; i++)
        T_CHECK(buf[i] == (float)i, "idle pool wrote at %u", i);
}

static void test_patches(void)
{
    npiq_cloud_patch p, q;
    uint32_t i;
    npiq_cloud_patch_init(&p);
    q = npiq_cloud_factory[NPIQ_CLOUD_P_OFF];
    q.level = p.level;
    T_CHECK(memcmp(&p, &q, sizeof p) == 0, "factory 0 is the default with level 0");
    T_CHECK(npiq_cloud_factory[NPIQ_CLOUD_P_OFF].level == 0, "factory 0 silent");
    for (i = 0; i < NPIQ_CLOUD_FACTORY; i++) {
        q = npiq_cloud_factory[i];
        T_CHECK(npiq_cloud_patch_clamp(&q) == 0, "factory %u out of range", i);
    }
    memset(&q, 0xFF, sizeof q);
    q.tune = -30000;
    q.fenv = -128;
    T_CHECK(npiq_cloud_patch_clamp(&q) > 10 && q.osc == NPIQ_CLOUD_OSC_MAX && q.width == NPIQ_CLOUD_WIDTH_MAX &&
            q.tune == -NPIQ_CLOUD_TUNE_MAX && q.fenv == -NPIQ_CLOUD_FENV_MAX, "clamp");
    q.osc = 0;
    q.width = 0;
    npiq_cloud_patch_clamp(&q);
    T_CHECK(q.osc == 1 && q.width == NPIQ_CLOUD_WIDTH_MIN, "clamp low");
}

/* the factory patches, 4 notes on the pool (steals included): finite, sounding, under full scale x 4 */
static void test_factory_sound(void)
{
    static npiq_cloud cl;
    uint32_t i, j;
    for (i = 1; i < NPIQ_CLOUD_FACTORY; i++) {
            npiq_cloud_event e[4];
            double pk = 0.0, rms = 0.0;
            for (j = 0; j < 4; j++)
                e[j] = ev_on(j, 48u + 4u * j, 110);
            npiq_cloud_init(&cl, NPIQ_CLOUD_VOICES_MAX, &npiq_cloud_factory[i], NULL, 3);
            render(&cl, e, 4, 132000, 256, buf);
            for (j = 0; j < 132000; j++) {
                T_CHECK(isfinite(buf[j]), "not finite");
                if (fabsf(buf[j]) > pk)
                    pk = fabsf(buf[j]);
                rms += (double)buf[j] * buf[j];
            }
            rms = sqrt(rms / 132000.0);
            T_CHECK(pk < 4.0 && rms > 0.01, "patch %u: peak %.2f rms %.3f", i, pk, rms);
        }
}

int main(int argc, char **argv)
{
    T_RUN(test_tan);
    T_RUN(test_tables);
    T_RUN(test_spread);
    T_RUN(test_unison_pitch);
    T_RUN(test_in_phase);
    T_RUN(test_drift);
    T_RUN(test_svf_response);
    T_RUN(test_svf_bounded);
    T_RUN(test_onset);
    T_RUN(test_declick);
    T_RUN(test_phase);
    T_RUN(test_steal);
    T_RUN(test_velocity);
    T_RUN(test_glide);
    T_RUN(test_blocks);
    T_RUN(test_contract);
    T_RUN(test_patches);
    T_RUN(test_factory_sound);
    printf("cloud hash %08x\n", hash_out);
    if (argc > 1) {
        FILE *f = fopen(argv[1], "w");
        if (f) {
            fprintf(f, "%08x\n", hash_out);
            fclose(f);
        }
    }
    return T_EXIT();
}
