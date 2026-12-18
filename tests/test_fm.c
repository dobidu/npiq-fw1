/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - tests for core/voice/fm (plan 04-02): the 8 algorithms against a double-precision reference (AC-1), the
 * pitch against TUNING (AC-2), envelopes and velocity (AC-3), feedback (AC-4), the pool and its play modes (AC-5),
 * block-size independence and the render contract (AC-6). libm is the oracle here; core/ has none.
 *
 * Usage: test_fm [hash-file]   (writes the hash of a fixed render there, for the gcc = clang check) */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "t.h"
#include "../core/npiq.h"
#include "../core/util/dspmath.h"
#include "../core/voice/fm.h"

#define T_PI 3.14159265358979323846
static const double FS = (double)NPIQ_FS_NUM / (double)NPIQ_FS_DEN;

/* ---- helpers ------------------------------------------------------------------------------------------- */

static npiq_fm_patch base_patch(uint32_t alg)
{
    npiq_fm_patch p;
    uint32_t k;
    memset(&p, 0, sizeof p);
    for (k = 0; k < NPIQ_FM_OPS; k++) {
        p.op[k].coarse = 1;
        p.op[k].level = 99;
        p.op[k].sustain = 99;
    }
    p.alg = (uint8_t)alg;
    p.level = 99;
    p.pmod.drift_rate = 30;
    p.pmod.vib_rate = 550;
    p.pmod.seed = 1;
    return p;
}

static npiq_fm_event ev_on(uint32_t off, uint32_t note, uint32_t vel)
{
    npiq_fm_event e;
    memset(&e, 0, sizeof e);
    e.offset = (uint16_t)off;
    e.type = NPIQ_FM_EV_ON;
    e.note = (uint8_t)note;
    e.vel = (uint8_t)vel;
    return e;
}

static npiq_fm_event ev_off(uint32_t off, uint32_t note)
{
    npiq_fm_event e = ev_on(off, note, 0);
    e.type = NPIQ_FM_EV_OFF;
    return e;
}

/* one note from sample 0, n samples (blocks of 256) */
static void render_note(const npiq_fm_patch *p, uint32_t note, uint32_t vel, uint32_t n, float *out)
{
    static npiq_fm fm;
    npiq_fm_event e = ev_on(0, note, vel);
    uint32_t pos = 0;
    npiq_fm_init(&fm, 1, p, NULL, 7);
    memset(out, 0, n * sizeof *out);
    while (pos < n) {
        uint32_t k = n - pos < 256u ? n - pos : 256u;
        npiq_fm_render(&fm, &e, pos == 0 ? 1u : 0u, k, out + pos);
        pos += k;
    }
}

static int is_sub(float x)
{
    return fpclassify(x) == FP_SUBNORMAL;
}

/* ---- AC-1: the graphs ---------------------------------------------------------------------------------- */

/* the test's own copy of docs/FM.md's table: mods[alg][k] = operators modulating operator k + 1 (bit j = j + 1) */
static const uint8_t ref_mods[NPIQ_FM_ALGS][4] = {
    { 0x2, 0x4, 0x8, 0x0 },   /* 0: 4>3>2>[1] */
    { 0x2, 0xC, 0x0, 0x0 },   /* 1: 4>2, 3>2, 2>[1] */
    { 0x6, 0x0, 0x8, 0x0 },   /* 2: 4>3>[1], 2>[1] */
    { 0xA, 0x4, 0x0, 0x0 },   /* 3: 3>2>[1], 4>[1] */
    { 0x2, 0x0, 0x8, 0x0 },   /* 4: 4>[3], 2>[1] */
    { 0x8, 0x8, 0x8, 0x0 },   /* 5: 4>[1], 4>[2], 4>[3] */
    { 0x0, 0x0, 0x8, 0x0 },   /* 6: 4>[3], [2], [1] */
    { 0x0, 0x0, 0x0, 0x0 },   /* 7: [1] [2] [3] [4] */
};
static const uint8_t ref_car[NPIQ_FM_ALGS] = { 0x1, 0x1, 0x1, 0x1, 0x5, 0x7, 0x7, 0xF };

static double amp_of(uint32_t l)
{
    return l ? pow(2.0, ((double)l - 99.0) / 8.0) : 0.0;
}

static int popcount4(uint32_t m)
{
    return (int)((m & 1u) + ((m >> 1) & 1u) + ((m >> 2) & 1u) + ((m >> 3) & 1u));
}

/* the reference: phases accumulate in float exactly as the voice does (same operations, wrapped at the same tick
 * boundaries), so what is compared is the graph and the sine; sines and sums in double. Feedback 0, envelopes held. */
static void ref_render(const npiq_fm_patch *p, uint32_t note, uint32_t n, double *out)
{
    float inc = npiq_pitch_inc(npiq_pitch_cents(npiq_tuning_get(NULL, p->table), p->ref, note, 0.0f));
    float ph[4] = { 0, 0, 0, 0 }, r[4];
    double g[4];
    uint32_t alg = p->alg, k, i, ncar = (uint32_t)popcount4(ref_car[alg]);
    double vamp = amp_of(p->level);
    for (k = 0; k < 4; k++) {
        r[k] = (p->op[k].coarse ? (float)p->op[k].coarse : 0.5f) * (1.0f + (float)p->op[k].fine * 0.01f);
        g[k] = amp_of(p->op[k].level) * ((ref_car[alg] >> k) & 1u ? vamp / ncar : (double)NPIQ_FM_INDEX_MAX);
    }
    for (i = 0; i < n; i++) {
        double o[4], y = 0.0;
        int kk;
        if (i % NPIQ_PMOD_TICK == 0)
            for (k = 0; k < 4; k++)
                ph[k] -= (float)(int32_t)ph[k];
        for (k = 0; k < 4; k++)
            ph[k] += inc * r[k];
        for (kk = 3; kk >= 0; kk--) {
            double m = 0.0;
            uint32_t j;
            for (j = 0; j < 4; j++)
                if ((ref_mods[alg][kk] >> j) & 1u)
                    m += o[j];
            o[kk] = g[kk] * sin(2.0 * T_PI * ((double)ph[kk] + m));
        }
        for (k = 0; k < 4; k++)
            if ((ref_car[alg] >> k) & 1u)
                y += o[k];
        out[i] = y;
    }
}

/* the error of the voice's sine (npiq_fm_sin), over [0, 1) and shifted by the modulation's range */
static double sine_error(void)
{
    double e = 0.0;
    int i;
    for (i = 0; i < 1000000; i++) {
        float x = (float)i / 1000000.0f + (float)(i % 13 - 6);
        double d = fabs((double)npiq_fm_sin(x) - sin(2.0 * T_PI * (double)x));
        if (d > e)
            e = d;
    }
    return e;
}

/* the bound: E_k = |g_k| (e + 2 pi sum of its modulators' E_j), modulator outputs being in turns; output = sum of the
 * carriers' E_k, plus 1e-5 for float rounding of phases and sums */
static double ref_bound(const npiq_fm_patch *p, double e)
{
    double E[4], g[4], vamp = amp_of(p->level), b = 1e-5;
    uint32_t alg = p->alg, ncar = (uint32_t)popcount4(ref_car[alg]), k;
    int kk;
    for (k = 0; k < 4; k++)
        g[k] = amp_of(p->op[k].level) * ((ref_car[alg] >> k) & 1u ? vamp / ncar : (double)NPIQ_FM_INDEX_MAX);
    for (kk = 3; kk >= 0; kk--) {
        double s = 0.0;
        uint32_t j;
        for (j = 0; j < 4; j++)
            if ((ref_mods[alg][kk] >> j) & 1u)
                s += E[j];
        E[kk] = g[kk] * (e + 2.0 * T_PI * s);
    }
    for (k = 0; k < 4; k++)
        if ((ref_car[alg] >> k) & 1u)
            b += E[k];
    return b;
}

/* the table (tools/tables/gen_fm_sine.py) against libm: each point within float rounding, the last equal to the first */
static void test_table(void)
{
    uint32_t i, bad = 0;
    for (i = 0; i <= NPIQ_FM_SINE_N; i++)
        if (fabs((double)npiq_fm_sine[i] - sin(2.0 * T_PI * i / NPIQ_FM_SINE_N)) > 6e-8)
            bad++;
    T_CHECK(bad == 0, "%u table points off", bad);
    T_CHECK(npiq_fm_sine[NPIQ_FM_SINE_N] == npiq_fm_sine[0] && npiq_fm_sine[0] == 0.0f, "table ends");
}

static void test_algorithms(void)
{
    static float got[4096];
    static double want[4096];
    double e = sine_error();
    uint32_t alg, li;
    static const uint8_t levels[2] = { 80, 99 };
    printf("  sine error e = %.6f\n", e);
    /* the table's bound: (2 pi / N)^2 for a negative argument (one step of extrapolation), plus float rounding */
    T_CHECK(e <= pow(2.0 * T_PI / NPIQ_FM_SINE_N, 2.0) + 1e-6, "sine error %.3g", e);
    for (alg = 0; alg < NPIQ_FM_ALGS; alg++)
        for (li = 0; li < 2; li++) {
            npiq_fm_patch p = base_patch(alg);
            double worst = 0.0, bound;
            uint32_t k, i;
            for (k = 0; k < 4; k++) {
                p.op[k].level = levels[li];
                p.op[k].coarse = (uint8_t)(k + 1u);
                p.op[k].fine = (uint8_t)(k * 13u);
            }
            render_note(&p, 57, 127, 4096, got);
            ref_render(&p, 57, 4096, want);
            bound = ref_bound(&p, e);
            for (i = 0; i < 4096; i++) {
                double d = fabs((double)got[i] - want[i]);
                if (d > worst)
                    worst = d;
            }
            printf("  alg %u level %u: worst %.6f, bound %.6f\n", alg, levels[li], worst, bound);
            T_CHECK(worst <= bound, "alg %u level %u: %.6f > %.6f", alg, levels[li], worst, bound);
        }
}

/* carriers found by sound alone: only operator k at level 99 sounds iff it is a carrier */
static void test_carriers(void)
{
    static float y[2048];
    uint32_t alg, k, i;
    static const uint32_t count[NPIQ_FM_ALGS] = { 1, 1, 1, 1, 2, 3, 3, 4 };
    for (alg = 0; alg < NPIQ_FM_ALGS; alg++) {
        uint32_t mask = 0;
        for (k = 0; k < 4; k++) {
            npiq_fm_patch p = base_patch(alg);
            double peak = 0.0;
            uint32_t j;
            for (j = 0; j < 4; j++)
                p.op[j].level = j == k ? 99 : 0;
            render_note(&p, 60, 127, 2048, y);
            for (i = 0; i < 2048; i++)
                if (fabs(y[i]) > peak)
                    peak = fabs(y[i]);
            if (peak > 0.01)
                mask |= 1u << k;
            else
                T_CHECK(peak == 0.0, "alg %u op %u: modulator alone leaks %.6f", alg, k + 1, peak);
        }
        T_CHECK((uint32_t)popcount4(mask) == count[alg] && mask == ref_car[alg], "alg %u: carriers 0x%x, want 0x%x",
                alg, mask, ref_car[alg]);
    }
}

/* ---- AC-2: pitch ------------------------------------------------------------------------------------------ */

/* mean frequency in turns per sample from rising zero crossings (linear interpolation), skipping `skip` samples */
static double zc_inc(const float *y, uint32_t n, uint32_t skip)
{
    double first = -1.0, last = 0.0;
    uint32_t i, count = 0;
    for (i = skip + 1u; i < n; i++)
        if (y[i - 1] < 0.0f && y[i] >= 0.0f) {
            double t = (double)(i - 1) + (double)y[i - 1] / ((double)y[i - 1] - (double)y[i]);
            if (first < 0.0)
                first = t;
            else
                count++;
            last = t;
        }
    return count ? (double)count / (last - first) : 0.0;
}

static void test_pitch(void)
{
    static float y[44100];
    static npiq_tuning_bank bank;
    static npiq_fm fm;
    uint32_t t, note;
    double worst = 0.0, worst_r = 0.0;
    int16_t off[12] = { 0 };
    npiq_tuning_bank_init(&bank);
    off[4] = 3700;   /* +37 cents on class E (reference C) */
    T_CHECK(npiq_tuning_set_user(&bank, 9, off) == 0, "user table");
    for (t = 0; t < 5; t++)
        for (note = 12; note <= 120; note += 7) {
            npiq_fm_patch p = base_patch(7);
            npiq_fm_event e = ev_on(0, note, 127);
            uint32_t pos = 0, i;
            double want, got, c;
            p.op[1].level = p.op[2].level = p.op[3].level = 0;
            p.table = (uint8_t)(t < 4 ? t : 9u);
            npiq_fm_init(&fm, 1, &p, &bank, 3);
            memset(y, 0, sizeof y);
            for (pos = 0; pos < 44100; pos += 256) {
                uint32_t k = 44100 - pos < 256 ? 44100 - pos : 256;
                npiq_fm_render(&fm, &e, pos == 0, k, y + pos);
            }
            want = npiq_pitch_inc(npiq_pitch_cents(npiq_tuning_get(&bank, p.table), 0, note, 0.0f));
            got = zc_inc(y, 44100, 64);
            c = 1200.0 * log2(got / want);
            if (fabs(c) > worst)
                worst = fabs(c);
            T_CHECK(fabs(c) <= 1.0, "table %u note %u: %.3f cents", p.table, note, c);
            if (t == 4 && note % 12 == 4) {
                /* AC-08: +37 cents from 12-TET, +-1 */
                double tet = npiq_pitch_inc(100.0f * ((float)note - 69.0f));
                double dev = 1200.0 * log2(got / tet);
                T_CHECK(fabs(dev - 37.0) <= 1.0, "AC-08 note %u: %.3f cents from 12-TET", note, dev);
            }
            for (i = 0; i < 44100; i++)
                if (!isfinite(y[i]))
                    break;
            T_CHECK(i == 44100, "finite");
        }
    /* an operator's ratio and detune */
    {
        static const uint8_t coarse[4] = { 0, 1, 2, 7 };
        static const uint8_t fine[3] = { 0, 50, 99 };
        static const int8_t det[3] = { -50, 0, 50 };
        uint32_t a, b, c2;
        for (a = 0; a < 4; a++)
            for (b = 0; b < 3; b++)
                for (c2 = 0; c2 < 3; c2++) {
                    npiq_fm_patch p = base_patch(7);
                    double want, got, ce;
                    p.op[1].level = p.op[2].level = p.op[3].level = 0;
                    p.op[0].coarse = coarse[a];
                    p.op[0].fine = fine[b];
                    p.op[0].detune = det[c2];
                    render_note(&p, 48, 127, 44100, y);
                    want = npiq_pitch_inc(npiq_pitch_cents(npiq_tuning_get(NULL, 0), 0, 48, 0.0f))
                           * (coarse[a] ? coarse[a] : 0.5) * (1.0 + fine[b] / 100.0) * pow(2.0, det[c2] / 1200.0);
                    got = zc_inc(y, 44100, 64);
                    ce = 1200.0 * log2(got / want);
                    if (fabs(ce) > worst_r)
                        worst_r = fabs(ce);
                    T_CHECK(fabs(ce) <= 0.1, "coarse %u fine %u detune %d: %.4f cents", coarse[a], fine[b], det[c2], ce);
                }
    }
    printf("  pitch worst %.4f cents (limit 1); ratio/detune worst %.4f cents (limit 0.1)\n", worst, worst_r);
}

/* ---- AC-3: envelopes ------------------------------------------------------------------------------------ */

/* one operator's envelope, sample by sample: note at 0, release at rel (0 = never); e[i] is the value after sample i */
static void env_trace(const npiq_fm_patch *p, uint32_t rel, uint32_t n, float *e, float *y)
{
    static npiq_fm fm;
    uint32_t i;
    npiq_fm_init(&fm, 1, p, NULL, 5);
    for (i = 0; i < n; i++) {
        npiq_fm_event ev = i == rel && rel ? ev_off(0, 60) : ev_on(0, 60, 127);
        float o = 0.0f;
        npiq_fm_render(&fm, &ev, (i == 0 || (i == rel && rel)) ? 1u : 0u, 1, &o);
        e[i] = npiq_fm_env_now(&fm.v[0], 0);
        y[i] = o;
    }
}

static int64_t first_at_or_above(const float *e, uint32_t from, uint32_t n, float v)
{
    uint32_t i;
    for (i = from; i < n; i++)
        if (e[i] >= v)
            return (int64_t)i;
    return -1;
}

static void check_floor(const float *e, const float *y, uint32_t n, const char *what)
{
    uint32_t i, bad = 0;
    for (i = 0; i < n; i++)
        if ((e[i] != 0.0f && e[i] < 1e-20f) || is_sub(y[i]) || is_sub(e[i]) || !isfinite(y[i]))
            bad++;
    T_CHECK(bad == 0, "%s: %u values below 1e-20, subnormal or not finite", what, bad);
}

/* no step larger than one tick's change: within a tick the step is constant */
static void check_linear(const float *e, uint32_t from, uint32_t n, const char *what)
{
    uint32_t i, bad = 0;
    for (i = from + 2u; i < n; i++) {
        double d1 = (double)e[i - 1] - (double)e[i - 2], d2 = (double)e[i] - (double)e[i - 1];
        /* a tick boundary sits between i - 1 and i at most once every 32 samples: allow a change there */
        if (fabs(d2 - d1) > 1e-6 && (i % NPIQ_PMOD_TICK) != 0u && fabs(d2) > 1.0 / NPIQ_PMOD_TICK + 1e-6)
            bad++;
    }
    T_CHECK(bad == 0, "%s: %u steps larger than one tick's change", what, bad);
}

static void test_envelopes(void)
{
    static float e[480000], y[480000];
    static const uint16_t times[] = { 1, 10, 100, 1000, 10000 };
    uint32_t a;
    for (a = 0; a < sizeof times / sizeof *times; a++) {
        npiq_fm_patch p = base_patch(7);
        uint32_t A = (uint32_t)(times[a] * FS / 1000.0 + 0.5), n = A + 2000u;
        int64_t t;
        p.op[1].level = p.op[2].level = p.op[3].level = 0;
        p.op[0].attack = times[a];
        env_trace(&p, 0, n, e, y);
        t = first_at_or_above(e, 0, n, 1.0f);
        T_CHECK(t >= 0 && llabs(t - (int64_t)A) <= (int64_t)NPIQ_PMOD_TICK + 1,
                "attack %u ms: full at %lld, want %u", times[a], (long long)t, A);
        check_linear(e, 0, n, "attack");
        check_floor(e, y, n, "attack");
    }
    {
        static const uint8_t sus[] = { 0, 50, 80, 99 };
        uint32_t d, s;
        for (d = 0; d < sizeof times / sizeof *times; d++)
            for (s = 0; s < 4; s++) {
                npiq_fm_patch p = base_patch(7);
                uint32_t D = (uint32_t)(times[d] * FS / 1000.0 + 0.5), n = D + 4000u;
                double sa = amp_of(sus[s]);
                p.op[1].level = p.op[2].level = p.op[3].level = 0;
                p.op[0].decay = times[d];
                p.op[0].sustain = sus[s];
                env_trace(&p, 0, n, e, y);
                if (sus[s] == 99)
                    continue;
                if (sus[s] == 0) {
                    T_CHECK(e[D + 2u * NPIQ_PMOD_TICK] == 0.0f, "decay %u to 0: %.3g at D + 64", times[d],
                            (double)e[D + 2u * NPIQ_PMOD_TICK]);
                    if (D > 2u * NPIQ_PMOD_TICK)
                        T_CHECK(e[D - NPIQ_PMOD_TICK - 1u] > 0.0009f, "decay %u to 0 early", times[d]);
                } else {
                    double db = 20.0 * log10((double)e[D + NPIQ_PMOD_TICK] / sa);
                    T_CHECK(fabs(db) <= 0.5, "decay %u ms to %u: %.3f dB off at D + 32", times[d], sus[s], db);
                    if (D > 2u * NPIQ_PMOD_TICK)
                        T_CHECK(e[D - NPIQ_PMOD_TICK - 1u] > sa, "decay %u ms to %u early", times[d], sus[s]);
                }
                check_linear(e, 0, n, "decay");
                check_floor(e, y, n, "decay");
            }
    }
    {
        uint32_t r;
        for (r = 0; r < sizeof times / sizeof *times; r++) {
            npiq_fm_patch p = base_patch(7);
            uint32_t R = (uint32_t)(times[r] * FS / 1000.0 + 0.5), rel = 4410u + 13u, n = rel + R + 2000u;
            p.op[1].level = p.op[2].level = p.op[3].level = 0;
            p.op[0].release = times[r];
            env_trace(&p, rel, n, e, y);
            T_CHECK(e[rel - 1u] == 1.0f, "held at sustain 99");
            T_CHECK(e[rel + R + NPIQ_PMOD_TICK] <= 0.00101f, "release %u ms: %.5f at R + 32", times[r],
                    (double)e[rel + R + NPIQ_PMOD_TICK]);
            if (R > 2u * NPIQ_PMOD_TICK)
                T_CHECK(e[rel + R - NPIQ_PMOD_TICK - 1u] > 0.001f, "release %u ms early", times[r]);
            T_CHECK(e[rel + R + 3u * NPIQ_PMOD_TICK] == 0.0f, "release %u ms: not 0 after", times[r]);
            check_linear(e, rel, n, "release");
            check_floor(e, y, n, "release");
        }
    }
}

static void test_velocity(void)
{
    static npiq_fm fm;
    uint32_t s, vel;
    for (s = 0; s <= 7; s++)
        for (vel = 1; vel <= 127; vel += 3) {
            npiq_fm_patch p = base_patch(7);
            npiq_fm_event e = ev_on(0, 60, vel);
            float o[8] = { 0 };
            double want, got;
            p.op[0].vel_sens = (uint8_t)s;
            npiq_fm_init(&fm, 1, &p, NULL, 1);
            npiq_fm_render(&fm, &e, 1, 8, o);
            want = pow(10.0, -(s / 7.0) * 40.0 * (127.0 - vel) / 126.0 / 20.0) / 4.0;   /* / 4 carriers */
            got = fm.v[0].op[0].g;
            T_CHECK(fabs(got / want - 1.0) <= 1e-4, "vel_sens %u vel %u: %.6g, want %.6g", s, vel, got, want);
            if (s == 7 && vel == 1)
                T_CHECK(got <= 0.0101 / 4.0, "velocity 1 at sens 7: %.6g", got);
        }
}

/* the note starts at its own sample, whatever the tick phase */
static void test_onset(void)
{
    static npiq_fm fm;
    uint32_t off, bad = 0;
    for (off = 1; off < 255; off += 5) {
        npiq_fm_patch p = base_patch(7);
        static float y[4096];
        npiq_fm_event e[2];
        uint32_t i;
        p.op[1].level = p.op[2].level = p.op[3].level = 0;
        npiq_fm_init(&fm, 1, &p, NULL, 1);
        /* a first note to move the tick phase, released at once (release 0), left to stop */
        e[0] = ev_on(0, 60, 127);
        e[1] = ev_off(off % 31u + 1u, 60);
        memset(y, 0, sizeof y);
        npiq_fm_render(&fm, e, 2, 256, y);
        for (i = 0; i < 8; i++)
            npiq_fm_render(&fm, NULL, 0, 256, y + 256);
        T_CHECK(!fm.v[0].on, "first note stopped");
        memset(y, 0, sizeof y);
        e[0] = ev_on(off, 72, 127);
        npiq_fm_render(&fm, e, 1, 256, y);
        if (!(y[off - 1u] == 0.0f && y[off] != 0.0f))
            bad++;
        /* with an attack: 0 at the note's sample (envelope 0), rising from the next */
        p.op[0].attack = 50;
        npiq_fm_init(&fm, 1, &p, NULL, 1);
        memset(y, 0, sizeof y);
        e[0] = ev_on(off, 72, 127);
        npiq_fm_render(&fm, e, 1, 256, y);
        if (!(y[off] == 0.0f && y[off + 1u] != 0.0f))
            bad++;
    }
    T_CHECK(bad == 0, "%u onsets off their sample", bad);
}

/* ---- AC-4: feedback -------------------------------------------------------------------------------------- */

static void fft(double *re, double *im, uint32_t n)
{
    uint32_t i, j = 0, len, k;
    for (i = 1; i < n; i++) {
        uint32_t bit = n >> 1;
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
            for (k = 0; k < len / 2; k++) {
                double wr = cos(a * k), wi = sin(a * k);
                double xr = re[i + k + len / 2] * wr - im[i + k + len / 2] * wi;
                double xi = re[i + k + len / 2] * wi + im[i + k + len / 2] * wr;
                re[i + k + len / 2] = re[i + k] - xr;
                im[i + k + len / 2] = im[i + k] - xi;
                re[i + k] += xr;
                im[i + k] += xi;
            }
    }
}

/* the share of energy above Fs/4, in dB, of n = 8192 samples (Hann) */
static double hf_db(const double *x)
{
    static double re[8192], im[8192];
    double hi = 0.0, all = 0.0;
    uint32_t i;
    for (i = 0; i < 8192; i++) {
        re[i] = x[i] * (0.5 - 0.5 * cos(2.0 * T_PI * i / 8192.0));
        im[i] = 0.0;
    }
    fft(re, im, 8192);
    for (i = 1; i < 4096; i++) {
        double p = re[i] * re[i] + im[i] * im[i];
        all += p;
        if (i >= 2048)
            hi += p;
    }
    return 10.0 * log10(hi / all);
}

static void test_feedback(void)
{
    static float y[441000];
    static double x[8192], ref[8192];
    uint32_t alg, fb, note;
    double peak_all = 0.0;
    for (alg = 0; alg < NPIQ_FM_ALGS; alg++)
        for (fb = 0; fb <= NPIQ_FM_FB_MAX; fb++)
            for (note = 0; note <= 127; note += 3) {
                npiq_fm_patch p = base_patch(alg);
                uint32_t i, n = (fb == 7 && (note == 24 || note == 60 || note == 96)) ? 441000u : 8820u;
                p.fb = (uint8_t)fb;
                p.op[0].coarse = 1; p.op[1].coarse = 3; p.op[2].coarse = 5; p.op[3].coarse = 14;
                render_note(&p, note, 127, n, y);
                for (i = 0; i < n; i++) {
                    double a = fabs((double)y[i]);
                    if (!isfinite(y[i]) || a > 1.0011) {
                        T_CHECK(0, "alg %u fb %u note %u: sample %u = %g", alg, fb, note, i, (double)y[i]);
                        break;
                    }
                    if (a > peak_all)
                        peak_all = a;
                }
            }
    printf("  peak over all algorithms, feedback and notes: %.5f (bound 1.0011)\n", peak_all);
    /* the feedback's spectrum: operator 4 alone as a carrier, feedback 7; with the two-sample mean (the voice) and a
     * reference without it (y = sin(2 pi (p + 0.5 y[n-1]))) */
    for (note = 24; note <= 48; note += 24) {
        npiq_fm_patch p = base_patch(7);
        double inc, ph = 0.0, prev = 0.0, h_avg, h_raw;
        uint32_t i;
        p.op[0].level = p.op[1].level = p.op[2].level = 0;
        p.fb = 7;
        render_note(&p, note, 127, 16384, y);
        for (i = 0; i < 8192; i++)
            x[i] = y[8192 + i];
        inc = npiq_pitch_inc(100.0f * ((float)note - 69.0f));
        for (i = 0; i < 16384; i++) {
            double v;
            ph += inc;
            v = sin(2.0 * T_PI * (ph + (double)NPIQ_FM_FB_TURNS * prev));
            prev = v;
            if (i >= 8192)
                ref[i - 8192] = v;
        }
        h_avg = hf_db(x);
        h_raw = hf_db(ref);
        printf("  feedback 7, note %u: energy above Fs/4 %.1f dB (mean of two), %.1f dB (no mean)\n", note, h_avg,
               h_raw);
        T_CHECK(h_avg < -30.0, "note %u: %.1f dB above Fs/4", note, h_avg);
        T_CHECK(h_avg < h_raw, "note %u: the mean does not help (%.1f vs %.1f)", note, h_avg, h_raw);
    }
}

/* ---- AC-6 (one voice): blocks, n = 0, adds into the buffer, idle ----------------------------------------- */

typedef struct { uint32_t at; npiq_fm_event e; } tl_ev;

/* a timeline of events at absolute samples, rendered with block sizes from `sizes` (cycled; 0 = random) */
static void render_timeline(npiq_fm *fm, const tl_ev *tl, uint32_t ntl, uint32_t n, const uint32_t *sizes,
                            uint32_t nsizes, uint32_t rseed, float *out)
{
    uint32_t pos = 0, t = 0, si = 0;
    memset(out, 0, n * sizeof *out);
    srand(rseed);
    while (pos < n) {
        uint32_t k = sizes[si % nsizes], ne = 0;
        npiq_fm_event ev[NPIQ_FM_EV_MAX];
        si++;
        if (k == 0)
            k = 1u + (uint32_t)rand() % 700u;
        if (k > n - pos)
            k = n - pos;
        while (t < ntl && tl[t].at < pos + k && ne < NPIQ_FM_EV_MAX) {
            ev[ne] = tl[t].e;
            ev[ne].offset = (uint16_t)(tl[t].at - pos);
            ne++;
            t++;
        }
        if (t < ntl && tl[t].at < pos + k)   /* more events than a call takes: cut the block there */
            k = tl[t].at - pos;
        npiq_fm_render(fm, ev, ne, k, out + pos);
        pos += k;
    }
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

static uint32_t voice_timeline(tl_ev *tl, uint32_t seed, int poly)
{
    uint32_t n = 0, at = 17, i;
    uint32_t held[16], nh = 0;
    srand(seed);
    for (i = 0; i < 60; i++) {
        at += 200u + (uint32_t)rand() % 3000u;
        if (nh && (rand() % 3 == 0 || nh >= (poly ? 8u : 3u))) {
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

static void fill_patch(npiq_fm_patch *p, uint32_t alg, uint32_t mode)
{
    *p = base_patch(alg);
    p->fb = 5;
    p->mode = (uint8_t)mode;
    p->op[0].attack = 3; p->op[0].decay = 400; p->op[0].sustain = 70; p->op[0].release = 300;
    p->op[1].coarse = 2; p->op[1].level = 85; p->op[1].decay = 900; p->op[1].sustain = 40; p->op[1].release = 200;
    p->op[2].coarse = 0; p->op[2].fine = 37; p->op[2].detune = 7; p->op[2].level = 75; p->op[2].attack = 40;
    p->op[3].coarse = 7; p->op[3].level = 60; p->op[3].vel_sens = 5; p->op[3].decay = 150; p->op[3].sustain = 20;
    p->pmod.drift_depth = 15;
    p->pmod.drift_rate = 40;
    p->pmod.vib_depth = 20;
    p->pmod.vib_delay_ms = 120;
    p->pmod.glide_ms = mode == NPIQ_FM_MONO ? 150 : 0;
}

static uint32_t hash_out;

static void test_blocks(void)
{
    static float ref[200000], got[200000];
    static tl_ev tl[64];
    static npiq_fm fm;
    static const uint32_t s256[] = { 256 }, s1[] = { 1 }, s7[] = { 7 }, s64[] = { 64 }, s128[] = { 128 },
                          s1000[] = { 1000 }, srnd[] = { 0 };
    static const uint32_t *sizes[] = { s1, s7, s64, s128, s1000, srnd };
    uint32_t mode, alg, si, nv;
    for (mode = 0; mode < 2; mode++)
        for (alg = 0; alg < NPIQ_FM_ALGS; alg += 3)
            for (nv = 1; nv <= NPIQ_FM_VOICES_MAX; nv += 5) {
                npiq_fm_patch p;
                uint32_t ntl = voice_timeline(tl, 11u + alg + 100u * mode + nv, mode == NPIQ_FM_POLY), n;
                fill_patch(&p, alg, mode);
                n = tl[ntl - 1].at + 30000u;
                if (n > 200000u) n = 200000u;
                npiq_fm_init(&fm, nv, &p, NULL, 99);
                render_timeline(&fm, tl, ntl, n, s256, 1, 1, ref);
                if (mode == 0 && alg == 0 && nv == 1)
                    hash_out = hash_f(ref, n);
                for (si = 0; si < 6; si++) {
                    npiq_fm_init(&fm, nv, &p, NULL, 99);
                    render_timeline(&fm, tl, ntl, n, sizes[si], 1, 5u + si, got);
                    T_CHECK(memcmp(ref, got, n * sizeof *ref) == 0, "mode %u alg %u voices %u sizes %u: differs", mode,
                            alg, nv, sizes[si][0]);
                }
            }
    /* n = 0 changes nothing; the render adds into the buffer; an idle pool writes nothing */
    {
        npiq_fm_patch p;
        static npiq_fm a, b;
        static float y0[512], y1[512];
        npiq_fm_event e = ev_on(10, 60, 100);
        uint32_t i;
        fill_patch(&p, 2, 0);
        npiq_fm_init(&a, 4, &p, NULL, 3);
        npiq_fm_render(&a, &e, 1, 300, y0);
        b = a;
        npiq_fm_render(&a, NULL, 0, 0, NULL);
        T_CHECK(memcmp(&a, &b, sizeof a) == 0, "n = 0 changed the pool");
        for (i = 0; i < 512; i++) {
            y0[i] = 0.0f;
            y1[i] = 0.25f;
        }
        b = a;
        npiq_fm_render(&a, NULL, 0, 512, y0);
        npiq_fm_render(&b, NULL, 0, 512, y1);
        for (i = 0; i < 512; i++)
            if (y1[i] != 0.25f + y0[i])
                break;
        T_CHECK(i == 512, "the render overwrote the buffer at %u", i);
        npiq_fm_init(&a, 6, &p, NULL, 3);
        for (i = 0; i < 512; i++)
            y1[i] = 0.5f;
        npiq_fm_render(&a, NULL, 0, 512, y1);
        for (i = 0; i < 512; i++)
            if (y1[i] != 0.5f)
                break;
        T_CHECK(i == 512, "an idle pool wrote at %u", i);
    }
}

/* ---- AC-5: the pool ----------------------------------------------------------------------------------------- */

/* the reference model of the poly allocation rule: per voice, its note, gate, start counter and release time */
typedef struct { uint32_t note, gate, start, rel; } ref_voice;

/* random poly sequences against the model. long_rel: release 10 s, so a used voice never goes idle in the run (idle =
 * never used); else release 1 ms and events >= 100 samples apart, so a released voice is idle by the next event
 * (a 1-sample release ends at the next tick boundary, <= 32 samples, and the voice turns off at the one after) */
static void pool_random(uint32_t nv, int long_rel, uint32_t seed)
{
    static npiq_fm fm;
    static float y[2048];
    ref_voice rv[NPIQ_FM_VOICES_MAX];
    npiq_fm_patch p = base_patch(7);
    uint32_t i, ev, now = 0, count = 0, stray = 0, refused = 0, bad = 0;
    p.op[1].level = p.op[2].level = p.op[3].level = 0;
    p.op[0].release = long_rel ? 10000 : 1;
    npiq_fm_init(&fm, nv, &p, NULL, seed);
    memset(rv, 0, sizeof rv);
    srand(seed);
    for (ev = 0; ev < 10000; ev++) {
        uint32_t gap = long_rel ? 1u + (uint32_t)rand() % 40u : 100u + (uint32_t)rand() % 200u;
        uint32_t note = 40u + (uint32_t)rand() % 12u, r = (uint32_t)rand() % 100u, off = (uint32_t)rand() % 8u;
        npiq_fm_event e;
        int want = -1;
        /* advance: render up to the event (in pieces of at most 2048) */
        while (gap) {
            uint32_t k = gap < 2048u ? gap : 2048u;
            npiq_fm_render(&fm, NULL, 0, k, y);
            now += k;
            gap -= k;
        }
        if (r < 3) {                              /* refused: a bad note, velocity 0, an offset past the block */
            e = r == 0 ? ev_on(off, 128u + note, 100) : r == 1 ? ev_on(off, note, 0) : ev_on(8, note, 100);
            refused++;
            npiq_fm_render(&fm, &e, 1, 8, y);
            now += 8;
            continue;
        }
        if (r < 55) {                             /* note on */
            uint32_t k, best = 0, age = 0;
            e = ev_on(off, note, 1u + (uint32_t)rand() % 127u);
            for (k = 0; k < nv && want < 0; k++)      /* the voice sounding this note */
                if (rv[k].start && rv[k].note == note && (rv[k].gate || long_rel))
                    want = (int)k;
            for (k = 0; k < nv && want < 0; k++)      /* an idle voice */
                if (!rv[k].start || (!rv[k].gate && !long_rel))
                    want = (int)k;
            if (want < 0) {                            /* the oldest note */
                for (k = 0; k < nv; k++)
                    if (count - rv[k].start >= age) {
                        age = count - rv[k].start;
                        best = k;
                    }
                want = (int)best;
            }
            count++;
            rv[want].note = note;
            rv[want].gate = 1;
            rv[want].start = count;
        } else {                                  /* note off */
            uint32_t k;
            e = ev_off(off, note);
            for (k = 0; k < nv && want < 0; k++)
                if (rv[k].start && rv[k].gate && rv[k].note == note)
                    want = (int)k;
            if (want >= 0) {
                rv[want].gate = 0;
                rv[want].rel = now + off;
            } else {
                stray++;
            }
        }
        npiq_fm_render(&fm, &e, 1, 8, y);
        now += 8;
        for (i = 0; i < nv; i++)
            if (rv[i].start && (fm.v[i].note != rv[i].note || fm.v[i].gate != rv[i].gate
                                || fm.v[i].start != rv[i].start))
                bad++;
    }
    T_CHECK(bad == 0, "voices %u %s: %u mismatches with the model", nv, long_rel ? "long" : "short", bad);
    T_CHECK(fm.stray == stray, "stray %u, model %u", fm.stray, stray);
    T_CHECK(fm.refused == refused, "refused %u, want %u", fm.refused, refused);
    T_CHECK(fm.count == count, "count %u, model %u", fm.count, count);
}

static double max_step(const float *y, uint32_t from, uint32_t to)
{
    double m = 0.0;
    uint32_t i;
    for (i = from + 1u; i < to; i++)
        if (fabs((double)y[i] - (double)y[i - 1]) > m)
            m = fabs((double)y[i] - (double)y[i - 1]);
    return m;
}

static double peak_of(const float *y, uint32_t from, uint32_t to)
{
    double m = 0.0;
    uint32_t i;
    for (i = from; i < to; i++)
        if (fabs((double)y[i]) > m)
            m = fabs((double)y[i]);
    return m;
}

/* a steal (or retrigger) keeps the old output and fades it: y = new x m + tail x (1 - m), m up 1/32 a sample, so a step
 * is at most the new sound's own largest step + |new - tail| / 32 <= step_new + 2 peak / 32 */
static void test_steal(void)
{
    static npiq_fm fm;
    static float y[8192], f[8192];
    npiq_fm_patch p = base_patch(7);
    npiq_fm_event e[2];
    uint32_t at, bad = 0;
    double worst = 0.0;
    p.op[1].level = p.op[2].level = p.op[3].level = 0;
    /* the new note fresh, for its own largest step */
    render_note(&p, 84, 127, 8192, f);
    for (at = 300; at < 332; at++) {
        double s_new = max_step(f, 0, 8192), pk = peak_of(f, 0, 8192), s, bound;
        npiq_fm_init(&fm, 1, &p, NULL, 1);
        memset(y, 0, sizeof y);
        e[0] = ev_on(0, 72, 127);
        npiq_fm_render(&fm, e, 1, at, y);
        e[0] = ev_on(0, 84, 127);   /* one voice: steals */
        npiq_fm_render(&fm, e, 1, 8192 - at, y + at);
        s = max_step(y, at - 1u, at + 64u);
        bound = s_new + 2.0 * pk / NPIQ_FM_XFADE + 1e-6;
        if (s > bound)
            bad++;
        if (s / bound > worst)
            worst = s / bound;
    }
    printf("  steal: worst step %.3f of its bound\n", worst);
    T_CHECK(bad == 0, "%u steals over the step bound", bad);
}

/* phases restart at a non-legato note: two notes from idle at the same tick phase sound the same */
static void test_restart(void)
{
    static npiq_fm fm;
    static float a[4096], b[4096];
    npiq_fm_patch p = base_patch(0);
    npiq_fm_event e[2];
    p.op[0].attack = 20;
    p.op[1].coarse = 3;
    p.op[0].release = 1; p.op[1].release = 1; p.op[2].release = 1; p.op[3].release = 1;
    p.pmod.drift_depth = 0;
    p.pmod.vib_depth = 0;
    npiq_fm_init(&fm, 1, &p, NULL, 1);
    memset(a, 0, sizeof a);
    memset(b, 0, sizeof b);
    e[0] = ev_on(5, 60, 100);
    e[1] = ev_off(200, 60);
    npiq_fm_render(&fm, e, 2, 4096, a);
    T_CHECK(!fm.v[0].on && !fm.v[0].xn, "idle after the first note");
    e[0] = ev_on(5, 60, 100);   /* 4096 + 5 = 5 mod 32: same tick phase */
    npiq_fm_render(&fm, e, 2, 4096, b);
    T_CHECK(memcmp(a, b, sizeof a) == 0, "the second attack differs from the first");
    /* retrigger of a sounding note: the same voice, phases from 0, never two voices */
    npiq_fm_init(&fm, 4, &p, NULL, 1);
    e[0] = ev_on(0, 60, 100);
    npiq_fm_render(&fm, e, 1, 100, a);
    npiq_fm_render(&fm, e, 1, 100, a);
    T_CHECK(fm.v[0].on && !fm.v[1].on && !fm.v[2].on && !fm.v[3].on, "a retrigger took a second voice");
}

static void test_mono(void)
{
    static npiq_fm fm;
    static float y[4096];
    npiq_fm_patch p = base_patch(0);
    npiq_fm_event e;
    float tgt;
    uint32_t i;
    p.mode = NPIQ_FM_MONO;
    p.pmod.glide_ms = 100;
    p.op[0].decay = 500;
    p.op[0].sustain = 60;
    npiq_fm_init(&fm, 4, &p, NULL, 1);
    e = ev_on(0, 60, 100);
    npiq_fm_render(&fm, &e, 1, 1000, y);
    T_CHECK(fm.v[0].on && fm.v[0].note == 60, "first note");
    {
        float e0 = npiq_fm_env_now(&fm.v[0], 0), p0 = fm.v[0].op[1].p;
        uint32_t st = fm.v[0].op[0].st;
        tgt = fm.v[0].pm.target;
        e = ev_on(0, 67, 100);   /* legato */
        npiq_fm_render(&fm, &e, 1, 1, y);
        T_CHECK(fm.v[0].note == 67 && fm.v[0].pm.target != tgt, "legato moves the pitch target");
        T_CHECK(fm.v[0].op[0].st == st && fabsf(npiq_fm_env_now(&fm.v[0], 0) - e0) < 0.01f && fm.v[0].op[1].p != 0.0f,
                "legato restarted the envelope or the phases (%u/%u, %g/%g, p %g/%g)", fm.v[0].op[0].st, st,
                (double)npiq_fm_env_now(&fm.v[0], 0), (double)e0, (double)fm.v[0].op[1].p, (double)p0);
        T_CHECK(fm.v[0].xn == 0, "legato crossfades");
    }
    tgt = fm.v[0].pm.target;
    e = ev_off(0, 67);           /* back to 60, legato */
    npiq_fm_render(&fm, &e, 1, 500, y);
    T_CHECK(fm.v[0].note == 60 && fm.v[0].gate && fm.v[0].pm.target != tgt && fm.v[0].xn == 0,
            "release of the top note glides back to the held one");
    e = ev_off(0, 60);
    npiq_fm_render(&fm, &e, 1, 500, y);
    T_CHECK(!fm.v[0].gate && fm.nheld == 0, "the last release releases the voice");
    for (i = 1; i < 4; i++)
        T_CHECK(!fm.v[i].on, "mono used voice %u", i);
    /* a note off for a note not held: counted */
    e = ev_off(0, 99);
    npiq_fm_render(&fm, &e, 1, 1, y);
    T_CHECK(fm.stray == 1, "stray in mono %u", fm.stray);
    /* overflow: 9 notes held, the oldest dropped */
    npiq_fm_init(&fm, 1, &p, NULL, 1);
    for (i = 0; i < 9; i++) {
        e = ev_on(0, 50u + i, 100);
        npiq_fm_render(&fm, &e, 1, 10, y);
    }
    T_CHECK(fm.nheld == NPIQ_FM_MONO_STACK && fm.dropped == 1 && fm.held[0] == 51, "stack overflow: %u held, %u "
            "dropped, oldest %u", fm.nheld, fm.dropped, fm.held[0]);
    /* the dropped note's off is a stray; the rest unwind down the stack */
    e = ev_off(0, 50);
    npiq_fm_render(&fm, &e, 1, 10, y);
    T_CHECK(fm.stray == 1, "dropped note's off");
    for (i = 8; i >= 2; i--) {
        e = ev_off(0, 50u + i);
        npiq_fm_render(&fm, &e, 1, 10, y);
        T_CHECK(fm.v[0].note == 50u + i - 1u && fm.v[0].gate, "unwind to %u", 50u + i - 1u);
    }
    /* a note with nothing held restarts (phases from 0, crossfade from the old sound) */
    e = ev_off(0, 51);
    npiq_fm_render(&fm, &e, 1, 10, y);
    e = ev_on(0, 70, 100);
    npiq_fm_render(&fm, &e, 1, 1, y);
    T_CHECK(fm.v[0].xn == NPIQ_FM_XFADE - 1u, "a fresh mono note after a release crossfades (xn %u)", fm.v[0].xn);
}

/* switching the mode releases every voice with the fade; the output stays continuous */
static void test_mode_switch(void)
{
    static npiq_fm fm;
    static float y[4096];
    npiq_fm_patch p = base_patch(7), q;
    npiq_fm_event e[4];
    uint32_t i;
    double pk, s;
    p.op[1].level = p.op[2].level = p.op[3].level = 0;
    npiq_fm_init(&fm, 4, &p, NULL, 1);
    memset(y, 0, sizeof y);
    for (i = 0; i < 4; i++)
        e[i] = ev_on(i, 60u + 4u * i, 127);
    npiq_fm_render(&fm, e, 4, 2000, y);
    q = p;
    q.mode = NPIQ_FM_MONO;
    npiq_fm_set_patch(&fm, &q);
    for (i = 0; i < 4; i++)
        T_CHECK(!fm.v[i].on && fm.v[i].xn == NPIQ_FM_XFADE, "voice %u not faded at the switch", i);
    npiq_fm_render(&fm, NULL, 0, 2000, y + 2000);
    pk = peak_of(y, 1000, 2000);
    s = max_step(y, 1999, 2040);
    T_CHECK(s <= max_step(y, 1000, 2000) + pk / NPIQ_FM_XFADE + 1e-6, "switch step %.4f", s);
    T_CHECK(peak_of(y, 2000 + NPIQ_FM_XFADE, 4000) == 0.0, "sound after the fade");
    T_CHECK(fm.mode == NPIQ_FM_MONO && fm.nheld == 0, "mode");
}

/* the render's contract: out-of-order events applied at the current position and counted; more than EV_MAX refused */
static void test_contract(void)
{
    static npiq_fm fm;
    static float y[256];
    npiq_fm_patch p = base_patch(7);
    npiq_fm_event e[NPIQ_FM_EV_MAX + 3];
    uint32_t i;
    npiq_fm_init(&fm, 6, &p, NULL, 1);
    e[0] = ev_on(100, 60, 100);
    e[1] = ev_on(50, 62, 100);
    npiq_fm_render(&fm, e, 2, 256, y);
    T_CHECK(fm.late == 1 && fm.v[0].on && fm.v[1].on, "late %u", fm.late);
    npiq_fm_init(&fm, 6, &p, NULL, 1);
    for (i = 0; i < NPIQ_FM_EV_MAX + 3u; i++)
        e[i] = ev_off(i, 30);
    npiq_fm_render(&fm, e, NPIQ_FM_EV_MAX + 3u, 256, y);
    T_CHECK(fm.refused == 3 && fm.stray == NPIQ_FM_EV_MAX, "over EV_MAX: refused %u stray %u", fm.refused, fm.stray);
    /* a voice count out of range is clamped */
    npiq_fm_init(&fm, 0, &p, NULL, 1);
    T_CHECK(fm.nv == 1, "nv 0 -> %u", fm.nv);
    npiq_fm_init(&fm, 99, &p, NULL, 1);
    T_CHECK(fm.nv == NPIQ_FM_VOICES_MAX, "nv 99 -> %u", fm.nv);
}

static void test_pool(void)
{
    uint32_t nv;
    for (nv = 1; nv <= NPIQ_FM_VOICES_MAX; nv++) {
        pool_random(nv, 0, 100u + nv);
        pool_random(nv, 1, 200u + nv);
    }
}

/* the band cap (patch.bandlimit; docs/FM.md "Aliasing"): off changes nothing (the fm hash); its table grows with s;
 * a low note sounds as without it; a modulator above the limit is switched off (the carrier alone) */
static void test_bandlimit(void)
{
    static float a[8192], b[8192];
    npiq_fm_patch p = base_patch(0), q;
    npiq_fm_prep d;
    uint32_t k, i;
    p.op[2].level = p.op[3].level = 0;
    p.op[1].coarse = 14;
    p.bandlimit = 1;
    npiq_fm_prepare(&d, &p);
    for (k = 1; k <= NPIQ_FM_BAND_STEPS; k++)
        T_CHECK(d.band[k] >= d.band[k - 1], "band table not monotone at %u", k);
    T_CHECK(d.band[0] > 0.0f, "band at s = 0");
    q = p;
    q.bandlimit = 0;
    p.op[1].coarse = 1;
    q.op[1].coarse = 1;
    render_note(&p, 36, 127, 8192, a);
    render_note(&q, 36, 127, 8192, b);
    T_CHECK(memcmp(a, b, sizeof a) == 0, "the cap changed a low note");
    /* ratio 14 at note 96: the modulator alone is at 29 kHz, past 0.45 Fs: s = 0 */
    p.op[1].coarse = 14;
    q = p;
    q.bandlimit = 0;
    q.op[1].level = 0;
    render_note(&p, 96, 127, 8192, a);
    render_note(&q, 96, 127, 8192, b);
    for (i = 0; i < 8192; i++)
        if (a[i] != b[i])
            break;
    T_CHECK(i == 8192, "capped to s = 0 is not the carrier alone (sample %u)", i);
    /* the step a note takes is the largest s = i / 16 with band[i] within the limit (0.45 / its increment): every
     * note of a ratio-7 patch, the modulator's gain capped by exactly s */
    p = base_patch(0);
    p.op[2].level = p.op[3].level = 0;
    p.op[1].coarse = 7;
    p.bandlimit = 1;
    q = p;
    q.bandlimit = 0;
    npiq_fm_prepare(&d, &p);
    {
        static npiq_fm fa, fb;
        uint32_t note, bad = 0, cut = 0;
        for (note = 24; note <= 108; note++) {
            npiq_fm_event e = ev_on(0, note, 127);
            float lim = 0.45f / npiq_pitch_inc(npiq_pitch_cents(npiq_tuning_get(NULL, 0), 0, note, 0.0f)), y[4];
            uint32_t want = 0, s16;
            for (k = 0; k <= NPIQ_FM_BAND_STEPS; k++)
                if (d.band[k] <= lim)
                    want = k;
            npiq_fm_init(&fa, 1, &p, NULL, 1);
            npiq_fm_init(&fb, 1, &q, NULL, 1);
            npiq_fm_render(&fa, &e, 1, 1, y);
            npiq_fm_render(&fb, &e, 1, 1, y);
            s16 = (uint32_t)(fa.v[0].op[1].g / fb.v[0].op[1].g * (float)NPIQ_FM_BAND_STEPS + 0.5f);
            if (s16 != want)
                bad++;
            cut += want < NPIQ_FM_BAND_STEPS;
        }
        T_CHECK(bad == 0 && cut > 10u, "band cap steps: %u notes off the largest step that fits (%u notes capped)",
                bad, cut);
    }
}

/* state right after a note: the phase step is the new note's from its own sample (not the old note's until the next
 * tick), and the envelope stored after n samples is the value for the next sample: n x the attack's step */
static void test_note_state(void)
{
    static npiq_fm fm;
    static float y[512];
    npiq_fm_patch p = base_patch(7);
    npiq_fm_event e;
    uint32_t n;
    double want, got;
    p.op[1].level = p.op[2].level = p.op[3].level = 0;
    p.op[0].attack = 100;
    npiq_fm_init(&fm, 1, &p, NULL, 1);
    e = ev_on(0, 60, 127);
    npiq_fm_render(&fm, &e, 1, 300, y);        /* tick phase now 300 mod 32 = 12 */
    e = ev_on(0, 72, 127);                     /* a steal mid-tick */
    npiq_fm_render(&fm, &e, 1, 1, y);
    want = npiq_pitch_inc(npiq_pitch_cents(npiq_tuning_get(NULL, 0), 0, 72, 0.0f)) * NPIQ_FM_SINE_N;
    got = fm.v[0].op[0].c;
    T_CHECK(fabs(got / want - 1.0) < 1e-6, "phase step after a mid-tick note %.6g, want %.6g", got, want);
    for (n = 1; n < 20; n++) {
        double att = 1.0 / (100.0 * FS / 1000.0);
        npiq_fm_init(&fm, 1, &p, NULL, 1);
        e = ev_on(0, 60, 127);
        npiq_fm_render(&fm, &e, 1, n, y);
        got = npiq_fm_env_now(&fm.v[0], 0);
        T_CHECK(fabs(got - n * att) < 1e-6, "envelope after %u samples %.8f, want %.8f", n, got, n * att);
    }
}

/* the default patch (plan 04-02 Task 4): in range, band cap on (Carlos, 2026-12-18), silent until a sound is set */
static void test_patch_init(void)
{
    static npiq_fm fm;
    npiq_fm_patch p;
    npiq_fm_event e = ev_on(0, 60, 127);
    float y[512] = { 0 };
    uint32_t i;
    memset(&p, 0xA5, sizeof p);
    npiq_fm_patch_init(&p);
    T_CHECK(p.bandlimit == 1u, "the band cap is off by default");
    T_CHECK(npiq_fm_patch_clamp(&p) == 0, "the default patch is out of range");
    T_CHECK(p.op[0].level == 0 && p.op[3].level == 0 && p.level == NPIQ_FM_LEVEL_MAX && p.fb == 0 && p.alg == 0 &&
            p.mode == NPIQ_FM_POLY && p.pmod.drift_depth == 0 && p.pmod.vib_depth == 0, "default values");
    npiq_fm_init(&fm, 2, &p, NULL, 1);
    npiq_fm_render(&fm, &e, 1, 512, y);
    for (i = 0; i < 512 && y[i] == 0.0f; i++) {}
    T_CHECK(i == 512, "the default patch sounds at %u", i);
}

/* after the note the voice's pitch follows its pitch modulation, a tick at a time (plan 04-02 Task 4: npiq_pmod_hold):
 * a mono-legato glide moves every operator's step to the new note's, and the vibrato swings it */
static void test_pitch_follows(void)
{
    static npiq_fm fm;
    static float y[44100];
    npiq_fm_patch p = base_patch(7);
    npiq_fm_event e[2];
    double inc72 = npiq_pitch_inc(npiq_pitch_cents(npiq_tuning_get(NULL, 0), 0, 72, 0.0f)) * NPIQ_FM_SINE_N;
    double lo = 1e9, hi = 0.0;
    uint32_t i;
    p.mode = NPIQ_FM_MONO;
    p.op[1].coarse = 3;
    p.pmod.glide_ms = 50;
    npiq_fm_init(&fm, 1, &p, NULL, 1);
    e[0] = ev_on(0, 60, 127);
    e[1] = ev_on(100, 72, 127);                 /* legato: glides */
    npiq_fm_render(&fm, e, 2, 8820, y);         /* 200 ms: the glide is over */
    T_CHECK(fabs(fm.v[0].op[0].c / inc72 - 1.0) < 1e-5 && fabs(fm.v[0].op[1].c / (3.0 * inc72) - 1.0) < 1e-5,
            "after the glide the steps are %.6g / %.6g, want %.6g / %.6g", fm.v[0].op[0].c, fm.v[0].op[1].c, inc72,
            3.0 * inc72);
    p = base_patch(7);
    p.pmod.vib_depth = 50;
    p.pmod.vib_rate = 500;
    npiq_fm_init(&fm, 1, &p, NULL, 1);
    e[0] = ev_on(0, 72, 127);
    npiq_fm_render(&fm, e, 1, 11025, y);       /* past the vibrato's fade-in */
    for (i = 0; i < 64; i++) {                  /* two vibrato cycles, a tick at a time */
        double c = fm.v[0].op[0].c / inc72;
        if (c < lo) lo = c;
        if (c > hi) hi = c;
        npiq_fm_render(&fm, NULL, 0, 87, y);
    }
    T_CHECK(hi > 1.02 && lo < 0.98, "the vibrato (50 cents) does not move the step: %.4f .. %.4f", lo, hi);
}

int main(int argc, char **argv)
{
    T_RUN(test_table);
    T_RUN(test_algorithms);
    T_RUN(test_carriers);
    T_RUN(test_pitch);
    T_RUN(test_envelopes);
    T_RUN(test_velocity);
    T_RUN(test_onset);
    T_RUN(test_feedback);
    T_RUN(test_blocks);
    T_RUN(test_pool);
    T_RUN(test_steal);
    T_RUN(test_restart);
    T_RUN(test_mono);
    T_RUN(test_mode_switch);
    T_RUN(test_contract);
    T_RUN(test_bandlimit);
    T_RUN(test_note_state);
    T_RUN(test_patch_init);
    T_RUN(test_pitch_follows);
    printf("fm hash %08x\n", hash_out);
    if (argc > 1) {
        FILE *f = fopen(argv[1], "w");
        if (f) {
            fprintf(f, "%08x\n", hash_out);
            fclose(f);
        }
    }
    return T_EXIT();
}
