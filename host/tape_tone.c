/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: the TAPE alone (core/tape, as built), for its aliasing audit (tools/alias/tape_aliasing.py,
 * plan 06-01, docs/ALIASING.md "Phase 6"). Writes raw little-endian float32.
 *
 *   tape_tone rec  F AMP SECONDS OUT   a stereo sine at F Hz, amplitude AMP (1.0 = full scale), recorded from frame 0
 *                                      (a first pass: dub 0, input 100 %); writes the line written, at Fs/2, in tap
 *                                      units (the line / 16384)
 *   tape_tone play F SPEED SECONDS OUT the line filled with a sine at F Hz (at Fs/2), amplitude 0.25 (-12 dBFS), the
 *                                      whole line a loop; played at SPEED % (negative: reversed) from a loop start at
 *                                      frame 0; writes the TAPE's output at Fs, SECONDS long
 *   tape_tone glitch F SPEED REV SECONDS OUT
 *                                      as play, with a glitch word of half speed (intensity 127: k = 0.5), reversed
 *                                      too if REV is 1, written to glitch_req before the first call: the take, the
 *                                      glide and the gain's ramp are the core's own (plan 06-05 P2)
 *   tape_tone jump SEED OUT            plan 06-05 J1: a sine loop (-12 dBFS, 1 935 periods in 42 692 half-rate
 *                                      samples, a continuous seam) at 100 %, one half-rate sample a call: 64 slice
 *                                      jumps; 8 presses of repeat 1/16 (2 668) until 64 wraps; armed at dub 50 %,
 *                                      input 50 % (the bus: the TAPE's own playback), 16 slices, 8 of them starting
 *                                      behind the write head (slice_near); then disarmed mid-loop and one loop more.
 *                                      Writes the output at Fs to OUT and each jump (kind, frame) to OUT.idx, with
 *                                      the arm and where the punch-in and punch-out positions are read back */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "../core/tape/tape.h"
#include "../core/seq/seq.h"

#define FS (24e6 / 544.0)
#define BLK NPIQ_TAPE_CHUNK
#define TAPE_PI 3.14159265358979323846

static int16_t line[NPIQ_TAPE_LEN];
static npiq_tape T;

static void cfg_of(npiq_tape_cfg *c, int speed)
{
    int v = speed < 0 ? -speed : speed, i;
    c->speed = (int8_t)(v - 100);
    c->rev = speed < 0;
    c->dub = 0;
    c->input_off = 0;
    for (i = 0; i < 12; i++)
        c->pad[i] = 0;
}

/* plan 06-05 J1 */
#define J_LEN   42692u               /* 16 steps at 124 BPM, half-rate samples */
#define J_PER   1935u                /* sine periods in the loop: 999.8 Hz, a continuous seam */
#define J_WIN   2668u                /* repeat 1/16 at 124 BPM (the UI's glitch_window(2)) */
#define J_WARM  4096u                /* frames before the first jump counted */

static uint32_t rng;
static uint32_t rnd(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static int jump(uint32_t seed, const char *out)
{
    static float mix[4];
    static char ipath[4096];
    npiq_tape_cfg c;
    npiq_event ev;
    FILE *o, *ix;
    uint32_t i, done = 0, next, phase = 0, press = 0, wraps0 = 0, nslice = 0, ndub = 0, armed_ls = 0,
             nev_loop = 0, ev_at[2] = { 0u, 0u }, ev_k[2] = { 0u, 0u }, nnear = 0,
             pin = NPIQ_TAPE_NOW, pout = NPIQ_TAPE_NOW, out_at = 0, end_at = 0, arm_at = 0;
    rng = seed ? seed : 1u;
    if (!npiq_tape_attach(&T, line, NPIQ_TAPE_LEN))
        return 1;
    for (i = 0; i < J_LEN; i++)
        line[i] = (int16_t)lrint(0.25 * NPIQ_TAPE_SCALE * sin(2.0 * TAPE_PI * (double)J_PER * (double)i / J_LEN));
    T.len = J_LEN;                       /* a loop already recorded (host only) */
    T.seam = 0.0f;                       /* its two sides continuous */
    cfg_of(&c, 100);
    snprintf(ipath, sizeof ipath, "%s.idx", out);
    o = fopen(out, "wb");
    ix = fopen(ipath, "w");
    if (!o || !ix)
        return 1;
    ev.track = NPIQ_TRACK_TAPE;
    ev.inst = 0;
    ev.vel = 127;
    ev.step = 0;
    ev.bounce = 0;
    ev.cents = 0;
    ev.dev = 0;
    ev.offset = 0;
    ev.note = 0;
    next = J_WARM + 2u * (1000u + rnd() % 2000u);
    /* phase 0: slices; 1: presses of repeat (held / released); 2: armed, slices under DUB; 3: disarmed 30 000
     * half-rate samples into the next loop, then one more loop heard (the punch-in and punch-out played back) */
    while (phase < 4u) {
        uint32_t s0 = T.slices, n0 = T.slice_near, w0 = T.glitch_wraps, g0 = T.glitches, p0 = T.passes,
                 on0 = T.gon, ne = 0, r, loop = done % (2u * J_LEN) == 0u ? 0u : 2u;
        if (phase == 0u && done == next) {
            ev.note = (uint8_t)(rnd() % 8u);
            ne = 1;
            next = done + 2u * (1000u + rnd() % 2000u);
        } else if (phase == 1u && done == next) {
            if (!T.gon && T.gpend == NPIQ_TAPE_NO_EV) {   /* a fresh press */
                press++;
                T.glitch_req = NPIQ_GLITCH_WORD(J_WIN, 127u, NPIQ_GLITCH_REPEAT, 0u, 0u, press);
                wraps0 = T.glitch_wraps;
                next = 0xFFFFFFFFu;
            }
        } else if (phase == 2u && nev_loop < 2u && done == ev_at[nev_loop]) {
            ev.note = (uint8_t)ev_k[nev_loop];
            ne = 1;
            nev_loop++;
        }
        if (phase == 2u && done == arm_at) {
            T.rec_req = 1;               /* the punch-in, mid-loop */
            pin = T.w;
            fprintf(ix, "arm %u\n", (unsigned)done);
        }
        if (phase == 3u && done == out_at) {
            T.rec_req = 0;               /* the punch-out */
            pout = T.w;
        }
        npiq_tape_begin(&T, 1u, 0u, &c);
        r = npiq_tape_play(&T, 2u, loop, &ev, ne);
        mix[0] = mix[1] = r ? T.out[0] : 0.0f;
        mix[2] = mix[3] = r ? T.out[1] : 0.0f;
        npiq_tape_rec(&T, mix, 2u);
        fwrite(r ? T.out : mix + 0, sizeof(float), 1, o);   /* r 0: silence */
        {
            float z = r ? T.out[1] : 0.0f;
            fwrite(&z, sizeof z, 1, o);
        }
        if (done >= J_WARM) {
            if (T.slices != s0)
                fprintf(ix, "%s %u\n", T.slice_near != n0 ? "near" : (phase == 2u ? "dub" : "slice"), (unsigned)done);
            if (T.glitch_wraps != w0)
                fprintf(ix, "wrap %u\n", (unsigned)done);
            if (T.glitches != g0)
                fprintf(ix, "enter %u\n", (unsigned)done);
            if (on0 && !T.gon)
                fprintf(ix, "release %u\n", (unsigned)done);
            if (T.passes != p0 && !T.gon)
                fprintf(ix, "loop %u\n", (unsigned)done);
            if (!T.gon && T.xf == 0u && ((pin != NPIQ_TAPE_NOW && T.rd.i == pin + 1u) ||
                                         (pout != NPIQ_TAPE_NOW && T.rd.i == pout + 1u)))   /* a punch read */
                fprintf(ix, "%s %u\n", pin != NPIQ_TAPE_NOW && T.rd.i == pin + 1u ? "punchin" : "punchout",
                        (unsigned)done);
        }
        if (T.slices != s0)
            nslice++;
        if (T.slice_near != n0)
            nnear++;
        done += 2u;
        if (phase == 3u && done == end_at)
            phase = 4;
        if (phase == 0u && nslice >= 64u) {
            phase = 1;
            next = done + 2u * (1000u + rnd() % 2000u);
        } else if (phase == 1u && T.gon && T.glitch_wraps - wraps0 >= 8u && T.glitch_req != NPIQ_GLITCH_WORD(0u, 0u, 0u, 0u, 0u, press)) {
            T.glitch_req = NPIQ_GLITCH_WORD(0u, 0u, 0u, 0u, 0u, press);   /* released (G6) */
            next = press >= 8u ? 0xFFFFFFFFu : done + 2u * (1000u + rnd() % 2000u);
        } else if (phase == 1u && press >= 8u && !T.gon && T.xf == 0u &&
                   T.glitch_req == NPIQ_GLITCH_WORD(0u, 0u, 0u, 0u, 0u, press)) {
            phase = 2;                   /* dub 50 %, input 50 %, set while disarmed (their ramp done) */
            c.dub = 50;
            c.input_off = 50;
            arm_at = done + 256u;        /* then armed: the punch-in, mid-loop */
            nslice = 0;
            armed_ls = 0;
            nev_loop = 2;                /* no event before the next loop start after the arm */
        } else if (phase == 2u && T.rec_req && done % (2u * J_LEN) == 0u) {
            if (armed_ls++ && ndub >= 16u) {
                phase = 3;
                out_at = done + 2u * 30000u;
                end_at = done + 4u * J_LEN;
            } else {                     /* this loop's two events: one under the write head, one at random */
                uint32_t k = 1u + rnd() % 3u, j = ((k * J_LEN) >> 3) + rnd() % NPIQ_TAPE_UNDER;
                ev_k[0] = k;
                ev_at[0] = done + 2u * j;
                ev_k[1] = rnd() % 8u;
                ev_at[1] = done + 2u * (22000u + rnd() % 18000u);
                nev_loop = ndub < 16u ? 0u : 2u;
                ndub += 2u;
            }
        }
    }
    fclose(o);
    fclose(ix);
    printf("tape_tone jump: %u frames, slices %u (near %u, late %u), wraps %u, presses %u, clamps %u; punch-in at %u, "
           "punch-out at %u\n", (unsigned)done, (unsigned)T.slices, (unsigned)nnear, (unsigned)T.slice_late,
           (unsigned)T.glitch_wraps, (unsigned)press, (unsigned)T.clamps, (unsigned)pin, (unsigned)pout);
    return 0;
}

int main(int argc, char **argv)
{
    static float mix[2u * BLK];
    npiq_tape_cfg c;
    double f, a, sec;
    unsigned long n, done = 0, i;
    FILE *o;
    if (argc >= 4 && argv[1][0] == 'j')
        return jump((uint32_t)strtoul(argv[2], NULL, 10), argv[3]);
    if (argc < 6 || (argv[1][0] == 'g' && argc < 7))
        return 2;
    f = atof(argv[2]);
    a = atof(argv[3]);
    sec = atof(argv[argv[1][0] == 'g' ? 5 : 4]);
    n = (unsigned long)(sec * FS);
    if (!npiq_tape_attach(&T, line, NPIQ_TAPE_LEN))
        return 1;
    o = fopen(argv[argv[1][0] == 'g' ? 6 : 5], "wb");
    if (!o)
        return 1;
    if (argv[1][0] == 'r') {                 /* rec */
        cfg_of(&c, 100);
        T.rec_req = 1;
        while (done < n) {
            uint32_t m = n - done < BLK ? (uint32_t)(n - done) : BLK;
            npiq_tape_begin(&T, 1u, 0u, &c);
            (void)npiq_tape_play(&T, m, done == 0 ? 0u : m, 0, 0u);   /* the loop start at frame 0: the first pass */
            for (i = 0; i < m; i++)
                mix[2u * i] = mix[2u * i + 1u] = (float)(a * sin(2.0 * TAPE_PI * f * (double)(done + i) / FS));
            npiq_tape_rec(&T, mix, m);
            done += m;
        }
        for (i = 0; i < T.w; i++) {
            float v = (float)line[i] * (1.0f / NPIQ_TAPE_SCALE);
            fwrite(&v, sizeof v, 1, o);
        }
    } else {                                 /* play, glitch */
        int speed = atoi(argv[3]);
        for (i = 0; i < NPIQ_TAPE_LEN; i++)
            line[i] = (int16_t)lrint(0.25 * NPIQ_TAPE_SCALE * sin(2.0 * TAPE_PI * f * (double)i / (FS / 2.0)));
        cfg_of(&c, speed);
        T.len = NPIQ_TAPE_LEN;               /* a loop already recorded: the whole line (host only) */
        for (i = 0; i < 2u * BLK; i++)
            mix[i] = 0.0f;
        if (argv[1][0] == 'g')               /* the word as the UI writes it, taken by npiq_tape_begin (P2) */
            T.glitch_req = NPIQ_GLITCH_WORD(0u, 127u, NPIQ_GLITCH_NONE, atoi(argv[4]) != 0, 1u, 1u);
        while (done < n) {
            uint32_t m = n - done < BLK ? (uint32_t)(n - done) : BLK;
            npiq_tape_begin(&T, 1u, 0u, &c);
            (void)npiq_tape_play(&T, m, done == 0 ? 0u : m, 0, 0u);
            npiq_tape_rec(&T, mix, m);
            fwrite(T.out, sizeof(float), m, o);
            done += m;
        }
    }
    fclose(o);
    return 0;
}
