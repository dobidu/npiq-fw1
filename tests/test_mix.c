/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the mix bus (plan 05-01 AC-1, AC-2, AC-3): the SIGNAL block in the pattern (zero = unity, the setter
 * clamps), the level and pan tables against a double oracle, each TRACK's contribution alone (dry L / R and the send
 * buses), exact silence when off, the gain ramp (length in samples, its bound, block independence, retarget from the
 * gain reached, no ramp for an unchanged gain), the sends filled but never heard, the buses zeroed when the last send
 * goes off, panic / stop / patch changes keep the blocks, random blocks and inputs stay finite and bounded. The old
 * goldens and mix_beat (every block size) are in the Makefile. Host only. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/seq/demo.h"
#include "../core/mix/out.h"

#define SEED 0x6B697431u
#define S 8388607.0

static npiq_engine E, F;
static npiq_pattern P, Q;
static int32_t buf[2u * 4096u], buf2[2u * 4096u];

static npiq_track_signal sig(int32_t gain2, int32_t pan, uint32_t echo, uint32_t reverb)
{
    npiq_track_signal b;
    memset(&b, 0, sizeof b);
    b.gain2 = (int8_t)gain2;
    b.pan = (int8_t)pan;
    b.echo = (uint8_t)echo;
    b.reverb = (uint8_t)reverb;
    return b;
}

static void set_sig(npiq_pattern *p, uint32_t t, int32_t gain2, int32_t pan, uint32_t echo, uint32_t reverb)
{
    npiq_track_signal b = sig(gain2, pan, echo, reverb);
    T_CHECK(npiq_pattern_signal_set(p, t, &b) == 0, "in range");
}

static void start(npiq_engine *e, const npiq_pattern *p)
{
    npiq_init_instrument(e, SEED, NPIQ_DEMO_BEAT_BPM100, p);
    npiq_fm_patch_select(e, 4u);
    npiq_cloud_patch_select(e, 1u);
    npiq_transport(e, 1u);
}

/* the oracle of tools/mix/gen_mix_tables.py, in double */
static double level_ref(int32_t g2)
{
    return g2 == NPIQ_SIGNAL_GAIN2_OFF ? 0.0 : pow(10.0, g2 * 0.5 / 20.0);
}

static void pan_ref(int32_t p, double *l, double *r)
{
    const double q = 3.14159265358979323846 / 4.0;
    double t = p <= 0 ? (p + 64) / 64.0 * q : q + p / 63.0 * q;
    *l = sqrt(2.0) * cos(t);
    *r = sqrt(2.0) * sin(t);
}

static void test_block_default_and_clamp(void)
{
    npiq_track_signal b;
    uint32_t t, k;
    T_CHECK(sizeof(npiq_track_signal) == 8u, "8 bytes");
    npiq_pattern_init(&P);
    for (t = 0; t < NPIQ_TRACKS; t++) {
        const uint8_t *x = (const uint8_t *)&P.signal[t];
        for (k = 0; k < 8u; k++)
            T_CHECK(x[k] == 0u, "zeroed block, TRACK %u byte %u", t, k);
    }
    b = sig(13, -65, 101, 255);
    b.pump = 200;
    b.pad[0] = 7;
    T_CHECK(npiq_pattern_signal_set(&P, 1u, &b) == 5, "five fields clamped");
    T_CHECK(P.signal[1].gain2 == 12 && P.signal[1].pan == -64 && P.signal[1].echo == 100 && P.signal[1].reverb == 100 &&
            P.signal[1].pump == 100 && P.signal[1].pad[0] == 0, "clamped values");
    b = sig(-128, 63, 0, 0);
    T_CHECK(npiq_pattern_signal_set(&P, 3u, &b) == 0 && P.signal[3].gain2 == -128 && P.signal[3].pan == 63,
            "off and hard right are in range (the TAPE's block stored)");
    b = sig(-127, 127, 0, 0);
    T_CHECK(npiq_pattern_signal_set(&P, 0u, &b) == 1 && P.signal[0].pan == 63, "pan clamped high");
    T_CHECK(npiq_pattern_signal_set(&P, 4u, &b) == -1, "bad TRACK");
}

static void test_tables(void)
{
    float g[NPIQ_MIX_GAINS];
    npiq_track_signal b;
    int32_t g2, p;
    double worst = 0.0, worst2 = 0.0, l, r;
    for (g2 = NPIQ_SIGNAL_GAIN2_MIN; g2 <= NPIQ_SIGNAL_GAIN2_MAX; g2++) {
        double ref = level_ref(g2), e;
        b = sig(g2, 0, 0, 0);
        npiq_mix_gains(&b, g);
        e = fabs(g[NPIQ_MIX_L] - ref) / ref;
        if (e > worst)
            worst = e;
        T_CHECK(g[NPIQ_MIX_L] == g[NPIQ_MIX_R], "centre: L = R at %d", g2);
    }
    T_CHECK(worst <= 1e-6, "level table within 1e-6 relative (worst %.3g)", worst);
    b = sig(0, 0, 0, 0);
    npiq_mix_gains(&b, g);
    T_CHECK(g[0] == 1.0f && g[1] == 1.0f && g[2] == 0.0f && g[3] == 0.0f, "defaults: exactly 1 / 1, no sends");
    b = sig(-128, -20, 100, 100);
    npiq_mix_gains(&b, g);
    T_CHECK(g[0] == 0.0f && g[1] == 0.0f && g[2] == 0.0f && g[3] == 0.0f, "off: exact zeros, sends too");
    b = sig(0, 0, 100, 50);
    npiq_mix_gains(&b, g);
    T_CHECK(g[2] == 1.0f && fabs(g[3] - 0.5) < 1e-7, "sends: 100 %% is 1, 50 %% is 0.5");
    b = sig(-12, 30, 40, 0);
    npiq_mix_gains(&b, g);
    T_CHECK(fabs(g[2] - level_ref(-12) * 0.4) < 1e-7, "send post-level, not panned");
    for (p = NPIQ_SIGNAL_PAN_MIN; p <= NPIQ_SIGNAL_PAN_MAX; p++) {
        double s2;
        b = sig(0, p, 0, 0);
        npiq_mix_gains(&b, g);
        s2 = (double)g[0] * g[0] + (double)g[1] * g[1];
        if (fabs(s2 - 2.0) > worst2)
            worst2 = fabs(s2 - 2.0);
        pan_ref(p, &l, &r);
        T_CHECK(fabs(g[0] - l) < 1e-6 && fabs(g[1] - r) < 1e-6, "pan %d against the oracle", p);
        if (p > NPIQ_SIGNAL_PAN_MIN) {
            float h[NPIQ_MIX_GAINS];
            npiq_track_signal c = sig(0, p - 1, 0, 0);
            npiq_mix_gains(&c, h);
            T_CHECK(g[0] < h[0] && g[1] > h[1], "pan monotonic at %d", p);
        }
    }
    T_CHECK(worst2 <= 1e-6, "gL^2 + gR^2 = 2 within 1e-6 (worst %.3g)", worst2);
    b = sig(0, -64, 0, 0);
    npiq_mix_gains(&b, g);
    T_CHECK(g[0] == (float)sqrt(2.0) && g[1] == 0.0f, "hard left: sqrt 2, 0");
    b = sig(0, 63, 0, 0);
    npiq_mix_gains(&b, g);
    T_CHECK(g[0] == 0.0f && g[1] == (float)sqrt(2.0), "hard right: 0, sqrt 2");
}

/* a mono chunk of ones through a ramp, split as `split` says; returns the L gains sample by sample in out */
static void ramp_run(const npiq_track_signal *a, const npiq_track_signal *b, uint32_t n, uint32_t split, float *out)
{
    npiq_mix_ch c;
    static float o[256], mix[512], se[256], sr[256];
    uint32_t done = 0, i;
    memset(&c, 0, sizeof c);
    npiq_mix_set(&c, a, 1u);
    npiq_mix_set(&c, b, 0u);
    while (done < n) {
        uint32_t m = split ? split : 1u + (uint32_t)(rand() % 256);
        if (m > n - done)
            m = n - done;
        if (m > 256u)
            m = 256u;
        for (i = 0; i < m; i++) {
            o[i] = 1.0f;
            mix[2u * i] = mix[2u * i + 1u] = 0.0f;
        }
        npiq_mix_mono(&c, o, mix, m, 1u, se, sr);
        for (i = 0; i < m; i++) {
            out[done + i] = mix[2u * i];
            T_CHECK(o[i] == 0.0f, "pool chunk zeroed");
        }
        done += m;
    }
}

static void test_ramp(void)
{
    static float r1[300], r2[300];
    npiq_track_signal a = sig(0, 0, 0, 0), b = sig(-24, -30, 50, 0);
    float ga[NPIQ_MIX_GAINS], gb[NPIQ_MIX_GAINS], bound;
    uint32_t i, s;
    const uint32_t splits[] = { 1u, 7u, 64u, 256u, 0u };
    npiq_mix_ch c;
    npiq_mix_gains(&a, ga);
    npiq_mix_gains(&b, gb);
    bound = fabsf(gb[0] - ga[0]) / (float)NPIQ_MIX_RAMP * 1.0001f + 1e-7f;
    ramp_run(&a, &b, 300u, 256u, r1);
    for (i = 0; i < NPIQ_MIX_RAMP - 1u; i++)
        T_CHECK(r1[i] != gb[0], "still ramping at %u", i);
    for (i = NPIQ_MIX_RAMP - 1u; i < 300u; i++)
        T_CHECK(r1[i] == gb[0], "exactly at the target from sample %u", i);
    T_CHECK(fabsf(r1[0] - ga[0]) <= bound, "first step bounded");
    for (i = 1; i < 300u; i++)
        T_CHECK(fabsf(r1[i] - r1[i - 1u]) <= bound, "per-sample change <= |new - old| / %u at %u", NPIQ_MIX_RAMP, i);
    for (s = 0; s < sizeof splits / sizeof splits[0]; s++) {
        ramp_run(&a, &b, 300u, splits[s], r2);
        T_CHECK(memcmp(r1, r2, sizeof r1) == 0, "the ramp is the same at split %u", splits[s]);
    }
    /* an unchanged gain never ramps; a block with only the TAPE-unread pump changed moves nothing */
    memset(&c, 0, sizeof c);
    npiq_mix_set(&c, &b, 1u);
    {
        npiq_track_signal b2 = b;
        b2.pump = 50;
        npiq_mix_set(&c, &b2, 0u);
    }
    T_CHECK(c.left == 0u, "same gains: no ramp");
    /* retarget mid-ramp: from the gain reached, no jump */
    {
        static float o[256], mix[512], se[256], sr[256];
        npiq_track_signal d = sig(12, 63, 0, 0);
        float before, after;
        memset(&c, 0, sizeof c);
        npiq_mix_set(&c, &a, 1u);
        npiq_mix_set(&c, &b, 0u);
        for (i = 0; i < 20u; i++)
            o[i] = 1.0f;
        npiq_mix_mono(&c, o, mix, 20u, 0u, se, sr);
        before = mix[2u * 19u + 1u];
        npiq_mix_set(&c, &d, 0u);
        T_CHECK(c.left == NPIQ_MIX_RAMP, "a new ramp of %u samples", NPIQ_MIX_RAMP);
        o[0] = 1.0f;
        mix[1] = 0.0f;
        npiq_mix_mono(&c, o, mix, 1u, 0u, se, sr);
        after = mix[1];
        {
            float gd[NPIQ_MIX_GAINS];
            npiq_mix_gains(&d, gd);
            T_CHECK(fabsf(after - before) <= fabsf(gd[1] - before) / (float)NPIQ_MIX_RAMP * 1.0001f + 1e-7f,
                    "retarget starts from the gain reached (%g -> %g)", before, after);
        }
    }
}

/* one TRACK sounding (the others off), its block a, against the same at defaults: the dry output = its sound x its
 * gains, and the send buses = its mono x its sends */
static void isolate(uint32_t track, int32_t gain2, int32_t pan, uint32_t echo, uint32_t reverb)
{
    uint32_t t, c, i, bad = 0, sbad = 0;
    float g[NPIQ_MIX_GAINS];
    npiq_track_signal b = sig(gain2, pan, echo, reverb);
    /* the rounding of both outputs (0.5 LSB each, the second scaled by its gain) and the float's own at 2^22 (a
     * 24-bit mantissa: up to 0.5 LSB per product) */
    double tolo = 0.5 + 0.5 * 2.9 + 1.0;
    npiq_mix_gains(&b, g);
    npiq_pattern_demo_beat(&P);
    for (t = 0; t < NPIQ_MIX_TRACKS; t++)
        if (t != track)
            set_sig(&P, t, NPIQ_SIGNAL_GAIN2_OFF, 0, 0u, 0u);
    npiq_pattern_copy(&Q, &P);
    set_sig(&Q, track, gain2, pan, echo, reverb);
    start(&E, &P);
    start(&F, &Q);
    for (c = 0; c < 300u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        for (i = 0; i < 256u; i++) {
            double l = buf[2u * i], r = buf[2u * i + 1u], mono = track == NPIQ_TRACK_KIT ? (l + r) * 0.5 : l;
            if (fabs(buf2[2u * i] - l * g[0]) > tolo || fabs(buf2[2u * i + 1u] - r * g[1]) > tolo)
                bad++;
            if (fabs(F.send_echo[i] - mono / S * g[2]) > 1.0 / S || fabs(F.send_rev[i] - mono / S * g[3]) > 1.0 / S)
                sbad++;
        }
    }
    T_CHECK(bad == 0u, "TRACK %u alone: dry L / R = its sound x its gains (%u samples off)", track, bad);
    T_CHECK(sbad == 0u, "TRACK %u alone: sends = its mono x its sends (%u samples off)", track, sbad);
}

static void test_isolation(void)
{
    uint32_t i, nz = 0;
    isolate(NPIQ_TRACK_KIT, 12, -64, 30u, 70u);   /* +6 dB hard left: the right channel exactly 0 */
    for (i = 0; i < 256u; i++)
        nz += buf2[2u * i + 1u] != 0;
    T_CHECK(nz == 0u, "hard left: R exactly 0");
    isolate(NPIQ_TRACK_KIT, -12, 25, 0u, 100u);
    isolate(NPIQ_TRACK_FM, -12, 40, 30u, 20u);
    isolate(NPIQ_TRACK_CLOUD, -18, -40, 0u, 50u);
    isolate(NPIQ_TRACK_CLOUD, 6, 63, 100u, 100u);
}

static void test_off_silent(void)
{
    uint32_t c, i, nz = 0;
    npiq_pattern_demo_beat(&P);
    for (i = 0; i < NPIQ_TRACKS; i++)
        set_sig(&P, i, NPIQ_SIGNAL_GAIN2_OFF, 0, 100u, 100u);
    start(&E, &P);
    for (c = 0; c < 200u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        for (i = 0; i < 512u; i++)
            nz += buf[i] != 0;
        for (i = 0; i < 256u; i++)
            nz += E.send_echo[i] != 0.0f || E.send_rev[i] != 0.0f;
    }
    T_CHECK(nz == 0u, "every TRACK off: exact silence, sends too (%u non-zero)", nz);
    T_CHECK(E.sends_on == 0u, "off sends nothing");
}

/* publish a pattern edit through the UI's path */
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

static void sends_off(npiq_pattern *p)
{
    uint32_t t;
    for (t = 0; t < NPIQ_TRACKS; t++) {
        npiq_track_signal b = p->signal[t];
        b.echo = b.reverb = 0;
        (void)npiq_pattern_signal_set(p, t, &b);
    }
}

static void sends_full(npiq_pattern *p)
{
    uint32_t t;
    for (t = 0; t < NPIQ_TRACKS; t++) {
        npiq_track_signal b = p->signal[t];
        b.echo = b.reverb = 100;
        (void)npiq_pattern_signal_set(p, t, &b);
    }
}

static void touch_pump(npiq_pattern *p)
{
    npiq_track_signal b = p->signal[1];
    b.pump = 40;
    (void)npiq_pattern_signal_set(p, 1u, &b);
}

static void mute_fm(npiq_pattern *p)
{
    npiq_track_signal b = p->signal[NPIQ_TRACK_FM];
    b.mute = 1;
    (void)npiq_pattern_signal_set(p, NPIQ_TRACK_FM, &b);
}

static void unmute_fm(npiq_pattern *p)
{
    npiq_track_signal b = p->signal[NPIQ_TRACK_FM];
    b.mute = 0;
    (void)npiq_pattern_signal_set(p, NPIQ_TRACK_FM, &b);
}

static void mute_kit(npiq_pattern *p)
{
    npiq_track_signal b = p->signal[NPIQ_TRACK_KIT];
    b.mute = 1;
    (void)npiq_pattern_signal_set(p, NPIQ_TRACK_KIT, &b);
}

/* plan 07-01 AC-2: a muted TRACK's gains are the off gains (dry and sends exactly 0), reached over the mix ramp with
 * bounded steps; unmuted, its own gains exactly; muted, it keeps sequencing (its voices identical: unmuted again, the
 * output is bit for bit the never-muted one) and a muted KIT still keys the PUMP */
static void test_mute(void)
{
    static float r[300];
    npiq_track_signal a = sig(-6, 20, 40, 60), m = a;
    float ga[NPIQ_MIX_GAINS], gm[NPIQ_MIX_GAINS], bound;
    uint32_t i, k, c, diff = 0, nz = 0;
    m.mute = 1;
    npiq_mix_gains(&a, ga);
    npiq_mix_gains(&m, gm);
    for (k = 0; k < NPIQ_MIX_GAINS; k++)
        T_CHECK(gm[k] == 0.0f && ga[k] != 0.0f, "muted gain %u exactly 0 (own %g)", k, ga[k]);
    bound = ga[0] / (float)NPIQ_MIX_RAMP * 1.0001f + 1e-7f;
    ramp_run(&a, &m, 300u, 7u, r);
    for (i = NPIQ_MIX_RAMP - 1u; i < 300u; i++)
        nz += r[i] != 0.0f;
    T_CHECK(nz == 0u, "muted: 0 from sample %u on (%u non-zero)", NPIQ_MIX_RAMP - 1u, nz);
    T_CHECK(fabsf(r[0] - ga[0]) <= bound, "mute: first step bounded");
    for (i = 1; i < 300u; i++)
        T_CHECK(fabsf(r[i] - r[i - 1u]) <= bound, "mute: step bounded at %u", i);
    ramp_run(&m, &a, 300u, 64u, r);
    T_CHECK(r[299] == ga[0], "unmuted: its own gain exactly (%g, %g)", r[299], ga[0]);
    T_CHECK(npiq_pattern_signal_set(&P, 1u, &m) == 0 && P.signal[1].mute == 1u, "mute 1 kept");
    m.mute = 7;
    T_CHECK(npiq_pattern_signal_set(&P, 1u, &m) == 1 && P.signal[1].mute == 1u, "mute clamped to 1");
    /* the FM alone (no sends): muted then unmuted against never muted */
    npiq_pattern_demo_beat(&P);
    for (k = 0; k < NPIQ_MIX_TRACKS; k++)
        if (k != NPIQ_TRACK_FM)
            set_sig(&P, k, NPIQ_SIGNAL_GAIN2_OFF, 0, 0u, 0u);
    start(&E, &P);
    start(&F, &P);
    for (c = 0; c < 40u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
    }
    publish(&E, mute_fm);
    nz = 0;
    for (c = 0; c < 200u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        if (c > 0u)
            for (i = 0; i < 512u; i++)
                nz += buf[i] != 0;
    }
    T_CHECK(nz == 0u, "FM muted: silence after the ramp (%u non-zero)", nz);
    T_CHECK(memcmp(E.fm.v, F.fm.v, sizeof E.fm.v) == 0, "muted FM: its voices the same as never muted (it sequences)");
    publish(&E, unmute_fm);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
    for (c = 0; c < 100u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        diff += memcmp(buf, buf2, sizeof buf) != 0;
    }
    T_CHECK(diff == 0u, "unmuted: bit for bit the never-muted FM (%u blocks differ)", diff);
    /* a muted KIT keys the PUMP the same */
    npiq_pattern_pump_demo(&P);
    start(&E, &P);
    start(&F, &P);
    publish(&E, mute_kit);
    diff = 0;
    for (c = 0; c < 200u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        diff += memcmp(&E.pump, &F.pump, sizeof E.pump) != 0;
    }
    T_CHECK(diff == 0u, "a muted KIT keys the PUMP as an unmuted one (%u blocks differ)", diff);
}

static void test_sends_not_heard(void)
{
    uint32_t c, i, diff = 0, nz = 0, filled = 0;
    npiq_pattern_mix_demo(&P);
    npiq_pattern_copy(&Q, &P);
    sends_full(&Q);
    start(&E, &P);
    start(&F, &Q);
    for (c = 0; c < 400u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        diff += memcmp(buf, buf2, 2u * 256u * sizeof buf[0]) != 0;
        for (i = 0; i < 256u; i++)
            filled += F.send_echo[i] != 0.0f;
    }
    T_CHECK(diff == 0u, "sends at 100 %% sound the same as the demo's (%u calls differ)", diff);
    T_CHECK(filled > 10000u, "the send buses are filled (%u)", filled);
    T_CHECK(F.sends_on == 1u, "sends on");
    publish(&F, sends_off);
    npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);   /* takes the block: the sends ramp down in this call */
    T_CHECK(F.sends_on == 1u, "still on while ramping down");
    npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);   /* nothing sends: the buses zeroed once */
    T_CHECK(F.sends_on == 0u, "off once every send is 0");
    for (c = 0; c < 20u; c++) {
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
        for (i = 0; i < NPIQ_ENGINE_CHUNK; i++)
            nz += F.send_echo[i] != 0.0f || F.send_rev[i] != 0.0f;
    }
    T_CHECK(nz == 0u, "no stale chunk on the buses (%u)", nz);
}

static void test_counter_and_keep(void)
{
    uint32_t a, k;
    float g[NPIQ_MIX_TRACKS][NPIQ_MIX_GAINS];
    npiq_pattern_mix_demo(&P);
    start(&E, &P);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    a = E.signal_applies;
    T_CHECK(a == 0u, "no apply at init (%u)", a);
    publish(&E, npiq_pattern_mix_edit);
    npiq_render(&E, buf, 7u, NPIQ_MASTER_UNITY);
    T_CHECK(E.signal_applies == 1u, "one apply for the edit");
    T_CHECK(E.mixch[NPIQ_TRACK_KIT].left == NPIQ_MIX_RAMP - 7u, "the KIT ramps (%u left)", E.mixch[0].left);
    T_CHECK(E.mixch[NPIQ_TRACK_FM].left == NPIQ_MIX_RAMP - 7u, "the FM's echo ramps");
    for (k = 0; k < 20u; k++)
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    T_CHECK(E.signal_applies == 1u, "an unchanged block applies nothing");
    publish(&E, touch_pump);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    T_CHECK(E.signal_applies == 2u && E.mixch[1].left == 0u, "pump alone: taken, no ramp");
    for (k = 0; k < NPIQ_MIX_TRACKS; k++)
        memcpy(g[k], E.mixch[k].g, sizeof g[k]);
    npiq_panic(&E);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    npiq_transport(&E, 1u);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    npiq_transport(&E, 0u);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    npiq_fm_patch_select(&E, 2u);
    npiq_cloud_patch_select(&E, 3u);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    for (k = 0; k < NPIQ_MIX_TRACKS; k++)
        T_CHECK(memcmp(g[k], E.mixch[k].g, sizeof g[k]) == 0, "panic, stop, patch keep TRACK %u's gains", k);
    T_CHECK(E.signal_applies == 2u, "and take nothing");
}

static uint32_t rnd(void) { return (uint32_t)rand(); }

static void test_random(void)
{
    npiq_mix_ch c;
    static float o[256], mix[512], se[256], sr[256];
    uint32_t it, i, bad = 0;
    memset(&c, 0, sizeof c);
    for (it = 0; it < 1000u; it++) {
        npiq_track_signal b;
        uint32_t m = 1u + rnd() % 256u, sends = rnd() & 1u, stereo = rnd() & 1u;
        uint8_t *x = (uint8_t *)&b;
        for (i = 0; i < 8u; i++)
            x[i] = (uint8_t)rnd();   /* any bytes: the render clamps its table indices */
        npiq_mix_set(&c, &b, (rnd() % 50u) == 0u);
        for (i = 0; i < m; i++) {
            o[i] = (float)((double)rnd() / RAND_MAX * 2.0 - 1.0);
            mix[2u * i] = (float)((double)rnd() / RAND_MAX * 2.0 - 1.0);
            mix[2u * i + 1u] = (float)((double)rnd() / RAND_MAX * 2.0 - 1.0);
            se[i] = sr[i] = 0.0f;
        }
        if (stereo)
            npiq_mix_stereo(&c, mix, m, sends, se, sr);
        else
            npiq_mix_mono(&c, o, mix, m, sends, se, sr);
        for (i = 0; i < m; i++) {
            float lim = stereo ? 2.83f : 3.83f;   /* 1.995 x sqrt 2 (+ what was there for a pool) */
            if (!(fabsf(mix[2u * i]) <= lim) || !(fabsf(mix[2u * i + 1u]) <= lim) || !(fabsf(se[i]) <= 2.0f) ||
                !(fabsf(sr[i]) <= 2.0f))
                bad++;
        }
        for (i = 0; i < NPIQ_MIX_GAINS; i++)
            if (!(c.g[i] == c.g[i]) || fabsf(c.g[i]) > 2.83f)
                bad++;
    }
    T_CHECK(bad == 0u, "1000 random blocks: finite and bounded (%u bad)", bad);
}

/* ---- the master limiter (AC-4) ---- */

static float frand(double a) { return (float)(((double)rnd() / RAND_MAX * 2.0 - 1.0) * a); }

static void test_lim_constants(void)
{
    double fs = 24e6 / 544.0;
    T_CHECK(fabs(NPIQ_LIM_REL - exp(-1.0 / (0.080 * fs))) < 1e-7, "release = exp(-1 / (80 ms x Fs))");
    T_CHECK(fabs(NPIQ_LIM_THR - pow(10.0, -1.0 / 20.0)) < 1e-7, "threshold = -1 dBFS");
    T_CHECK(fabs(NPIQ_LIM_SNAP - 1e-6) < 1e-12, "snap within 1e-6 of 1");
    T_CHECK(NPIQ_LIM_HOLD == (uint32_t)(0.005 * fs + 0.5), "hold = round(5 ms x Fs) = %u frames", NPIQ_LIM_HOLD);
    T_CHECK(NPIQ_LIM_DMAX == 1.0f - 0x1p-24f && NPIQ_LIM_DMAX < 1.0f, "the deepest gain is 2^-24, never 0");
}

/* 10 000 random blocks: overloads to +40 dB, single-sample spikes, full-scale squares; nothing above thr */
static void test_lim_never_over(void)
{
    static float x[512];
    npiq_limiter l;
    uint32_t it, i, over = 0, bad = 0, engaged = 0;
    npiq_limit_init(&l);
    for (it = 0; it < 10000u; it++) {
        uint32_t m = 1u + rnd() % 256u, kind = rnd() % 4u;
        double a = kind == 0 ? 1.0 : kind == 1 ? 100.0 : kind == 2 ? 0.5 : 10.0;
        for (i = 0; i < 2u * m; i++)
            x[i] = kind == 3 ? ((i / 40u) & 1u ? 10.0f : -10.0f) : frand(a);
        if (kind == 2 && m > 3u)
            x[2u * (rnd() % m)] = (rnd() & 1u) ? 300.0f : -300.0f;   /* one spike */
        npiq_limit(&l, x, m);
        for (i = 0; i < 2u * m; i++) {
            if (x[i] > NPIQ_LIM_THR || x[i] < -NPIQ_LIM_THR)
                over++;
            if (!(x[i] == x[i]))
                bad++;
        }
        engaged += (1.0f - l.d) < 1.0f;
        if (!((1.0f - l.d) > 0.0f && (1.0f - l.d) <= 1.0f))
            bad++;
    }
    T_CHECK(over == 0u, "no sample above the threshold, exactly (%u over)", over);
    T_CHECK(bad == 0u, "finite outputs and gain in (0, 1] (%u bad)", bad);
    T_CHECK(engaged > 1000u, "the limiter worked (%u blocks)", engaged);
}

static void test_lim_release_and_snap(void)
{
    static float x[2u * 4096u];
    npiq_limiter l;
    uint32_t i, n = 3529u;
    float g0;
    npiq_limit_init(&l);
    x[0] = x[1] = 2.0f * NPIQ_LIM_THR;          /* +6 dB: g = 0.5 */
    npiq_limit(&l, x, 1u);
    g0 = (1.0f - l.d);
    T_CHECK(fabsf(g0 - 0.5f) < 1e-6f && x[0] <= NPIQ_LIM_THR, "+6 dB: gain 0.5 at once (%g)", g0);
    for (i = 0; i < 2u * n; i++)
        x[i] = 0.0f;
    npiq_limit(&l, x, NPIQ_LIM_HOLD);      /* the hold (plan 05-07): the gain does not move */
    T_CHECK((1.0f - l.d) == g0 && l.hold == 0u, "held exactly for %u frames", NPIQ_LIM_HOLD);
    npiq_limit(&l, x, n);
    T_CHECK(fabs((1.0 - (1.0f - l.d)) / (1.0 - g0) - exp(-1.0)) < 1e-3, "80 ms later the gap to 1 is 1/e (%g)",
            (1.0 - (1.0f - l.d)) / (1.0 - g0));
    for (i = 0; i < 40u; i++)
        npiq_limit(&l, x, 4096u);
    T_CHECK(l.d == 0.0f, "back to exactly 1.0f: the distance to 1 is exactly 0, no denormal tail (%.9g)", l.d);
    for (i = 0; i < 4096u; i++)                /* below the threshold: bit for bit */
        x[2u * i] = x[2u * i + 1u] = 0.7f * (float)sin(2.0 * 3.14159265358979 * 1000.0 * i / 44117.647);
    {
        static float y[2u * 4096u];
        memcpy(y, x, sizeof y);
        npiq_limit(&l, x, 4096u);
        T_CHECK(memcmp(x, y, sizeof y) == 0 && (1.0f - l.d) == 1.0f, "a signal below the threshold passes untouched");
    }
}

/* the peak hold (plan 05-07): its length, re-arming, no re-arm at p g == thr exactly, carried across calls */
static void test_lim_hold(void)
{
    static float x[2u * 1024u];
    npiq_limiter l;
    uint32_t i;
    float d0;
    npiq_limit_init(&l);
    T_CHECK(l.hold == 0u, "init: no hold");
    memset(x, 0, sizeof x);
    x[0] = x[1] = 2.0f * NPIQ_LIM_THR;          /* attack at frame 0: g = 0.5 */
    npiq_limit(&l, x, 1u);
    d0 = l.d;
    T_CHECK(l.hold == NPIQ_LIM_HOLD, "an attack arms the hold (%u)", l.hold);
    memset(x, 0, sizeof x);
    for (i = 0; i < NPIQ_LIM_HOLD; i++)          /* frame by frame: the chunk edge at every frame */
        npiq_limit(&l, &x[2u * i], 1u);
    T_CHECK(l.d == d0 && l.hold == 0u, "the gain held for exactly %u frames", NPIQ_LIM_HOLD);
    npiq_limit(&l, x, 1u);
    T_CHECK(l.d == d0 * NPIQ_LIM_REL, "the release starts on the next frame");

    /* re-arm: a second attack at frame 100 holds until frame 100 + HOLD */
    npiq_limit_init(&l);
    memset(x, 0, sizeof x);
    x[0] = x[1] = 2.0f * NPIQ_LIM_THR;
    x[200] = x[201] = 4.0f * NPIQ_LIM_THR;      /* frame 100: +12 dB */
    npiq_limit(&l, x, 101u);
    d0 = l.d;
    T_CHECK(fabsf((1.0f - d0) - 0.25f) < 1e-6f && l.hold == NPIQ_LIM_HOLD, "a new attack re-arms the hold");
    memset(x, 0, sizeof x);
    npiq_limit(&l, x, NPIQ_LIM_HOLD);
    T_CHECK(l.d == d0, "held from the second attack");
    npiq_limit(&l, x, 1u);
    T_CHECK(l.d < d0, "then released");

    /* p g == thr exactly is no attack: the hold is not re-armed */
    npiq_limit_init(&l);
    memset(x, 0, sizeof x);
    x[0] = x[1] = 2.0f * NPIQ_LIM_THR;          /* g = 0.5 exactly */
    x[200] = x[201] = 2.0f * NPIQ_LIM_THR;      /* frame 100: p g = thr exactly, gain still held */
    npiq_limit(&l, x, 101u);
    T_CHECK((1.0f - l.d) == 0.5f, "g is 0.5 exactly");
    T_CHECK(l.hold == NPIQ_LIM_HOLD - 100u, "p g == thr: not an attack, the hold runs on (%u)", l.hold);
    T_CHECK(x[200] == NPIQ_LIM_THR, "and the sample lands on the threshold");
}

static void test_lim_nan_inf(void)
{
    float x[8];
    npiq_limiter l;
    npiq_limit_init(&l);
    x[0] = (float)NAN; x[1] = 0.5f;
    x[2] = (float)INFINITY; x[3] = 0.0f;
    x[4] = -(float)INFINITY; x[5] = (float)NAN;
    x[6] = 0.3f; x[7] = -0.2f;
    npiq_limit(&l, x, 4u);
    T_CHECK(!(x[0] == x[0]) && npiq_out_sample(x[0], 1.0f) == 0, "NaN in: 0 out of the output stage");
    T_CHECK(x[2] == NPIQ_LIM_THR && x[3] == 0.0f, "+Inf held at the threshold");
    T_CHECK(x[4] == -NPIQ_LIM_THR, "-Inf held at -threshold");
    T_CHECK((1.0f - l.d) > 0.0f && (1.0f - l.d) < 1.0f && (1.0f - l.d) == (1.0f - l.d), "the gain finite (%g)", (1.0f - l.d));
    T_CHECK(fabsf(x[6]) <= NPIQ_LIM_THR && x[6] == x[6], "the next frame finite");
}

static void test_lim_blocks(void)
{
    static float src[2u * 20000u], ref[2u * 20000u], y[2u * 20000u];
    const uint32_t splits[] = { 1u, 7u, 64u, 256u, 1000u, 0u };
    npiq_limiter l;
    uint32_t i, s;
    for (i = 0; i < 2u * 20000u; i++)
        src[i] = frand((i / 3000u) & 1u ? 3.0 : 0.6);
    memcpy(ref, src, sizeof ref);
    npiq_limit_init(&l);
    npiq_limit(&l, ref, 20000u);
    for (s = 0; s < sizeof splits / sizeof splits[0]; s++) {
        uint32_t done = 0;
        memcpy(y, src, sizeof y);
        npiq_limit_init(&l);
        while (done < 20000u) {
            uint32_t m = splits[s] ? splits[s] : 1u + rnd() % 600u;
            if (m > 20000u - done)
                m = 20000u - done;
            npiq_limit(&l, &y[2u * done], m);
            done += m;
        }
        T_CHECK(memcmp(y, ref, sizeof y) == 0, "the same output at split %u", splits[s]);
    }
}

/* the engine: pushed into the limiter, MASTER after it, and the state kept across panic and stop */
static void loud(npiq_pattern *p)
{
    uint32_t t, k;
    for (k = 0; k < 16u; k += 4u) {        /* every KIT instrument on each beat, full velocity */
        p->trk[0].step[k].on = 1u;
        p->trk[0].step[k].kit = 0xFFu;
        p->trk[0].step[k].vel = 127u;
    }
    for (t = 0; t < NPIQ_MIX_TRACKS; t++)
        set_sig(p, t, 12, 63, 0u, 0u);   /* +6 dB, all hard right: +9 dB on R */
}

static void test_lim_engine(void)
{
    uint32_t c, i, over = 0, engaged = 0, half = 0;
    int32_t top = (int32_t)(NPIQ_LIM_THR * 8388607.0 + 0.5), top2 = (int32_t)(NPIQ_LIM_THR * 0.5 * 8388607.0 + 1.0);
    npiq_pattern_demo_beat(&P);
    loud(&P);
    start(&E, &P);
    start(&F, &P);
    for (c = 0; c < 400u; c++) {
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY / 2u);
        engaged += (1.0f - E.lim.d) < 1.0f;
        for (i = 0; i < 512u; i++) {
            over += buf[i] > top || buf[i] < -top;
            half += buf2[i] > top2 || buf2[i] < -top2;
        }
    }
    T_CHECK(engaged > 20u, "the loud demo reaches the limiter (%u calls)", engaged);
    T_CHECK(over == 0u, "output at or under the threshold (%u over)", over);
    T_CHECK(half == 0u, "MASTER 1/2 after the limiter: under half the threshold (%u over)", half);
    {
        float g = (1.0f - E.lim.d);
        npiq_panic(&E);
        npiq_render(&E, buf, 1u, NPIQ_MASTER_UNITY);
        T_CHECK((1.0f - E.lim.d) != 1.0f || g == 1.0f, "a panic does not reset the gain");
        {
            uint32_t h = E.lim.hold;
            npiq_panic(&E);
            T_CHECK(E.lim.hold == h, "a panic keeps the hold count (%u)", h);
        }
    }
    npiq_init(&F, 1u);   /* probe mode: not routed through the limiter (core d065e8d6, make test) */
    npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
    T_CHECK(F.mode == NPIQ_MODE_PROBE, "probe mode");
}

int main(void)
{
    srand(5011u);
    T_RUN(test_block_default_and_clamp);
    T_RUN(test_lim_hold);
    T_RUN(test_tables);
    T_RUN(test_ramp);
    T_RUN(test_isolation);
    T_RUN(test_off_silent);
    T_RUN(test_sends_not_heard);
    T_RUN(test_mute);
    T_RUN(test_counter_and_keep);
    T_RUN(test_random);
    T_RUN(test_lim_constants);
    T_RUN(test_lim_never_over);
    T_RUN(test_lim_release_and_snap);
    T_RUN(test_lim_nan_inf);
    T_RUN(test_lim_blocks);
    T_RUN(test_lim_engine);
    return T_EXIT();
}
