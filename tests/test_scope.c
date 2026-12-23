/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the SIGNAL screen's scope tap (plan 05-05 AC-1): attach errors; the sound bit for bit the same with the
 * scope attached and on as without it (the WEAR and PUMP demos, every block size); the ring and the index the same
 * under every split; the worn half = the limiter's output (checked against the render's own output at unity MASTER);
 * plan 05-07 D2: each entry is the frame of its group of NPIQ_SCOPE_DECIM with the largest |worn - clean|, never less
 * than the 05-05 point sample (the group's first frame); clean = worn when WEAR, the FX and the limiter do nothing;
 * saturation; the index per chunk; off = untouched. Host only. */
#include <math.h>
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

static int wear_off;                     /* start(): the WEAR demo with every stage following a macro of 0 */

static void start(int demo)
{
    if (demo == DEMO_WEAR) {
        npiq_pattern_wear_demo(&P);
        if (wear_off) {
            npiq_master_signal m = P.master;
            uint32_t k;
            m.wear = 0;
            for (k = 0; k < NPIQ_WEAR_STAGES; k++)
                m.stage[k] = (uint8_t)NPIQ_WEAR_FOLLOW;
            (void)npiq_pattern_master_set(&P, &m);
        }
    }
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

/* frame by frame (1-frame calls): each frame's clean value from the scratch, the output, and each group's first
 * frame (the 05-05 point sample) from the group in progress when k = 1 */
#define F1 40000u
static int16_t cl1[F1], pc1[F1 / NPIQ_SCOPE_DECIM], pw1[F1 / NPIQ_SCOPE_DECIM];

static void frames1(int demo, int32_t *out)
{
    uint32_t f;
    start(demo);
    (void)npiq_engine_scope_attach(&E, &SC);
    npiq_engine_scope_on(&E, 1u);
    for (f = 0; f < F1; f++) {
        npiq_render(&E, out + 2u * f, 1u, NPIQ_MASTER_UNITY);
        cl1[f] = SC.scratch[0];
        if (SC.k == 1u) {
            pc1[f / NPIQ_SCOPE_DECIM] = SC.bc;
            pw1[f / NPIQ_SCOPE_DECIM] = SC.bw;
        }
    }
}

/* the frame's worn value from the output: at unity MASTER the render's output is round(x x 8388607), so the mono
 * int16 is (L + R) / 2 x 32768 / 8388607 within 1 */
static double worn_of(const int32_t *out, uint32_t f)
{
    return ((double)out[2u * f] + (double)out[2u * f + 1u]) * 0.5 * 32768.0 / 8388607.0;
}

/* the last ring's entries against the frames: the pair comes from one frame of its group (clean exactly, worn within
 * 1 of the output); its |worn - clean| is the group's largest (within the 1 of the output's rounding) and never below
 * the point sample's, exactly */
static void check_entries(const char *what, const int32_t *out, uint32_t *nonzero)
{
    uint32_t n = npiq_engine_scope_index(&E), i, bad_pair = 0, bad_peak = 0, below = 0, j;
    T_CHECK(n == F1 / NPIQ_SCOPE_DECIM, "%s: one entry a group of %u (%u)", what, NPIQ_SCOPE_DECIM, n);
    *nonzero = 0;
    for (i = n - NPIQ_SCOPE_LEN; i < n; i++) {
        int32_t c = SC.clean[i & (NPIQ_SCOPE_LEN - 1u)], w = SC.worn[i & (NPIQ_SCOPE_LEN - 1u)];
        int32_t r = w > c ? w - c : c - w, rp = pw1[i] > pc1[i] ? pw1[i] - pc1[i] : pc1[i] - pw1[i];
        double most = 0.0;
        int found = 0;
        for (j = 0; j < NPIQ_SCOPE_DECIM; j++) {
            uint32_t f = i * NPIQ_SCOPE_DECIM + j;
            double wf = worn_of(out, f), rf = fabs(wf - (double)cl1[f]);
            found |= cl1[f] == c && fabs(wf - (double)w) <= 1.01;
            most = rf > most ? rf : most;
        }
        bad_pair += !found;
        bad_peak += (double)r < most - 1.01;
        below += r < rp;
        *nonzero += w != 0;
    }
    T_CHECK(bad_pair == 0u, "%s: every pair from one frame of its group (%u off)", what, bad_pair);
    T_CHECK(bad_peak == 0u, "%s: every entry the group's largest |worn - clean| (%u off)", what, bad_peak);
    T_CHECK(below == 0u, "%s: never below the 05-05 point sample (%u below)", what, below);
}

/* worn = the limiter's output, at the group's peak frame */
static void test_worn_is_output(void)
{
    uint32_t nonzero;
    frames1(DEMO_WEAR, outa);
    check_entries("WEAR demo", outa, &nonzero);
    T_CHECK(nonzero > NPIQ_SCOPE_LEN / 2u, "the window has sound (%u entries)", nonzero);
}

/* the clean tap is before WEAR: every frame's clean value is the same with WEAR off, the output is not */
static void test_clean_before_wear(void)
{
    static int16_t c0[F1];
    uint32_t i, cd = 0, wd = 0, nonzero = 0;
    frames1(DEMO_WEAR, outa);
    memcpy(c0, cl1, sizeof c0);
    wear_off = 1;
    frames1(DEMO_WEAR, outb);
    wear_off = 0;
    for (i = 0; i < F1; i++) {
        cd += c0[i] != cl1[i];
        wd += outa[2u * i] != outb[2u * i];
        nonzero += c0[i] != 0;
    }
    T_CHECK(cd == 0u && nonzero > F1 / 2u, "clean is before WEAR: %u frames differ with WEAR off (%u sound)", cd,
            nonzero);
    T_CHECK(wd > F1 / 4u, "worn is after it: %u frames differ", wd);
}

/* worn is after the limiter: on the loud mix (the limiter at work) it is still the output */
static void test_worn_after_limiter(void)
{
    uint32_t nonzero, i, big = 0;
    frames1(DEMO_LOUD, outa);
    check_entries("loud", outa, &nonzero);
    for (i = 0; i < F1; i++)
        big += cl1[i] > 32000 || cl1[i] < -32000;
    T_CHECK(big > 0u, "loud: clean past 32000 (%u frames) while worn is the limited output", big);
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

/* a tie goes to the earliest frame: with clean = worn every residual is 0, so every entry is its group's first frame,
 * the 05-05 point sample */
static void test_tie_earliest(void)
{
    uint32_t n, i, off = 0, moving = 0;
    frames1(DEMO_QUIET, outa);
    n = npiq_engine_scope_index(&E);
    for (i = n - NPIQ_SCOPE_LEN; i < n; i++) {
        off += SC.clean[i & (NPIQ_SCOPE_LEN - 1u)] != pc1[i];
        moving += cl1[i * NPIQ_SCOPE_DECIM] != cl1[i * NPIQ_SCOPE_DECIM + 1u];
    }
    T_CHECK(off == 0u, "residual 0: every entry its group's first frame (%u off)", off);
    T_CHECK(moving > NPIQ_SCOPE_LEN / 2u, "and the frames within a group differ (%u groups)", moving);
}

static void test_saturation(void)
{
    uint32_t i, c, top = 0, bot = 0, min16 = 0;
    int16_t peak = 0;
    start(DEMO_LOUD);
    (void)npiq_engine_scope_attach(&E, &SC);
    npiq_engine_scope_on(&E, 1u);
    for (c = 0; c < FRAMES / 256u; c++) {   /* every chunk's 64 new clean entries */
        uint32_t n0 = npiq_engine_scope_index(&E);
        npiq_render(&E, outa, 256u, NPIQ_MASTER_UNITY);
        for (i = n0; i < npiq_engine_scope_index(&E); i++) {
            int16_t v = SC.clean[i & (NPIQ_SCOPE_LEN - 1u)];
            top += v == 32767;
            bot += v == -32767;
            min16 += v == -32768;
            if (v > peak)
                peak = v;
        }
    }
    T_CHECK(top > 0u && bot > 0u && min16 == 0u, "the loud clean bus saturates at +32767 (%u entries, peak %d) and "
            "-32767 (%u), never wraps", top, peak, bot);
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
    npiq_render(&E, outa, 7u, NPIQ_MASTER_UNITY);   /* frames 256..262: the group 256..259 done, 260.. open */
    T_CHECK(npiq_engine_scope_index(&E) == 65u && SC.ph == 1u && SC.k == 3u,
            "7 frames: 1 entry, a group open with 3 frames, the next starts at offset 1");
    npiq_render(&E, outa, 1u, NPIQ_MASTER_UNITY);   /* frame 263: the open group's 4th */
    T_CHECK(npiq_engine_scope_index(&E) == 66u && SC.ph == 0u && SC.k == 0u, "1 frame closes it: 66 entries");
    npiq_render(&E, outa, 2u, NPIQ_MASTER_UNITY);   /* a group left open, then the scope off and on: dropped */
    npiq_engine_scope_on(&E, 0u);
    npiq_engine_scope_on(&E, 1u);
    T_CHECK(SC.k == 0u && SC.ph == 0u, "turning on drops a group left open from before");
    npiq_engine_scope_on(&E, 1u);
    T_CHECK(npiq_engine_scope_index(&E) == 66u, "on while on: nothing changes");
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
    T_RUN(test_clean_before_wear);
    T_RUN(test_worn_after_limiter);
    T_RUN(test_clean_equals_worn);
    T_RUN(test_tie_earliest);
    T_RUN(test_saturation);
    T_RUN(test_index_and_off);
    return T_EXIT();
}
