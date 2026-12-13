/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host tests for core/voice/kit and core/util/dspmath (plan 03-02, AC-2b, AC-3): each instrument's
 * character by numbers (printed with the measured value), headroom, silence, choke, retrigger, safe settings, exp2.
 * The tests may use libm; core/ may not. */
#include <float.h>
#include <math.h>

#include "t.h"
#include "../core/voice/kit.h"
#include "../core/util/dspmath.h"

#define FS   (24000000.0 / 544.0)
#define MAXN 220000u

static npiq_kit K;
static float L[MAXN], R[MAXN], M[MAXN];

/* render n frames of the KIT into L, R and M = L + R */
static void render(uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        L[i] = R[i] = 0.0f;
        npiq_kit_tick(&K, &L[i], &R[i]);
        M[i] = L[i] + R[i];
    }
}

static uint32_t solo(uint32_t inst, uint32_t vel, int32_t cents, uint32_t n)
{
    npiq_kit_init(&K, 1234u);
    npiq_kit_trigger(&K, inst, vel, cents);
    render(n);
    return n;
}

static double peak(const float *x, uint32_t a, uint32_t b)
{
    double p = 0;
    uint32_t i;
    for (i = a; i < b; i++)
        if (fabs(x[i]) > p)
            p = fabs(x[i]);
    return p;
}

/* power spectrum of x[0..n) at bin k (naive DFT; n a few thousand) */
static double power_at(const float *x, uint32_t n, uint32_t k)
{
    double re = 0, im = 0, w = 2.0 * 3.14159265358979323846 * k / n;
    uint32_t i;
    for (i = 0; i < n; i++) {
        re += x[i] * cos(w * i);
        im -= x[i] * sin(w * i);
    }
    return re * re + im * im;
}

/* share of the energy above hz, and the strongest bin's frequency, over x[0..n) */
static double share_above(const float *x, uint32_t n, double hz, double *fpeak)
{
    double tot = 0, hi = 0, best = -1;
    uint32_t k;
    for (k = 1; k < n / 2u; k++) {
        double p = power_at(x, n, k), f = k * FS / n;
        tot += p;
        if (f > hz)
            hi += p;
        if (p > best) {
            best = p;
            *fpeak = f;
        }
    }
    return hi / tot;
}

/* frequency from upward zero crossings between samples a and b (the mean period) */
static double zc_freq(const float *x, uint32_t a, uint32_t b)
{
    uint32_t i, first = 0, last = 0, n = 0;
    for (i = a + 1u; i < b; i++)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) {
            if (n == 0)
                first = i;
            last = i;
            n++;
        }
    return n < 2 ? 0.0 : (n - 1) * FS / (last - first);
}

/* the mean frequency over the first half cycle: the hit starts at a zero (phase 0); the next sign change is half a
 * period later */
static double first_half_freq(const float *x, uint32_t n)
{
    uint32_t i;
    for (i = 3; i < n; i++)
        if ((x[i - 1] < 0.0f) != (x[i] < 0.0f))
            return FS / (2.0 * i);
    return 0.0;
}

/* ---- dspmath ----------------------------------------------------------------------------------------------- */

static void test_exp2(void)
{
    int32_t c;
    double worst = 0, worst_rel = 0, x;
    for (c = -2400; c <= 2400; c++) {
        double got = npiq_exp2((float)c / 1200.0f), err = fabs(1200.0 * log2(got) - c);
        if (err > worst)
            worst = err;
    }
    for (x = -125.0; x <= 125.0; x += 0.0137) {
        double rel = fabs(npiq_exp2((float)x) / exp2((float)x) - 1.0);
        if (rel > worst_rel)
            worst_rel = rel;
    }
    printf("     exp2: worst %.4f cent over +-2400 cents; worst relative %.2e over +-125\n", worst, worst_rel);
    T_CHECK(worst < 0.1, "exp2 error %.4f cent", worst);
    T_CHECK(worst_rel < 6e-5, "exp2 relative error %.2e", worst_rel);
    T_CHECK(fabs(npiq_decay60(441.0f) - pow(0.001, 1.0 / 441.0)) < 1e-6, "decay60");
    T_CHECK(npiq_wrap1(-0.25f) == 0.75f && npiq_wrap1(2.5f) == 0.5f && npiq_wrap1(0.0f) == 0.0f, "wrap1");
}

/* ---- AC-3: each instrument, by numbers ----------------------------------------------------------------------- */

static void test_kick(void)
{
    double fe, fl, p64, p127;
    /* the pitch fall alone: color 0 (no FM blip, which would move the first zero crossing) */
    npiq_kit_init(&K, 1234u);
    K.set[NPIQ_KIT_KICK].color = 0;
    npiq_kit_trigger(&K, NPIQ_KIT_KICK, 127, 0);
    render(26000);
    fe = first_half_freq(M, (uint32_t)(0.010 * FS));
    fl = zc_freq(M, (uint32_t)(0.080 * FS), (uint32_t)(0.120 * FS));
    printf("     kick: %.1f Hz over its first half cycle, %.1f Hz at 80-120 ms: x%.2f\n", fe, fl, fe / fl);
    T_CHECK(fe >= 2.0 * fl && fe < 250.0 && fl > 40.0 && fl < 60.0, "kick pitch fall %.1f -> %.1f", fe, fl);
    p127 = peak(M, 0, 26000);
    solo(NPIQ_KIT_KICK, 64, 0, 26000);
    p64 = peak(M, 0, 26000);
    printf("     kick: velocity 64 / 127 peak ratio %.4f (curve (64/127)^2 = %.4f)\n", p64 / p127,
           (64.0 / 127) * (64.0 / 127));
    T_CHECK(fabs(p64 / p127 - (64.0 / 127) * (64.0 / 127)) < 0.02, "velocity curve");
    solo(NPIQ_KIT_KICK, 127, 1200, 26000);
    fe = zc_freq(M, (uint32_t)(0.080 * FS), (uint32_t)(0.120 * FS));
    printf("     kick: +1200 cents -> %.1f Hz at 80-120 ms (x%.3f)\n", fe, fe / fl);
    T_CHECK(fabs(fe / fl - 2.0) < 0.02, "pitch offset in cents");
}

static void test_snare(void)
{
    uint32_t n = 4096, k, kpk = 0;
    double hi, fpk, best = 0, floor_sum = 0;
    uint32_t floor_n = 0;
    solo(NPIQ_KIT_SNARE, 127, 0, n);
    hi = share_above(M, n, 2000.0, &fpk);
    for (k = (uint32_t)(150.0 * n / FS); k <= (uint32_t)(400.0 * n / FS); k++) {
        double p = power_at(M, n, k);
        if (p > best) {
            best = p;
            kpk = k;
        }
    }
    for (k = (uint32_t)(600.0 * n / FS); k <= (uint32_t)(1200.0 * n / FS); k++) {
        floor_sum += power_at(M, n, k);
        floor_n++;
    }
    printf("     snare: tonal peak %.0f Hz %.1f dB above the 600-1200 Hz floor; %.0f %% of energy above 2 kHz\n",
           kpk * FS / n, 10 * log10(best / (floor_sum / floor_n)), 100 * hi);
    T_CHECK(10 * log10(best / (floor_sum / floor_n)) >= 10.0, "snare tone");
    T_CHECK(hi >= 0.30, "snare noise above 2 kHz %.2f", hi);
}

static void test_hats(void)
{
    double hc, ho, f;
    solo(NPIQ_KIT_CHAT, 127, 0, 4096);
    hc = share_above(M, 4096, 5000.0, &f);
    solo(NPIQ_KIT_OHAT, 127, 0, 4096);
    ho = share_above(M, 4096, 5000.0, &f);
    printf("     hats: %.0f %% (closed), %.0f %% (open) of energy above 5 kHz\n", 100 * hc, 100 * ho);
    T_CHECK(hc >= 0.70 && ho >= 0.70, "hats above 5 kHz");
}

/* clap: envelope peaks (max |x| per 1 ms) in the first 40 ms, counted when they stand 6 dB over the dip before */
static void test_clap(void)
{
    double e[40], dip;
    uint32_t i, peaks = 0;
    int rising = 1;
    solo(NPIQ_KIT_CLAP, 127, 0, 4410);
    for (i = 0; i < 40; i++)
        e[i] = peak(M, (uint32_t)(i * FS / 1000), (uint32_t)((i + 1) * FS / 1000));
    dip = 0;
    for (i = 0; i < 40; i++) {
        if (rising && (i == 39 || e[i + 1] < e[i])) {
            if (peaks == 0 || e[i] >= 2.0 * dip)
                peaks++;
            rising = 0;
            dip = e[i];
        } else if (!rising && e[i] < dip) {
            dip = e[i];
        } else if (!rising && e[i] > dip) {
            rising = 1;
        }
    }
    printf("     clap: %u bursts 6 dB apart in the first 40 ms\n", peaks);
    T_CHECK(peaks >= 3, "clap bursts %u", peaks);
}

static void test_click_toms(void)
{
    double p, after, fl, fh, f;
    solo(NPIQ_KIT_CLICK, 127, 0, 4410);
    p = peak(M, 0, 4410);
    after = peak(M, (uint32_t)(0.010 * FS), 4410);
    printf("     click: %.1f dB at 10 ms\n", 20 * log10(after / p + 1e-12));
    T_CHECK(after < 0.01 * p, "click not below -40 dB at 10 ms");
    solo(NPIQ_KIT_LTOM, 127, 0, 26000);
    fl = zc_freq(M, (uint32_t)(0.15 * FS), (uint32_t)(0.25 * FS));
    (void)share_above(M, 8192, 1e9, &f);
    solo(NPIQ_KIT_HTOM, 127, 0, 26000);
    fh = zc_freq(M, (uint32_t)(0.15 * FS), (uint32_t)(0.25 * FS));
    printf("     toms: low %.1f Hz, high %.1f Hz (x%.2f)\n", fl, fh, fh / fl);
    T_CHECK(fl > 60.0 && fh >= 1.3 * fl, "toms");
}

/* ---- AC-3: headroom, silence, choke, retrigger -------------------------------------------------------------- */

static void test_headroom(void)
{
    static const int16_t tune[] = { -1200, 0, 1200 };
    static const uint8_t color[] = { 0, 100 };
    static const int8_t pan[] = { -100, 0, 100 };
    uint32_t a, b, c, d, rt, i;
    double sum = 0, worst = 0;
    for (i = 0; i < NPIQ_KIT_N; i++)
        sum += npiq_kit_ceiling(i);
    T_CHECK(sum <= NPIQ_KIT_PEAK + 1e-6, "ceilings sum %.3f", sum);
    for (a = 0; a < 3; a++)
        for (b = 0; b < 2; b++)
            for (c = 0; c < 2; c++)
                for (d = 0; d < 3; d++)
                    for (rt = 0; rt < 3; rt++) {
                        npiq_kit_init(&K, 99u + a);
                        for (i = 0; i < NPIQ_KIT_N; i++) {
                            npiq_kit_set s = K.set[i];
                            s.tune = tune[a];
                            s.decay = b ? 65535u : 0u;      /* clamped to the instrument's range */
                            s.color = color[c];
                            s.pan = pan[d];
                            s.level = 100;
                            (void)npiq_kit_set_inst(&K, i, &s);
                            npiq_kit_trigger(&K, i, 127, 0);
                        }
                        render(rt == 0 ? 13000u : 17u * rt);
                        if (worst < peak(L, 0, rt == 0 ? 13000u : 17u * rt)) worst = peak(L, 0, rt ? 17u * rt : 13000u);
                        if (worst < peak(R, 0, rt == 0 ? 13000u : 17u * rt)) worst = peak(R, 0, rt ? 17u * rt : 13000u);
                        if (rt) {                       /* retrigger all 8 while they sound */
                            for (i = 0; i < NPIQ_KIT_N; i++)
                                npiq_kit_trigger(&K, i, 127, 0);
                            render(13000u);
                            if (worst < peak(L, 0, 13000u)) worst = peak(L, 0, 13000u);
                            if (worst < peak(R, 0, 13000u)) worst = peak(R, 0, 13000u);
                        }
                    }
    printf("     headroom: all 8 at 127 on one sample, 108 cases of tune, decay, color, pan, retrigger: peak %.3f "
           "(bound %.2f)\n", worst, sum);
    T_CHECK(worst <= 0.9, "peak %.3f", worst);
}

static void test_silence(void)
{
    uint32_t i, bad = 0, n;
    npiq_kit_init(&K, 5u);
    render(44118u);
    for (i = 0; i < 44118u; i++)
        if (L[i] != 0.0f || R[i] != 0.0f)
            bad++;
    T_CHECK(bad == 0, "no hit, not silent");
    for (i = 0; i < NPIQ_KIT_N; i++) {
        npiq_kit_set s = K.set[i];
        s.decay = 65535u;
        (void)npiq_kit_set_inst(&K, i, &s);
        npiq_kit_trigger(&K, i, 127, 0);
    }
    for (n = 0; n < 50u; n++) {                         /* 5 s: the longest decay is 2 s to -60 dB, 4 s to the floor */
        render(4411u);
        for (i = 0, bad = 0; i < NPIQ_KIT_N; i++)
            bad += K.v[i].on;
        if (bad == 0)
            break;
    }
    T_CHECK(bad == 0, "%u voices still on after 5 s", bad);
    render(1000u);
    for (i = 0, bad = 0; i < 1000u; i++)
        if (L[i] != 0.0f || R[i] != 0.0f)
            bad++;
    for (i = 0; i < NPIQ_KIT_N; i++)
        if (K.v[i].svf.ic1 != 0.0f || K.v[i].svf.ic2 != 0.0f)
            bad++;
    printf("     silence: every voice idle after %.1f s; output exactly 0, filter states 0\n", (n + 1) * 0.1);
    T_CHECK(bad == 0, "not exact silence after idle: %u", bad);
}

/* no state goes subnormal while a voice plays (RT-02): pi32v2 FTZ is unverified, and a subnormal multiply can cost
 * tens of cycles on an FPU without it. Every instrument at its longest decay, state checked after every frame */
static int sub(float x)
{
    return x != 0.0f && fabsf(x) < FLT_MIN;
}

static uint32_t subnormal_run(uint32_t block)
{
    uint32_t i, f, bad = 0;
    npiq_kit_init(&K, 9u);
    for (i = 0; i < NPIQ_KIT_N; i++) {
        npiq_kit_set s = K.set[i];
        s.decay = 65535u;
        (void)npiq_kit_set_inst(&K, i, &s);
        npiq_kit_trigger(&K, i, 127, 0);
    }
    for (f = 0; f < 5u * 44118u; f += block) {
        for (i = 0; i < 2u * block; i++)
            L[i] = 0.0f;
        npiq_kit_render_add(&K, L, block);
        for (i = 0; i < 2u * block; i++)
            bad += sub(L[i]);
        for (i = 0; i < NPIQ_KIT_N; i++) {
            const npiq_kit_voice *v = &K.v[i];
            bad += sub(v->env) || sub(v->env2) || sub(v->penv) || sub(v->svf.ic1) || sub(v->svf.ic2)
                   || sub(v->last) || sub(v->tail);
        }
    }
    return bad;
}

static void test_no_subnormal(void)
{
    uint32_t b1 = subnormal_run(1u), b256 = subnormal_run(256u), b1000 = subnormal_run(1000u);
    printf("     subnormal: %u / %u / %u in blocks of 1 / 256 / 1000\n", b1, b256, b1000);
    T_CHECK(b1 == 0 && b256 == 0 && b1000 == 0, "subnormal state or output");
}

static void test_choke_retrigger(void)
{
    uint32_t i, bad = 0;
    double worst_rt = 0;
    float buf[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
    npiq_kit_init(&K, 7u);
    npiq_kit_trigger(&K, NPIQ_KIT_OHAT, 127, 0);
    render(1000u);
    npiq_kit_trigger(&K, NPIQ_KIT_CHAT, 127, 0);
    render(33u);
    T_CHECK(!K.v[NPIQ_KIT_OHAT].on && K.v[NPIQ_KIT_OHAT].tail_d == 0.0f && K.v[NPIQ_KIT_CHAT].on,
            "closed hat did not choke the open hat");
    /* same sample: both play (instrument order) */
    npiq_kit_init(&K, 7u);
    npiq_kit_trigger(&K, NPIQ_KIT_CHAT, 127, 0);
    npiq_kit_trigger(&K, NPIQ_KIT_OHAT, 127, 0);
    render(10u);
    T_CHECK(K.v[NPIQ_KIT_OHAT].on && K.v[NPIQ_KIT_CHAT].on, "same-sample hats");

    /* retrigger mid-sound: the biggest sample-to-sample step after it stays within 1.3 x a fresh hit's own. The
     * crossfade itself adds at most |new - old| / 32 per sample, and the noise voices' steps vary from hit to hit;
     * a hard cut would jump by the old sound's whole value */
    for (i = 0; i < NPIQ_KIT_N; i++) {
        double fresh = 0, again = 0;
        uint32_t j;
        solo(i, 127, 0, 600u);
        for (j = 1; j < 600u; j++)
            if (fabs(M[j] - M[j - 1]) > fresh) fresh = fabs(M[j] - M[j - 1]);
        npiq_kit_init(&K, 1234u);
        npiq_kit_trigger(&K, i, 127, 0);
        render(300u);
        {
            float prev = M[299];
            npiq_kit_trigger(&K, i, 127, 0);
            render(600u);
            again = fabs(M[0] - prev);
            for (j = 1; j < 600u; j++)
                if (fabs(M[j] - M[j - 1]) > again) again = fabs(M[j] - M[j - 1]);
        }
        if (again > fresh * 1.3 + 1e-6) {
            bad++;
            printf("     retrigger %u: step %.4f vs fresh %.4f\n", i, again, fresh);
        }
        if (again / (fresh + 1e-12) > worst_rt)
            worst_rt = again / (fresh + 1e-12);
    }
    printf("     retrigger: worst step x%.2f of a fresh hit's largest step\n", worst_rt);
    T_CHECK(bad == 0, "retrigger clicks: %u instruments", bad);
    /* n = 0 touches nothing */
    npiq_kit_init(&K, 7u);
    npiq_kit_trigger(&K, NPIQ_KIT_KICK, 127, 0);
    npiq_kit_render_add(&K, buf, 0);
    T_CHECK(buf[0] == 1.0f && buf[3] == 4.0f, "n = 0 wrote");
}

/* AC-2b: raw settings and arguments past every range stay finite and within the bound */
static void test_settings_safe(void)
{
    static const int16_t tune[] = { -32768, -1201, 1201, 32767 };
    static const uint16_t decay[] = { 0u, 1u, 65535u };
    static const uint8_t u8[] = { 0u, 101u, 255u };
    static const int8_t pan[] = { -128, 127 };
    static const int32_t cents[] = { -100000, 0, 100000 };
    uint32_t a, b, c, d, i, j, bad = 0, runs = 0;
    npiq_kit_set s;
    T_CHECK(npiq_kit_set_inst(&K, 8, &K.set[0]) == -1, "bad instrument accepted");
    s.tune = 32767; s.decay = 0; s.level = 255; s.pan = -128; s.color = 255; s.pad = 0;
    (void)npiq_kit_set_inst(&K, NPIQ_KIT_KICK, &s);
    T_CHECK(K.set[0].tune == 1200 && K.set[0].decay == 50 && K.set[0].level == 100 && K.set[0].pan == -100
            && K.set[0].color == 100, "setter does not clamp");
    for (a = 0; a < 4; a++)
        for (b = 0; b < 3; b++)
            for (c = 0; c < 3; c++)
                for (d = 0; d < 3; d++) {
                    npiq_kit_init(&K, a * 7u + b);
                    for (i = 0; i < NPIQ_KIT_N; i++) {
                        K.set[i].tune = tune[a];         /* raw: the hit clamps again */
                        K.set[i].decay = decay[b];
                        K.set[i].level = u8[c];
                        K.set[i].color = u8[(c + d) % 3];
                        K.set[i].pan = pan[d & 1u];
                        npiq_kit_trigger(&K, i, d == 0 ? 0u : (d == 1 ? 127u : 999u), cents[d]);
                    }
                    npiq_kit_trigger(&K, 77u, 127u, 0);   /* ignored */
                    render(8000u);
                    runs++;
                    for (j = 0; j < 8000u; j++)
                        if (!isfinite(L[j]) || !isfinite(R[j]) || fabs(L[j]) > 0.9 || fabs(R[j]) > 0.9)
                            bad++;
                }
    T_CHECK(bad == 0, "extreme settings: %u bad samples in %u runs", bad, runs);
}

int main(void)
{
    T_RUN(test_exp2);
    T_RUN(test_kick);
    T_RUN(test_snare);
    T_RUN(test_hats);
    T_RUN(test_clap);
    T_RUN(test_click_toms);
    T_RUN(test_headroom);
    T_RUN(test_silence);
    T_RUN(test_no_subnormal);
    T_RUN(test_choke_retrigger);
    T_RUN(test_settings_safe);
    return T_EXIT();
}
