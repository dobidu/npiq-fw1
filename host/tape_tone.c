/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: the TAPE alone (core/tape, as built), for its aliasing audit (tools/alias/tape_aliasing.py,
 * plan 06-01, docs/ALIASING.md "Phase 6"). Writes raw little-endian float32.
 *
 *   tape_tone rec  F AMP SECONDS OUT   a stereo sine at F Hz, amplitude AMP (1.0 = full scale), recorded from frame 0
 *                                      (a first pass: dub 0, input 100 %); writes the line written, at Fs/2, in tap
 *                                      units (the line / 16384)
 *   tape_tone play F SPEED SECONDS OUT the line filled with a sine at F Hz (at Fs/2), amplitude 0.25 (-12 dBFS), the
 *                                      whole line a loop; played at SPEED % (negative: reversed) from a loop start at
 *                                      frame 0; writes the TAPE's output at Fs, SECONDS long */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "../core/tape/tape.h"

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

int main(int argc, char **argv)
{
    static float mix[2u * BLK];
    npiq_tape_cfg c;
    double f, a, sec;
    unsigned long n, done = 0, i;
    FILE *o;
    if (argc < 6)
        return 2;
    f = atof(argv[2]);
    a = atof(argv[3]);
    sec = atof(argv[4]);
    n = (unsigned long)(sec * FS);
    if (!npiq_tape_attach(&T, line, NPIQ_TAPE_LEN))
        return 1;
    o = fopen(argv[5], "wb");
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
    } else {                                 /* play */
        int speed = atoi(argv[3]);
        for (i = 0; i < NPIQ_TAPE_LEN; i++)
            line[i] = (int16_t)lrint(0.25 * NPIQ_TAPE_SCALE * sin(2.0 * TAPE_PI * f * (double)i / (FS / 2.0)));
        cfg_of(&c, speed);
        T.len = NPIQ_TAPE_LEN;               /* a loop already recorded: the whole line (host only) */
        for (i = 0; i < 2u * BLK; i++)
            mix[i] = 0.0f;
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
