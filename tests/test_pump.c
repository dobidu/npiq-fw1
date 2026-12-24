/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - PUMP (plan 05-04 AC-1 to AC-4): the block and its clamps, the tables, the envelope's shape against the
 * numbers fixed in the plan (attack and hold exact, release to 1/e within 1 %, the floor within 14 release times, no
 * downward step at a retrigger, the largest step), a sample-by-sample reference model (written apart from core/pump)
 * that every split of a render must match bit for bit, dense key events (64 in a chunk, word boundaries), keys and
 * routing in the engine (the key's own TRACK, amount 0, the sends ducked and the returns not, the ghost kick, FM
 * note-offs), the manual hit, panic, stop, pattern and key changes, the skip rule, and block splits of the engine.
 * The pump_beat golden (every block size) is in the Makefile. Host only. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/seq/demo.h"

#define SEED 0x6B697431u
#define FS (24000000.0 / 544.0)
#define NMAX 600000u

static npiq_engine E, F;
static npiq_pattern P, Q;
static int32_t buf[2u * 1024u], buf2[2u * 1024u];
static int16_t ee[NPIQ_ECHO_LEN], er[NPIQ_REV_LEN], fe[NPIQ_ECHO_LEN], fr_[NPIQ_REV_LEN];

static uint32_t rng_s = 12345u;
static uint32_t rnd(void)
{
    rng_s = rng_s * 1664525u + 1013904223u;
    return rng_s >> 8;
}

static npiq_pump_signal blk(uint32_t key, uint32_t depth, uint32_t attack, uint32_t hold, uint32_t release)
{
    npiq_pump_signal b;
    memset(&b, 0, sizeof b);
    b.key = (uint8_t)key;
    b.depth = (uint8_t)depth;
    b.attack = (uint8_t)attack;
    b.hold = (uint8_t)hold;
    b.release = (uint8_t)release;
    return b;
}

/* ---- the reference model: one sample at a time, from the plan's words (not core/pump's code) ---- */

typedef struct ref {
    float env, astep, r;
    uint32_t ph, left, rl, A, H;
    uint8_t tgt[4];
    float step[4];
} ref;

enum { R_IDLE, R_ATT, R_HOLD, R_REL, R_FALL };

static float ref_val(const ref *s, uint32_t k)
{
    return (float)s->tgt[k] * 0.01f - s->step[k] * (float)s->rl;
}

static void ref_block(ref *s, const npiq_pump_signal *b)
{
    s->A = npiq_pump_attack_n(b->attack);
    s->H = npiq_pump_hold_n(b->hold);
    s->r = npiq_pump_release_r(b->release);
}

static void ref_targets(ref *s, uint32_t depth, const uint8_t a[3], int at_once)
{
    uint8_t t[4];
    float now[4];
    uint32_t k;
    int moved = 0;
    t[0] = (uint8_t)(depth > 100u ? 100u : depth);
    for (k = 0; k < 3u; k++)
        t[1u + k] = (uint8_t)(a[k] > 100u ? 100u : a[k]);
    for (k = 0; k < 4u; k++) {
        moved |= t[k] != s->tgt[k];
        now[k] = ref_val(s, k);
    }
    if (at_once) {
        for (k = 0; k < 4u; k++) {
            s->tgt[k] = t[k];
            s->step[k] = 0.0f;
        }
        s->rl = 0;
        return;
    }
    if (!moved)
        return;
    for (k = 0; k < 4u; k++) {
        s->tgt[k] = t[k];
        s->step[k] = ((float)t[k] * 0.01f - now[k]) * (1.0f / 64.0f);
    }
    s->rl = 64u;
}

static void ref_panic(ref *s)
{
    if (s->env > 0.0f) {
        s->astep = s->env * (1.0f / 32.0f);
        s->left = 32u;
        s->ph = R_FALL;
    } else {
        s->env = 0.0f;
        s->ph = R_IDLE;
    }
}

/* one sample: trig = a key event here; the gains of the three TRACKS (amount index 1 + t) into g[3] */
static void ref_sample(ref *s, int trig, float g[3])
{
    uint32_t t;
    if (s->tgt[0] == 0u && ref_val(s, 0u) == 0.0f) {   /* skipped: nothing keys, env at rest, every gain 1 */
        s->env = 0.0f;
        s->ph = R_IDLE;
        g[0] = g[1] = g[2] = 1.0f;
        return;
    }
    if (trig) {
        s->astep = (1.0f - s->env) / (float)s->A;
        s->left = s->A;
        s->ph = R_ATT;
    }
    if (s->rl) {
        s->rl--;
        if (s->rl == 0u && s->tgt[0] == 0u) {
            s->env = 0.0f;
            s->ph = R_IDLE;
        }
    }
    switch (s->ph) {
    case R_ATT:
        s->left--;
        s->env = 1.0f - s->astep * (float)s->left;
        if (s->left == 0u) {
            s->left = s->H;
            s->ph = s->H ? R_HOLD : R_REL;
        }
        break;
    case R_HOLD:
        if (--s->left == 0u)
            s->ph = R_REL;
        break;
    case R_REL:
        s->env *= s->r;
        if (s->env < 1e-6f) {
            s->env = 0.0f;
            s->ph = R_IDLE;
        }
        break;
    case R_FALL:
        s->left--;
        s->env = s->astep * (float)s->left;
        if (s->left == 0u)
            s->ph = R_IDLE;
        break;
    default:
        break;
    }
    for (t = 0; t < 3u; t++)
        g[t] = 1.0f - ref_val(s, 0u) * ref_val(s, 1u + t) * s->env;
}

/* ---- the unit harness: core/pump driven as the engine drives it, the TRACKS' buffers all ones ---- */

#define ACT_MAX 64u
typedef struct act {
    uint32_t at;                           /* a call starts here */
    int kind;                              /* 0 block, 1 targets, 2 manual hit, 3 panic */
    npiq_pump_signal b;
    uint32_t depth;
    uint8_t amt[NPIQ_PUMP_TRACKS];   /* the TAPE's (plan 06-01) stays 0: the reference models three */
} act;

typedef struct scen {
    uint32_t n;                            /* samples */
    uint32_t nk;                           /* key events (KIT kick, vel 100) at kpos[] (sorted; repeats allowed) */
    uint32_t kpos[4096];
    uint32_t na;
    act a[ACT_MAX];
    npiq_pump_signal b0;
    uint32_t d0;
    uint8_t a0[NPIQ_PUMP_TRACKS];
} scen;

static scen SC;
static float gk[NMAX], gf[NMAX], gc[NMAX], gr[3][NMAX], envr[NMAX];
static float kbuf[2u * 256u], fbuf[256u], cbuf[256u];
static npiq_event evs[300];

/* run the scenario through core/pump in calls cut at every action and at most `block` samples (0: random 1..300),
 * chunks of at most 256 within a call; gains into gk (KIT, L and R checked equal), gf, gc */
static void run_unit(const scen *s, uint32_t block, npiq_pump *p)
{
    uint32_t done = 0, ai = 0, ki = 0, i;
    npiq_pump_init(p);
    npiq_pump_set(p, &s->b0);
    npiq_pump_targets_now(p, s->d0, s->a0);
    while (done < s->n) {
        uint32_t n = block ? block : 1u + rnd() % 300u;
        if (n > s->n - done)
            n = s->n - done;
        while (ai < s->na && s->a[ai].at == done) {   /* a call's start: the engine's takes */
            const act *a = &s->a[ai++];
            if (a->kind == 0)
                npiq_pump_set(p, &a->b);
            else if (a->kind == 1)
                (void)npiq_pump_targets(p, a->depth, a->amt);
            else if (a->kind == 2)
                npiq_pump_hit(p);
            else
                npiq_pump_panic(p);
        }
        if (ai < s->na && n > s->a[ai].at - done)
            n = s->a[ai].at - done;
        while (n > 0u) {                   /* the call's chunks */
            uint32_t m = n < 256u ? n : 256u, ne = 0, d;
            npiq_pump_mask mk;
            while (ki < s->nk && s->kpos[ki] < done + m) {
                npiq_event *e = &evs[ne++];
                memset(e, 0, sizeof *e);
                e->offset = s->kpos[ki++] - done;
                e->track = 0;
                e->inst = 0;
                e->vel = 100;
            }
            for (i = 0; i < m; i++) {
                kbuf[2u * i] = kbuf[2u * i + 1u] = 1.0f;
                fbuf[i] = cbuf[i] = 1.0f;
            }
            d = npiq_pump_begin(p, mk, evs, ne, 0u, m);
            if (d & 1u)
                npiq_pump_duck(p, mk, kbuf, m, 1u, 0u);
            if (d & 2u)
                npiq_pump_duck(p, mk, fbuf, m, 0u, 1u);
            if (d & 4u)
                npiq_pump_duck(p, mk, cbuf, m, 0u, 2u);
            npiq_pump_end(p, mk, m);
            for (i = 0; i < m; i++) {
                if (kbuf[2u * i] != kbuf[2u * i + 1u])
                    T_CHECK(0, "KIT L and R ducked alike at %u", done + i);
                gk[done + i] = kbuf[2u * i];
                gf[done + i] = fbuf[i];
                gc[done + i] = cbuf[i];
            }
            done += m;
            n -= m;
        }
    }
}

/* the same scenario through the reference model */
static void run_ref(const scen *s)
{
    ref R;
    uint32_t i, ai = 0, ki = 0;
    float g[3];
    memset(&R, 0, sizeof R);
    ref_block(&R, &s->b0);
    ref_targets(&R, s->d0, s->a0, 1);
    for (i = 0; i < s->n; i++) {
        int trig = 0;
        while (ai < s->na && s->a[ai].at == i) {
            const act *a = &s->a[ai++];
            if (a->kind == 0)
                ref_block(&R, &a->b);
            else if (a->kind == 1)
                ref_targets(&R, a->depth, a->amt, 0);
            else if (a->kind == 2)
                trig = 1;
            else {
                ref_panic(&R);
                trig = 0;                  /* a panic drops a hit taken with it */
            }
        }
        while (ki < s->nk && s->kpos[ki] == i) {
            trig = 1;
            ki++;
        }
        ref_sample(&R, trig, g);
        gr[0][i] = g[0];
        gr[1][i] = g[1];
        gr[2][i] = g[2];
        envr[i] = R.env;
    }
}

static void scen_clear(scen *s, uint32_t n)
{
    memset(s, 0, sizeof *s);
    s->n = n;
}

static void scen_act(scen *s, uint32_t at, int kind, npiq_pump_signal b, uint32_t depth, uint32_t a0, uint32_t a1,
                     uint32_t a2)
{
    act *a = &s->a[s->na++];
    a->at = at;
    a->kind = kind;
    a->b = b;
    a->depth = depth;
    a->amt[0] = (uint8_t)a0;
    a->amt[1] = (uint8_t)a1;
    a->amt[2] = (uint8_t)a2;
    a->amt[3] = 0;
}

/* unit vs reference, bit for bit; the key's own TRACK (the KIT: the kick is the key here) is never ducked */
static uint32_t compare_ref(const char *what)
{
    uint32_t i, bad = 0, own = 0;
    for (i = 0; i < SC.n; i++) {
        bad += gf[i] != gr[1][i] || gc[i] != gr[2][i];
        own += gk[i] != 1.0f;
    }
    T_CHECK(bad == 0u, "%s: core/pump = the reference model (%u samples differ)", what, bad);
    T_CHECK(own == 0u, "%s: the key's own TRACK untouched (%u)", what, own);
    return bad;
}

/* ---- AC-1: the block ---- */

static void test_block(void)
{
    npiq_pump_signal b;
    const uint8_t *x;
    uint32_t k;
    T_CHECK(sizeof(npiq_pump_signal) == 8u && sizeof(npiq_pattern) == 2792u, "8 B block, pattern 2 792 B");
    npiq_pattern_init(&P);
    x = (const uint8_t *)&P.pump;
    for (k = 0; k < 8u; k++)
        T_CHECK(x[k] == 0u, "init: zeroed block (key 0 = the kick, depth 0 = off), byte %u", k);
    for (k = 0; k < NPIQ_TRACKS; k++)
        T_CHECK(P.signal[k].pump == 0u, "init: amount 0, TRACK %u", k);
    b = blk(10u, 101u, 200u, 255u, 101u);
    b.pad[0] = 9;
    b.pad[2] = 1;
    T_CHECK(npiq_pattern_pump_set(&P, &b) == 5, "five fields clamped");
    T_CHECK(P.pump.key == 9u && P.pump.depth == 100u && P.pump.attack == 100u && P.pump.hold == 100u &&
            P.pump.release == 100u && P.pump.pad[0] == 0u && P.pump.pad[2] == 0u, "clamped values, pad zeroed");
    b = blk(9u, 100u, 0u, 0u, 0u);
    T_CHECK(npiq_pattern_pump_set(&P, &b) == 0, "in range: nothing clamped");
    T_CHECK(sizeof(npiq_pump) + sizeof(npiq_pump_signal) + sizeof(npiq_pump_mask) <= 128u,
            "state %u + block 8 + mask 32 <= 128 B", (unsigned)sizeof(npiq_pump));
}

/* ---- the tables ---- */

static void test_tables(void)
{
    uint32_t v, bad_a = 0, bad_h = 0;
    double worst_t = 0.0, worst_r = 0.0;
    T_CHECK(npiq_pump_attack_n(0u) == 22u && npiq_pump_attack_n(100u) == 2206u, "attack 0.5 ms = 22, 50 ms = 2206 (%u, %u)",
            npiq_pump_attack_n(0u), npiq_pump_attack_n(100u));
    T_CHECK(npiq_pump_hold_n(0u) == 0u && npiq_pump_hold_n(100u) == 8824u, "hold 0, 200 ms = 8824 (%u)",
            npiq_pump_hold_n(100u));
    for (v = 0; v <= 100u; v++) {
        double ams = 0.5 * pow(100.0, v / 100.0), tau = 0.020 * pow(100.0, v / 100.0) * FS;
        double r = npiq_pump_release_r(v), t = npiq_pump_release_tau(v);
        bad_a += (double)npiq_pump_attack_n(v) != floor(ams * FS / 1000.0 + 0.5);
        bad_h += (double)npiq_pump_hold_n(v) != floor(v * 0.002 * FS + 0.5);
        if (fabs(t / tau - 1.0) > worst_t)
            worst_t = fabs(t / tau - 1.0);
        /* the release reaches 1/e after tau samples: log(r) x tau = -1 within 1 % */
        if (fabs(-log(r) * tau - 1.0) > worst_r)
            worst_r = fabs(-log(r) * tau - 1.0);
    }
    T_CHECK(bad_a == 0u, "attack = round(attack_ms x Fs / 1000) for every value (%u differ)", bad_a);
    T_CHECK(bad_h == 0u, "hold = round(hold_ms x Fs / 1000) for every value (%u differ)", bad_h);
    T_CHECK(worst_t < 1e-4, "tau within 1e-4 of 20 ms x 100^(v/100) (%.2e)", worst_t);
    T_CHECK(worst_r < 0.01, "r^tau = 1/e within 1 %% (%.2e)", worst_r);
    T_CHECK(npiq_pump_attack_n(255u) == 2206u && npiq_pump_hold_n(255u) == 8824u, "values clamped to 100");
}

/* ---- AC-2: the envelope's shape ---- */

static void test_shape(void)
{
    static const uint32_t rels[] = { 0u, 30u, 55u, 80u };   /* 100 (2 s) in test_tables: 14 tau is 28 s */
    uint32_t ri, n0 = 1000u, i;
    npiq_pump p;
    for (ri = 0; ri < 4u; ri++) {
        uint32_t rv = rels[ri], A = npiq_pump_attack_n(10u), H = npiq_pump_hold_n(5u);
        double tau = npiq_pump_release_tau(rv);
        uint32_t n = n0 + A + H + (uint32_t)(15.0 * tau) + 10u, rs = n0 + A + H, k1e = 0, zero_at = 0;
        float maxstep = 0.0f;
        int down = 0;
        if (n > NMAX)
            n = NMAX;
        scen_clear(&SC, n);
        SC.b0 = blk(0u, 100u, 10u, 5u, rv);
        SC.d0 = 100u;
        SC.a0[0] = SC.a0[1] = SC.a0[2] = 100u;
        SC.kpos[SC.nk++] = n0;
        run_unit(&SC, 256u, &p);
        run_ref(&SC);
        (void)compare_ref("shape");
        T_CHECK(gf[n0 - 1u] == 1.0f && gf[n0] < 1.0f, "release %u: the gain moves at n0 exactly (n0-1 %g, n0 %g)", rv,
                (double)gf[n0 - 1u], (double)gf[n0]);
        T_CHECK(fabsf(gf[n0] - (1.0f - 1.0f / (float)A)) < 1e-6f, "n0 carries the first attack step (%g)", (double)gf[n0]);
        T_CHECK(gf[n0 + A - 2u] > 0.0f && gf[n0 + A - 1u] == 0.0f, "attack: env 1 after exactly %u samples", A);
        for (i = n0 + A; i < rs; i++)
            if (gf[i] != 0.0f)
                break;
        T_CHECK(i == rs && gf[rs] > 0.0f, "hold: exactly %u samples at 1 (left at %u)", H, i - (n0 + A));
        for (i = rs; i < n; i++) {         /* env = 1 - gain (depth and amount 1) */
            float env = 1.0f - gf[i];
            if (!k1e && env <= (float)exp(-1.0))
                k1e = i - rs + 1u;
            if (!zero_at && gf[i] == 1.0f)
                zero_at = i - rs + 1u;
        }
        T_CHECK(fabs(k1e - tau) <= 0.01 * tau + 1.0, "release %u: 1/e after %u samples, tau %.1f (within 1 %%)", rv, k1e, tau);
        T_CHECK(rs + (uint32_t)(10.0 * tau) < n && 1.0f - gf[rs + (uint32_t)(10.0 * tau)] < 1e-4f, "below 1e-4 after 10 tau");
        T_CHECK(zero_at > 0u && zero_at <= (uint32_t)(14.0 * tau) + 1u, "exactly 0 within 14 tau (%u, 14 tau %.0f)",
                zero_at, 14.0 * tau);
        for (i = 1; i < n; i++) {
            float st = fabsf(gf[i] - gf[i - 1u]);
            if (st > maxstep)
                maxstep = st;
            if (gf[i] < 0.0f || gf[i] > 1.0f)
                down = 1;
        }
        T_CHECK(maxstep <= 1.0f / (float)A + 1e-6f, "largest step %g <= depth / attack %g", (double)maxstep,
                1.0 / A);
        T_CHECK(!down, "gain in [0, 1]");
    }
    /* the shortest attack: the step bound at 0.5 ms */
    scen_clear(&SC, 4000u);
    SC.b0 = blk(0u, 100u, 0u, 0u, 0u);
    SC.d0 = 100u;
    SC.a0[1] = 100u;
    SC.kpos[SC.nk++] = 100u;
    SC.kpos[SC.nk++] = 900u;
    run_unit(&SC, 256u, &p);
    {
        float mx = 0.0f;
        for (i = 1; i < SC.n; i++)
            if (fabsf(gf[i] - gf[i - 1u]) > mx)
                mx = fabsf(gf[i] - gf[i - 1u]);
        T_CHECK(mx <= 1.0f / 22.0f + 1e-6f, "attack 0.5 ms: largest step %g <= 1/22", (double)mx);
    }
}

static void test_retrigger(void)
{
    uint32_t A, T1, T2;
    npiq_pump p;
    scen_clear(&SC, 20000u);
    SC.b0 = blk(0u, 100u, 40u, 0u, 50u);
    SC.d0 = 100u;
    SC.a0[1] = 100u;
    A = npiq_pump_attack_n(40u);
    T1 = 500u + A + 3000u;                 /* in the release */
    T2 = T1 + 5u;                          /* in the new attack */
    SC.kpos[SC.nk++] = 500u;
    SC.kpos[SC.nk++] = T1;
    SC.kpos[SC.nk++] = T2;
    run_unit(&SC, 0u, &p);
    run_ref(&SC);
    (void)compare_ref("retrigger");
    T_CHECK(gf[T1 - 1u] > gf[T1 - 2u], "releasing before the retrigger");
    T_CHECK(gf[T1] < gf[T1 - 1u] && gf[T2] < gf[T2 - 1u],
            "a retrigger rises from where env is, in the release and in the attack: no downward step of env");
    T_CHECK(fabsf((1.0f - gf[T1]) - ((1.0f - gf[T1 - 1u]) + gf[T1 - 1u] / (float)A)) < 1e-6f,
            "the first step from where it was: (1 - env) / attack");
}

/* depth and amount ramp linearly over 64 samples from where they are (env held at 1 by a long hold) */
static void test_ramps(void)
{
    uint32_t i, bad = 0;
    npiq_pump p;
    scen_clear(&SC, 12000u);
    SC.b0 = blk(0u, 100u, 0u, 100u, 0u);
    SC.d0 = 100u;
    SC.a0[1] = 100u;
    SC.a0[2] = 100u;
    SC.kpos[SC.nk++] = 10u;
    scen_act(&SC, 1000u, 1, SC.b0, 50u, 0u, 100u, 100u);   /* depth 100 -> 50 */
    scen_act(&SC, 1030u, 1, SC.b0, 50u, 0u, 20u, 100u);    /* mid-ramp: FM's amount 100 -> 20 */
    run_unit(&SC, 0u, &p);
    run_ref(&SC);
    (void)compare_ref("ramps");
    T_CHECK(gf[999] == 0.0f && gc[999] == 0.0f, "held at env 1, depth 1");
    for (i = 1000u; i < 1030u; i++)        /* d = 1 - 0.5 (k + 1) / 64 */
        bad += fabsf(gc[i] - 0.5f * (float)(i - 999u) / 64.0f) > 1e-6f;
    T_CHECK(bad == 0u, "depth ramps linearly a 64th a sample (%u off)", bad);
    T_CHECK(gc[1093u] == 0.5f && gc[1094u] == 0.5f, "depth lands on 0.5 exactly, 64 samples after the second change (%g)",
            (double)gc[1093u]);
    T_CHECK(fabsf(gf[1093u] - 0.9f) < 1e-6f, "FM's gain lands at 1 - 0.5 x 0.2 (%g)", (double)gf[1093u]);
}

/* ---- AC-4: every split = the reference, bit for bit; dense key events ---- */

static void random_scen(scen *s, uint32_t n, uint32_t dense)
{
    uint32_t i, at;
    scen_clear(s, n);
    s->b0 = blk(0u, rnd() % 101u, rnd() % 40u, rnd() % 30u, rnd() % 60u);
    s->d0 = s->b0.depth;
    s->a0[0] = (uint8_t)(rnd() % 101u);
    s->a0[1] = (uint8_t)(rnd() % 101u);
    s->a0[2] = (uint8_t)(rnd() % 101u);
    for (i = 0; i < n && s->nk < 4096u; i++)   /* key events: sparse, or a dense patch now and then */
        if (rnd() % (dense ? 8u : 2000u) == 0u) {
            s->kpos[s->nk++] = i;
            if (rnd() % 4u == 0u && s->nk < 4096u)
                s->kpos[s->nk++] = i;      /* two on one sample: one trigger */
        }
    for (at = 500u + rnd() % 3000u; at < n && s->na < ACT_MAX - 1u; at += 300u + rnd() % 6000u) {
        uint32_t k = rnd() % 10u;
        if (k < 3u)
            scen_act(s, at, 0, blk(rnd() % 10u, 0u, rnd() % 101u, rnd() % 101u, rnd() % 101u), 0u, 0u, 0u, 0u);
        else if (k < 7u)
            scen_act(s, at, 1, s->b0, rnd() % 3u == 0u ? 0u : rnd() % 101u, rnd() % 101u, rnd() % 3u ? rnd() % 101u : 0u,
                     rnd() % 101u);
        else if (k < 9u)
            scen_act(s, at, 2, s->b0, 0u, 0u, 0u, 0u);
        else
            scen_act(s, at, 3, s->b0, 0u, 0u, 0u, 0u);
    }
}

static float hk[NMAX], hf[NMAX], hc[NMAX];

static void test_splits(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 128u, 256u, 1000u, 0u, 0u };
    uint32_t it, bi, i;
    npiq_pump p;
    for (it = 0; it < 12u; it++) {
        uint32_t bad_ref = 0;
        random_scen(&SC, 120000u, it & 1u);
        /* the key is the kick here: no block action may change it (the unit harness keys the kick only) */
        for (i = 0; i < SC.na; i++)
            SC.a[i].b.key = 0;
        run_ref(&SC);
        for (bi = 0; bi < 8u; bi++) {
            uint32_t bad = 0;
            run_unit(&SC, blocks[bi], &p);
            if (bi == 0u) {
                for (i = 0; i < SC.n; i++) {
                    hk[i] = gk[i];
                    hf[i] = gf[i];
                    hc[i] = gc[i];
                    bad_ref += gf[i] != gr[1][i] || gc[i] != gr[2][i] || gk[i] != 1.0f;
                }
            } else {
                for (i = 0; i < SC.n; i++)
                    bad += gk[i] != hk[i] || gf[i] != hf[i] || gc[i] != hc[i];
                T_CHECK(bad == 0u, "scenario %u: block %u = block 1 (%u samples differ)", it, blocks[bi], bad);
            }
        }
        T_CHECK(bad_ref == 0u, "scenario %u (%u key events, %u actions): = the reference model (%u differ)", it, SC.nk,
                SC.na, bad_ref);
    }
}

/* 64 key events in one chunk, across every mask word's boundary, and two on one sample */
static void test_dense(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 31u, 32u, 33u, 64u, 256u, 0u };
    uint32_t bi, i, k, base = 2048u;
    npiq_pump p, q;
    scen_clear(&SC, 6000u);
    SC.b0 = blk(0u, 100u, 0u, 0u, 20u);
    SC.d0 = 100u;
    SC.a0[1] = SC.a0[2] = 100u;
    for (k = 0; k < 64u; k++)              /* offsets 0, 4, ..., 252 of the chunk at 2048, plus 31, 32, 63, 64 ... */
        SC.kpos[SC.nk++] = base + 4u * k;
    for (k = 0; k < 8u; k++)               /* the last sample of every mask word (31, 63, ..., 255) */
        SC.kpos[SC.nk++] = base + 32u * k + 31u;
    for (i = 0; i < SC.nk; i++)            /* sorted */
        for (k = i + 1u; k < SC.nk; k++)
            if (SC.kpos[k] < SC.kpos[i]) {
                uint32_t t = SC.kpos[i];
                SC.kpos[i] = SC.kpos[k];
                SC.kpos[k] = t;
            }
    SC.kpos[SC.nk++] = base + 255u;        /* a second on the chunk's last sample */
    run_ref(&SC);
    for (bi = 0; bi < 8u; bi++) {
        run_unit(&SC, blocks[bi], &p);
        {
            uint32_t bad = 0;
            for (i = 0; i < SC.n; i++)
                bad += gf[i] != gr[1][i];
            T_CHECK(bad == 0u, "72 key events in one chunk (+1 on one sample), block %u: every one honoured (%u differ)", blocks[bi], bad);
        }
    }
    /* two events on one sample are one trigger: the same as one */
    SC.nk--;
    run_unit(&SC, 256u, &q);
    for (i = 0; i < SC.n; i++)
        hf[i] = gf[i];
    SC.nk++;
    run_unit(&SC, 256u, &q);
    {
        uint32_t bad = 0;
        for (i = 0; i < SC.n; i++)
            bad += gf[i] != hf[i];
        T_CHECK(bad == 0u, "two key events on one sample = one (%u differ)", bad);
    }
    /* the three TRACKS see one envelope: with every amount 1, the same gain sample for sample */
    scen_clear(&SC, 6000u);
    SC.b0 = blk(8u, 100u, 0u, 0u, 20u);    /* the FM as the key: the KIT and the CLOUD ducked */
    SC.d0 = 100u;
    SC.a0[0] = SC.a0[1] = SC.a0[2] = 100u;
    run_unit(&SC, 256u, &p);               /* no event of the FM here: nothing keys, every gain 1 */
    {
        uint32_t bad = 0;
        for (i = 0; i < SC.n; i++)
            bad += gk[i] != 1.0f || gc[i] != 1.0f || gf[i] != 1.0f;
        T_CHECK(bad == 0u, "an FM key ignores the KIT's events (%u)", bad);
    }
    {
        npiq_pump_mask mk;
        uint32_t d, bad = 0;
        npiq_event ev[2];
        memset(ev, 0, sizeof ev);
        ev[0].offset = 5;
        ev[0].track = 1;                   /* an FM note-on: keys */
        ev[0].vel = 90;
        ev[1].offset = 9;
        ev[1].track = 1;
        ev[1].vel = 0;                     /* vel 0: never keys */
        npiq_pump_init(&p);
        npiq_pump_set(&p, &SC.b0);
        npiq_pump_targets_now(&p, 100u, SC.a0);
        for (i = 0; i < 256u; i++) {
            kbuf[2u * i] = kbuf[2u * i + 1u] = 1.0f;
            fbuf[i] = cbuf[i] = 1.0f;
        }
        d = npiq_pump_begin(&p, mk, ev, 2u, 0u, 256u);
        T_CHECK(d == 5u, "an FM key ducks the KIT and the CLOUD, never the FM (%u)", d);
        T_CHECK(mk[0] == (1u << 5), "only the note-on is in the mask (%08x)", mk[0]);
        npiq_pump_duck(&p, mk, kbuf, 256u, 1u, 0u);
        npiq_pump_duck(&p, mk, cbuf, 256u, 0u, 2u);
        npiq_pump_end(&p, mk, 256u);
        for (i = 0; i < 256u; i++)
            bad += kbuf[2u * i] != cbuf[i];
        T_CHECK(bad == 0u && kbuf[2u * 5u] < 1.0f && kbuf[2u * 4u] == 1.0f, "the KIT (stereo) and the CLOUD see one envelope");
    }
}

/* ---- AC-3 / AC-4 in the engine ---- */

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

static void sig(npiq_pattern *p, uint32_t t, int32_t gain2, uint32_t echo, uint32_t reverb, uint32_t amount)
{
    npiq_track_signal b;
    memset(&b, 0, sizeof b);
    b.gain2 = (int8_t)gain2;
    b.echo = (uint8_t)echo;
    b.reverb = (uint8_t)reverb;
    b.pump = (uint8_t)amount;
    (void)npiq_pattern_signal_set(p, t, &b);
}

static void set_pump(npiq_pattern *p, uint32_t key, uint32_t depth, uint32_t attack, uint32_t hold, uint32_t release)
{
    npiq_pump_signal b = blk(key, depth, attack, hold, release);
    (void)npiq_pattern_pump_set(p, &b);
}

/* depth 0 with every amount non-zero, and depth > 0 with every amount 0: the old engine, bit for bit */
static void test_zero_identity(void)
{
    uint32_t c, diff = 0, words = 0;
    npiq_pattern_mix_demo(&P);
    npiq_pattern_copy(&Q, &P);
    sig(&Q, 0u, 6, 10u, 0u, 100u);
    sig(&Q, 1u, -12, 30u, 20u, 100u);
    sig(&Q, 2u, -18, 0u, 50u, 100u);
    Q.signal[1].pan = 40;
    Q.signal[2].pan = -40;
    start(&E, &P);
    start(&F, &Q);
    for (c = 0; c < 600u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        diff += memcmp(buf, buf2, sizeof buf[0] * 512u) != 0;
    }
    T_CHECK(diff == 0u, "depth 0, amounts 100: the old output (%u calls differ)", diff);
    T_CHECK(F.pump_word == 0u && npiq_pump_env(&F.pump) == 0.0f, "skipped: env 0, word 0");
    npiq_pattern_copy(&Q, &P);
    set_pump(&Q, 0u, 100u, 0u, 10u, 40u);
    start(&E, &P);
    start(&F, &Q);
    diff = 0;
    for (c = 0; c < 600u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        diff += memcmp(buf, buf2, sizeof buf[0] * 512u) != 0;
        words += F.pump_word != 0u;
    }
    T_CHECK(diff == 0u, "depth 100, every amount 0: the old output (%u calls differ)", diff);
    T_CHECK(words > 50u, "and the envelope runs: the word moves (%u calls)", words);
}

/* the sends are ducked with the TRACK: the echo bus against the reference model fed with the chunk's kick events.
 * The kick is muted (the ghost kick still keys), the CLOUD off, the FM alone on the echo send */
static void test_sends_ducked(void)
{
    uint32_t c, i, prev = 0, bad = 0, env_bad = 0, kicks = 0, ducked = 0;
    ref R;
    float g[3];
    npiq_pattern_mix_demo(&P);
    sig(&P, 0u, NPIQ_SIGNAL_GAIN2_OFF, 0u, 0u, 0u);
    sig(&P, 1u, -24, 100u, 0u, 100u);
    sig(&P, 2u, NPIQ_SIGNAL_GAIN2_OFF, 0u, 0u, 0u);
    npiq_pattern_copy(&Q, &P);
    set_pump(&Q, 0u, 100u, 0u, 0u, 30u);
    start(&E, &Q);
    start(&F, &P);
    memset(&R, 0, sizeof R);
    {
        npiq_pump_signal b = Q.pump;
        uint8_t a[NPIQ_PUMP_TRACKS] = { 0u, 100u, 0u, 0u };
        ref_block(&R, &b);
        ref_targets(&R, 100u, a, 1);
    }
    for (c = 0; c < 800u; c++) {
        uint32_t ne;
        uint8_t trig[256];
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        ne = E.events - prev;
        prev = E.events;
        memset(trig, 0, sizeof trig);
        for (i = 0; i < ne; i++)
            if (E.ev[i].track == 0u && E.ev[i].inst == 0u && E.ev[i].vel > 0u) {
                trig[E.ev[i].offset] = 1;
                kicks++;
            }
        for (i = 0; i < 256u; i++) {
            float want;
            ref_sample(&R, trig[i], g);
            want = F.send_echo[i] * g[1];
            if (fabsf(E.send_echo[i] - want) > 1e-6f * fabsf(F.send_echo[i]) + 1e-12f)
                bad++;
            ducked += g[1] < 0.99f && F.send_echo[i] != 0.0f;
        }
        env_bad += npiq_pump_env(&E.pump) != R.env;
    }
    T_CHECK(kicks > 20u && ducked > 1000u, "kicks %u, ducked samples %u", kicks, ducked);
    T_CHECK(bad == 0u, "the FM's echo send = undocked x the reference gain (%u samples off)", bad);
    T_CHECK(env_bad == 0u, "the engine's envelope = the reference at every call's end (%u calls differ): every kick at "
            "its own sample, the muted kick keying", env_bad);
}

/* the key's own TRACK never ducked; a TRACK with amount 0 bit for bit */
static void test_routing(void)
{
    uint32_t c, diff = 0, words = 0, w2 = 0;
    /* only the KIT has an amount, the kick is the key: nothing changes */
    npiq_pattern_mix_demo(&P);
    npiq_pattern_copy(&Q, &P);
    sig(&Q, 0u, 6, 10u, 0u, 100u);
    set_pump(&Q, 0u, 100u, 0u, 0u, 40u);
    start(&E, &P);
    start(&F, &Q);
    for (c = 0; c < 500u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        diff += memcmp(buf, buf2, sizeof buf[0] * 512u) != 0;
        words += F.pump_word != 0u;
    }
    T_CHECK(diff == 0u && words > 50u, "a kick key never ducks the KIT (%u calls differ; %u with the word up)", diff, words);
    /* the FM key with the FM's own amount: nothing changes */
    npiq_pattern_copy(&Q, &P);
    sig(&Q, 1u, -12, 30u, 20u, 100u);
    Q.signal[1].pan = 40;
    set_pump(&Q, 8u, 100u, 0u, 0u, 40u);
    start(&E, &P);
    start(&F, &Q);
    diff = 0;
    for (c = 0; c < 500u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        diff += memcmp(buf, buf2, sizeof buf[0] * 512u) != 0;
        w2 += F.pump_word != 0u;
    }
    T_CHECK(diff == 0u && w2 > 50u, "an FM key never ducks the FM (%u calls differ; %u with the word up)", diff, w2);
    /* only the CLOUD sounds, amount 0; the FM's amount 100: the CLOUD bit for bit */
    npiq_pattern_mix_demo(&P);
    sig(&P, 0u, NPIQ_SIGNAL_GAIN2_OFF, 0u, 0u, 0u);
    sig(&P, 1u, NPIQ_SIGNAL_GAIN2_OFF, 0u, 0u, 0u);
    npiq_pattern_copy(&Q, &P);
    sig(&Q, 1u, NPIQ_SIGNAL_GAIN2_OFF, 0u, 0u, 100u);
    set_pump(&Q, 0u, 100u, 0u, 0u, 40u);
    start(&E, &P);
    start(&F, &Q);
    diff = 0;
    for (c = 0; c < 500u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        diff += memcmp(buf, buf2, sizeof buf[0] * 512u) != 0;
    }
    T_CHECK(diff == 0u, "a TRACK with amount 0 is bit for bit (%u calls differ)", diff);
    /* the FM as the key, the FM and CLOUD off, manual hits: the KIT ducked on both channels (depth 100, amount 100:
     * in hold the bus is silent while the same beat without PUMP sounds) */
    {
        uint32_t loud = 0, left = 0, i;
        npiq_pattern_mix_demo(&P);
        sig(&P, 1u, NPIQ_SIGNAL_GAIN2_OFF, 0u, 0u, 0u);
        sig(&P, 2u, NPIQ_SIGNAL_GAIN2_OFF, 0u, 0u, 0u);
        npiq_pattern_copy(&Q, &P);
        sig(&Q, 0u, 0, 0u, 0u, 100u);
        sig(&P, 0u, 0, 0u, 0u, 0u);
        set_pump(&Q, 8u, 100u, 0u, 100u, 40u);
        start(&E, &P);
        start(&F, &Q);
        for (c = 0; c < 20u; c++) {
            npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
            npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        }
        npiq_engine_pump_hit(&F);
        npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);   /* the attack (22 samples) */
        npiq_render(&F, buf2, 64u, NPIQ_MASTER_UNITY);
        for (c = 0; c < 30u; c++) {                     /* 174 ms of the 200 ms hold */
            npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
            npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
            for (i = 0; i < 512u; i++) {
                loud += buf[i] != 0;
                left += buf2[i] != 0;
            }
        }
        T_CHECK(F.pump.ph == NPIQ_PUMP_HOLD && loud > 1000u && left == 0u,
                "the FM key: the KIT ducked to silence on both channels (%u samples left, %u without PUMP)",
                left, loud);
    }
}

static void edit_on(npiq_pattern *p);

/* the returns are not ducked: the FM and CLOUD silent, the echo's loop ringing on (feedback 115 %), manual hits at
 * depth 100: the output is the same as without PUMP */
static void test_returns_not_ducked(void)
{
    uint32_t c, diff = 0, up = 0, loud = 0, i;
    npiq_pattern_fx_demo(&P);
    npiq_pattern_fx_edit(&P);
    sig(&P, 0u, NPIQ_SIGNAL_GAIN2_OFF, 0u, 0u, 100u);   /* the KIT silent: only the returns sound */
    P.signal[1].pump = 100u;
    P.signal[2].pump = 100u;
    set_pump(&P, 0u, 0u, 0u, 50u, 60u);    /* off until every TRACK is silent: the echo's content is the same */
    start(&E, &P);
    start(&F, &P);
    (void)npiq_engine_fx_attach(&E, ee, NPIQ_ECHO_LEN, er, NPIQ_REV_LEN);
    (void)npiq_engine_fx_attach(&F, fe, NPIQ_ECHO_LEN, fr_, NPIQ_REV_LEN);
    for (c = 0; c < 400u; c++) {           /* 2.3 s of the beat into the echo */
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
    }
    npiq_transport(&E, 0u);
    npiq_transport(&F, 0u);
    for (c = 0; c < 1200u; c++) {          /* 7 s: every voice rings out; the loop sounds on */
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
    }
    publish(&E, edit_on);
    for (c = 0; c < 400u; c++) {
        if (c % 40u == 0u)
            npiq_engine_pump_hit(&E);
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        diff += memcmp(buf, buf2, sizeof buf[0] * 512u) != 0;
        up += E.pump_word > 100u;
        for (i = 0; i < 512u; i++)
            loud += abs(buf[i]) > 1000;
    }
    T_CHECK(up > 50u && loud > 10000u, "the envelope up (%u calls) while the returns sound (%u samples)", up, loud);
    T_CHECK(diff == 0u, "the FX returns are not ducked (%u calls differ)", diff);
}

static void edit_on(npiq_pattern *p) { set_pump(p, 0u, 100u, 0u, 50u, 60u); }
static void edit_key_fm(npiq_pattern *p) { set_pump(p, 8u, 100u, 0u, 0u, 60u); }
static void edit_unrelated(npiq_pattern *p) { p->trk[0].length = 15; }
static void edit_depth0(npiq_pattern *p) { set_pump(p, 0u, 0u, 0u, 100u, 60u); }
static void edit_depth100(npiq_pattern *p) { set_pump(p, 0u, 100u, 0u, 100u, 60u); }
static void edit_depth50(npiq_pattern *p) { set_pump(p, 0u, 50u, 0u, 100u, 60u); }

static void test_hit_panic_stop(void)
{
    npiq_note n;
    float before;
    memset(&n, 0, sizeof n);
    npiq_pattern_mix_demo(&P);
    P.signal[1].pump = 100u;
    set_pump(&P, 0u, 100u, 0u, 100u, 60u);   /* attack 22, hold 8824 */
    npiq_init_instrument(&E, SEED, NPIQ_DEMO_BEAT_BPM100, &P);   /* stopped */
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump_word == 0u && E.pump.ph == NPIQ_PUMP_IDLE, "idle until a key event");
    npiq_engine_pump_hit(&E);
    npiq_engine_pump_hit(&E);
    npiq_engine_pump_hit(&E);
    npiq_render(&E, buf, 21u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_ATTACK && E.pump.left == 1u, "the hit fired at the call's sample 0: 21 of 22 attack "
            "samples done (%u left)", E.pump.left);
    T_CHECK(E.pump_hits == 1u && E.pump_hit_ack == 3u && E.pump_hit_ack - E.pump_hits == 2u,
            "three requests: one hit, two merged");
    npiq_render(&E, buf, 1u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_HOLD && E.pump_word == 255u, "hold, word 255");
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump_hits == 1u, "no request: no hit");
    /* a pattern change and a stop keep the envelope */
    publish(&E, edit_unrelated);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    npiq_transport(&E, 1u);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    npiq_transport(&E, 0u);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_HOLD, "pattern change, start, stop: still in hold");
    /* panic: env falls to 0 over 32 samples */
    npiq_panic(&E);
    npiq_render(&E, buf, 16u, NPIQ_MASTER_UNITY);
    T_CHECK(fabsf(npiq_pump_env(&E.pump) - 0.5f) < 1e-6f, "half way down after 16 samples (%g)",
            (double)npiq_pump_env(&E.pump));
    npiq_render(&E, buf, 16u, NPIQ_MASTER_UNITY);
    T_CHECK(npiq_pump_env(&E.pump) == 0.0f && E.pump.ph == NPIQ_PUMP_IDLE, "0 and idle after 32");
    /* a hit requested with a panic in the same call never fires */
    npiq_engine_pump_hit(&E);
    npiq_panic(&E);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_IDLE && E.pump_word == 0u && E.pump_hits == 2u,
            "a hit taken with a panic never fires (hits %u)", E.pump_hits);
    /* a live kick with the transport stopped keys */
    n.track = 0;
    n.inst = 0;
    n.note = 36;
    n.vel = 100;
    T_CHECK(npiq_note_push(&E, &n) == 0, "pushed");
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_HOLD, "a live kick, stopped: the envelope fires");
    /* a live snare does not (the kick is the key) */
    npiq_panic(&E);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    n.inst = 1;
    (void)npiq_note_push(&E, &n);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_IDLE, "a live snare: nothing");
    /* the FM as the key: a live note-on keys, its key-up does not */
    publish(&E, edit_key_fm);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    n.track = 1;
    n.inst = 0;
    n.note = 60;
    n.vel = 0;
    (void)npiq_note_push(&E, &n);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_IDLE, "an FM key-up never keys");
    n.vel = 100;
    (void)npiq_note_push(&E, &n);
    npiq_render(&E, buf, 30u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_RELEASE && npiq_pump_env(&E.pump) > 0.9f, "an FM live note-on keys (hold 0: release)");
    /* a key change keeps the envelope where it is */
    before = npiq_pump_env(&E.pump);
    publish(&E, edit_depth100);            /* the kick again, hold 200 ms */
    npiq_render(&E, buf, 1u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_RELEASE && npiq_pump_env(&E.pump) < before && npiq_pump_env(&E.pump) > 0.99f * before,
            "a key change: the release goes on from where it was");
    /* skip, then on again: no stale release */
    npiq_engine_pump_hit(&E);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_HOLD, "held");
    publish(&E, edit_depth0);
    npiq_render(&E, buf, 63u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_HOLD && E.pump.rleft == 1u, "depth ramping down: the envelope runs");
    npiq_render(&E, buf, 1u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_IDLE && npiq_pump_env(&E.pump) == 0.0f, "depth reached 0: skipped, env 0 at once");
    npiq_engine_pump_hit(&E);
    n.track = 0;
    n.inst = 0;
    (void)npiq_note_push(&E, &n);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_IDLE && E.pump_word == 0u, "skipped: a hit and a kick are ignored");
    publish(&E, edit_depth100);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_IDLE && npiq_pump_env(&E.pump) == 0.0f, "on again: env 0, nothing stale");
    /* the UI word is depth x env: depth 50 in hold reads 128 */
    publish(&E, edit_depth50);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    npiq_engine_pump_hit(&E);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pump.ph == NPIQ_PUMP_HOLD && E.pump_word == 128u, "depth 50 in hold: word 128 (%u)", E.pump_word);
}

/* the engine under every block split, the PUMP demo's edits at fixed call boundaries (manual hits land at a call's
 * start by contract, so none here: they are tested on their own above) */
static int32_t outa[2u * 300000u], outb[2u * 300000u];
static void edit_demo(npiq_pattern *p) { npiq_pattern_pump_edit(p); }
static void edit_off(npiq_pattern *p) { npiq_pattern_pump_off(p); }

static void render_demo(int32_t *out, uint32_t frames, uint32_t block)
{
    static const uint32_t at[2] = { 130007u, 260011u };
    uint32_t done = 0, sw = 0;
    npiq_pattern_pump_demo(&P);
    start(&E, &P);
    while (done < frames) {
        uint32_t n = block ? block : 1u + rnd() % 1000u;
        if (n > frames - done)
            n = frames - done;
        if (sw < 2u && done < at[sw] && n > at[sw] - done)
            n = at[sw] - done;
        if (sw < 2u && done == at[sw]) {
            publish(&E, sw == 0u ? edit_demo : edit_off);
            sw++;
        }
        npiq_render(&E, out + 2u * done, n, NPIQ_MASTER_UNITY);
        done += n;
    }
}

static void test_engine_splits(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 128u, 1000u, 0u };
    uint32_t bi, frames = 300000u, i, moved = 0;
    render_demo(outa, frames, 256u);
    T_CHECK(E.pump_applies == 2u, "two edits taken (%u)", E.pump_applies);
    render_demo(outb, frames, 256u);
    npiq_pattern_mix_demo(&P);             /* the demo without PUMP differs: it pumps */
    start(&F, &P);
    for (i = 0; i + 256u <= frames; i += 256u) {
        npiq_render(&F, buf, 256u, NPIQ_MASTER_UNITY);
        moved += memcmp(buf, outa + 2u * i, sizeof buf[0] * 512u) != 0;
    }
    T_CHECK(moved > 500u, "the PUMP demo pumps (%u calls differ from the MIX demo)", moved);
    for (bi = 0; bi < 6u; bi++) {
        uint32_t bad = 0;
        render_demo(outb, frames, blocks[bi]);
        for (i = 0; i < 2u * frames; i++)
            bad += outa[i] != outb[i];
        T_CHECK(bad == 0u, "the PUMP demo at block %u = block 256 (%u samples differ)", blocks[bi], bad);
    }
}

int main(void)
{
    T_RUN(test_block);
    T_RUN(test_tables);
    T_RUN(test_shape);
    T_RUN(test_retrigger);
    T_RUN(test_ramps);
    T_RUN(test_splits);
    T_RUN(test_dense);
    T_RUN(test_zero_identity);
    T_RUN(test_sends_ducked);
    T_RUN(test_routing);
    T_RUN(test_returns_not_ducked);
    T_RUN(test_hit_panic_stop);
    T_RUN(test_engine_splits);
    return T_EXIT();
}
