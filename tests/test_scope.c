/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the SIGNAL screen's scope tap (plan 05-05 AC-1): attach errors; the sound bit for bit the same with the
 * scope attached and on as without it (the WEAR and PUMP demos, every block size); the ring and the index the same
 * under every split; the worn half = the limiter's output (checked against the render's own output at unity MASTER),
 * taken every NPIQ_SCOPE_DECIM-th frame from the render's first; clean = worn when WEAR, the FX and the limiter do
 * nothing; saturation; the index per chunk; off = untouched. Host only. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/seq/demo.h"

#define SEED 0x73636F70u
#define FRAMES 200000u

static npiq_engine E;
static npiq_pattern P;
static npiq_scope SC, SB;
static int16_t fe[NPIQ_ECHO_LEN], fr_[NPIQ_REV_LEN];
static int32_t outa[2u * FRAMES], outb[2u * FRAMES];

static uint32_t rng_s = 777u;
static uint32_t rnd(void)
{
    rng_s = rng_s * 1664525u + 1013904223u;
    return rng_s >> 8;
}

enum { DEMO_WEAR, DEMO_PUMP, DEMO_LOUD, DEMO_QUIET };

static void loud(npiq_pattern *p, int32_t gain2)
{
    uint32_t t;
    for (t = 0; t < NPIQ_TRACKS; t++) {
        npiq_track_signal b = p->signal[t];
        b.gain2 = (int8_t)gain2;
        if (gain2 > 0) {                 /* loud: every send full into a self-oscillating echo and a long reverb */
            b.echo = NPIQ_SIGNAL_SEND_MAX;
            b.reverb = NPIQ_SIGNAL_SEND_MAX;
        }
        (void)npiq_pattern_signal_set(p, t, &b);
    }
    if (gain2 > 0) {
        npiq_fx_signal f;
        memset(&f, 0, sizeof f);
        f.echo_time = 60u;
        f.echo_fb = NPIQ_FX_FB_MAX;
        f.echo_ret = NPIQ_FX_PCT_MAX;
        f.rev_decay = NPIQ_FX_PCT_MAX;
        f.rev_ret = NPIQ_FX_PCT_MAX;
        (void)npiq_pattern_fx_set(p, &f);
    }
}

static void start(int demo)
{
    if (demo == DEMO_WEAR)
        npiq_pattern_wear_demo(&P);
    else if (demo == DEMO_PUMP)
        npiq_pattern_pump_demo(&P);
    else {
        npiq_pattern_mix_demo(&P);
        loud(&P, demo == DEMO_LOUD ? NPIQ_SIGNAL_GAIN2_MAX : -40);   /* +6 dB each, or -20 dB each */
    }
    npiq_init_instrument(&E, SEED, NPIQ_DEMO_BEAT_BPM100, &P);
    npiq_fm_patch_select(&E, 4u);
    npiq_cloud_patch_select(&E, 1u);
    (void)npiq_engine_fx_attach(&E, fe, NPIQ_ECHO_LEN, fr_, NPIQ_REV_LEN);
    npiq_transport(&E, 1u);
}

/* block 0: random 1..1000; scope: 0 none, 1 attached and on, 2 attached and off */
static void render(int demo, int32_t *out, uint32_t frames, uint32_t block, int scope, npiq_scope *r)
{
    uint32_t done = 0;
    start(demo);
    if (scope) {
        T_CHECK(npiq_engine_scope_attach(&E, r) == 0u, "attached");
        npiq_engine_scope_on(&E, scope == 1);
    }
    while (done < frames) {
        uint32_t n = block ? block : 1u + rnd() % 1000u;
        if (n > frames - done)
            n = frames - done;
        npiq_render(&E, out + 2u * done, n, NPIQ_MASTER_UNITY);
        done += n;
    }
}

static void test_attach(void)
{
    start(DEMO_WEAR);
    T_CHECK(npiq_engine_scope_attach(&E, NULL) == 1u && E.scope == NULL, "NULL refused");
    T_CHECK(npiq_engine_scope_index(&E) == 0u, "index 0 with none attached");
    npiq_engine_scope_on(&E, 1u);                    /* no scope: nothing to turn on, nothing breaks */
    npiq_render(&E, outa, 256u, NPIQ_MASTER_UNITY);
    SC.on = 1u;
    SC.n = 99u;
    SC.ph = 3u;
    SC.clean[5] = 7;
    T_CHECK(npiq_engine_scope_attach(&E, &SC) == 0u && E.scope == &SC, "attached");
    T_CHECK(SC.on == 0u && SC.n == 0u && SC.ph == 0u && SC.clean[5] == 0, "attach zeroes it, off");
    T_CHECK(npiq_engine_scope_attach(&E, NULL) == 1u && E.scope == NULL, "NULL detaches");
}

static void test_identity(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 256u, 1000u, 0u };
    int demo;
    uint32_t bi;
    for (demo = DEMO_WEAR; demo <= DEMO_PUMP; demo++) {
        render(demo, outa, FRAMES, 256u, 0, &SC);
        for (bi = 0; bi < 6u; bi++) {
            render(demo, outb, FRAMES, blocks[bi], 1, &SC);
            T_CHECK(memcmp(outa, outb, sizeof outa) == 0, "demo %d block %u: the scope changes no sample", demo,
                    blocks[bi]);
            T_CHECK(npiq_engine_scope_index(&E) == (FRAMES + NPIQ_SCOPE_DECIM - 1u) / NPIQ_SCOPE_DECIM,
                    "demo %d block %u: one entry every %u frames (%u)", demo, blocks[bi], NPIQ_SCOPE_DECIM,
                    npiq_engine_scope_index(&E));
        }
    }
}

static void test_splits(void)
{
    static const uint32_t blocks[] = { 1u, 3u, 7u, 64u, 1000u, 0u };
    uint32_t bi, n0;
    render(DEMO_WEAR, outa, FRAMES - 5u, 256u, 1, &SB);
    n0 = npiq_engine_scope_index(&E);
    for (bi = 0; bi < 6u; bi++) {
        render(DEMO_WEAR, outa, FRAMES - 5u, blocks[bi], 1, &SC);
        T_CHECK(npiq_engine_scope_index(&E) == n0 && SC.ph == SB.ph &&
                memcmp((const void *)SC.clean, (const void *)SB.clean, sizeof SC.clean) == 0 &&
                memcmp((const void *)SC.worn, (const void *)SB.worn, sizeof SC.worn) == 0,
                "block %u: the ring and the index = block 256's", blocks[bi]);
    }
}

/* worn = the limiter's output: at unity MASTER the render's output is round(x x 8388607), so the entry for frame f
 * is (L + R) / 2 x 32768 / 8388607 within 1 */
static void test_worn_is_output(void)
{
    uint32_t n, i, bad = 0, nonzero = 0;
    render(DEMO_WEAR, outa, FRAMES, 0u, 1, &SC);
    n = npiq_engine_scope_index(&E);
    for (i = n - NPIQ_SCOPE_LEN; i < n; i++) {
        uint32_t f = i * NPIQ_SCOPE_DECIM;
        double want = ((double)outa[2u * f] + (double)outa[2u * f + 1u]) * 0.5 * 32768.0 / 8388607.0;
        double got = SC.worn[i & (NPIQ_SCOPE_LEN - 1u)];
        bad += got - want > 1.01 || want - got > 1.01;
        nonzero += got != 0.0;
    }
    T_CHECK(bad == 0u, "worn = the output at frames 0, %u, ... (%u entries off)", NPIQ_SCOPE_DECIM, bad);
    T_CHECK(nonzero > NPIQ_SCOPE_LEN / 2u, "the window has sound (%u entries)", nonzero);
}

static void test_clean_equals_worn(void)
{
    uint32_t i, diff = 0, nonzero = 0;
    render(DEMO_QUIET, outa, FRAMES, 0u, 1, &SC);
    for (i = 0; i < NPIQ_SCOPE_LEN; i++) {
        diff += SC.clean[i] != SC.worn[i];
        nonzero += SC.clean[i] != 0;
    }
    T_CHECK(diff == 0u, "WEAR 0, FX off, limiter idle: clean = worn (%u entries differ)", diff);
    T_CHECK(nonzero > NPIQ_SCOPE_LEN / 2u, "and not silent (%u)", nonzero);
}

static void test_saturation(void)
{
    uint32_t i, c, top = 0, min16 = 0;
    int16_t peak = 0;
    start(DEMO_LOUD);
    (void)npiq_engine_scope_attach(&E, &SC);
    npiq_engine_scope_on(&E, 1u);
    for (c = 0; c < FRAMES / 256u; c++) {   /* every chunk's 64 new clean entries */
        uint32_t n0 = npiq_engine_scope_index(&E);
        npiq_render(&E, outa, 256u, NPIQ_MASTER_UNITY);
        for (i = n0; i < npiq_engine_scope_index(&E); i++) {
            int16_t v = SC.clean[i & (NPIQ_SCOPE_LEN - 1u)];
            top += v == 32767 || v == -32767;
            min16 += v == -32768;
            if (v > peak)
                peak = v;
        }
    }
    T_CHECK(top > 0u && min16 == 0u, "the loud clean bus saturates at +-32767 (%u entries, peak %d), never wraps", top,
            peak);
}

static void test_index_and_off(void)
{
    uint32_t n;
    static npiq_scope snap;
    start(DEMO_WEAR);
    (void)npiq_engine_scope_attach(&E, &SC);
    npiq_engine_scope_on(&E, 1u);
    npiq_render(&E, outa, 256u, NPIQ_MASTER_UNITY);
    T_CHECK(npiq_engine_scope_index(&E) == 64u, "a 256-frame call: 64 entries (%u)", npiq_engine_scope_index(&E));
    npiq_render(&E, outa, 7u, NPIQ_MASTER_UNITY);   /* frames 256..262: 256, 260 */
    T_CHECK(npiq_engine_scope_index(&E) == 66u && SC.ph == 1u, "7 frames: 2 entries, next at offset 1");
    npiq_render(&E, outa, 1u, NPIQ_MASTER_UNITY);   /* frame 263: none */
    T_CHECK(npiq_engine_scope_index(&E) == 66u && SC.ph == 0u, "1 frame off the phase: none");
    npiq_engine_scope_on(&E, 0u);
    memcpy(&snap, (const void *)&SC, sizeof snap);
    n = npiq_engine_scope_index(&E);
    npiq_render(&E, outa, 1000u, NPIQ_MASTER_UNITY);
    T_CHECK(npiq_engine_scope_index(&E) == n && memcmp(&snap, (const void *)&SC, sizeof snap) == 0,
            "off: rings, index and phase untouched");
    render(DEMO_WEAR, outa, 4096u, 256u, 2, &SC);
    T_CHECK(npiq_engine_scope_index(&E) == 0u, "attached but never on: index 0");
}

int main(void)
{
    T_RUN(test_attach);
    T_RUN(test_identity);
    T_RUN(test_splits);
    T_RUN(test_worn_is_output);
    T_RUN(test_clean_equals_worn);
    T_RUN(test_saturation);
    T_RUN(test_index_and_off);
    return T_EXIT();
}
