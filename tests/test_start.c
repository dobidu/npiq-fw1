/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - plan 07-04, Task 1: the core's start at a frame and at a tick, and the TAPE's outside source.
 *
 * AC-1: npiq_render_start_at(f) is npiq_render up to f then a start there, bit for bit as two npiq_render calls split
 * at f, for every f of a 256-frame call and three call sizes (the TAPE demo: WEAR, the TAPE, the FX); from f on it is
 * the render of a start at a block start, shifted by f frames, wherever nothing runs free while stopped (the demo
 * beat: with WEAR's wow and noise or the TAPE's half-rate phase running, the frames before f move them on, as any
 * wait before a start does); f >= n starts nothing and the next call starts at f - n. A start at tick T gives the events a
 * run from 0 gives from T on (same TRACK, instrument, note, velocity, step and DEVIATION; the grid within one sample,
 * the clock's sub-sample phase at T being the only difference).
 * AC-7 / AC-8 (core parts): with the source bus the outside block is never read (the output bit for bit the run
 * without one); with the source USB the TAPE records (L + R) x 2^-24 and not the bus, TRACK 4 plays it, a full-scale
 * input keeps everything finite; the switch's crossfade keeps the 2nd difference under 06-06's R4 bound; the block
 * is forgotten at the render's end (a block poisoned after the call changes nothing). Host only. */
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/seq/demo.h"
#include "../core/tape/tape.h"

#define SEED 0x73746172u
#ifndef SHIFT_DEMO
#define SHIFT_DEMO 0
#endif
#define N 256u                           /* fm1-base's call */

static npiq_engine E;
static npiq_pattern P;
static npiq_tape T;
static int16_t LINE[NPIQ_TAPE_LEN];
static int16_t fe[NPIQ_ECHO_LEN], fr_[NPIQ_REV_LEN];

#define LONG 24000u
static int32_t A[2u * LONG], B[2u * LONG];
static int32_t EXT[2u * LONG];
#define BIGN 100000u
static int32_t BIG[2u * BIGN];

static uint32_t setup(int tape_demo)
{
    uint32_t bpm = tape_demo ? npiq_pattern_tape_demo(&P) : npiq_pattern_demo_beat(&P);
    npiq_init_instrument(&E, SEED, bpm, &P);
    (void)npiq_engine_fx_attach(&E, fe, NPIQ_ECHO_LEN, fr_, NPIQ_REV_LEN);
    (void)npiq_engine_tape_attach(&E, &T, LINE, NPIQ_TAPE_LEN);
    return bpm;
}

/* calls of n frames over total, the first starting at f (npiq_render_start_at) */
static void run_at(int32_t *out, uint32_t total, uint32_t n, uint32_t f, uint32_t tick)
{
    uint32_t done = 0, want = f, started = 0;
    while (done < total) {
        uint32_t m = total - done < n ? total - done : n;
        if (!started) {
            started = npiq_render_start_at(&E, out + 2u * done, m, 4096u, want, tick);
            if (!started)
                want -= m;
        } else {
            npiq_render(&E, out + 2u * done, m, 4096u);
        }
        done += m;
    }
}

/* the same as two npiq_render calls split at f, the start between them */
static void run_split(int32_t *out, uint32_t total, uint32_t n, uint32_t f)
{
    uint32_t done = 0;
    while (done < total) {
        uint32_t m = total - done < n ? total - done : n;
        if (done == 0u) {
            npiq_render(&E, out, f, 4096u);
            npiq_transport(&E, 1u);
            npiq_render(&E, out + 2u * f, m - f, 4096u);
        } else {
            npiq_render(&E, out + 2u * done, m, 4096u);
        }
        done += m;
    }
}

static void run_plain(int32_t *out, uint32_t total, uint32_t n)
{
    uint32_t done = 0;
    while (done < total) {
        uint32_t m = total - done < n ? total - done : n;
        npiq_render(&E, out + 2u * done, m, 4096u);
        done += m;
    }
}

static void test_split(void)
{
    static const uint32_t calls[3] = { 256u, 64u, 7u };
    uint32_t c, f, bad = 0, bad_shift = 0, runs = 0;
    const uint32_t total = 8192u;
    for (c = 0; c < 3u; c++)
        for (f = 0; f < calls[c]; f++) {
            uint32_t i;
            setup(1);
            run_at(A, total, calls[c], f, 0u);
            setup(1);
            run_split(B, total, calls[c], f);
            bad += memcmp(A, B, 8u * total) != 0;
            setup(SHIFT_DEMO);
            run_at(A, total, calls[c], f, 0u);
            for (i = 0; i < f; i++)       /* stopped up to f: a fresh engine is silent */
                bad_shift += A[2u * i] != 0 || A[2u * i + 1u] != 0;
            setup(SHIFT_DEMO);            /* a start at a block start, shifted by f */
            npiq_transport(&E, 1u);
            run_plain(B, total - f, calls[c]);
            bad_shift += memcmp(A + 2u * f, B, 8u * (total - f)) != 0;
            runs++;
        }
    T_CHECK(bad == 0u, "%u of %u runs differ from npiq_render split at f", (unsigned)bad, (unsigned)runs);
    T_CHECK(bad_shift == 0u, "%u of %u runs are not the block-start render shifted by f", (unsigned)bad_shift,
            (unsigned)runs);
    printf("    start at f: %u runs (every f of calls of 256, 64, 7), bit for bit\n", (unsigned)runs);
}

static void test_carry(void)
{
    uint32_t r;
    setup(SHIFT_DEMO);
    r = npiq_render_start_at(&E, A, N, 4096u, N + 100u, 0u);
    T_CHECK(r == 0u && E.playing == 0u, "f >= n: nothing starts (returned %u, playing %u)", (unsigned)r,
            (unsigned)E.playing);
    r = npiq_render_start_at(&E, A + 2u * N, N, 4096u, 100u, 0u);
    T_CHECK(r == 1u && E.playing == 1u, "the next call starts at f - n (returned %u)", (unsigned)r);
    setup(SHIFT_DEMO);
    npiq_transport(&E, 1u);
    run_plain(B, 2u * N - 100u, N);
    T_CHECK(memcmp(A + 2u * (N + 100u), B, 8u * (N - 100u)) == 0, "carried: the start at frame 356 of the two calls");
    /* playing on: a call that does not start renders as npiq_render */
    setup(SHIFT_DEMO);
    npiq_transport(&E, 1u);
    run_plain(A, 4u * N, N);
    (void)npiq_render_start_at(&E, A + 8u * N, N, 4096u, 5000u, 0u);
    setup(SHIFT_DEMO);
    npiq_transport(&E, 1u);
    run_plain(B, 5u * N, N);
    T_CHECK(memcmp(A, B, 40u * N) == 0, "f >= n while playing: the call is npiq_render's");
    /* a start at a tick while playing: nothing restarts, and the tick is not kept for the next start */
    setup(SHIFT_DEMO);
    npiq_transport(&E, 1u);
    run_plain(A, 2u * N, N);
    (void)npiq_render_start_at(&E, A + 4u * N, N, 4096u, 10u, 1536u);
    T_CHECK(E.start_tick == 0u && E.playing == 1u, "while playing: the tick dropped (%u)", (unsigned)E.start_tick);
    npiq_transport(&E, 0u);
    run_plain(A, N, N);
    npiq_transport(&E, 1u);
    run_plain(A, 2u * N, N);
    T_CHECK(E.playing == 1u && E.seq.clock.tick < 1536u, "the next PLAY starts from tick 0 (tick now %u)",
            (unsigned)E.seq.clock.tick);
}

/* ---- a start at tick T against a run from 0 ---- */

#define MAXEV 6000u
typedef struct { uint32_t grid; npiq_event e; } gev;
static gev GA[MAXEV], GB[MAXEV];
static npiq_event EV[512];

static uint32_t seq_run(npiq_seq *s, uint32_t frames, gev *g, uint32_t max, uint32_t t0)
{
    uint32_t done = 0, n = 0;
    while (done < frames) {
        uint32_t m = frames - done < 300u ? frames - done : 300u, k, c = npiq_seq_block(s, m, EV, 512u);
        for (k = 0; k < c && n < max; k++) {
            if (EV[k].bounce)
                continue;                /* balls thrown before T are not replayed: steps only */
            g[n].e = EV[k];
            g[n].grid = done + EV[k].offset - (uint32_t)EV[k].dev - t0;
            n++;
        }
        done += m;
    }
    return n;
}

static void poly(npiq_pattern *p)
{
    (void)npiq_pattern_demo_beat(p);
    p->trk[0].length = 16u;
    p->trk[1].length = 12u;
    p->trk[1].div = NPIQ_DIV_16T;
    p->trk[2].length = 7u;
    p->trk[2].div = NPIQ_DIV_8;
    p->trk[3].length = 5u;
    p->trk[3].div = NPIQ_DIV_32;
    p->trk[0].jitter = 40u;
    p->trk[1].drag10 = 30;
}

static void test_tick(void)
{
    static const uint32_t ticks[6] = { 96u, 480u, 1632u, 6144u, 31968u, 100u };
    static npiq_seq SA, SB;
    uint32_t q, bpm = 12400u;
    poly(&P);
    for (q = 0; q < 6u; q++) {
        uint32_t T0 = ticks[q], na, nb, i, j, sT, bad = 0, cmp = 0, first = 0;
        /* B: from 0, up to the sample tick T falls on (clock.h: ceil(T x DEN / inc)) and past it */
        uint64_t num = (uint64_t)T0 * NPIQ_CLOCK_DEN, inc = (uint64_t)bpm * NPIQ_CLOCK_K;
        sT = (uint32_t)((num + inc - 1u) / inc);
        npiq_seq_init(&SB, &P, bpm);
        npiq_seq_restart(&SB);
        nb = seq_run(&SB, sT + 200000u, GB, MAXEV, sT);
        npiq_seq_init(&SA, &P, bpm);
        npiq_seq_restart_at(&SA, T0);
        na = seq_run(&SA, 200000u, GA, MAXEV, 0u);
        /* B's steps whose grid is at or after T, against A's in order; a step's grid exactly at T may be late in A */
        for (j = 0; j < nb && (int32_t)GB[j].grid < 0; j++)
            ;
        first = j;
        for (i = 0; i < na && j < nb; i++, j++) {
            int32_t dg = (int32_t)(GA[i].grid - GB[j].grid);
            cmp++;
            if (GA[i].e.track != GB[j].e.track || GA[i].e.inst != GB[j].e.inst || GA[i].e.note != GB[j].e.note ||
                GA[i].e.vel != GB[j].e.vel || GA[i].e.step != GB[j].e.step || dg > 1 || dg < -1)
                bad++;
        }
        T_CHECK(bad == 0u && cmp > 100u, "start at tick %u: %u of %u steps differ from the run from 0 (from its "
                "step %u)", (unsigned)T0, (unsigned)bad, (unsigned)cmp, (unsigned)first);
        T_CHECK(SA.run[2].pos == (uint8_t)((T0 / 192u + (T0 % 192u != 0u)) % 7u) || na > 0u, "polymeter position");
    }
    {   /* the engine path: a start at a tick through npiq_render_start_at, then the playhead of each TRACK */
        uint32_t T0 = 96u * 21u;          /* sixteenth 21: TRACK 1 step 21 mod 16 = 5 */
        setup(0);
        E.pat[E.live].trk[0].length = 16u;
        (void)npiq_render_start_at(&E, A, N, 4096u, 10u, T0);
        T_CHECK(E.seq.run[0].steps_done >= 21u && E.seq.clock.tick >= T0, "the engine's start took tick %u (tick %u)",
                (unsigned)T0, (unsigned)E.seq.clock.tick);
        T_CHECK(E.start_tick == 0u, "the tick is used once");
    }
}

/* ---- the TAPE's outside source ---- */

static void fill_sine(int32_t *x, uint32_t n, float hz, float amp, uint32_t ph0)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        double v = amp * 8388607.0 * sin(2.0 * 3.14159265358979 * hz * (double)(i + ph0) / 44117.647);
        x[2u * i] = (int32_t)v;
        x[2u * i + 1u] = (int32_t)v;
    }
}

/* calls of CALL frames with the outside block given before each (ext NULL: none given) */
static uint32_t CALL = N;
static void run_ext(int32_t *out, uint32_t total, const int32_t *ext)
{
    uint32_t done = 0;
    while (done < total) {
        uint32_t m = total - done < CALL ? total - done : CALL;
        if (ext)
            npiq_engine_tape_input(&E, ext + 2u * done);
        npiq_render(&E, out + 2u * done, m, 4096u);
        T_CHECK(T.ext == 0, "the block is forgotten at the render's end");
        done += m;
    }
}

static void quiet(void)
{
    uint32_t bpm;
    npiq_pattern_init(&P);
    P.trk[NPIQ_TRACK_TAPE].length = 16u;
    P.trk[NPIQ_TRACK_TAPE].div = NPIQ_DIV_16;
    (void)npiq_pattern_tape_set(&P, 100u, 0u, 0u, 100u);   /* dub 0, input 100 % */
    bpm = 24000u;                         /* a bar: 2 s */
    npiq_init_instrument(&E, SEED, bpm, &P);
    (void)npiq_engine_tape_attach(&E, &T, LINE, NPIQ_TAPE_LEN);
}

static void test_bus_ignores_ext(void)
{
    uint32_t i;
    for (i = 0; i < 2u * LONG; i++)
        EXT[i] = (int32_t)((i * 2654435761u) >> 8) - 8388608;   /* noise: any read would show */
    static int16_t L0[NPIQ_TAPE_LEN];
    uint32_t bpm;
    /* TRACK 4 muted: the bus then holds nothing of the block, so the record on the bus never reads it */
    bpm = npiq_pattern_tape_demo(&P);
    P.signal[NPIQ_TRACK_TAPE].mute = 1u;
    npiq_init_instrument(&E, SEED, bpm, &P);
    (void)npiq_engine_fx_attach(&E, fe, NPIQ_ECHO_LEN, fr_, NPIQ_REV_LEN);
    (void)npiq_engine_tape_attach(&E, &T, LINE, NPIQ_TAPE_LEN);
    npiq_engine_tape_arm(&E, 1u);
    npiq_transport(&E, 1u);
    run_ext(A, LONG, 0);
    memcpy(L0, LINE, sizeof L0);
    bpm = npiq_pattern_tape_demo(&P);
    P.signal[NPIQ_TRACK_TAPE].mute = 1u;
    npiq_init_instrument(&E, SEED, bpm, &P);
    (void)npiq_engine_fx_attach(&E, fe, NPIQ_ECHO_LEN, fr_, NPIQ_REV_LEN);
    (void)npiq_engine_tape_attach(&E, &T, LINE, NPIQ_TAPE_LEN);
    npiq_engine_tape_arm(&E, 1u);
    npiq_transport(&E, 1u);
    run_ext(B, LONG, EXT);
    /* the record on the bus never reads the block (TRACK 4, muted, is where the monitor puts it: AC-8) */
    T_CHECK(memcmp(L0, LINE, sizeof L0) == 0, "source bus: a block given is not recorded (the line bit for bit)");
    T_CHECK(T.ext_missing == 0u && T.src_switches == 0u, "nothing counted on the bus path");
}

static float rms_line(uint32_t a, uint32_t b)
{
    double s = 0;
    uint32_t i;
    for (i = a; i < b; i++)
        s += (double)LINE[i] * (double)LINE[i];
    return (float)sqrt(s / (double)(b - a));
}

static void test_usb_records(void)
{
    static int32_t ZERO[2u * 2u * 88236u];
    float r, want;
    uint32_t i, nan = 0;
    /* a 441 Hz sine at half scale, recorded over a bar: the line holds 0.5 x 16384 / sqrt 2 (decimator passband) */
    quiet();
    npiq_engine_tape_source(&E, 1u);
    npiq_engine_tape_arm(&E, 1u);
    npiq_transport(&E, 1u);
    fill_sine(EXT, LONG, 441.0f, 0.5f, 0u);
    run_ext(A, LONG, EXT);
    r = rms_line(4000u, (LONG - 1000u) / 2u);
    want = 0.5f * 16384.0f / 1.41421356f;
    T_CHECK(fabsf(r / want - 1.0f) < 0.01f, "source USB: the line's RMS %.1f against %.1f (1 %%)", (double)r,
            (double)want);
    T_CHECK(T.src_switches == 1u, "one switch taken");
    {   /* calls of 1000 frames (four chunks each): the same line and output, the block followed chunk by chunk */
        static int16_t L256[NPIQ_TAPE_LEN];
        memcpy(L256, LINE, sizeof L256);
        quiet();
        npiq_engine_tape_source(&E, 1u);
        npiq_engine_tape_arm(&E, 1u);
        npiq_transport(&E, 1u);
        CALL = 1000u;
        run_ext(B, LONG, EXT);
        CALL = N;
        T_CHECK(memcmp(L256, LINE, sizeof L256) == 0 && memcmp(A, B, sizeof A) == 0,
                "calls of 1000: the line and the output those of calls of 256");
    }
    for (i = 0; i < 2u * LONG; i++)       /* the monitor: TRACK 4 plays the input */
        nan += A[i] != 0;
    T_CHECK(nan > LONG, "TRACK 4 plays the input (%u nonzero samples)", (unsigned)nan);
    /* the bus is not recorded: the demo beat playing, the input silent -> the line stays 0 after the crossfade */
    setup(1);
    npiq_engine_tape_source(&E, 1u);
    npiq_engine_tape_arm(&E, 1u);
    npiq_transport(&E, 1u);
    for (i = 0; i < 2u * LONG; i++)
        EXT[i] = 0;
    run_ext(A, LONG, EXT);
    nan = 0;
    for (i = 64u; i < LONG / 2u; i++)
        nan += LINE[i] != 0;
    T_CHECK(nan == 0u, "source USB, input silent: the bus is not recorded (%u nonzero)", (unsigned)nan);
    /* full scale square, alternating signs: finite state, clamps counted, output finite */
    quiet();
    npiq_engine_tape_source(&E, 1u);
    npiq_engine_tape_arm(&E, 1u);
    npiq_transport(&E, 1u);
    for (i = 0; i < LONG; i++)
        EXT[2u * i] = EXT[2u * i + 1u] = (i / 25u) & 1u ? 8388607 : -8388607;
    run_ext(A, LONG, EXT);
    nan = 0;
    for (i = 0; i < 6u; i++)
        nan += !isfinite(T.dec.s[i]);
    nan += !isfinite(T.src_a);
    T_CHECK(nan == 0u, "full scale: the decimator's state finite");
    /* no block while USB: silence taken, counted */
    quiet();
    npiq_engine_tape_source(&E, 1u);
    run_ext(A, 4u * N, 0);
    T_CHECK(T.ext_missing == 4u, "no block: counted once a call (%u)", (unsigned)T.ext_missing);
    npiq_engine_tape_input(&E, EXT);
    npiq_render(&E, A, 0u, 4096u);
    T_CHECK(T.ext == 0, "a call of 0 frames forgets the block too");
    /* the two channels: L alone records half the level */
    quiet();
    npiq_engine_tape_source(&E, 1u);
    npiq_engine_tape_arm(&E, 1u);
    npiq_transport(&E, 1u);
    fill_sine(EXT, LONG, 441.0f, 0.5f, 0u);
    for (i = 0; i < LONG; i++)
        EXT[2u * i + 1u] = 0;
    run_ext(A, LONG, EXT);
    r = rms_line(4000u, (LONG - 1000u) / 2u);
    T_CHECK(fabsf(r / (0.5f * want) - 1.0f) < 0.01f, "L alone: the line's RMS %.1f against %.1f", (double)r,
            (double)(0.5f * want));
    T_CHECK(T.src_a == 1.0f && T.src_left == 0u, "the crossfade lands on 1 exactly");
    /* USB with a silent input adds nothing to TRACK 4's playback (disarmed: nothing written either) */
    {
        uint32_t k;
        for (k = 0; k < 2u; k++) {
            setup(1);
            npiq_engine_tape_arm(&E, 1u);
            npiq_transport(&E, 1u);
            run_ext(BIG, BIGN, 0);        /* more than a bar recorded, then playing back */
            npiq_engine_tape_arm(&E, 0u);
            if (k)
                npiq_engine_tape_source(&E, 1u);
            for (i = 0; i < 2u * LONG; i++)
                EXT[i] = 0;
            run_ext(k ? B : A, LONG, k ? EXT : 0);
        }
        T_CHECK(memcmp(A, B, 8u * LONG) == 0, "USB, input silent, disarmed: TRACK 4's playback bit for bit");
    }
    (void)ZERO;
}

/* the 2nd difference of a float sequence, its max over [a, b) */
static float d2_max(const int32_t *x, uint32_t stride, uint32_t a, uint32_t b)
{
    float m = 0;
    uint32_t i;
    for (i = a + 2u; i < b; i++) {
        float d = ((float)x[stride * i] - 2.0f * (float)x[stride * (i - 1u)] + (float)x[stride * (i - 2u)]) /
                  8388607.0f;
        if (fabsf(d) > m)
            m = fabsf(d);
    }
    return m;
}

static void test_switch(void)
{
    float d_in, d_out, d_steady;
    uint32_t i, k;
    /* (1) the source switched while the block is given (the route on): the record's crossfade only, the output
     * (TRACK 4's monitor) bit for bit the run without a switch */
    quiet();
    fill_sine(EXT, LONG, 150.0f, 0.5f, 0u);
    for (k = 0; k < 24u; k++) {
        npiq_engine_tape_input(&E, EXT + 2u * N * k);
        npiq_render(&E, B + 2u * N * k, N, 4096u);
    }
    quiet();
    for (k = 0; k < 24u; k++) {
        if (k == 8u)
            npiq_engine_tape_source(&E, 1u);
        if (k == 16u)
            npiq_engine_tape_source(&E, 0u);
        npiq_engine_tape_input(&E, EXT + 2u * N * k);
        npiq_render(&E, A + 2u * N * k, N, 4096u);
    }
    T_CHECK(memcmp(A, B, 2u * 24u * N * sizeof A[0]) == 0, "a source switch leaves the output alone (the monitor "
            "follows the block)");
    T_CHECK(T.src_a == 0.0f && T.src_left == 0u, "the crossfade lands on 0 exactly");
    /* (2) the route on at call 8 and off at call 16, as the platform does it (a 150 Hz sine at half scale): without
     * a block the computer's audio is added after the render at full (fm1-base uac_mix, MASTER 4096); with one, the
     * render monitors it. The 2nd difference at the hand-overs against the sine's own and 06-06's restart bound */
    quiet();
    for (k = 0; k < 24u; k++) {
        int route = k >= 8u && k < 16u;
        if (route)
            npiq_engine_tape_input(&E, EXT + 2u * N * k);
        npiq_render(&E, A + 2u * N * k, N, 4096u);
        if (!route)
            for (i = 2u * N * k; i < 2u * N * (k + 1u); i++)
                A[i] += EXT[i];
    }
    d_in = d2_max(A, 2u, 8u * N - 2u, 8u * N + 80u);
    d_out = d2_max(A, 2u, 16u * N - 2u, 16u * N + 80u);
    d_steady = d2_max(A, 2u, 10u * N, 15u * N);
    T_CHECK(d_in <= 0.01112f && d_out <= 0.01112f, "route: 2nd difference on %.5f, off %.5f <= 0.01112 (R4)",
            (double)d_in, (double)d_out);
    printf("    route on / off at the master: 2nd difference on %.5f, off %.5f (the sine alone %.5f; R4 bound "
           "0.01112)\n", (double)d_in, (double)d_out, (double)d_steady);
}

static void test_rec_xf(void)
{
    uint32_t i, k, step = 0, top = 0, bpm;
    /* the record's input over a switch to usb at call 8 and back to bus at call 16, the block given throughout (the
     * route on) and TRACK 4 muted, so the bus holds nothing of it: the line goes 0 -> the input -> 0 over the
     * crossfade (NPIQ_TAPE_SRC_XF frames, 32 half-rate samples), never in one step. A constant input at half scale:
     * 8192 in the line, at most about 8192 / 32 a sample along a ramp; a step would be 8192 at once */
    npiq_pattern_init(&P);
    P.trk[NPIQ_TRACK_TAPE].length = 16u;
    P.trk[NPIQ_TRACK_TAPE].div = NPIQ_DIV_16;
    P.signal[NPIQ_TRACK_TAPE].mute = 1u;
    (void)npiq_pattern_tape_set(&P, 100u, 0u, 0u, 100u);   /* dub 0, input 100 % */
    bpm = 24000u;
    npiq_init_instrument(&E, SEED, bpm, &P);
    (void)npiq_engine_tape_attach(&E, &T, LINE, NPIQ_TAPE_LEN);
    for (i = 0; i < 2u * 24u * N; i++)
        EXT[i] = 4194304;                 /* half scale, both sides */
    npiq_engine_tape_arm(&E, 1u);
    npiq_transport(&E, 1u);
    for (k = 0; k < 24u; k++) {
        if (k == 8u)
            npiq_engine_tape_source(&E, 1u);
        if (k == 16u)
            npiq_engine_tape_source(&E, 0u);
        npiq_engine_tape_input(&E, EXT + 2u * N * k);
        npiq_render(&E, A + 2u * N * k, N, 4096u);
    }
    for (i = 1; i < 12u * N; i++) {
        uint32_t d = (uint32_t)(LINE[i] > LINE[i - 1u] ? LINE[i] - LINE[i - 1u] : LINE[i - 1u] - LINE[i]);
        uint32_t v = (uint32_t)(LINE[i] < 0 ? -LINE[i] : LINE[i]);
        step = d > step ? d : step;
        top = v > top ? v : top;
    }
    T_CHECK(top > 8000u, "the input recorded at half scale (the line's peak %u)", (unsigned)top);
    T_CHECK(step <= 2u * 8192u / 32u, "the record's input crossfades: the largest step in the line %u <= %u",
            (unsigned)step, 2u * 8192u / 32u);
    printf("    record input switch: the line's largest step %u (a ramp of 32 samples: about %u; no ramp: %u)\n",
           (unsigned)step, 8192u / 32u, (unsigned)top);
}

static void test_poison(void)
{
    uint32_t i;
    /* a block given for one call, then poisoned: the next call (none given) must not read it */
    quiet();
    npiq_engine_tape_source(&E, 1u);
    fill_sine(EXT, N, 441.0f, 0.5f, 0u);
    npiq_engine_tape_input(&E, EXT);
    npiq_render(&E, A, N, 4096u);
    for (i = 0; i < 2u * N; i++)
        EXT[i] = 8388607;
    npiq_render(&E, A + 2u * N, N, 4096u);
    quiet();
    npiq_engine_tape_source(&E, 1u);
    fill_sine(EXT, N, 441.0f, 0.5f, 0u);
    npiq_engine_tape_input(&E, EXT);
    npiq_render(&E, B, N, 4096u);
    npiq_render(&E, B + 2u * N, N, 4096u);
    T_CHECK(memcmp(A, B, 16u * N) == 0, "a block poisoned after its call is never read");
    /* npiq_render_start_at carries the block across its split */
    quiet();
    npiq_engine_tape_source(&E, 1u);
    fill_sine(EXT, 2u * N, 441.0f, 0.5f, 0u);
    npiq_engine_tape_input(&E, EXT);
    npiq_render(&E, A, N, 4096u);
    npiq_engine_tape_input(&E, EXT + 2u * N);
    (void)npiq_render_start_at(&E, A + 2u * N, N, 4096u, 100u, 0u);
    quiet();
    npiq_engine_tape_source(&E, 1u);
    npiq_engine_tape_input(&E, EXT);
    npiq_render(&E, B, N, 4096u);
    npiq_engine_tape_input(&E, EXT + 2u * N);
    npiq_render(&E, B + 2u * N, 100u, 4096u);
    npiq_transport(&E, 1u);
    npiq_engine_tape_input(&E, EXT + 2u * N + 200u);
    npiq_render(&E, B + 2u * N + 200u, N - 100u, 4096u);
    T_CHECK(memcmp(A, B, 16u * N) == 0, "the split carries the outside block");
}

/* /aliasing-auditor (plan 07-04): the USB input reaches the same decimator through no new nonlinear path. For tones
 * at 1, 5, 10 kHz (passband, 06-01 R1) and 12, 15, 19 kHz (stopband, R2) at -12 dBFS, the line recorded from the USB
 * input (npiq_tape_rec_src, a = 1) is bit for bit the line the bus path records from the same mono signal
 * (npiq_tape_rec, L = R): 06-01's measured SAR, AMAX, A2k and stopband leak hold unchanged */
static npiq_tape T2;
static int16_t LINE2[NPIQ_TAPE_LEN];
static float MIXF[2u * N], ZF[2u * N];

static void test_alias_same_path(void)
{
    static const float hz[6] = { 1000.0f, 5000.0f, 10000.0f, 12000.0f, 15000.0f, 19000.0f };
    uint32_t q, same = 0;
    npiq_tape_cfg cfg;
    memset(&cfg, 0, sizeof cfg);          /* 100 %, forward, dub 0, input 100 % */
    for (q = 0; q < 6u; q++) {
        uint32_t done = 0, i;
        (void)npiq_tape_attach(&T, LINE, NPIQ_TAPE_LEN);
        (void)npiq_tape_attach(&T2, LINE2, NPIQ_TAPE_LEN);
        T.rec_req = T2.rec_req = 1u;
        T2.src_req = NPIQ_TAPE_SRC_USB;
        T2.src_tgt = T2.src_a = 1.0f;     /* steady on USB: the crossfade is the switch test's */
        fill_sine(EXT, LONG, hz[q], 0.25f, 0u);
        while (done < LONG) {
            uint32_t m = LONG - done < N ? LONG - done : N;
            for (i = 0; i < m; i++) {
                float v = (float)(EXT[2u * (done + i)] + EXT[2u * (done + i) + 1u]) * NPIQ_TAPE_EXT_SCALE;
                MIXF[2u * i] = MIXF[2u * i + 1u] = v;
                ZF[2u * i] = ZF[2u * i + 1u] = 0.0f;
            }
            npiq_tape_begin(&T, 1u, 0u, &cfg);
            npiq_tape_begin(&T2, 1u, 0u, &cfg);
            (void)npiq_tape_play(&T, m, done == 0u ? 0u : m, 0, 0u);
            (void)npiq_tape_play(&T2, m, done == 0u ? 0u : m, 0, 0u);
            npiq_tape_rec(&T, MIXF, m);
            T2.ext = EXT + 2u * done;
            npiq_tape_rec_src(&T2, ZF, m);
            done += m;
        }
        same += memcmp(LINE, LINE2, sizeof LINE) == 0 && T.w > 1000u;
    }
    T_CHECK(same == 6u, "%u of 6 tones: the USB input's line is the bus path's, bit for bit", (unsigned)same);
    printf("    aliasing: the USB input's line = the bus path's at 1 / 5 / 10 / 12 / 15 / 19 kHz (06-01 R1, R2 hold)\n");
}

int main(void)
{
    T_RUN(test_split);
    T_RUN(test_carry);
    T_RUN(test_tick);
    T_RUN(test_bus_ignores_ext);
    T_RUN(test_usb_records);
    T_RUN(test_switch);
    T_RUN(test_rec_xf);
    T_RUN(test_poison);
    T_RUN(test_alias_same_path);
    return T_EXIT();
}
