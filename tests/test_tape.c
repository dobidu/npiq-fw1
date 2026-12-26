/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the TAPE (plan 06-01, docs/TAPE.md): attach, the first pass, overdub, the clamp, punch out, the read
 * head's lead D (measured), glide, the seam and restart crossfades, reverse, block-split independence while
 * recording, erase, no stale read after a cut first pass, empty = bit for bit, NaN at the tap, panic, the loop clock
 * from TRACK 4 (the sequencer's word) and a tempo change.
 *
 * Two harnesses. The unit one drives core/tape alone: a call per chunk, the loop starts given, the master made of an
 * external signal plus (fb) the TAPE's own playback at unity (the mix bus at its defaults, WEAR off). The engine one
 * plays the demo beat with the TAPE attached. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/seq/demo.h"
#include "../core/budget.h"

#define FS 44117.647f
#define NMAX 3000000u
#define GUARD 64u

static int16_t LINE[NPIQ_TAPE_LEN + GUARD];
static int16_t SNAP[NPIQ_TAPE_LEN];
static npiq_tape T, T2;
static float OUT[NMAX], OUT2[NMAX];
static npiq_engine E, E2;
static npiq_pattern P;
static int16_t fe[NPIQ_ECHO_LEN], fr_[NPIQ_REV_LEN], fe2[NPIQ_ECHO_LEN], fr2[NPIQ_REV_LEN];
static int16_t LINE2[NPIQ_TAPE_LEN];
static int32_t LR[2u * NMAX / 4u], LR2[2u * NMAX / 4u];

static uint32_t rng_s = 4242u;
static uint32_t rnd(void)
{
    rng_s = rng_s * 1664525u + 1013904223u;
    return rng_s >> 8;
}

/* ---- the unit harness ---- */

enum { X_ZERO, X_SINE, X_CONST, X_CLICK, X_SAW, X_NAN, X_TWO };
static int xk;
static float xa, xf;                      /* amplitude, frequency (Hz) or the click period (frames) */
static uint32_t xper;
static float xfa;                         /* X_TWO: xfa before frame xsw, xf from it (plan 06-06) */
static uint32_t xsw;

static float ext(uint32_t f)
{
    switch (xk) {
    case X_SINE: return xa * sinf(6.2831853f * xf * (float)f / FS);
    case X_CONST: return xa;
    case X_CLICK: return f % xper == 7u ? xa : 0.0f;
    case X_SAW: return xa * (-1.0f + 2.0f * (float)(f % xper) / (float)xper);
    case X_NAN: return (f % 97u == 3u) ? NAN : (f % 89u == 5u ? INFINITY : xa);
    case X_TWO: return xa * sinf(6.2831853f * (f < xsw ? xfa : xf) * (float)f / FS);
    default: return 0.0f;
    }
}

static npiq_tape_cfg cfg(uint32_t speed, uint32_t rev, uint32_t dub, uint32_t in)
{
    npiq_pattern_init(&P);
    (void)npiq_pattern_tape_set(&P, speed, rev, dub, in);
    return P.trk[NPIQ_TRACK_TAPE].slot.tape;
}

static uint32_t ufr;                      /* the harness's frame count (= the TAPE's since attach) */
static uint32_t upanic;                   /* 1: npiq_tape_begin sees a panic (plan 06-06) */
/* TRACK 4 events for the unit harness (plan 06-02): at absolute frames, in order; others' events mixed in */
#define SCH_MAX 4096u
static uint32_t sch_f[SCH_MAX], sch_n, sch_i;
static uint8_t sch_note[SCH_MAX], sch_vel[SCH_MAX], sch_trk[SCH_MAX];
static void sch_add(uint32_t f, uint32_t note, uint32_t vel)
{
    sch_f[sch_n] = f;
    sch_note[sch_n] = (uint8_t)note;
    sch_vel[sch_n] = (uint8_t)vel;
    sch_trk[sch_n] = (uint8_t)NPIQ_TRACK_TAPE;
    sch_n++;
}
/* the chunk [a, a + m)'s events into ev, offsets in the chunk; returns their count */
static uint32_t sch_chunk(uint32_t a, uint32_t m, npiq_event *ev)
{
    uint32_t n = 0;
    while (sch_i < sch_n && sch_f[sch_i] < a)
        sch_i++;
    while (sch_i < sch_n && sch_f[sch_i] < a + m && n < 64u) {
        npiq_event *e = &ev[n++];
        memset(e, 0, sizeof *e);
        e->offset = sch_f[sch_i] - a;
        e->track = sch_trk[sch_i];
        e->note = sch_note[sch_i];
        e->vel = sch_vel[sch_i];
        sch_i++;
    }
    return n;
}
static uint32_t lper, lph;                /* loop starts every lper frames from lph (lper 0: none) */

static uint32_t loop_in(uint32_t a, uint32_t m)
{
    uint32_t L;
    if (!lper)
        return NPIQ_SEQ_NO_LOOP;
    L = a <= lph ? lph : lph + ((a - lph + lper - 1u) / lper) * lper;
    return L - a < m ? L - a : NPIQ_SEQ_NO_LOOP;
}

/* n frames in calls of `block` (0: random 1..700), chunks of at most 256: begin at each call, play, the master, rec */
static void urun(npiq_tape *t, uint32_t n, uint32_t block, const npiq_tape_cfg *c, uint32_t playing, int fb,
                 float *out, uint32_t *silent_chunks)
{
    static float mix[2u * NPIQ_TAPE_CHUNK];
    uint32_t done = 0;
    while (done < n) {
        uint32_t call = block ? block : 1u + rnd() % 700u;
        if (call > n - done)
            call = n - done;
        npiq_tape_begin(t, playing, upanic, c);
        while (call > 0u) {
            npiq_event ev[64];
            uint32_t m = call < NPIQ_TAPE_CHUNK ? call : NPIQ_TAPE_CHUNK, i, ne = sch_chunk(ufr, m, ev);
            uint32_t got = npiq_tape_play(t, m, loop_in(ufr, m), ev, ne);
            if (!got && silent_chunks)
                (*silent_chunks)++;
            for (i = 0; i < m; i++) {
                float y = got ? t->out[i] : 0.0f, x = ext(ufr + i) + (fb ? y : 0.0f);
                mix[2u * i] = mix[2u * i + 1u] = x;
                if (out)
                    out[done + i] = y;
            }
            npiq_tape_rec(t, mix, m);
            ufr += m;
            done += m;
            call -= m;
        }
    }
}

static void uattach(npiq_tape *t, int16_t *line)
{
    T_CHECK(npiq_tape_attach(t, line, NPIQ_TAPE_LEN) == 1u, "attached");
    ufr = 0;
    sch_n = sch_i = 0;
}

/* the reference decimator over the master (the same converter, run alongside on the same frames) */
static npiq_hb_dec RD;
static float rdec(uint32_t f, float x)
{
    if (!(x == x))
        x = 0.0f;
    x = x > 4.0f ? 4.0f : (x < -4.0f ? -4.0f : x);
    if (f & 1u) {
        RD.s[NPIQ_HB_ODD] = x;
        return 0.0f;
    }
    return npiq_hb_down(&RD, x);
}

/* ---- tests ---- */

static void test_attach(void)
{
    uint32_t i;
    for (i = 0; i < NPIQ_TAPE_LEN; i++)
        LINE[i] = 0x5555;
    T_CHECK(npiq_tape_attach(NULL, LINE, NPIQ_TAPE_LEN) == 0u, "NULL state refused");
    T_CHECK(npiq_tape_attach(&T, NULL, NPIQ_TAPE_LEN) == 0u && T.line == NULL, "NULL line: off");
    T_CHECK(npiq_tape_attach(&T, LINE, NPIQ_TAPE_LEN - 1u) == 0u && T.line == NULL, "short line: off");
    T_CHECK(LINE[0] == 0x5555, "a refused line is not touched");
    T_CHECK(npiq_tape_play(&T, 64u, 0u, 0, 0u) == 0u, "off: silent");
    for (i = 0; i < GUARD; i++)
        LINE[NPIQ_TAPE_LEN + i] = 0x1234;
    T_CHECK(npiq_tape_attach(&T, LINE, NPIQ_TAPE_LEN) == 1u && T.line == LINE && T.len == 0u, "attached, empty");
    for (i = 0; i < NPIQ_TAPE_LEN && LINE[i] == 0; i++)
        ;
    T_CHECK(i == NPIQ_TAPE_LEN, "the line zeroed at attach");
    npiq_init_instrument(&E, 1u, NPIQ_DEMO_BEAT_BPM100, NULL);
    T_CHECK(npiq_engine_tape_attach(&E, NULL, LINE, NPIQ_TAPE_LEN) == 0u && E.tape == NULL, "engine: NULL state");
    T_CHECK(npiq_engine_tape_attach(&E, &T, NULL, NPIQ_TAPE_LEN) == 0u && E.tape == NULL, "engine: NULL line");
    T_CHECK(npiq_engine_tape_attach(&E, &T, LINE, 100u) == 0u && E.tape == NULL, "engine: short line");
    T_CHECK(npiq_engine_tape_attach(&E, &T, LINE, NPIQ_TAPE_LEN) == 1u && E.tape == &T, "engine: attached");
    T_CHECK(NPIQ_TAPE_LEN * 2u == NPIQ_RAM_TAPE, "the line is NPIQ_RAM_TAPE");
    printf("    sizeof(npiq_tape) %u B (the app's), the line %u B\n", (unsigned)sizeof(npiq_tape),
           (unsigned)(NPIQ_TAPE_LEN * 2u));
}

static void test_settings(void)
{
    npiq_pattern Q;
    npiq_track_pitch b;
    npiq_tape_cfg z;
    memset(&Q, 0, sizeof Q);
    memset(&b, 0, sizeof b);
    T_CHECK(npiq_pattern_pitch_set(&Q, NPIQ_TRACK_TAPE, &b) == -1, "pitch_set refuses TRACK 4 (the TAPE's slot)");
    T_CHECK(npiq_pattern_pitch_set(&Q, 1u, &b) >= 0, "and takes the FM");
    T_CHECK(npiq_pattern_tape_set(&Q, 10u, 3u, 150u, 101u) == 4, "four clamps");
    z = Q.trk[NPIQ_TRACK_TAPE].slot.tape;
    T_CHECK(z.speed == -75 && z.rev == 1u && z.dub == 100u && z.input_off == 0u, "clamped to 25 %%, rev, 100, 100");
    T_CHECK(npiq_pattern_tape_set(&Q, 100u, 0u, 0u, 100u) == 0, "the defaults");
    z = Q.trk[NPIQ_TRACK_TAPE].slot.tape;
    T_CHECK(z.speed == 0 && z.rev == 0u && z.dub == 0u && z.input_off == 0u, "the defaults are zeros");
    memset(&z, 0, sizeof z);               /* a zeroed block: 100 %, forward, dub 0, input 100 % */
    uattach(&T, LINE);
    npiq_tape_begin(&T, 1u, 0u, &z);
    T_CHECK(T.s_tgt == 1.0f && T.dub_tgt == 0.0f && T.inp_tgt == 1.0f, "zeroed: 100 %% fwd, dub 0, input 100 %%");
    T_CHECK(sizeof(npiq_track_cfg) == 612u, "npiq_track_cfg's size unchanged by the union");
    T_CHECK(npiq_pattern_tape_set(&Q, 250u, 0u, 0u, 100u) == 1 && Q.trk[NPIQ_TRACK_TAPE].slot.tape.speed == 100,
            "the setter: 250 %% clamped to 200 %%");
    z.speed = 127;                         /* a raw block past the range: begin holds 25..200 % too */
    npiq_tape_begin(&T, 1u, 0u, &z);
    T_CHECK(T.s_tgt == 2.0f, "begin: +127 held at 200 %% (%g)", (double)T.s_tgt);
    z.speed = -100;
    z.rev = 1u;
    npiq_tape_begin(&T, 1u, 0u, &z);
    T_CHECK(T.s_tgt == -0.25f, "begin: 0 %% held at 25 %%, reversed (%g)", (double)T.s_tgt);
}

/* a pass shorter than NPIQ_TAPE_MIN_LEN is no loop; a pass that fills the line ends there */
static void test_pass_limits(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u);
    uattach(&T, LINE);
    xk = X_SINE; xa = 0.3f; xf = 300.0f;
    lper = 2u * NPIQ_TAPE_MIN_LEN - 24u; lph = 0u;   /* 500 half-rate samples a loop */
    T.rec_req = 1u;
    urun(&T, 10u * lper + 10u, 256u, &c, 1u, 0, NULL, NULL);
    T_CHECK(T.len == 0u && T.firsts == 0u && T.rec == NPIQ_TAPE_FIRST, "500-sample loops: none kept (len %u)",
            (unsigned)T.len);
    uattach(&T, LINE);
    lper = 2u * NPIQ_TAPE_MIN_LEN; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 2u * lper + 10u, 256u, &c, 1u, 0, NULL, NULL);
    T_CHECK(T.len == NPIQ_TAPE_MIN_LEN && T.firsts == 1u, "512: kept (len %u)", (unsigned)T.len);
    uattach(&T, LINE);
    lper = 4000000u; lph = 0u;             /* one loop start, never another: the line fills */
    T.rec_req = 1u;
    urun(&T, 2u * NPIQ_TAPE_LEN + 1000u, 256u, &c, 1u, 0, NULL, NULL);
    T_CHECK(T.len == NPIQ_TAPE_LEN && T.firsts == 1u && T.rec == NPIQ_TAPE_DUB,
            "the line full: the loop is the line (len %u)", (unsigned)T.len);
}

/* the dub and input ramps: 1/32 of the change a half-rate sample, while writing or not */
static void test_ramps(void)
{
    npiq_tape_cfg c0 = cfg(100u, 0u, 0u, 100u), c1 = cfg(100u, 0u, 100u, 0u);
    uattach(&T, LINE);
    xk = X_ZERO;
    lper = 20000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 10000u, 256u, &c0, 1u, 0, NULL, NULL);
    urun(&T, 2u, 2u, &c1, 1u, 0, NULL, NULL);              /* one half-rate sample, writing */
    T_CHECK(T.dub == 1.0f / 32.0f && T.inp == 1.0f - 1.0f / 32.0f, "writing: one step (dub %g, input %g)",
            (double)T.dub, (double)T.inp);
    urun(&T, 62u, 62u, &c1, 1u, 0, NULL, NULL);
    T_CHECK(T.dub == 1.0f && T.inp == 0.0f, "32 steps: there (dub %g)", (double)T.dub);
    T.rec_req = 0u;
    urun(&T, 2u, 2u, &c0, 1u, 0, NULL, NULL);
    T_CHECK(T.dub == 1.0f - 1.0f / 32.0f, "not writing: the ramp moves on too (dub %g)", (double)T.dub);
    urun(&T, 256u, 256u, &c0, 1u, 0, NULL, NULL);
    T_CHECK(T.dub == 0.0f && T.inp == 1.0f, "and arrives (dub %g)", (double)T.dub);
    urun(&T, 2u, 2u, &c1, 0u, 0, NULL, NULL);              /* stopped: the ramp moves on too (plan 06-06) */
    T_CHECK(T.dub == 1.0f / 32.0f, "stopped: the ramp moves on too (dub %g)", (double)T.dub);
}

/* arm mid-loop: waits; the first pass: len, dub forced 0, silent, the line = the reference */
static void test_first_pass(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 100u, 100u);   /* dub 100: forced to 0 on the first pass */
    uint32_t i, k, f, bad = 0, loud = 0;
    uattach(&T, LINE);
    for (i = 0; i < NPIQ_TAPE_LEN; i++)
        LINE[i] = 7777;                    /* stale: the first pass must not keep any of it */
    xk = X_SINE; xa = 0.3f; xf = 441.0f;
    lper = 20000u; lph = 1000u;
    T.rec_req = 1u;
    urun(&T, 999u, 0u, &c, 1u, 1, OUT, NULL);
    T_CHECK(T.rec == NPIQ_TAPE_WAIT && T.len == 0u && LINE[0] == 7777, "armed while empty mid-loop: waits");
    urun(&T, 21000u - 999u, 0u, &c, 1u, 1, OUT + 999u, NULL);
    memcpy(SNAP, LINE, sizeof SNAP);
    urun(&T, 2u, 0u, &c, 1u, 1, NULL, NULL);               /* the next loop start (frame 21000) */
    T_CHECK(T.len == 10000u && T.firsts == 1u && T.rec == NPIQ_TAPE_DUB, "the first pass: len %u (10000)",
            (unsigned)T.len);
    for (f = 0; f < 21000u; f++)
        loud |= OUT[f] != 0.0f;
    T_CHECK(!loud, "silent during the first pass");
    memset(&RD, 0, sizeof RD);
    for (f = 0, k = 0; f < 21000u; f++) {
        float h = rdec(f, ext(f));
        if (f >= 1000u && !(f & 1u)) {
            float s = h * 16384.0f;
            int16_t q = (int16_t)(int32_t)(s > 32767.0f ? 32767.0f : (s < -32767.0f ? -32767.0f : s));
            bad += SNAP[k] != q;
            k++;
        }
    }
    T_CHECK(k == 10000u && bad == 0u, "the line = the decimated master, dub forced 0 (%u differ)", (unsigned)bad);
    for (i = 0, bad = 0; i < GUARD; i++)
        bad += LINE[NPIQ_TAPE_LEN + i] != 0x1234;
    T_CHECK(bad == 0u, "nothing written past the line");
}

/* the overdub's arithmetic, exact, against the reference (no feedback: the master is the external signal) */
static void test_overdub(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 50u, 80u);
    uint32_t f, k, bad = 0;
    uattach(&T, LINE);
    xk = X_CONST; xa = 0.3f;
    lper = 8000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 8000u, 256u, &c, 1u, 0, NULL, NULL);          /* the first pass (input ramps 100 -> 80 meanwhile) */
    memcpy(SNAP, LINE, sizeof SNAP);
    xk = X_SINE; xa = 0.2f; xf = 1000.0f;
    memset(&RD, 0, sizeof RD);
    for (f = 0; f < 8000u; f++)            /* the reference decimator's state at the second pass */
        (void)rdec(f, f < 8000u ? 0.3f : 0.0f);
    urun(&T, 8000u, 256u, &c, 1u, 0, NULL, NULL);
    for (f = 8000u, k = 0; f < 16000u; f++) {
        float h = rdec(f, ext(f));
        if (!(f & 1u)) {
            float s = h * 16384.0f * 0.8f + (float)SNAP[k] * 0.5f;
            int16_t q = (int16_t)(int32_t)(s > 32767.0f ? 32767.0f : (s < -32767.0f ? -32767.0f : s));
            bad += LINE[k] != q;
            k++;
        }
    }
    T_CHECK(T.len == 4000u && bad == 0u, "s = trunc(in x input + old x dub), exact (%u differ)", (unsigned)bad);
}

/* the clamp and its count; 60 s at dub 100 % input 100 % with the TAPE in its own master: bounded and finite */
static void test_clamp(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 100u, 100u);
    uint32_t f, nf = 0, n = (uint32_t)(60.0f * FS);
    float peak = 0.0f;
    uattach(&T, LINE);
    xk = X_CONST; xa = 1.9f;
    lper = 8000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 16000u, 256u, &c, 1u, 0, NULL, NULL);
    T_CHECK(T.clamps >= 3900u && T.clamps <= 4100u, "the second pass clamps: %u", (unsigned)T.clamps);
    uattach(&T, LINE);
    xk = X_SINE; xa = 0.5f; xf = 220.0f;
    lper = 88235u; lph = 0u;
    T.rec_req = 1u;
    if (n > NMAX)
        n = NMAX;
    urun(&T, n, 0u, &c, 1u, 1, OUT, NULL);
    for (f = 0; f < n; f++) {
        float a = fabsf(OUT[f]);
        nf += !(OUT[f] == OUT[f]) || a > 1e9f;
        peak = a > peak ? a : peak;
    }
    T_CHECK(nf == 0u && peak < 3.0f, "60 s at dub 100 %%: finite, peak %.3f", peak);
    T_CHECK(T.clamps > 0u, "clamps counted: %u", (unsigned)T.clamps);
    printf("    60 s at dub 100 %% input 100 %%: %u clamps, playback peak %.3f\n", (unsigned)T.clamps, peak);
    {
        /* just past the clamp, both signs: each sample held at +-32767 and counted (no int16 wrap) */
        int sgn;
        for (sgn = 1; sgn >= -1; sgn -= 2) {
            uint32_t i, bad = 0;
            uattach(&T, LINE);
            xk = X_CONST; xa = 1.07f * (float)sgn;
            lper = 8000u; lph = 0u;
            T.rec_req = 1u;
            urun(&T, 16010u, 256u, &c, 1u, 0, NULL, NULL);
            for (i = 0; i < 3900u; i++)
                bad += LINE[i] != (int16_t)(32767 * sgn);
            T_CHECK(bad == 0u && T.clamps >= 3900u && T.clamps <= 4010u, "%s: held at the clamp (%u off, %u counted)",
                    sgn > 0 ? "positive" : "negative", (unsigned)bad, (unsigned)T.clamps);
        }
    }
}

/* punch out: a disarm mid-pass leaves the rest of the loop as it was */
static void test_punch_out(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u);
    uint32_t i, w, bad = 0, moved = 0;
    uattach(&T, LINE);
    xk = X_SINE; xa = 0.3f; xf = 300.0f;
    lper = 20000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 20000u, 256u, &c, 1u, 0, NULL, NULL);
    memcpy(SNAP, LINE, sizeof SNAP);
    xk = X_CONST; xa = 0.1f;
    urun(&T, 9000u, 256u, &c, 1u, 0, NULL, NULL);
    T.rec_req = 0u;
    urun(&T, 256u, 256u, &c, 1u, 0, NULL, NULL);
    w = T.w;
    urun(&T, 20000u - 9256u, 256u, &c, 1u, 0, NULL, NULL);
    for (i = 0; i < T.len; i++) {
        if (i + 1u < 4500u)
            moved += LINE[i] != SNAP[i];
        else if (i >= w)
            bad += LINE[i] != SNAP[i];
    }
    T_CHECK(bad == 0u && moved > 4000u, "punch out: %u changed before, %u after (0)", (unsigned)moved, (unsigned)bad);
}

/* ---- punch in and out mid-loop (plan 06-06, R4) ----
 * The loop: lper 20000 frames (len 10000), a first pass of 150 Hz, then playing disarmed over 230 Hz (B: the
 * decimator runs). An arm at frame 47000 writes from position 3500 (the punch fade, pw 0 -> 1 over 32), a disarm at
 * 56000 from 8000 (the tail: 32 more writes, pw 1 -> 0). The line is checked against a model of the write: pw per
 * position, h from the reference decimator over every frame. */
#define PN_ARM 47000u
#define PN_OUT 56000u
#define PN_END 100000u
static float PW[10000];                   /* the model's weight a position: -1 not written */
static int16_t PSNAP[NPIQ_TAPE_LEN];

/* the model's weights: a ramp from p0 to tgt over 32 writes from position a (left 31 .. 0), as the core counts */
static float pn_ramp(uint32_t a, float p0, float tgt, uint32_t n)
{
    float step = (tgt - p0) * NPIQ_TAPE_RAMP_INV;
    uint32_t j;
    for (j = 0; j < n && j < NPIQ_TAPE_RAMP; j++) {
        uint32_t left = NPIQ_TAPE_RAMP - 1u - j;
        PW[a + j] = left ? tgt - step * (float)left : tgt;
    }
    return n < NPIQ_TAPE_RAMP ? PW[a + n - 1u] : tgt;
}

/* the run: script 0 punch in/out; 1 re-arm in the tail (16 samples in), out again at 58000; 2 a panic at the
 * disarm; 3 a stop at the disarm (2000 frames), restarted disarmed */
static void pn_run(uint32_t block, uint32_t dub, uint32_t in, int script, float *out)
{
    npiq_tape_cfg c = cfg(100u, 0u, dub, in);
    uattach(&T, LINE);
    upanic = 0;
    xk = X_TWO; xa = 0.2f; xfa = 150.0f; xf = 230.0f; xsw = 20000u;
    lper = 20000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 20000u, block, &c, 1u, 0, out, NULL);
    T.rec_req = 0u;                        /* at the first pass's end: cut there, no tail */
    urun(&T, PN_ARM - 20000u, block, &c, 1u, 0, out ? out + 20000u : NULL, NULL);
    memcpy(PSNAP, LINE, sizeof PSNAP);
    T.rec_req = 1u;
    urun(&T, PN_OUT - PN_ARM, block, &c, 1u, 0, out ? out + PN_ARM : NULL, NULL);
    T.rec_req = 0u;
    if (script == 1) {
        urun(&T, 32u, block, &c, 1u, 0, out ? out + PN_OUT : NULL, NULL);
        T.rec_req = 1u;
        urun(&T, 58000u - PN_OUT - 32u, block, &c, 1u, 0, out ? out + PN_OUT + 32u : NULL, NULL);
        T.rec_req = 0u;
        urun(&T, PN_END - 58000u, block, &c, 1u, 0, out ? out + 58000u : NULL, NULL);
    } else if (script == 2) {
        upanic = 1;
        urun(&T, 256u, block, &c, 1u, 0, out ? out + PN_OUT : NULL, NULL);
        upanic = 0;
        urun(&T, PN_END - PN_OUT - 256u, block, &c, 1u, 0, out ? out + PN_OUT + 256u : NULL, NULL);
    } else if (script == 3) {
        T.rec_req = 1u;                    /* still armed: the stop cuts the write */
        urun(&T, 2000u, block, &c, 0u, 0, out ? out + PN_OUT : NULL, NULL);
        T.rec_req = 0u;
        urun(&T, PN_END - PN_OUT - 2000u, block, &c, 1u, 0, out ? out + PN_OUT + 2000u : NULL, NULL);
    } else {
        urun(&T, PN_END - PN_OUT, block, &c, 1u, 0, out ? out + PN_OUT : NULL, NULL);
    }
}

/* the line against the model (|diff| <= 1 LSB); positions the model leaves unwritten bit for bit as PSNAP */
static void pn_check(const char *what, float dub, float inp, float *d2)
{
    uint32_t f, k, bad = 0, same = 0, n = 0, worst = 0;
    memset(&RD, 0, sizeof RD);
    for (f = 0; f < 60000u; f++) {
        float h = rdec(f, ext(f));
        if (f < 40000u || (f & 1u))
            continue;
        k = (f - 40000u) >> 1;
        if (PW[k] >= 0.0f) {
            float o = (float)PSNAP[k], pw = PW[k], s;
            int32_t q, d;
            if (pw == 1.0f)
                s = h * NPIQ_TAPE_SCALE * inp + o * dub;
            else
                s = o + pw * (h * NPIQ_TAPE_SCALE * inp + o * (dub - 1.0f));
            s = s > 32767.0f ? 32767.0f : (s < -32767.0f ? -32767.0f : s);
            q = (int32_t)s;
            d = q > LINE[k] ? q - LINE[k] : LINE[k] - q;
            bad += d > 1;
            worst = (uint32_t)d > worst ? (uint32_t)d : worst;
            n++;
        } else {
            same += LINE[k] != PSNAP[k];
        }
    }
    {
        uint32_t i;
        float m = 0.0f;
        for (i = 3400u; i + 2u < 10000u; i++) {
            float v = fabsf((float)LINE[i + 2u] - 2.0f * (float)LINE[i + 1u] + (float)LINE[i]) * NPIQ_TAPE_INV;
            m = v > m ? v : m;
        }
        *d2 = m;
    }
    T_CHECK(bad == 0u && same == 0u && n > 0u, "%s: %u written as the model (worst %u LSB), %u off; the rest bit for "
            "bit (%u moved)", what, (unsigned)n, (unsigned)worst, (unsigned)bad, (unsigned)same);
}

static void test_punch(void)
{
    float d2;
    uint32_t i;
    /* in, out: the fade in at 3500, steady, the tail at 8000 */
    for (i = 0; i < 10000u; i++)
        PW[i] = -1.0f;
    (void)pn_ramp(3500u, 0.0f, 1.0f, NPIQ_TAPE_RAMP);
    for (i = 3500u + NPIQ_TAPE_RAMP; i < 8000u; i++)
        PW[i] = 1.0f;
    (void)pn_ramp(8000u, 1.0f, 0.0f, NPIQ_TAPE_RAMP);
    pn_run(256u, 50u, 50u, 0, OUT);
    pn_check("punch in and out, dub 50 / input 50", 0.5f, 0.5f, &d2);
    T_CHECK(d2 <= 0.01112f, "2nd difference over the punches %.5f <= 0.01112 (the restart bound)", (double)d2);
    printf("    punch in/out: 2nd difference %.5f (06-05 R4: 0.0576 in, 0.0016 out)\n", (double)d2);
    {   /* block-size independence (AC-03): the line and the output at any split */
        static const uint32_t bl[4] = { 1u, 7u, 64u, 4096u };
        uint32_t b;
        memcpy(LINE2, LINE, sizeof LINE2);
        for (b = 0; b < 4u; b++) {
            uint32_t dl = 0, dout = 0;
            pn_run(bl[b], 50u, 50u, 0, OUT2);
            for (i = 0; i < NPIQ_TAPE_LEN; i++)
                dl += LINE[i] != LINE2[i];
            for (i = 0; i < PN_END; i++)
                dout += OUT[i] != OUT2[i];
            T_CHECK(dl == 0u && dout == 0u, "block %u: line and output as at 256 (%u, %u differ)", (unsigned)bl[b],
                    (unsigned)dl, (unsigned)dout);
        }
    }
    /* dub 100, input 0: the line never moves */
    pn_run(256u, 100u, 0u, 0, NULL);
    {
        uint32_t moved = 0;
        for (i = 0; i < NPIQ_TAPE_LEN; i++)
            moved += LINE[i] != PSNAP[i];
        T_CHECK(moved == 0u, "dub 100 / input 0 through both punches: the line bit for bit (%u moved)", (unsigned)moved);
    }
    /* a re-arm 16 samples into the tail: up again from where pw fell (16/32), out again at 9000 */
    for (i = 8000u; i < 10000u; i++)
        PW[i] = -1.0f;
    {
        float p = pn_ramp(8000u, 1.0f, 0.0f, 16u);
        (void)pn_ramp(8016u, p, 1.0f, NPIQ_TAPE_RAMP);
        for (i = 8016u + NPIQ_TAPE_RAMP; i < 9000u; i++)
            PW[i] = 1.0f;
        (void)pn_ramp(9000u, 1.0f, 0.0f, NPIQ_TAPE_RAMP);
    }
    pn_run(256u, 50u, 50u, 1, NULL);
    pn_check("re-armed in the tail", 0.5f, 0.5f, &d2);
    T_CHECK(d2 <= 0.01112f, "re-armed in the tail: 2nd difference %.5f <= 0.01112", (double)d2);
    /* a panic and a stop at the disarm: no tail (the write cut, reported: plan 06-06 Task 2) */
    for (i = 8000u; i < 10000u; i++)
        PW[i] = -1.0f;
    pn_run(256u, 50u, 50u, 2, NULL);
    pn_check("a panic at the disarm: no tail", 0.5f, 0.5f, &d2);
    printf("    a panic mid-loop: 2nd difference %.5f (reported)\n", (double)d2);
    pn_run(256u, 50u, 50u, 3, NULL);
    pn_check("a stop while armed: no tail", 0.5f, 0.5f, &d2);
    printf("    a stop while armed mid-loop: 2nd difference %.5f (reported)\n", (double)d2);
    /* a fade through the loop start: armed at 9984, 16 writes before the end; at position 0 (the 17th write) the
     * seam's weight takes what the write keeps of the old, 1 + pw x (dub - 1), not dub */
    {
        npiq_tape_cfg c = cfg(100u, 0u, 50u, 50u);
        float pw = 1.0f - NPIQ_TAPE_RAMP_INV * 15.0f, keep = 1.0f + pw * (0.5f - 1.0f);
        uattach(&T, LINE);
        xk = X_TWO; xa = 0.2f; xfa = 150.0f; xf = 230.0f; xsw = 20000u;
        lper = 20000u; lph = 0u;
        T.rec_req = 1u;
        urun(&T, 20000u, 256u, &c, 1u, 0, NULL, NULL);
        T.rec_req = 0u;
        urun(&T, 59968u - 20000u, 256u, &c, 1u, 0, NULL, NULL);
        T.rec_req = 1u;
        urun(&T, 2000u, 256u, &c, 1u, 0, NULL, NULL);
        T_CHECK(T.seam == keep, "a fade through the loop start: the seam %g (1 + pw x (dub - 1) = %g)", (double)T.seam,
                (double)keep);
        T.rec_req = 0u;
    }
    /* an erase in the tail, then armed again: a new first pass, and its overdub steady (pw 1, the old expression) */
    {
        npiq_tape_cfg c = cfg(100u, 0u, 50u, 50u);
        uint32_t f, k, bad = 0;
        pn_run(256u, 50u, 50u, 0, NULL);   /* to PN_END: the tail done long ago; once more with an erase in it */
        uattach(&T, LINE);
        xk = X_TWO; xa = 0.2f; xfa = 150.0f; xf = 230.0f; xsw = 20000u;
        lper = 20000u; lph = 0u;
        T.rec_req = 1u;
        urun(&T, 20000u, 256u, &c, 1u, 0, NULL, NULL);
        T.rec_req = 0u;
        urun(&T, PN_ARM - 20000u, 256u, &c, 1u, 0, NULL, NULL);
        T.rec_req = 1u;
        urun(&T, PN_OUT - PN_ARM, 256u, &c, 1u, 0, NULL, NULL);
        T.rec_req = 0u;
        urun(&T, 32u, 256u, &c, 1u, 0, NULL, NULL);
        T.erase_req = T.erase_req + 1u;
        urun(&T, 2000u, 256u, &c, 1u, 0, NULL, NULL);
        T_CHECK(T.len == 0u, "erased in the tail (len %u)", (unsigned)T.len);
        T.rec_req = 1u;                    /* WAIT, the first pass from 60000, the overdub from 80000 */
        urun(&T, 80000u - 58032u, 256u, &c, 1u, 0, NULL, NULL);
        memcpy(PSNAP, LINE, sizeof PSNAP);
        urun(&T, 20000u, 256u, &c, 1u, 0, NULL, NULL);
        memset(&RD, 0, sizeof RD);
        for (f = 0; f < 100000u; f++) {
            float h = rdec(f, ext(f));
            if (f < 80000u || (f & 1u))
                continue;
            k = (f - 80000u) >> 1;
            {
                float s = h * NPIQ_TAPE_SCALE * 0.5f + (float)PSNAP[k] * 0.5f;
                int16_t q = (int16_t)(int32_t)(s > 32767.0f ? 32767.0f : (s < -32767.0f ? -32767.0f : s));
                bad += LINE[k] != q;
            }
        }
        T_CHECK(T.len == 10000u && bad == 0u, "after the erase: the overdub at pw 1, exact (%u differ, len %u)",
                (unsigned)bad, (unsigned)T.len);
    }
    T.rec_req = 0u;
}

/* where a 300 Hz sine sits in the line (half-rate samples, positive = later), from its phase over 12000 positions */
static double line_pos(double f)
{
    double c = 0.0, sn = 0.0, w = 6.283185307179586 * f / ((double)FS / 2.0);
    uint32_t j;
    for (j = 2000u; j < 14000u; j++) {
        c += (double)LINE[j] * cos(w * (double)j);
        sn += (double)LINE[j] * sin(w * (double)j);
    }
    return -atan2(c, sn) / w;   /* sin(w (j - p)): atan2 gives -w p */
}

/* the read-to-tap round trip D: the forward head starts NPIQ_TAPE_HEAD ahead, so what is played from p is recorded back
 * at p + D - HEAD (one pass of its own playback, dub 0; measured on a 300 Hz sine's phase: a click's centroid is
 * biased by the half-bands' dispersion); 10 passes more move it 11 (D - HEAD) (22 us earlier a pass, ALIASING T1) */
static void test_alignment(void)
{
    npiq_tape_cfg c0 = cfg(100u, 0u, 0u, 100u);
    uint32_t pass;
    double p0, moved, step = (double)NPIQ_TAPE_D - (double)NPIQ_TAPE_HEAD;
    uattach(&T, LINE);
    xk = X_SINE; xa = 0.3f; xf = 300.0f;
    lper = 32000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 32000u, 256u, &c0, 1u, 1, NULL, NULL);
    p0 = line_pos(300.0);
    xk = X_ZERO;
    urun(&T, 32000u, 256u, &c0, 1u, 1, NULL, NULL);
    moved = line_pos(300.0) - p0;
    printf("    read-to-tap round trip: NPIQ_TAPE_HEAD %u %+.4f = %.4f half-rate samples (NPIQ_TAPE_D %.3f)\n",
           NPIQ_TAPE_HEAD, moved, (double)NPIQ_TAPE_HEAD + moved, (double)NPIQ_TAPE_D);
    T_CHECK(fabs(moved - step) < 0.01, "D measured within 0.01 of NPIQ_TAPE_D (%.4f)", (double)NPIQ_TAPE_HEAD + moved);
    for (pass = 0; pass < 10u; pass++)
        urun(&T, 32000u, 256u, &c0, 1u, 1, NULL, NULL);
    moved = line_pos(300.0) - p0;
    T_CHECK(fabs(moved - 11.0 * step) < 0.05, "11 passes move it 11 (D - HEAD) = %.3f (%.3f)", 11.0 * step, moved);
    printf("    11 passes: moved %.3f half-rate samples (11 x %.3f)\n", moved, step);
}

/* the read wraps inside the loop at every tap: a line holding a sine periodic in len (136 cycles, seam weight 0), read
 * forward at 141 % so the head crosses len -> 0 at a fraction: the output stays as smooth there as anywhere (its third
 * difference: 3.5e-4 anywhere, the int16 line's own; a first tap read from 0 instead of len - 1 gives 1.3e-3) */
static void test_wrap_taps(void)
{
    npiq_tape_cfg c = cfg(141u, 0u, 0u, 0u);
    uint32_t i;
    double worst = 0.0;
    uattach(&T, LINE);
    for (i = 0; i < 10001u; i++)
        LINE[i] = (int16_t)(4915.0 * sin(6.283185307179586 * 136.0 * (double)i / 10001.0));
    T.len = 10001u;                                    /* 3 + 1.41 t lands on [len, len + 1) at t = 7091: i = 0 */
    T.seam = 0.0f;
    xk = X_ZERO;
    lper = 20002u; lph = 0u;
    urun(&T, 100000u, 256u, &c, 1u, 0, OUT, NULL);
    for (i = 2000u; i < 100000u; i++) {
        double d3 = fabs((double)OUT[i] - 3.0 * (double)OUT[i - 1u] + 3.0 * (double)OUT[i - 2u] - (double)OUT[i - 3u]);
        if (i % 20002u > 200u)                             /* away from the restart's crossfade */
            worst = d3 > worst ? d3 : worst;
    }
    printf("    141 %% through len -> 0: the third difference at most %.2e\n", worst);
    T_CHECK(worst < 6e-4, "the read wraps smoothly at every tap (third difference %.2e)", worst);
}

/* the read at 100 % is flat: one pass of its own playback (dub 0) keeps an 8 kHz sine within 0.5 dB (at D's fraction
 * the Hermite took 7 dB off) */
static void test_passband(void)
{
    npiq_tape_cfg c0 = cfg(100u, 0u, 0u, 100u);
    uint32_t j;
    double a0 = 0.0, a1 = 0.0, db;
    uattach(&T, LINE);
    xk = X_SINE; xa = 0.3f; xf = 8000.0f;
    lper = 32000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 32000u, 256u, &c0, 1u, 1, NULL, NULL);
    for (j = 2000u; j < 14000u; j++)
        a0 += (double)LINE[j] * (double)LINE[j];
    xk = X_ZERO;
    urun(&T, 32000u, 256u, &c0, 1u, 1, NULL, NULL);
    for (j = 2000u; j < 14000u; j++)
        a1 += (double)LINE[j] * (double)LINE[j];
    db = 10.0 * log10(a1 / a0);
    printf("    8 kHz through one pass at 100 %%: %+.2f dB\n", db);
    T_CHECK(db > -0.5 && db < 0.5, "the read at 100 %% is flat at 8 kHz (%+.2f dB)", db);
}

/* the speed glides: no jump of the speed, monotonic, at the end exactly the target */
static void test_glide(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u), c2 = cfg(50u, 0u, 0u, 100u);
    uint32_t h, bad = 0;
    float prev;
    uattach(&T, LINE);
    xk = X_SINE; xa = 0.3f; xf = 300.0f;
    lper = 40000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 40000u, 256u, &c, 1u, 0, NULL, NULL);
    T.rec_req = 0u;
    prev = T.s;
    for (h = 0; h < 600u; h++) {           /* 2 frames = 1 half-rate sample at a time */
        urun(&T, 2u, 2u, &c2, 1u, 0, NULL, NULL);
        bad += T.s > prev || prev - T.s > 0.5f / 441.0f + 1e-6f;
        prev = T.s;
    }
    T_CHECK(bad == 0u && T.s == 0.5f, "glide 100 -> 50 %%: steps of at most 1/441 of the change, ends at 0.5 (%u)",
            (unsigned)bad);
}

/* the largest second difference of OUT over [a, b) */
static float d2max(const float *o, uint32_t a, uint32_t b)
{
    float m = 0.0f;
    uint32_t i;
    for (i = a + 2u; i < b; i++) {
        float d = fabsf(o[i] - 2.0f * o[i - 1u] + o[i - 2u]);
        m = d > m ? d : m;
    }
    return m;
}

/* the seam (two sides not written one after the other) and the restart: the largest second difference stays within
 * a linear fade's own kink over the crossfade (the peak-to-peak over 2 XF frames) plus the sine's curvature; an
 * unfaded step would be the step itself (up to 0.6 here) */
static void test_seam(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u), c2 = cfg(141u, 0u, 0u, 100u), c3 = cfg(100u, 1u, 0u, 100u);
    float steady, seam, rv;
    uattach(&T, LINE);
    xk = X_SINE; xa = 0.3f; xf = 437.0f;   /* not periodic in the loop: the seam is a step */
    lper = 30001u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 30001u, 256u, &c, 1u, 0, NULL, NULL);
    T.rec_req = 0u;
    urun(&T, 200000u, 256u, &c2, 1u, 0, OUT, NULL);
    T_CHECK(T.len == 15001u && T.seam == 1.0f, "a loop with a discontinuous seam (len %u, seam %g)", (unsigned)T.len,
            (double)T.seam);
    steady = 0.3f * powf(6.2831853f * 437.0f * 1.41f / FS, 2.0f);
    seam = d2max(OUT, 2000u, 200000u);
    T_CHECK(seam < 0.6f / (2.0f * NPIQ_TAPE_XF) + 1.5f * steady, "141 %%: seams and restarts, 2nd difference %.5f",
            seam);
    urun(&T, 200000u, 256u, &c3, 1u, 0, OUT, NULL);
    rv = d2max(OUT, 2000u, 200000u);
    T_CHECK(rv < 0.6f / (2.0f * NPIQ_TAPE_XF) + 1.5f * steady, "reverse: 2nd difference %.5f", rv);
    printf("    seam/restart click (2nd difference): 141 %% %.5f, reverse %.5f; the sine's own %.5f\n", seam, rv,
           steady);
}

/* the head gap's windows and the seam's weight: overdubbing a held loop (input 0, dub 100: the line unchanged, its
 * seam's step kept) at 141 % (the read crosses the seam), 50 % and reversed (the read meets the write head every
 * pass); no step anywhere (2nd difference as test_seam's) */
static void test_gap(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u);
    static const uint32_t sp[3] = { 141u, 50u, 100u };
    uint32_t k;
    uattach(&T, LINE);
    xk = X_SINE; xa = 0.3f; xf = 437.0f;
    lper = 30000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 30000u, 256u, &c, 1u, 0, NULL, NULL);
    xk = X_ZERO;
    for (k = 0; k < 3u; k++) {
        npiq_tape_cfg c2 = cfg(sp[k], k == 2u, 100u, 0u);
        float steady = 0.3f * powf(6.2831853f * 437.0f * (float)sp[k] * 0.01f / FS, 2.0f), d;
        uint32_t i, zeros = 0;
        urun(&T, 200000u, 256u, &c2, 1u, 0, OUT, NULL);
        d = d2max(OUT, 2000u, 200000u);
        for (i = 2000u; i < 200000u; i++)
            zeros += OUT[i] == 0.0f;
        if (k == 1u) {
            /* 50 %: leaving the zone, the read fades in over NPIQ_TAPE_GAP_W positions (0.5 / 96 a half-rate
             * sample), slower than the gain's own slew (1 / 32); the seam's fade is 0.5 / 64 */
            float dg = 0.0f, g0;
            uint32_t h;
            for (h = 0; h < 20000u; h++) {
                g0 = T.g;
                urun(&T, 2u, 2u, &c2, 1u, 0, NULL, NULL);
                dg = T.g - g0 > dg ? T.g - g0 : dg;
            }
            T_CHECK(dg < 1.0f / 64.0f, "50 %%: the gain rises at most %.5f a half-rate sample (< 1/64)", dg);
        }
        T_CHECK(d < 0.6f / (2.0f * NPIQ_TAPE_XF) + 1.5f * steady && (k == 0u || zeros > 50u),
                "%s while writing: the gap faded (2nd difference %.5f, %u zeros)",
                k == 0u ? "141 %" : (k == 1u ? "50 %" : "reversed"), d, (unsigned)zeros);
    }
}

/* reverse reads the loop backwards: a rising saw recorded plays falling */
static void test_reverse(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u), c2 = cfg(100u, 1u, 0u, 100u);
    uint32_t i, up = 0, down = 0;
    uattach(&T, LINE);
    xk = X_SAW; xa = 0.5f; xper = 40000u;
    lper = 40000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 40000u, 256u, &c, 1u, 0, NULL, NULL);
    T.rec_req = 0u;
    urun(&T, 40000u, 256u, &c2, 1u, 0, OUT, NULL);
    for (i = 2000u; i + 200u < 38000u; i += 100u) {
        up += OUT[i + 100u] > OUT[i];
        down += OUT[i + 100u] < OUT[i];
    }
    T_CHECK(down > 300u && up < 20u, "reverse: the saw falls (%u falling, %u rising)", (unsigned)down, (unsigned)up);
}

/* block-split independence while recording, at 141 % and reversed (the head gap), with the TAPE in its master */
static void split_run(uint32_t block, float *out, uint32_t *silent)
{
    npiq_tape_cfg c = cfg(100u, 0u, 50u, 100u), c2 = cfg(141u, 0u, 50u, 100u), c3 = cfg(100u, 1u, 70u, 90u);
    uattach(&T, LINE);
    rng_s = 99u;
    xk = X_SINE; xa = 0.25f; xf = 523.0f;
    lper = 33333u; lph = 500u;
    T.rec_req = 1u;
    urun(&T, 40000u, block, &c, 1u, 1, out, silent);
    urun(&T, 100000u, block, &c2, 1u, 1, out + 40000u, silent);
    urun(&T, 100000u, block, &c3, 1u, 1, out + 140000u, silent);
}

static void test_split(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 256u, 0u };
    uint32_t b, i, diff, gapped = 0;
    split_run(256u, OUT, NULL);
    memcpy(SNAP, LINE, sizeof SNAP);
    for (i = 40000u; i < 240000u; i++)
        gapped += OUT[i] == 0.0f;
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        split_run(blocks[b], OUT2, NULL);
        for (i = 0, diff = 0; i < 240000u; i++) {
            if (diff == 0u && memcmp(&OUT[i], &OUT2[i], sizeof(float)) != 0)
                printf("    block %u: first difference at frame %u: %.9g vs %.9g\n", (unsigned)blocks[b], (unsigned)i,
                       OUT[i], OUT2[i]);
            diff += memcmp(&OUT[i], &OUT2[i], sizeof(float)) != 0;
        }
        for (i = 0; i < NPIQ_TAPE_LEN; i++)
            diff += LINE[i] != SNAP[i];
        T_CHECK(diff == 0u, "recording at 141 %% and reversed: block %u = 256, bit for bit (%u differ)",
                (unsigned)blocks[b], (unsigned)diff);
    }
    T_CHECK(gapped > 100u, "the head gap acted (%u samples at 0)", (unsigned)gapped);
    {
        /* reversed while overdubbing, every loop start in the middle of a chunk: the read just past the restart
         * meets what the write head wrote just before it (the older run), the same under any split */
        npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u), c2;
        static const uint32_t bl[3] = { 256u, 1u, 0u };
        uint32_t q, dq;
        /* 100 % dub 0 (the seam written through: no seam fade) and dub 100; 141 % dub 0: the read is far from the
         * write head at the restart, so the new head starts, sounding, on what the write head has just written; the
         * same with the loop 20 half-rate samples longer than the tape (the write head stands at len, then jumps to
         * 0: what it wrote last is the older run) */
        static const uint32_t dsp[4] = { 100u, 100u, 141u, 141u }, ddub[4] = { 0u, 100u, 0u, 0u };
        static const uint32_t dper[4] = { 20100u, 20100u, 20100u, 20140u };
        for (dq = 0; dq < 4u; dq++)
        for (q = 0; q < 3u; q++) {
            c2 = cfg(dsp[dq], 1u, ddub[dq], 100u);
            uattach(&T, LINE);
            rng_s = 7u;
            xk = X_SINE; xa = 0.2f; xf = 523.0f;
            lper = 20100u; lph = 100u;
            T.rec_req = 1u;
            urun(&T, 20200u, bl[q], &c, 1u, 1, q ? OUT2 : OUT, NULL);
            lper = dper[dq]; lph = 20200u;  /* the first pass ends at 20200 (len 10050); then a loop every dper */
            urun(&T, 100000u, bl[q], &c2, 1u, 1, (q ? OUT2 : OUT) + 20200u, NULL);
            if (q) {
                for (i = 0, diff = 0; i < 120200u; i++)
                    diff += memcmp(&OUT[i], &OUT2[i], sizeof(float)) != 0;
                T_CHECK(diff == 0u, "reversed overdub at %u %%, dub %u, block %u = 256: bit for bit (%u differ)",
                        (unsigned)dsp[dq], (unsigned)ddub[dq], (unsigned)bl[q], (unsigned)diff);
            }
        }
    }
}

/* a first pass cut short (disarm, stop, panic) reads nothing past len; erase is O(1) and the next pass is fresh */
static void cut_case(int how)
{
    npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u);
    uint32_t i, loud = 0;
    uattach(&T, LINE);
    for (i = 0; i < NPIQ_TAPE_LEN; i++)
        LINE[i] = 12345;                   /* stale: never to be heard */
    xk = X_SINE; xa = 0.3f; xf = 300.0f;   /* the first pass holds a sine */
    lper = 40000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 20000u, 256u, &c, 1u, 0, NULL, NULL);
    xk = X_ZERO;
    if (how == 0) {
        T.rec_req = 0u;
        urun(&T, 100000u, 256u, &c, 1u, 1, OUT, NULL);
    } else if (how == 1) {
        urun(&T, 256u, 256u, &c, 0u, 1, NULL, NULL);       /* stop */
        T.rec_req = 0u;
        urun(&T, 100000u, 256u, &c, 1u, 1, OUT, NULL);
    } else {
        npiq_tape_begin(&T, 0u, 1u, &c);                   /* a panic (the transport stopped with it) */
        T_CHECK(!T.armed && T.rec == NPIQ_TAPE_IDLE && T.len == 10000u, "a panic disarms at begin, rec_req still set");
        npiq_tape_begin(&T, 1u, 1u, &c);
        T_CHECK(!T.armed && T.rec == NPIQ_TAPE_IDLE, "while panicked, armed stays off");
        T.rec_req = 0u;
        urun(&T, 100000u, 256u, &c, 1u, 1, OUT, NULL);
    }
    for (i = 0; i < 19000u; i++)           /* until the next loop start (frame 40000): silent */
        loud |= OUT[i] != 0.0f;
    {
        float peak = 0.0f;
        for (i = 21000u; i < 100000u; i++)
            peak = fabsf(OUT[i]) > peak ? fabsf(OUT[i]) : peak;
        T_CHECK(T.len == 10000u && !loud && peak > 0.2f && peak < 0.4f,
                "cut %s: len %u = written, silent until the restart, then the sine (peak %.3f), nothing stale",
                how == 0 ? "by disarm" : (how == 1 ? "by stop" : "by panic"), (unsigned)T.len, peak);
    }
}

static void test_cut_and_erase(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u);
    uint32_t i, same = 1, n = 0;
    cut_case(0);
    cut_case(1);
    cut_case(2);
    /* erase while playing: fades, then len 0; the line untouched (O(1)) */
    uattach(&T, LINE);
    xk = X_SINE; xa = 0.3f; xf = 300.0f;
    lper = 20000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 20000u, 256u, &c, 1u, 0, NULL, NULL);
    T.rec_req = 0u;
    urun(&T, 5000u, 256u, &c, 1u, 0, NULL, NULL);
    memcpy(SNAP, LINE, sizeof SNAP);
    T.erase_req = T.erase_req + 1u;
    urun(&T, 256u, 256u, &c, 1u, 0, OUT, NULL);
    T_CHECK(T.len == 0u && T.erase_ack == T.erase_req, "erased within a chunk (len %u)", (unsigned)T.len);
    for (i = 0; i < 256u; i++)
        n += OUT[i] != 0.0f;
    T_CHECK(n >= 2u * NPIQ_TAPE_XF - 4u && n <= 2u * NPIQ_TAPE_XF + 2u * 16u + 4u, "a fade of %u frames, then silence",
            (unsigned)n);
    for (i = 0; i < NPIQ_TAPE_LEN; i++)
        same &= LINE[i] == SNAP[i];
    T_CHECK(same, "erase writes nothing (O(1))");
    T.rec_req = 1u;
    urun(&T, 256u, 256u, &c, 1u, 0, NULL, NULL);
    T_CHECK(T.rec == NPIQ_TAPE_WAIT, "armed after an erase: a fresh first pass waits for the loop start");
}

/* NaN and Inf at the tap: the line and the converters stay finite */
static void test_nan(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 100u, 100u);
    uint32_t i, bad = 0;
    uattach(&T, LINE);
    xk = X_NAN; xa = 0.2f;
    lper = 10000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 50000u, 256u, &c, 1u, 1, OUT, NULL);
    for (i = 0; i < 6u; i++)
        bad += !(T.dec.s[i] == T.dec.s[i]) || fabsf(T.dec.s[i]) > 100.0f || !(T.up.s[i] == T.up.s[i]);
    for (i = 0; i < 50000u; i++)
        bad += !(OUT[i] == OUT[i]) || fabsf(OUT[i]) > 10.0f;
    T_CHECK(bad == 0u && T.len == 5000u, "NaN/Inf at the tap: everything finite (%u)", (unsigned)bad);
}

/* armed over a silent bus after a loud one: the decimator's states end at exact 0, never subnormal (RT-01) */
static void test_denormal(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u);
    uint32_t i, sub = 0, nz = 0;
    uattach(&T, LINE);
    xk = X_SINE; xa = 0.5f; xf = 3000.0f;
    lper = 40000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 20000u, 256u, &c, 1u, 0, NULL, NULL);
    xk = X_ZERO;
    for (i = 0; i < 200u; i++) {
        uint32_t j;
        urun(&T, 64u, 64u, &c, 1u, 0, NULL, NULL);
        for (j = 0; j < 6u; j++) {
            float v = fabsf(T.dec.s[j]);
            sub += v != 0.0f && v < 1.17549435e-38f;
        }
    }
    for (i = 0; i < 6u; i++)
        nz += T.dec.s[i] != 0.0f;
    T_CHECK(sub == 0u && nz == 0u, "silent bus while armed: no subnormal state (%u), all 6 at 0 (%u left)",
            (unsigned)sub, (unsigned)nz);
}

/* the stopped TAPE adds nothing after its fade; an empty one is skipped */
static void test_stopped(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u);
    uint32_t sil = 0;
    uattach(&T, LINE);
    xk = X_SINE; xa = 0.3f; xf = 300.0f;
    lper = 20000u; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 30000u, 256u, &c, 1u, 0, NULL, NULL);
    urun(&T, 256u, 256u, &c, 0u, 0, NULL, NULL);           /* stop: the fade (64 frames) */
    urun(&T, 2560u, 256u, &c, 0u, 0, NULL, &sil);
    T_CHECK(sil == 10u, "stopped: every chunk after the fade skipped (%u of 10)", (unsigned)sil);
    {
        npiq_tape_cfg c2 = cfg(60u, 0u, 0u, 100u);
        urun(&T, 2u * 441u + 256u, 256u, &c2, 0u, 0, NULL, &sil);
        T_CHECK(sil == 10u + 5u && T.s == T.s_tgt && fabsf(T.s - 0.6f) < 1e-6f, "skipped, the glide moves on: s %g (0.6), %u skipped", (double)T.s,
                (unsigned)sil);
    }
    uattach(&T, LINE);
    sil = 0;
    T.rec_req = 0u;
    urun(&T, 2560u, 256u, &c, 1u, 0, NULL, &sil);
    T_CHECK(sil == 10u, "empty and playing: skipped (%u of 10)", (unsigned)sil);
}

/* npiq_mix_skip moves a channel's ramp as npiq_mix_mono over silence does, at any chunk size */
static void test_mix_skip(void)
{
    static const uint32_t ms[] = { 1u, 7u, 31u, 32u, 33u, 100u, 256u };
    static float z[256], mix[512], se[256], sr[256];
    npiq_track_signal a = { 0, 0, 0, 0, 0, 0, { 0, 0 } }, b = { -12, 20, 30, 40, 0, 0, { 0, 0 } };
    uint32_t k, j, bad = 0;
    for (k = 0; k < sizeof ms / sizeof ms[0]; k++) {
        npiq_mix_ch c1, c2;
        memset(&c1, 0, sizeof c1);
        npiq_mix_set(&c1, &a, 1u);
        npiq_mix_set(&c1, &b, 0u);
        c2 = c1;
        for (j = 0; j < 6u; j++) {
            npiq_mix_mono(&c1, z, mix, ms[k], 1u, se, sr);
            npiq_mix_skip(&c2, ms[k]);
            bad += memcmp(&c1, &c2, sizeof c1) != 0;
        }
    }
    T_CHECK(bad == 0u, "skip = mono over silence, the ramp's state bit for bit (%u differ)", (unsigned)bad);
}

/* ---- the engine ---- */

static void eng(npiq_engine *e, int16_t *ef, int16_t *er, npiq_tape *t, int16_t *line, uint32_t wear)
{
    uint32_t bpm = npiq_pattern_demo_beat(&P);
    P.trk[NPIQ_TRACK_TAPE].length = 16u;  /* TRACK 4's loop: one bar (the demo's is 7 x 1/32) */
    P.trk[NPIQ_TRACK_TAPE].div = NPIQ_DIV_16;
    if (wear) {
        npiq_master_signal m = P.master;
        m.wear = (uint8_t)wear;
        (void)npiq_pattern_master_set(&P, &m);
    }
    npiq_init_instrument(e, 31u, bpm, &P);
    (void)npiq_engine_fx_attach(e, ef, NPIQ_ECHO_LEN, er, NPIQ_REV_LEN);
    if (t)
        (void)npiq_engine_tape_attach(e, t, line, NPIQ_TAPE_LEN);
    npiq_transport(e, 1u);
}

static void erender(npiq_engine *e, int32_t *lr, uint32_t n, uint32_t block)
{
    uint32_t done = 0;
    while (done < n) {
        uint32_t m = block ? block : 1u + rnd() % 1000u;
        if (m > n - done)
            m = n - done;
        npiq_render(e, lr + 2u * done, m, NPIQ_MASTER_UNITY);
        done += m;
    }
}

/* an empty TAPE attached: the bus bit for bit what it is without one (every block size) */
static void test_empty_bitexact(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 256u, 0u };
    uint32_t b, n = 300000u, diff;
    eng(&E, fe, fr_, NULL, NULL, 30u);
    erender(&E, LR, n, 256u);
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        eng(&E2, fe2, fr2, &T2, LINE2, 30u);
        erender(&E2, LR2, n, blocks[b]);
        diff = (uint32_t)(memcmp(LR, LR2, 2u * n * sizeof(int32_t)) != 0);
        T_CHECK(diff == 0u && T2.len == 0u, "an empty TAPE attached, block %u: bit for bit", (unsigned)blocks[b]);
    }
}

/* the loop clock: TRACK 4's loop starts at its step 0's grid, the same under any split; no event moves */
static void test_loop_word(void)
{
    static uint32_t at[2][64];
    static const uint32_t blocks[] = { 256u, 1u, 7u, 100u };
    uint32_t b, n[2] = { 0, 0 }, ev[2] = { 0, 0 }, ok = 1, i;
    npiq_seq s;
    npiq_event out[256];
    npiq_pattern_demo_beat(&P);
    P.trk[NPIQ_TRACK_TAPE].length = 12u;   /* a loop shorter than the KIT's */
    for (b = 0; b < 4u; b++) {
        uint32_t done = 0, k = b ? 1u : 0u;
        n[k] = 0;
        ev[k] = 0;
        npiq_seq_init(&s, &P, 12400u);
        npiq_seq_restart(&s);
        while (done < 1000000u) {
            uint32_t m = blocks[b];
            ev[k] += npiq_seq_block(&s, m, out, 256u);
            if (s.tape_loop != NPIQ_SEQ_NO_LOOP && n[k] < 64u)
                at[k][n[k]++] = done + s.tape_loop;
            done += m;
        }
        if (b) {
            ok &= n[1] == n[0] && ev[1] == ev[0];
            for (i = 0; i < n[0] && i < n[1]; i++)
                ok &= at[1][i] == at[0][i];
        }
    }
    T_CHECK(ok && n[0] > 10u && at[0][0] == 0u, "loop starts the same at every block size (%u)", (unsigned)n[0]);
    {
        uint32_t i2, due = 0;
        npiq_seq_init(&s, &P, 12400u);
        npiq_seq_restart(&s);
        for (i2 = 0; i2 < 4000u && !due; i2++) {
            (void)npiq_seq_block(&s, 64u, out, 256u);
            due = (s.tape_flags & NPIQ_SEQ_TAPE_DUE) != 0u;
        }
        npiq_seq_stop(&s);
        T_CHECK(due && s.tape_flags == 0u && s.tape_loop == NPIQ_SEQ_NO_LOOP, "a stop drops a due loop start (due %u, "
                "flags %u, loop %u)", (unsigned)due, (unsigned)s.tape_flags, (unsigned)s.tape_loop);
    }
    {
        /* 12 steps of 1/32 (the demo's TRACK 4) at 124 BPM: 12 x 48 ticks; the k-th at ceil(k x 576 x DEN / inc) */
        uint64_t inc = 12400u * 17u;
        uint32_t bad = 0;
        for (i = 0; i < n[0]; i++) {
            uint64_t tick = (uint64_t)i * 576u, want = (tick * NPIQ_CLOCK_DEN + inc - 1u) / inc;
            bad += at[0][i] != (uint32_t)want;
        }
        T_CHECK(bad == 0u, "each at its step 0's grid, sample-accurate (%u off)", (unsigned)bad);
    }
}

/* in the engine: arm, the first pass from the loop start, a panic keeps the tape; the tempo change */
static void test_engine(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 256u, 0u };
    uint32_t n = 400000u, b, len0, diff;
    eng(&E, fe, fr_, &T, LINE, 30u);
    npiq_engine_tape_arm(&E, 1u);
    erender(&E, LR, 150000u, 256u);
    len0 = T.len;
    T_CHECK(len0 > 40000u && len0 < 44000u && T.firsts == 1u, "the first pass: one bar of the demo beat (len %u)",
            (unsigned)len0);
    npiq_panic(&E);
    erender(&E, LR, 1000u, 256u);
    T_CHECK(T.len == len0 && T.rec_req == 0u && !T.armed, "a panic disarms and keeps the tape");
    /* tempo: slower (the loop longer than len): the write head stops at len, silent until the restart */
    eng(&E, fe, fr_, &T, LINE, 0u);
    npiq_engine_tape_arm(&E, 1u);
    erender(&E, LR, 100000u, 256u);
    npiq_engine_tape_arm(&E, 0u);
    len0 = T.len;
    npiq_set_bpm(&E, 10000u);
    erender(&E, LR, 105000u, 256u);
    T_CHECK(T.len == len0 && T.passes >= 1u, "slower: len kept (%u), passes %u", (unsigned)T.len, (unsigned)T.passes);
    {
        uint32_t hit = 0, i;
        for (i = 0; i < 2000u && !hit; i++) {
            erender(&E, LR, 64u, 64u);
            hit = T.w == T.len && T.over >= NPIQ_TAPE_XF;
        }
        T_CHECK(hit, "slower: the write head stands at len, the playback faded");
    }
    npiq_set_bpm(&E, 16000u);
    {
        uint32_t early = 0, i, p0 = T.passes;
        for (i = 0; i < 3000u; i++) {
            uint32_t w = T.w, p = T.passes;
            erender(&E, LR, 64u, 64u);
            early |= T.passes != p && w < T.len - 64u;
        }
        T_CHECK(early && T.passes > p0, "faster: the restart comes before len");
    }
    /* recording at 141 % and reversed with WEAR 30: the same under any block split */
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        eng(&E2, fe2, fr2, &T2, LINE2, 30u);
        rng_s = 5u;
        npiq_engine_tape_arm(&E2, 1u);
        erender(&E2, b ? LR2 : LR, 100000u, blocks[b]);
        {
            npiq_pattern *q = npiq_edit_begin(&E2);
            (void)npiq_pattern_tape_set(q, 141u, 0u, 60u, 100u);
            (void)npiq_edit_publish(&E2);
        }
        erender(&E2, (b ? LR2 : LR) + 200000u, 150000u, blocks[b]);
        while (npiq_edit_sync(&E2) != 0)
            ;
        {
            npiq_pattern *q = npiq_edit_begin(&E2);
            (void)npiq_pattern_tape_set(q, 100u, 1u, 60u, 100u);
            (void)npiq_edit_publish(&E2);
        }
        erender(&E2, (b ? LR2 : LR) + 500000u, n - 250000u, blocks[b]);
        if (b) {
            diff = (uint32_t)(memcmp(LR, LR2, 2u * n * sizeof(int32_t)) != 0);
            T_CHECK(diff == 0u, "engine, recording at 141 %% then reversed, block %u: bit for bit",
                    (unsigned)blocks[b]);
        }
    }
}

/* plan 07-01 AC-2: a muted TAPE keeps recording (the first pass writes the same line: the TAPE plays nothing yet), and
 * plays as a TAPE at the off level does: nothing */
static void test_mute_records(void)
{
    uint32_t len0, diff;
    npiq_pattern *q;
    npiq_track_signal b;
    eng(&E, fe, fr_, &T, LINE, 30u);
    eng(&E2, fe2, fr2, &T2, LINE2, 30u);
    q = npiq_edit_begin(&E);
    b = q->signal[NPIQ_TRACK_TAPE];
    b.mute = 1;
    (void)npiq_pattern_signal_set(q, NPIQ_TRACK_TAPE, &b);
    (void)npiq_edit_publish(&E);
    q = npiq_edit_begin(&E2);
    b = q->signal[NPIQ_TRACK_TAPE];
    b.gain2 = NPIQ_SIGNAL_GAIN2_OFF;
    (void)npiq_pattern_signal_set(q, NPIQ_TRACK_TAPE, &b);
    (void)npiq_edit_publish(&E2);
    npiq_engine_tape_arm(&E, 1u);
    npiq_engine_tape_arm(&E2, 1u);
    erender(&E, LR, 150000u, 256u);
    erender(&E2, LR2, 150000u, 256u);
    len0 = T.len;
    T_CHECK(len0 > 40000u && T.firsts == 1u && T2.len == len0, "muted: the first pass recorded (len %u)", (unsigned)len0);
    diff = (uint32_t)(memcmp(LINE, LINE2, NPIQ_TAPE_LEN * sizeof(int16_t)) != 0);
    T_CHECK(diff == 0u, "muted: the line the off-level TAPE writes");
    diff = (uint32_t)(memcmp(LR, LR2, 2u * 150000u * sizeof(int32_t)) != 0);
    T_CHECK(diff == 0u, "muted: the output of a TAPE at the off level, bit for bit");
}

/* the record tap is before the limiter; TRACK 4 is ducked by PUMP with its own amount; an empty TAPE's channel
 * ramps on (npiq_mix_skip) */
static void test_engine_wiring(void)
{
    uint32_t i;
    int32_t opk = 0;
    int16_t lpk = 0;
    /* hot: dub 0, input 100 %, TRACK 4 at +6 dB: each pass records the bus, which holds the last pass played back;
     * the bus grows pass after pass into the limiter, and the line follows the bus (not its own sum, as dub would) */
    eng(&E, fe, fr_, &T, LINE, 0u);
    {
        npiq_pattern *q = npiq_edit_begin(&E);
        npiq_track_signal b = q->signal[NPIQ_TRACK_TAPE];
        b.gain2 = NPIQ_SIGNAL_GAIN2_MAX;   /* +6 dB: with the centre pan's 0.707, a loop gain over 1 */
        (void)npiq_pattern_signal_set(q, NPIQ_TRACK_TAPE, &b);
        (void)npiq_pattern_tape_set(q, 100u, 0u, 0u, 100u);
        (void)npiq_edit_publish(&E);
    }
    npiq_engine_tape_arm(&E, 1u);
    erender(&E, LR, 300000u, 256u);
    for (i = 0; i < T.len; i++)
        lpk = (int16_t)(abs(LINE[i]) > lpk ? abs(LINE[i]) : lpk);
    for (i = 0; i < 2u * 300000u; i++)
        opk = abs(LR[i]) > opk ? abs(LR[i]) : opk;
    printf("    hot bus: the line's peak %.3f, the output's %.3f (the limiter's threshold %.3f)\n", lpk / 16384.0,
           opk / 8388607.0, (double)NPIQ_LIM_THR);
    T_CHECK(lpk / 16384.0 > 1.05 && opk / 8388607.0 < 1.0, "the tape holds the peaks the limiter takes off (%.3f)",
            lpk / 16384.0);
    /* PUMP: the kick ducks TRACK 4 by its own amount (the CLOUD's 0) */
    {
        uint32_t run, n = 120000u, diff = 0;
        for (run = 0; run < 2u; run++) {
            npiq_engine *e = run ? &E2 : &E;
            eng(e, run ? fe2 : fe, run ? fr2 : fr_, run ? &T2 : &T, run ? LINE2 : LINE, 0u);
            npiq_engine_tape_arm(e, 1u);
            erender(e, run ? LR2 : LR, 100000u, 256u);
            npiq_engine_tape_arm(e, 0u);
            {
                npiq_pattern *q = npiq_edit_begin(e);
                npiq_pump_signal pu = q->pump;
                npiq_track_signal b = q->signal[NPIQ_TRACK_TAPE], cl = q->signal[NPIQ_TRACK_CLOUD];
                pu.key = 0u;
                pu.depth = 100u;
                (void)npiq_pattern_pump_set(q, &pu);
                b.pump = run ? 100u : 0u;
                cl.pump = 0u;
                (void)npiq_pattern_signal_set(q, NPIQ_TRACK_TAPE, &b);
                (void)npiq_pattern_signal_set(q, NPIQ_TRACK_CLOUD, &cl);
                (void)npiq_edit_publish(e);
            }
            erender(e, run ? LR2 : LR, n, 256u);
        }
        for (i = 0; i < 2u * n; i++)
            diff += LR[i] != LR2[i];
        T_CHECK(diff > 1000u, "TRACK 4's PUMP amount ducks it (%u samples differ)", (unsigned)diff);
    }
    /* an empty TAPE: a level change on TRACK 4 still ramps out */
    eng(&E, fe, fr_, &T, LINE, 0u);
    erender(&E, LR, 1000u, 256u);
    {
        npiq_pattern *q = npiq_edit_begin(&E);
        npiq_track_signal b = q->signal[NPIQ_TRACK_TAPE];
        b.gain2 = -20;
        (void)npiq_pattern_signal_set(q, NPIQ_TRACK_TAPE, &b);
        (void)npiq_edit_publish(&E);
    }
    erender(&E, LR, 3000u, 256u);
    T_CHECK(E.mixch[NPIQ_TRACK_TAPE].left == 0u && T.len == 0u, "empty: TRACK 4's ramp done (left %u)",
            (unsigned)E.mixch[NPIQ_TRACK_TAPE].left);
}

/* ---- slices (plan 06-02, docs/TAPE.md "Slices"; the rules A1-A7 of 06-02-AUDIT.md) ---- */

static npiq_tape_cfg sl_cfg;

/* a loop of L half-rate samples recorded (lper = 2L frames from 0; a 437 Hz sine), then: arm 0 disarmed (the loop
 * plays, nothing written) or arm 1 overdubbing with the line unchanged (dub 100 %, input 0); rev: reversed. The
 * harness then stands at frame 2L + 1000 (even, the speed's glide done, mid-loop) */
static void sl_loop(uint32_t L, uint32_t arm, uint32_t rev)
{
    npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u);
    uattach(&T, LINE);
    xk = X_SINE; xa = 0.3f; xf = 437.0f;
    lper = 2u * L; lph = 0u;
    T.rec_req = 1u;
    urun(&T, 2u * L + 2u, 256u, &c, 1u, 0, NULL, NULL);    /* armed through the loop start: the first pass ends */
    T_CHECK(T.len == L && T.rec == NPIQ_TAPE_DUB && T.over == 0u, "the loop recorded (len %u)", (unsigned)T.len);
    sl_cfg = cfg(100u, rev, 100u, 0u);
    T.rec_req = arm;
    xk = X_ZERO;
    urun(&T, 998u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
}

/* one chunk of m frames by hand with one TRACK 4 event at offset o (o >= m: none); playing */
static void sl_chunk(uint32_t m, uint32_t o, uint32_t note, uint32_t vel, uint32_t playing)
{
    static float mix[2u * NPIQ_TAPE_CHUNK];
    npiq_event e;
    memset(&e, 0, sizeof e);
    e.track = (uint8_t)NPIQ_TRACK_TAPE;
    e.note = (uint8_t)note;
    e.vel = (uint8_t)vel;
    e.offset = o;
    npiq_tape_begin(&T, playing, 0u, &sl_cfg);
    (void)npiq_tape_play(&T, m, loop_in(ufr, m), &e, o < m ? 1u : 0u);
    npiq_tape_rec(&T, mix, m);
    ufr += m;
}

/* the slice's start: (k x len) >> 3 forward (fraction 0), its last sample reversed, k = note mod 8, odd len */
static void test_slice_start(void)
{
    static const uint32_t notes[12] = { 0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 63u, 48u, 127u };
    uint32_t r, j, bad = 0, L = 10001u;
    for (r = 0; r < 2u; r++) {
        sl_loop(L, 0u, r);
        for (j = 0; j < 12u; j++) {
            uint32_t k = notes[j] & 7u, at = r ? (((k + 1u) * L) >> 3) - 1u : (k * L) >> 3;
            uint32_t want = r ? at - 1u : at + 1u;        /* one half-rate sample played from it at +-100 % */
            sl_chunk(2u, 0u, notes[j], 100u, 1u);
            if (T.rd.i != want || T.rd.f != 0.0f || T.slice_last != k) {
                if (!bad)
                    printf("    %s note %u: head %u + %g, want %u (slice %u)\n", r ? "reversed" : "forward",
                           (unsigned)notes[j], (unsigned)T.rd.i, (double)T.rd.f, (unsigned)want, (unsigned)k);
                bad++;
            }
            urun(&T, 100u, 256u, &sl_cfg, 1u, 0, NULL, NULL);   /* the crossfade done */
        }
        T_CHECK(bad == 0u && T.slices == 12u && T.slice_late == 0u && T.slice_near == 0u,
                "%s: 12 slices land on their exact start (%u wrong)", r ? "reversed" : "forward", (unsigned)bad);
    }
}

/* A1: an event lands on the first half-rate sample at or after its frame; on a chunk's odd last frame, at the next
 * chunk's first; with events at every frame parity, every block split gives the same output, bit for bit */
static void test_slice_landing(void)
{
    static const uint32_t blocks[] = { 256u, 1u, 7u, 64u, 1000u, 0u };
    uint32_t b, j, i, diff, n = 120000u;
    uint32_t s0;
    sl_loop(12000u, 0u, 0u);
    s0 = T.slices;
    sl_chunk(5u, 4u, 3u, 100u, 1u);       /* frames f .. f + 4 (f even): offset 4 is even: lands here */
    T_CHECK(T.slices == s0 + 1u && T.held == NPIQ_TAPE_NO_EV, "an even frame lands in its chunk");
    urun(&T, 99u, 256u, &sl_cfg, 1u, 0, NULL, NULL);        /* now at an even frame again */
    s0 = T.slices;
    sl_chunk(4u, 3u, 5u, 100u, 1u);       /* the chunk's last frame, odd: held */
    T_CHECK(T.slices == s0 && T.held != NPIQ_TAPE_NO_EV, "the chunk's odd last frame: held");
    sl_chunk(2u, 9u, 0u, 0u, 1u);
    T_CHECK(T.slices == s0 + 1u && T.slice_last == 5u && T.held == NPIQ_TAPE_NO_EV && T.slice_late == 0u,
            "held: taken at the next chunk's first sample");
    urun(&T, 100u, 256u, &sl_cfg, 1u, 0, NULL, NULL);       /* the crossfade done; still even */
    s0 = T.slices;
    sl_chunk(3u, 1u, 6u, 100u, 1u);       /* starts even: offset 1 (odd) lands on offset 2 */
    T_CHECK(T.slices == s0 + 1u && T.slice_last == 6u, "an odd frame lands on the next even one in the chunk");
    urun(&T, 100u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    s0 = T.slices;
    j = ufr + 11u + ((ufr + 11u) & 1u ? 0u : 1u);   /* an odd frame and the even one after it: one half-rate sample */
    sch_add(j, 1u, 100u);                 /* the last wins */
    sch_add(j + 1u, 2u, 100u);
    urun(&T, 100u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T_CHECK(T.slices == s0 + 1u && T.slice_last == 2u && T.slice_late == 0u, "two on one sample: one jump, the last");
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        float *o = b ? OUT2 : OUT;
        sl_loop(12000u, 0u, 0u);
        rng_s = 11u;
        for (j = 0; j < 600u; j++) {      /* every parity; a pair 9 frames apart now and then (held: late) */
            uint32_t f = ufr + 100u + j * 191u;
            sch_add(f, j, 30u + (j * 37u) % 98u);
            if (j % 5u == 0u)
                sch_add(f + 9u, j + 3u, 127u);
        }
        urun(&T, n, blocks[b], &sl_cfg, 1u, 0, o, NULL);
        if (b == 0u) {
            T_CHECK(T.slices > 600u && T.slice_late > 50u, "%u slices, %u late", (unsigned)T.slices,
                    (unsigned)T.slice_late);
            continue;
        }
        for (i = 0, diff = 0; i < n; i++)
            diff += memcmp(&OUT[i], &OUT2[i], sizeof(float)) != 0;
        T_CHECK(diff == 0u, "slices at every frame parity: block %u = 256, bit for bit (%u differ)",
                (unsigned)blocks[b], (unsigned)diff);
    }
}

/* A2: an event while a crossfade runs is held and lands when it ends (slice_late); no sample step beyond 06-01's
 * restart bound, however close the events */
static void test_slice_late(void)
{
    uint32_t j, s0, at0 = 0, at1 = 0, h;
    float steady, worst;
    sl_loop(12000u, 0u, 0u);
    s0 = T.slices;
    sch_add(ufr + 10u, 2u, 100u);
    sch_add(ufr + 30u, 6u, 100u);         /* 10 half-rate samples later: inside the first's crossfade */
    for (h = 0; h < 200u; h++) {
        uint32_t before = T.slices;
        urun(&T, 2u, 2u, &sl_cfg, 1u, 0, NULL, NULL);
        if (T.slices != before && T.slices == s0 + 1u)
            at0 = h;
        if (T.slices != before && T.slices == s0 + 2u)
            at1 = h;
    }
    T_CHECK(T.slices == s0 + 2u && T.slice_late == 1u && at1 - at0 == NPIQ_TAPE_XF && T.slice_last == 6u,
            "the second waits for the crossfade: %u half-rate samples later (XF %u), late %u", (unsigned)(at1 - at0),
            NPIQ_TAPE_XF, (unsigned)T.slice_late);
    /* a live key (its word, taken at the call's start) inside a crossfade: held, counted late, then played */
    sch_add(ufr + 10u, 1u, 100u);
    urun(&T, 20u, 20u, &sl_cfg, 1u, 0, NULL, NULL);
    s0 = T.slices;
    j = T.slice_late;
    T.key_req = (((T.key_req >> 16) + 1u) << 16) | 100u << 8 | 4u;
    T_CHECK(T.xf != 0u, "a crossfade runs (%u)", (unsigned)T.xf);
    urun(&T, 2u, 2u, &sl_cfg, 1u, 0, NULL, NULL);
    T_CHECK(T.slice_late == j + 1u && T.slices == s0, "a key in a crossfade: held, late");
    urun(&T, 2u * NPIQ_TAPE_XF, 2u, &sl_cfg, 1u, 0, NULL, NULL);
    T_CHECK(T.slices == s0 + 1u && T.slice_last == 4u, "then played (slice %u)", (unsigned)T.slice_last);
    /* a burst: events every 3 to 40 frames over a sine loop, velocities moving */
    sl_loop(15001u, 0u, 0u);
    for (j = 0, h = ufr + 10u; j < 3000u; j++, h += 3u + (j * 7u) % 38u)
        sch_add(h, j * 5u, 20u + (j * 53u) % 108u);
    urun(&T, 80000u, 256u, &sl_cfg, 1u, 0, OUT, NULL);
    steady = 0.3f * powf(6.2831853f * 437.0f / FS, 2.0f);
    worst = d2max(OUT, 2000u, 80000u);
    printf("    slices every 3-40 frames: 2nd difference %.5f (06-01's restart bound %.5f), %u late\n", worst,
           0.6f / (2.0f * NPIQ_TAPE_XF) + 1.5f * steady, (unsigned)T.slice_late);
    T_CHECK(worst < 0.6f / (2.0f * NPIQ_TAPE_XF) + 1.5f * steady && T.slice_late > 1000u,
            "close slices click no more than a restart (%.5f)", worst);
}

/* A3: overdubbing at 100 %, a slice whose start is under the write head lands NPIQ_TAPE_HEAD ahead of it, as the loop
 * start: at velocity 127 the output is the same, bit for bit, as with no event (it is where the head is); without the
 * rule the slice would be silent to its end. Reversed: the start as given */
static void test_slice_near(void)
{
    static const uint32_t drag[3] = { 0u, 88u, 232u };   /* half-rate samples after the slice's start; UNDER 234 */
    uint32_t q, i, diff, n = 40000u, L = 16000u, at;
    sl_loop(L, 1u, 0u);
    urun(&T, 32000u - 1000u, 256u, &sl_cfg, 1u, 0, NULL, NULL);   /* at the second loop start after the first pass */
    urun(&T, n, 256u, &sl_cfg, 1u, 0, OUT, NULL);
    for (q = 0; q < 3u; q++) {
        sl_loop(L, 1u, 0u);
        urun(&T, 32000u - 1000u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
        at = ufr + 2u * ((2u * L) >> 3) + 2u * drag[q];         /* slice 2's start, played drag samples late */
        sch_add(at, 50u, 127u);
        urun(&T, n, 256u, &sl_cfg, 1u, 0, OUT2, NULL);
        for (i = 0, diff = 0; i < n; i++)
            diff += memcmp(&OUT[i], &OUT2[i], sizeof(float)) != 0;
        T_CHECK(diff == 0u && T.slice_near == 1u && T.slices == 1u && T.rec == NPIQ_TAPE_DUB,
                "under the write head (%u samples behind): it plays on from HEAD ahead, bit for bit (%u differ)",
                (unsigned)drag[q], (unsigned)diff);
    }
    sl_loop(L, 1u, 0u);                   /* just past UNDER: the start as given (a jump back, not silent) */
    urun(&T, 32000u - 1000u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    sch_add(ufr + 2u * ((2u * L) >> 3) + 2u * (NPIQ_TAPE_UNDER + 2u), 50u, 127u);
    urun(&T, n, 256u, &sl_cfg, 1u, 0, OUT2, NULL);
    {
        double e = 0.0;
        for (i = 2u * ((2u * L) >> 3) + 2u * (NPIQ_TAPE_UNDER + 2u) + 200u; i < 2u * ((3u * L) >> 3); i++)
            e += (double)OUT2[i] * (double)OUT2[i];
        T_CHECK(T.slice_near == 0u && e > 50.0, "past UNDER: the start as given, sounding (energy %.1f)", e);
    }
    sl_loop(L, 1u, 1u);                   /* reversed while overdubbing: the slice's last sample */
    sl_chunk(2u, 0u, 2u, 100u, 1u);
    T_CHECK(T.rd.i == ((3u * L) >> 3) - 2u && T.slice_near == 0u, "reversed: the start as given (%u)",
            (unsigned)T.rd.i);
}

/* A4: skipped and counted on every path: empty (the quiet return), stopped, a first pass; nothing with no line */
static void test_slice_skips(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u);
    uint32_t sil = 0, j;
    uattach(&T, LINE);
    lper = 20000u; lph = 0u;
    xk = X_ZERO;
    for (j = 0; j < 5u; j++)
        sch_add(100u + j * 700u, j, 100u);
    urun(&T, 4000u, 256u, &c, 1u, 0, NULL, &sil);
    T_CHECK(T.slice_skips == 5u && T.slices == 0u && sil == 16u, "empty: 5 skipped on the quiet return (%u), %u silent",
            (unsigned)T.slice_skips, (unsigned)sil);
    T.rec_req = 1u;                       /* the first pass: skipped too */
    xk = X_SINE; xa = 0.3f; xf = 300.0f;
    for (j = 0; j < 3u; j++)
        sch_add(25000u + j * 1000u, j, 100u);
    urun(&T, 20000u + 16000u, 256u, &c, 1u, 0, NULL, NULL);
    T_CHECK(T.rec == NPIQ_TAPE_FIRST && T.slice_skips == 8u && T.slices == 0u, "first pass: skipped (%u)",
            (unsigned)T.slice_skips);
    urun(&T, 6000u, 256u, &c, 1u, 0, NULL, NULL);
    T.rec_req = 0u;
    urun(&T, 2000u, 256u, &c, 0u, 0, NULL, NULL);      /* stopped: the fade, then the quiet return */
    for (j = 0; j < 4u; j++)
        sch_add(ufr + 10u + j * 300u, j, 100u);
    urun(&T, 2000u, 256u, &c, 0u, 0, NULL, NULL);
    T_CHECK(T.len == 10000u && T.slice_skips == 12u && T.slices == 0u, "stopped: skipped (%u)",
            (unsigned)T.slice_skips);
    {
        npiq_tape off;
        npiq_event e;
        memset(&e, 0, sizeof e);
        e.track = (uint8_t)NPIQ_TRACK_TAPE;
        (void)npiq_tape_attach(&off, NULL, 0u);
        T_CHECK(npiq_tape_play(&off, 64u, 0u, &e, 1u) == 0u && off.slice_skips == 0u, "no line: nothing counted");
    }
    /* in the fades: stopped and erasing, the gain not yet 0 (the per-sample path, not the quiet return) */
    sl_loop(12000u, 0u, 0u);
    urun(&T, 200u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    sch_add(ufr + 10u, 3u, 100u);
    urun(&T, 20u, 256u, &sl_cfg, 0u, 0, NULL, NULL);
    T_CHECK(T.g > 0.0f && T.slice_skips == 1u && T.slices == 0u, "stopped, fading: skipped (g %g)", (double)T.g);
    sl_loop(12000u, 0u, 0u);
    urun(&T, 200u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T.erase_req = T.erase_req + 1u;
    sch_add(ufr + 10u, 3u, 100u);
    urun(&T, 20u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T_CHECK(T.erase && T.slice_skips == 1u && T.slices == 0u, "erasing, fading: skipped");
    /* other TRACKS' events: never read */
    sl_loop(12000u, 0u, 0u);
    sch_add(ufr + 10u, 3u, 100u);
    sch_trk[sch_n - 1u] = (uint8_t)NPIQ_TRACK_FM;
    urun(&T, 1000u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T_CHECK(T.slices == 0u && T.slice_skips == 0u, "an FM event is not a slice");
}

/* A6: the slice gain lands on vel / 127 exactly in NPIQ_TAPE_XF samples, scales the output by it; a loop start brings it
 * to 1; an erase and a first pass's end reset it */
static void test_slice_gain(void)
{
    uint32_t h, i, ok = 1, n = 6000u;
    float want = 64.0f * (1.0f / 127.0f);
    double worst = 0.0;
    sl_loop(12000u, 0u, 0u);
    sl_chunk(2u, 0u, 1u, 64u, 1u);        /* the event's sample: the first of the XF */
    for (h = 1; h < NPIQ_TAPE_XF; h++) {
        ok &= T.sg != want;
        sl_chunk(2u, 9u, 0u, 0u, 1u);
    }
    T_CHECK(ok && T.sg == want && T.sg_left == 0u, "sg lands on 64/127 on the XF-th sample exactly (%.9g)",
            (double)T.sg);
    for (h = 0; h < 2u; h++) {            /* the level: vel 64 against vel 127, the same jump */
        sl_loop(12000u, 0u, 0u);
        sch_add(ufr + 10u, 1u, h ? 127u : 64u);
        urun(&T, n, 256u, &sl_cfg, 1u, 0, h ? OUT2 : OUT, NULL);
    }
    for (i = 400u, h = 0; i < n; i++)
        if (fabsf(OUT2[i]) > 0.05f) {
            double r = fabs((double)OUT[i] / (double)OUT2[i] - 64.0 / 127.0);
            worst = r > worst ? r : worst;
            h++;
        }
    T_CHECK(worst < 1e-6 && h > 2000u, "the level scales by vel / 127 (worst %.2e over %u samples)", worst,
            (unsigned)h);
    sl_loop(12000u, 0u, 0u);
    sch_add(ufr + 10u, 1u, 30u);
    urun(&T, 24000u - 1000u + 200u, 256u, &sl_cfg, 1u, 0, NULL, NULL);   /* past the next loop start */
    T_CHECK(T.sg == 1.0f && T.sg_tgt == 1.0f, "the loop start: sg back to 1 (%g)", (double)T.sg);
    sl_loop(12000u, 0u, 0u);
    sch_add(ufr + 10u, 1u, 30u);
    urun(&T, 200u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T.erase_req = T.erase_req + 1u;
    urun(&T, 2000u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T_CHECK(T.len == 0u && T.sg == 1.0f && T.sg_left == 0u, "an erase: sg 1 (%g)", (double)T.sg);
}

/* A7 and the loop start: an event on the loop start's own sample wins (one jump from the old head); one after it is a
 * second jump; a new len gives new slices */
static void test_slice_loop(void)
{
    uint32_t L = 12000u, L2 = 9000u, pre;
    sl_loop(L, 0u, 0u);
    sch_add(ufr + 100u, 6u, 127u);        /* a slice first: at the loop start the head is not at HEAD (a crossfade) */
    urun(&T, 2u * L - 1000u - 4u, 256u, &sl_cfg, 1u, 0, NULL, NULL);   /* 4 frames before the loop start */
    pre = T.rd.i;
    T_CHECK(pre != NPIQ_TAPE_HEAD && T.slices == 1u, "the head elsewhere before the loop start (%u)", (unsigned)pre);
    sl_chunk(4u, 9u, 0u, 0u, 1u);
    T_CHECK(T.g == 1.0f && T.xf == 0u, "the loop sounds before its start (g %g)", (double)T.g);
    sl_chunk(2u, 0u, 3u, 100u, 1u);       /* the loop start's frame, and the event on it */
    T_CHECK(T.slices == 2u && T.rd.i == ((3u * L) >> 3) + 1u && T.old.i == pre + 3u && T.xf == NPIQ_TAPE_XF - 1u,
            "on the loop start's sample the slice wins: one jump from the old head (%u -> %u)", (unsigned)T.old.i,
            (unsigned)T.rd.i);
    urun(&T, 2u * L - 2u, 256u, &sl_cfg, 1u, 0, NULL, NULL);            /* to the next loop start */
    sl_chunk(2u, 9u, 0u, 0u, 1u);
    T_CHECK(T.rd.i == NPIQ_TAPE_HEAD + 1u && T.slices == 2u, "the loop start alone: HEAD (%u)", (unsigned)T.rd.i);
    urun(&T, 174u, 256u, &sl_cfg, 1u, 0, NULL, NULL);                   /* DRAG +4 ms: 88 samples after it */
    sl_chunk(2u, 0u, 5u, 100u, 1u);
    T_CHECK(T.rd.i == ((5u * L) >> 3) + 1u && T.slices == 3u, "a dragged step 0: a second jump after the loop start");
    T.erase_req = T.erase_req + 1u;       /* a new first pass of another length: the next event uses it */
    urun(&T, 2000u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    lper = 2u * L2; lph = ufr + 1000u;
    T.rec_req = 1u;
    xk = X_SINE;
    urun(&T, 1000u + 2u * L2 + 600u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T.rec_req = 0u;
    urun(&T, 400u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    if (ufr & 1u)
        urun(&T, 1u, 1u, &sl_cfg, 1u, 0, NULL, NULL);
    sl_chunk(2u, 0u, 7u, 100u, 1u);
    T_CHECK(T.len == L2 && T.rd.i == ((7u * L2) >> 3) + 1u, "a new len: its slices (len %u, head %u)", (unsigned)T.len,
            (unsigned)T.rd.i);
}

/* the engine: TRACK 4's steps (DRAG, JITTER, chance, a RICOCHET) and a live key reach the TAPE; nothing is lost */
static void test_slice_engine(void)
{
    uint32_t c, k, tr = 0, bounces = 0, s0;
    eng(&E, fe, fr_, &T, LINE, 0u);
    npiq_engine_tape_arm(&E, 1u);
    {
        npiq_pattern *q = npiq_edit_begin(&E);
        for (k = 0; k < NPIQ_STEPS_MAX; k++)
            q->trk[NPIQ_TRACK_TAPE].step[k].on = 0;
        (void)npiq_edit_publish(&E);
    }
    erender(&E, LR, 150000u, 256u);
    npiq_engine_tape_arm(&E, 0u);
    while (npiq_edit_sync(&E) != 0)
        ;
    {
        npiq_pattern *q = npiq_edit_begin(&E);
        npiq_pattern_tape_slices(q);
        (void)npiq_edit_publish(&E);
    }
    s0 = T.slices + T.slice_skips;
    for (c = 0; c < 1500u; c++) {         /* one chunk a call: E.ev holds the call's events */
        uint32_t e0 = E.events, i;
        npiq_render(&E, LR, 256u, NPIQ_MASTER_UNITY);
        for (i = 0; i < E.events - e0; i++)
            if (E.ev[i].track == NPIQ_TRACK_TAPE) {
                tr++;
                bounces += E.ev[i].bounce != 0u;
            }
    }
    T_CHECK(T.len > 40000u && tr > 60u && bounces > 6u && T.slices + T.slice_skips + (T.held != NPIQ_TAPE_NO_EV) - s0 == tr,
            "every TRACK 4 event reached the TAPE: %u events (%u bounces), %u slices, %u skipped", (unsigned)tr,
            (unsigned)bounces, (unsigned)(T.slices - s0), (unsigned)T.slice_skips);
    {
        npiq_note nt;
        uint32_t s1;
        nt.track = (uint8_t)NPIQ_TRACK_TAPE;
        nt.inst = 0;
        nt.note = 53u;
        nt.vel = 100u;
        nt.id = 7u;
        s1 = T.slices;
        T_CHECK(npiq_note_push(&E, &nt) == 0, "pushed");
        npiq_render(&E, LR, 2u, NPIQ_MASTER_UNITY);
        T_CHECK((T.slices >= s1 + 1u && T.slice_last == 5u) || (T.held & 0xFFu) == 5u,
                "a live key plays its slice at offset 0 (slice %u)", (unsigned)T.slice_last);
        npiq_transport(&E, 0u);           /* stopped: no sequencer events; a key would be a skip */
        npiq_render(&E, LR, 512u, NPIQ_MASTER_UNITY);
        nt.vel = 100u;
        s1 = T.slice_skips;
        (void)npiq_note_push(&E, &nt);
        npiq_render(&E, LR, 2u, NPIQ_MASTER_UNITY);
        T_CHECK(T.slice_skips == s1 + 1u, "stopped: a key is a skip");
        nt.vel = 0u;
        s1 = T.slices + T.slice_skips + T.slice_late;
        (void)npiq_note_push(&E, &nt);
        npiq_render(&E, LR, 2u, NPIQ_MASTER_UNITY);
        T_CHECK(T.slices + T.slice_skips + T.slice_late == s1, "a key-up does nothing");
        nt.vel = 100u;
        (void)npiq_note_push(&E, &nt);
        npiq_panic(&E);                   /* a panic before the call: the key dropped */
        npiq_render(&E, LR, 2u, NPIQ_MASTER_UNITY);
        T_CHECK(T.slices + T.slice_skips + T.slice_late == s1 && T.held == NPIQ_TAPE_NO_EV, "a panic drops a key");
        npiq_render(&E, LR, 2u, NPIQ_MASTER_UNITY);
        T_CHECK(T.slices + T.slice_skips + T.slice_late == s1, "a key is taken once");
        nt.note = 61u;                    /* the word: slice note & 7, vel clamped to 127 */
        nt.vel = 200u;
        (void)npiq_note_push(&E, &nt);
        T_CHECK((T.key_req & 0xFFu) == 5u && (T.key_req >> 8 & 0xFFu) == 127u, "the key's word (%x)",
                (unsigned)T.key_req);
        npiq_render(&E, LR, 2u, NPIQ_MASTER_UNITY);
    }
}

/* ---- the glitch (plan 06-03, 06-03-AUDIT G1-G6) ---- */

static uint32_t tape_dist_t(uint32_t a, uint32_t b)   /* how far a is past b in the loop */
{
    return a >= b ? a - b : a + T.len - b;
}

static uint32_t gcnt;                     /* the harness's press count */
/* a gesture word; press 1: a fresh press (the count moves on) */
static uint32_t gword(uint32_t mode, uint32_t win, uint32_t p, uint32_t rev, uint32_t half, uint32_t press)
{
    if (press)
        gcnt++;
    return NPIQ_GLITCH_WORD(win, p, mode, rev, half, gcnt);
}
#define GNONE() NPIQ_GLITCH_WORD(0u, 0u, 0u, 0u, 0u, gcnt)

/* half-rate samples, one call each (2 frames from an even frame): rd.i after each into pos[] */
static void gsteps(uint32_t n, uint32_t *pos)
{
    uint32_t j;
    for (j = 0; j < n; j++) {
        urun(&T, 2u, 2u, &sl_cfg, 1u, 0, NULL, NULL);
        if (pos)
            pos[j] = T.rd.i;
    }
}

static uint32_t GP[20000];

/* freeze: the glitch head cycles a window of NPIQ_TAPE_FREEZE positions from the flow head's, period 1 024 at 100 %,
 * 2 048 at 50 %; the level 1 at p 127; the output repeats (within the interpolator's memory) */
static void test_glitch_freeze(void)
{
    uint32_t j, bad = 0, w0, s;
    float worst = 0.0f;
    for (s = 0; s < 2u; s++) {
        sl_loop(20000u, 0u, 0u);
        if (s) {
            sl_cfg = cfg(50u, 0u, 100u, 0u);
            urun(&T, 1000u, 256u, &sl_cfg, 1u, 0, NULL, NULL);   /* the glide done */
        }
        T.glitch_req = gword(NPIQ_GLITCH_FREEZE, 0u, 127u, 0u, 0u, 1u);
        gsteps(1u, NULL);
        T_CHECK(T.gon && T.gn == NPIQ_TAPE_FREEZE && tape_dist_t(T.rd.i, T.gws) <= 1u && T.glitches == 1u &&
                    T.glitch_mode == 2u,
                "frozen (window %u at %u, head at %u)", (unsigned)T.gn, (unsigned)T.gws, (unsigned)T.rd.i);
        w0 = T.glitch_wraps;
        gsteps(s ? 9000u : 6000u, GP);
        for (j = 0; j + (s ? 2048u : 1024u) < (s ? 9000u : 6000u); j++)
            bad += GP[j] != GP[j + (s ? 2048u : 1024u)];
        T_CHECK(bad == 0u && T.glitch_wraps - w0 >= (s ? 4u : 5u), "%s: the head repeats with period %u (%u wraps)",
                s ? "50 %" : "100 %", s ? 2048u : 1024u, (unsigned)(T.glitch_wraps - w0));
        T_CHECK(T.sg == 1.0f && T.gk == 1.0f, "level 1 at p 127 (%g)", (double)T.sg);
    }
    /* the output repeats: two periods 2 048 frames apart, after the first */
    sl_loop(20000u, 0u, 0u);
    T.glitch_req = gword(NPIQ_GLITCH_FREEZE, 0u, 127u, 0u, 0u, 1u);
    urun(&T, 20000u, 256u, &sl_cfg, 1u, 0, OUT, NULL);
    for (j = 8000u; j < 16000u; j++) {
        float d = fabsf(OUT[j] - OUT[j + 2048u]);
        worst = d > worst ? d : worst;
    }
    T_CHECK(worst < 1e-4f, "the frozen output repeats every 2 048 frames (worst %.2e)", (double)worst);
}

/* repeat: the window n (clamped to [2 XF, len]); n >= len: no window (no wraps) */
static void test_glitch_repeat(void)
{
    static const uint32_t ns[5] = { 300u, 5000u, 30000u, 10u, 0u };
    static const uint32_t want[5] = { 300u, 5000u, 20000u, NPIQ_GLITCH_MIN, NPIQ_GLITCH_MIN };
    uint32_t c, j, bad;
    for (c = 0; c < 5u; c++) {
        sl_loop(20000u, 0u, 0u);
        T.glitch_req = gword(NPIQ_GLITCH_REPEAT, ns[c], 127u, 0u, 0u, 1u);
        gsteps(1u, NULL);
        T_CHECK(T.gn == want[c], "window %u -> %u (%u)", (unsigned)ns[c], (unsigned)want[c], (unsigned)T.gn);
        if (want[c] < 20000u) {
            uint32_t ws = T.gws, w0 = T.glitch_wraps;
            gsteps(4000u, GP);
            for (j = 0, bad = 0; j < 4000u; j++)
                bad += tape_dist_t(GP[j], ws) >= want[c] + 2u * NPIQ_TAPE_XF;
            for (j = 400u; j + want[c] < 4000u; j++)
                bad += GP[j] != GP[j + want[c]];
            T_CHECK(bad == 0u && T.glitch_wraps - w0 + 1u >= 4000u / want[c],
                    "the head stays in its window, period %u (%u wraps)", (unsigned)want[c],
                    (unsigned)(T.glitch_wraps - w0));
        } else {
            gsteps(4000u, NULL);
            T_CHECK(T.glitch_wraps == 0u, "the whole loop: no wraps");
        }
    }
    /* field saturation: 131 071 at most in the word */
    T_CHECK(NPIQ_GLITCH_WIN(NPIQ_GLITCH_WORD(200000u, 0u, 2u, 0u, 0u, 0u)) == 131071u &&
                NPIQ_GLITCH_P(NPIQ_GLITCH_WORD(0u, 127u, 0u, 0u, 0u, 0u)) == 127u &&
                NPIQ_GLITCH_COUNT(NPIQ_GLITCH_WORD(0u, 0u, 0u, 0u, 0u, 17u)) == 1u,
            "the word's fields (G6)");
    /* the TAPE reversed: the window below the start, played downward */
    sl_loop(20000u, 0u, 1u);
    T.glitch_req = gword(NPIQ_GLITCH_REPEAT, 300u, 127u, 0u, 0u, 1u);
    gsteps(1u, NULL);
    {
        uint32_t ws = T.gws;
        T_CHECK(tape_dist_t(T.fl.i + 1u, ws) == 299u || tape_dist_t(T.fl.i + 2u, ws) == 299u,
                "reversed: the window ends at the start (%u, flow %u)", (unsigned)ws, (unsigned)T.fl.i);
        gsteps(3000u, GP);
        for (j = 0, bad = 0; j < 3000u; j++)
            bad += tape_dist_t(GP[j], ws) >= 300u + 2u * NPIQ_TAPE_XF;
        T_CHECK(bad == 0u && T.glitch_wraps >= 9u, "reversed: in its window (%u wraps)", (unsigned)T.glitch_wraps);
    }
}

/* entry, wraps and release on a sine loop: no step beyond 06-01's restart bound; and the release lands on the flow
 * head, which kept time: the same position as a run with no gesture (slices and loop starts included) */
static void test_glitch_return(void)
{
    uint32_t r, posi[2], rel_i[2] = { 0u, 1u };
    float posf[2], rel_f[2] = { 0.0f, 0.0f }, steady = 0.3f * powf(6.2831853f * 437.0f / FS, 2.0f), worst;
    for (r = 0; r < 2u; r++) {
        uint32_t j, t0;
        sl_loop(12000u, 0u, 0u);
        T.seam = 1.0f;                    /* sl_loop writes one sample through the loop start: not a continuous seam */
        t0 = ufr;
        for (j = 0; j < 20u; j++)
            sch_add(t0 + 3000u + j * 4321u, j * 3u, 40u + j * 4u);
        if (r) {
            urun(&T, 1000u, 256u, &sl_cfg, 1u, 0, OUT, NULL);
            T.glitch_req = gword(NPIQ_GLITCH_REPEAT, 700u, 127u, 0u, 0u, 1u);
            urun(&T, 30000u, 256u, &sl_cfg, 1u, 0, OUT + 1000u, NULL);
            T.glitch_req = gword(NPIQ_GLITCH_FREEZE, 0u, 127u, 1u, 0u, 1u);   /* another key: a re-take */
            urun(&T, 30000u, 256u, &sl_cfg, 1u, 0, OUT + 31000u, NULL);
            T.glitch_req = GNONE();
            urun(&T, 200u, 256u, &sl_cfg, 1u, 0, OUT + 61000u, NULL);
            rel_i[1] = T.rd.i;
            rel_f[1] = T.rd.f;
            urun(&T, 28800u, 256u, &sl_cfg, 1u, 0, OUT + 61200u, NULL);
            /* the bound: 06-01's restart bound, or the run's own without the gesture (sl_loop writes one sample
             * through the loop start, so the flow crosses a step at 0 | 1 in both runs: 06-03-EVIDENCE) */
            float b = 0.6f / (2.0f * NPIQ_TAPE_XF) + 1.5f * steady, b0 = d2max(OUT2, 200u, 90000u);
            b = b0 > b ? b0 : b;
            worst = d2max(OUT, 200u, 90000u);
            printf("    entry, %u wraps, a re-take, release: 2nd difference %.5f (bound %.5f; no gesture %.5f)\n",
                   (unsigned)T.glitch_wraps, worst, b, b0);
            T_CHECK(worst <= b && T.glitch_wraps > 30u && !T.gon &&
                        T.glitches == 2u,
                    "no step at entry, wraps, re-take, release (%.5f)", (double)worst);
        } else {
            urun(&T, 61200u, 256u, &sl_cfg, 1u, 0, OUT2, NULL);
            rel_i[0] = T.rd.i;
            rel_f[0] = T.rd.f;
            urun(&T, 28800u, 256u, &sl_cfg, 1u, 0, OUT2 + 61200u, NULL);
        }
        posi[r] = T.rd.i;
        posf[r] = T.rd.f;
        T_CHECK(T.slices == 20u, "the slices taken (%u)", (unsigned)T.slices);
    }
    T_CHECK(rel_i[0] == rel_i[1] && rel_f[0] == rel_f[1], "the release lands on the flow head: %u + %g, without %u + %g",
            (unsigned)rel_i[1], (double)rel_f[1], (unsigned)rel_i[0], (double)rel_f[0]);
    T_CHECK(posi[0] == posi[1] && posf[0] == posf[1], "the flow kept time: %u + %g with the gesture, %u + %g without",
            (unsigned)posi[1], (double)posf[1], (unsigned)posi[0], (double)posf[0]);
}

/* G1: the gesture's level and the flow's slice gain: a slice at vel 40, a gesture at p 127 (level 1 in XF), a slice
 * during it (the flow's gain only), the release (back to the flow's, in XF); no step */
static void test_glitch_gain(void)
{
    uint32_t h, ok = 1;
    float steady = 0.3f * powf(6.2831853f * 437.0f / FS, 2.0f), worst;
    sl_loop(12000u, 0u, 0u);
    sch_add(ufr + 10u, 2u, 40u);
    urun(&T, 400u, 2u, &sl_cfg, 1u, 0, OUT, NULL);
    T_CHECK(T.sg == 40.0f / 127.0f, "the slice's level (%g)", (double)T.sg);
    T.glitch_req = gword(NPIQ_GLITCH_FREEZE, 0u, 127u, 0u, 0u, 1u);
    gsteps(1u, NULL);
    for (h = 1; h < NPIQ_TAPE_XF; h++) {
        ok &= T.sg != 1.0f;
        gsteps(1u, NULL);
    }
    T_CHECK(ok && T.sg == 1.0f && T.sg_flow == 40.0f / 127.0f, "the gesture's level 1 in XF; the flow's kept (%g)",
            (double)T.sg_flow);
    sch_add(ufr + 10u, 5u, 90u);
    urun(&T, 400u, 2u, &sl_cfg, 1u, 0, NULL, NULL);
    T_CHECK(T.sg == 1.0f && T.sg_flow == 90.0f / 127.0f && T.slices == 2u, "a slice during it: the flow's gain only");
    T.glitch_req = GNONE();
    gsteps(NPIQ_TAPE_XF, NULL);
    T_CHECK(T.sg == 90.0f / 127.0f && !T.gon, "released: the flow's level (%g)", (double)T.sg);
    /* the same with the output watched */
    sl_loop(12000u, 0u, 0u);
    sch_add(ufr + 10u, 2u, 40u);
    urun(&T, 400u, 256u, &sl_cfg, 1u, 0, OUT, NULL);
    T.glitch_req = gword(NPIQ_GLITCH_REPEAT, 900u, 127u, 0u, 0u, 1u);
    urun(&T, 6000u, 256u, &sl_cfg, 1u, 0, OUT + 400u, NULL);
    T.glitch_req = GNONE();
    urun(&T, 3000u, 256u, &sl_cfg, 1u, 0, OUT + 6400u, NULL);
    worst = d2max(OUT, 200u, 9400u);
    T_CHECK(worst < 0.6f / (2.0f * NPIQ_TAPE_XF) + 1.5f * steady, "levels 40/127 -> 1 -> 40/127: no step (%.5f)",
            (double)worst);
}

/* G2: a loop start and a slice during a gesture move the flow head only: no crossfade, the old head untouched */
static void test_glitch_flow(void)
{
    uint32_t L = 12000u, j, moved = 0;
    npiq_tape_head o;
    sl_loop(L, 0u, 0u);
    T.glitch_req = gword(0u, 0u, 127u, 0u, 1u, 1u);   /* half speed: no window, no wraps */
    gsteps(2u * NPIQ_TAPE_XF, NULL);
    sch_add(ufr + 2u, 6u, 100u);
    o = T.old;
    for (j = 0; j < 4u; j++) {
        gsteps(1u, NULL);
        moved |= T.xf != 0u || T.old.i != o.i || T.old.f != o.f;
    }
    T_CHECK(!moved && T.slices == 1u && T.fl.i == ((6u * L) >> 3) + 3u && T.slice_late == 0u,
            "a slice moves the flow head only (flow %u, no crossfade)", (unsigned)T.fl.i);
    {
        uint32_t p0 = T.passes;
        o = T.old;
        for (j = 0; j < 30000u && T.passes == p0; j++)
            gsteps(1u, NULL);
        T_CHECK(T.passes == p0 + 1u && T.fl.i == NPIQ_TAPE_HEAD + 1u && T.gon && T.xf == 0u &&
                    T.old.i == o.i && T.old.f == o.f && T.sg_flow == 1.0f,
                "the loop start: the flow head at HEAD, silently (%u)", (unsigned)T.fl.i);
    }
}

/* reverse, half, stacking, the press count */
static void test_glitch_keys(void)
{
    uint32_t g0, x0;
    sl_loop(20000u, 0u, 0u);
    T.glitch_req = gword(0u, 0u, 127u, 0u, 1u, 1u);
    gsteps(1u, NULL);
    T_CHECK(T.gon && T.gk == 0.5f && T.gn == 0u && T.glitch_mode == 9u, "half at p 127: x 0.5 (%g)", (double)T.gk);
    T.glitch_req = gword(0u, 0u, 64u, 0u, 1u, 0u);
    x0 = T.glitches;
    gsteps(1u, NULL);
    T_CHECK(T.gk == 1.0f - 64.0f * (1.0f / 254.0f) && T.glitches == x0 && T.xf == 0u,
            "half at p 64: x %g, no re-take", (double)T.gk);
    T.glitch_req = gword(0u, 0u, 127u, 1u, 0u, 0u);
    gsteps(1u, NULL);
    T_CHECK(T.gk == -1.0f && T.glitch_mode == 5u, "reverse: x -1");
    T.glitch_req = gword(NPIQ_GLITCH_REPEAT, 400u, 127u, 1u, 1u, 1u);
    gsteps(1u, NULL);
    T_CHECK(T.gk == -0.5f && T.gn == 400u && T.glitch_mode == 15u, "repeat + reverse + half");
    g0 = T.glitches;
    gsteps(10u, NULL);
    T_CHECK(T.glitches == g0, "the same word: taken once");
    T.glitch_req = gword(NPIQ_GLITCH_REPEAT, 400u, 127u, 1u, 1u, 1u);   /* the same key again: a fresh press */
    gsteps(NPIQ_TAPE_XF + 1u, NULL);      /* (a wrap's crossfade may run: the take waits for it) */
    T_CHECK(T.glitches == g0 + 1u, "a fresh press re-takes the window");
    T.glitch_req = gword(NPIQ_GLITCH_FREEZE, 400u, 127u, 1u, 1u, 0u);   /* another mode, same count: a re-take */
    gsteps(NPIQ_TAPE_XF + 1u, NULL);
    T_CHECK(T.glitches == g0 + 2u && T.gn == NPIQ_TAPE_FREEZE, "another mode re-takes");
    T.glitch_req = gword(3u, 500u, 127u, 0u, 0u, 1u);   /* mode 3 (unused): a repeat (RT-01) */
    gsteps(NPIQ_TAPE_XF + 1u, NULL);
    T_CHECK(T.gn == 500u && T.glitch_mode == 3u, "mode 3 plays as repeat (%u)", (unsigned)T.glitch_mode);
    /* the release from a reversed gesture: the old head fades out moving at the gesture's speed (backward) */
    T.glitch_req = gword(0u, 0u, 127u, 1u, 0u, 1u);
    gsteps(2u * NPIQ_TAPE_XF, NULL);
    T.glitch_req = GNONE();
    gsteps(1u, NULL);
    {
        uint32_t o0 = T.old.i, x0 = T.xf;
        gsteps(1u, NULL);
        T_CHECK(x0 != 0u && !T.gon && T.old.i == (o0 == 0u ? T.len - 1u : o0 - 1u),
                "the old head keeps the gesture's direction (%u -> %u)", (unsigned)o0, (unsigned)T.old.i);
    }
    /* a word arriving while a crossfade runs: held to its end, counted late */
    {
        uint32_t g1, l0 = T.glitch_late, h;
        gsteps(2u * NPIQ_TAPE_XF, NULL);
        sch_add(ufr + 2u, 3u, 100u);      /* a slice: its crossfade starts */
        gsteps(2u, NULL);
        T_CHECK(T.xf != 0u && !T.gon, "a crossfade runs");
        g1 = T.glitches;
        T.glitch_req = gword(NPIQ_GLITCH_REPEAT, 600u, 127u, 0u, 0u, 1u);
        for (h = 0; h < NPIQ_TAPE_XF + 4u && T.glitches == g1; h++)
            gsteps(1u, NULL);
        T_CHECK(T.glitch_late == l0 + 1u && T.glitches == g1 + 1u && h >= NPIQ_TAPE_XF - 2u,
                "held to the crossfade's end (%u samples), counted late", (unsigned)h);
    }
}

/* G4 and the skips: empty, first pass, stopped, erasing (once a press); a stop, an erase or a panic end a gesture,
 * and the same press is not taken again */
static void test_glitch_skips(void)
{
    npiq_tape_cfg c = cfg(100u, 0u, 0u, 100u);
    uattach(&T, LINE);
    lper = 20000u; lph = 0u;
    xk = X_ZERO;
    T.glitch_req = gword(NPIQ_GLITCH_FREEZE, 0u, 127u, 0u, 0u, 1u);
    urun(&T, 4000u, 256u, &c, 1u, 0, NULL, NULL);
    T.glitch_req = gword(NPIQ_GLITCH_FREEZE, 0u, 127u, 0u, 1u, 0u);   /* a change, not a press */
    urun(&T, 4000u, 256u, &c, 1u, 0, NULL, NULL);
    T_CHECK(T.glitch_skips == 1u && !T.gon, "empty: one skip a press (%u)", (unsigned)T.glitch_skips);
    sl_loop(12000u, 0u, 0u);
    urun(&T, 200u, 256u, &sl_cfg, 0u, 0, NULL, NULL);   /* stopped */
    T.glitch_req = gword(NPIQ_GLITCH_REPEAT, 500u, 127u, 0u, 0u, 1u);
    urun(&T, 200u, 256u, &sl_cfg, 0u, 0, NULL, NULL);
    T_CHECK(T.glitch_skips == 1u && !T.gon && T.glitches == 0u, "stopped: skipped");
    /* stop during a gesture: ends, and the held press does not come back at the restart */
    sl_loop(12000u, 0u, 0u);
    T.glitch_req = gword(NPIQ_GLITCH_REPEAT, 500u, 127u, 0u, 0u, 1u);
    urun(&T, 200u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T_CHECK(T.gon, "on");
    urun(&T, 200u, 256u, &sl_cfg, 0u, 0, NULL, NULL);
    T_CHECK(!T.gon && T.glitch_mode == 0u && T.gdead, "a stop ends it");
    urun(&T, 400u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T_CHECK(!T.gon && T.glitches == 1u, "restarted: the same press not taken again");
    T.glitch_req = gword(NPIQ_GLITCH_REPEAT, 500u, 127u, 0u, 0u, 1u);
    urun(&T, 200u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T_CHECK(T.gon && T.glitches == 2u, "a new press: taken");
    /* panic */
    npiq_tape_begin(&T, 1u, 1u, &sl_cfg);
    T_CHECK(!T.gon && T.gdead, "a panic ends it");
    urun(&T, 400u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T_CHECK(!T.gon && T.glitches == 2u, "the same press not taken again after a panic");
    /* erase */
    T.glitch_req = gword(NPIQ_GLITCH_FREEZE, 0u, 127u, 0u, 0u, 1u);
    urun(&T, 200u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T.erase_req = T.erase_req + 1u;
    urun(&T, 2000u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T_CHECK(!T.gon && T.len == 0u && T.glitches == 3u, "an erase ends it");
    T.glitch_req = gword(NPIQ_GLITCH_FREEZE, 0u, 127u, 0u, 0u, 1u);
    urun(&T, 200u, 256u, &sl_cfg, 1u, 0, NULL, NULL);
    T_CHECK(T.glitch_skips == 1u && !T.gon, "erased: skipped (%u)", (unsigned)T.glitch_skips);
}

/* G3 and 7a: a freeze while overdubbing (dub 100, input 100, the TAPE's own playback fed back): the write head moves
 * as with no gesture, the output stays finite; the dropout where the write head crosses the frozen window is
 * measured (the zone and the head gap fade the glitch head as they fade the flow) */
static void test_glitch_rec(void)
{
    uint32_t i, ph, longest = 0, faded = 0, n = 3u * 12000u, bad = 0;
    npiq_tape_cfg c;
    for (ph = 0; ph < 8u; ph++) {         /* the freeze at 8 phases against the write head, at 141 % and 50 %: the
                                           * glitch head moves against the write head (at 100 % it keeps its distance) */
        uint32_t run = 0;
        c = cfg(ph & 1u ? 50u : 141u, 0u, 100u, 100u);
        sl_loop(12000u, 1u, 0u);
        xk = X_SINE; xa = 0.2f; xf = 211.0f;
        urun(&T, 2000u + ph * 1536u, 256u, &c, 1u, 1, NULL, NULL);
        T.glitch_req = gword(NPIQ_GLITCH_FREEZE, 0u, 127u, 0u, 0u, 1u);
        for (i = 0; i < n; i++) {         /* a half-rate sample a step: the gain (gate x windows) watched */
            uint32_t w = T.w;
            urun(&T, 2u, 2u, &c, 1u, 1, OUT + 2u * i, NULL);
            bad += !isfinite(OUT[2u * i]) || (T.w != w + 1u && T.w != 1u);
            if (i > 100u && T.g < 0.5f) {
                run++;
                faded++;
                longest = run > longest ? run : longest;
            } else {
                run = 0;
            }
        }
        bad += !T.gon;
    }
    printf("    frozen while overdubbing at 141 %% and 50 %%, 8 phases: the gain under 1/2 for at most %u half-rate samples in a row, "
           "%u of %u; %u clamps\n", (unsigned)longest, (unsigned)faded, (unsigned)(8u * n), (unsigned)T.clamps);
    T_CHECK(bad == 0u, "finite, the write head one a sample, still frozen");
    {   /* G3: while recording, the glitch head reads nothing the split could change: blocks 256, 7, random alike */
        static const uint32_t bl[3] = { 256u, 7u, 0u };
        uint32_t b, j, diff = 0;
        for (b = 0; b < 3u; b++) {
            c = cfg(141u, 0u, 100u, 100u);
            rng_s = 99u;
            sl_loop(12000u, 1u, 0u);
            xk = X_SINE; xa = 0.2f; xf = 211.0f;
            urun(&T, 3000u, 256u, &c, 1u, 1, NULL, NULL);
            T.glitch_req = gword(NPIQ_GLITCH_FREEZE, 0u, 127u, 0u, 0u, 1u);
            urun(&T, 60000u, bl[b], &c, 1u, 1, b ? OUT2 : OUT, NULL);
            if (b)
                for (j = 0; j < 60000u; j++)
                    diff += OUT[j] != OUT2[j];
        }
        T_CHECK(diff == 0u, "frozen while overdubbing: every block split alike (%u differ)", (unsigned)diff);
    }
    T_CHECK(faded > 0u && longest < NPIQ_TAPE_FREEZE + NPIQ_TAPE_XF,
            "the dropout under the write head is bounded (%u half-rate samples)", (unsigned)longest);
}

/* block independence: the word changed at even frames, calls split there; every block size gives the same output,
 * bit for bit */
static void grun(uint32_t block, float *out)
{
    static const uint32_t at[8] = { 3000u, 9000u, 14000u, 20000u, 26000u, 30000u, 36000u, 46000u };
    uint32_t j, done = 0, words[8];
    rng_s = 777u;
    sl_loop(12000u, 0u, 0u);
    gcnt = 0;
    words[0] = gword(NPIQ_GLITCH_FREEZE, 0u, 127u, 0u, 0u, 1u);
    words[1] = gword(NPIQ_GLITCH_REPEAT, 2756u, 127u, 0u, 0u, 1u);
    words[2] = gword(NPIQ_GLITCH_REPEAT, 345u, 127u, 0u, 0u, 1u);
    words[3] = gword(NPIQ_GLITCH_REPEAT, 345u, 127u, 1u, 0u, 0u);
    words[4] = gword(0u, 0u, 127u, 0u, 1u, 1u);
    words[5] = GNONE();
    words[6] = gword(NPIQ_GLITCH_REPEAT, 1378u, 127u, 1u, 1u, 1u);
    words[7] = GNONE();
    for (j = 0; j < 20u; j++)
        sch_add(ufr + 1500u + j * 2777u, j, 60u + j);
    for (j = 0; j <= 8u; j++) {
        uint32_t end = j < 8u ? at[j] : 56000u;
        urun(&T, end - done, block, &sl_cfg, 1u, 0, out + done, NULL);
        done = end;
        if (j < 8u)
            T.glitch_req = words[j];
    }
}

static void test_glitch_split(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 1000u, 0u };
    uint32_t b, i, diff;
    grun(256u, OUT);
    for (b = 0; b < 5u; b++) {
        grun(blocks[b], OUT2);
        for (i = 0, diff = 0; i < 56000u; i++)
            diff += OUT[i] != OUT2[i];
        T_CHECK(diff == 0u, "block %u: bit for bit with 256 (%u differ)", (unsigned)blocks[b], (unsigned)diff);
    }
    T_CHECK(T.glitches == 5u && T.glitch_wraps > 10u, "the gestures ran (%u, %u wraps)", (unsigned)T.glitches,
            (unsigned)T.glitch_wraps);
}

/* the engine: npiq_glitch_push writes the word; the TAPE off: nothing */
static void test_glitch_engine(void)
{
    eng(&E, fe, fr_, &T, LINE, 0u);
    npiq_glitch_push(&E, NPIQ_GLITCH_WORD(300u, 127u, 2u, 1u, 0u, 3u));
    T_CHECK(T.glitch_req == NPIQ_GLITCH_WORD(300u, 127u, 2u, 1u, 0u, 3u), "the word written");
    npiq_render(&E, LR, 256u, NPIQ_MASTER_UNITY);
    T_CHECK(T.glitch_skips == 1u && !T.gon, "an empty TAPE: a skip");
    memset(&E2, 0, sizeof E2);
    npiq_init_instrument(&E2, 1u, 12000u, NULL);
    npiq_glitch_push(&E2, 1u);
    T_CHECK(E2.tape == NULL, "no TAPE: nothing written");
}

int main(void)
{
    T_RUN(test_attach);
    T_RUN(test_settings);
    T_RUN(test_pass_limits);
    T_RUN(test_ramps);
    T_RUN(test_first_pass);
    T_RUN(test_overdub);
    T_RUN(test_clamp);
    T_RUN(test_punch_out);
    T_RUN(test_punch);
    T_RUN(test_alignment);
    T_RUN(test_passband);
    T_RUN(test_wrap_taps);
    T_RUN(test_glide);
    T_RUN(test_seam);
    T_RUN(test_gap);
    T_RUN(test_reverse);
    T_RUN(test_split);
    T_RUN(test_cut_and_erase);
    T_RUN(test_nan);
    T_RUN(test_denormal);
    T_RUN(test_stopped);
    T_RUN(test_mix_skip);
    T_RUN(test_empty_bitexact);
    T_RUN(test_loop_word);
    T_RUN(test_engine);
    T_RUN(test_mute_records);
    T_RUN(test_engine_wiring);
    T_RUN(test_slice_start);
    T_RUN(test_slice_landing);
    T_RUN(test_slice_late);
    T_RUN(test_slice_near);
    T_RUN(test_slice_skips);
    T_RUN(test_slice_gain);
    T_RUN(test_slice_loop);
    T_RUN(test_slice_engine);
    T_RUN(test_glitch_freeze);
    T_RUN(test_glitch_repeat);
    T_RUN(test_glitch_return);
    T_RUN(test_glitch_gain);
    T_RUN(test_glitch_flow);
    T_RUN(test_glitch_keys);
    T_RUN(test_glitch_skips);
    T_RUN(test_glitch_rec);
    T_RUN(test_glitch_split);
    T_RUN(test_glitch_engine);
    return T_EXIT();
}
