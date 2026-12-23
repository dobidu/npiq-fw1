/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: a sine through the FX alone (core/fx), for their aliasing measurement
 * (tools/alias/fx_aliasing.py, plan 05-03, docs/FX.md "Aliasing"). Writes the left channel as raw little-endian
 * float32, after SETTLE seconds (the loop or the tail in a steady state).
 *
 *   fx_tone rt F DB SECONDS OUT            the half-rate round trip alone (decimate, interpolate), settle 0.25 s
 *   fx_tone echo FB F DB SECONDS OUT       the echo alone: 100 ms, feedback FB %, tone open, return 100 %, the sine
 *                                          into the echo send all along; settle 2 s
 *   fx_tone reverb F DB SECONDS OUT        the reverb alone: decay 50, damp 0, return 100 %, the sine into the reverb
 *                                          send all along; settle 1 s
 *   fx_tone burst FB F DB SECONDS OUT      the echo as above, but only a 20 ms Hann-shaped burst of the sine at the
 *                                          start, no settle: each repeat's level (plan 05-07, make demo-close)
 * The output is the wet return only (the sends' own sine is not added). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/fx/fx.h"

#define FS (24e6 / 544.0)
#define BLK 256u
#define PI 3.14159265358979323846

static npiq_fx X;
static int16_t eline[NPIQ_ECHO_LEN], rline[NPIQ_REV_LEN];

int main(int argc, char **argv)
{
    static float x[2u * BLK], se[BLK], sr[BLK];
    static npiq_hb_dec dec;
    static npiq_hb_int up;
    npiq_fx_signal b;
    double f, a, settle = 0.25;
    unsigned long n, done = 0, i, set;
    int k = 2, mode;
    unsigned fb = 0;
    FILE *o;
    if (argc < 6)
        return 2;
    mode = strcmp(argv[1], "rt") == 0 ? 0 : strcmp(argv[1], "echo") == 0 ? 1 : strcmp(argv[1], "reverb") == 0 ? 2 : strcmp(argv[1], "burst") == 0 ? 3 : -1;
    if (mode < 0 || ((mode == 1 || mode == 3) && argc < 7))
        return 2;
    if (mode == 1 || mode == 3)
        fb = (unsigned)atoi(argv[k++]);
    f = atof(argv[k++]);
    a = pow(10.0, atof(argv[k++]) / 20.0);
    if (mode == 1)
        settle = 2.0;
    else if (mode == 2)
        settle = 1.0;
    else if (mode == 3)
        settle = 0.0;
    n = (unsigned long)(atof(argv[k++]) * FS);
    o = fopen(argv[k], "wb");
    if (!o)
        return 1;
    set = (unsigned long)(settle * FS);
    b.echo_time = 89u;                     /* 20 x 2^(89 log2(50) / 255) = 98 ms */
    b.echo_sync = 0u;
    b.echo_fb = (uint8_t)fb;
    b.echo_tone = 0u;
    b.echo_ret = mode == 1 || mode == 3 ? 100u : 0u;
    b.rev_decay = 50u;
    b.rev_damp = 0u;
    b.rev_ret = mode == 2 ? 100u : 0u;
    npiq_fx_init(&X);
    (void)npiq_fx_attach(&X, eline, NPIQ_ECHO_LEN, rline, NPIQ_REV_LEN);
    X.tempo_now = 12000u * 17u;
    npiq_fx_set(&X, &b, 1u);
    while (done < set + n) {
        unsigned long m = set + n - done < BLK ? set + n - done : BLK;
        for (i = 0; i < m; i++) {
            float v = (float)(a * sin(2.0 * PI * f * (double)(done + i) / FS));
            if (mode == 3) {               /* the burst: 20 ms, Hann */
                double t = (double)(done + i) / (0.020 * FS);
                v = t < 1.0 ? (float)((double)v * 0.5 * (1.0 - cos(2.0 * PI * t))) : 0.0f;
            }
            se[i] = mode == 1 || mode == 3 ? v : 0.0f;
            sr[i] = mode == 2 ? v : 0.0f;
            x[2u * i] = x[2u * i + 1u] = 0.0f;
        }
        if (mode == 0) {                   /* the converters alone, the frame parity from 0 as in npiq_fx_run */
            float h = 0.0f;
            for (i = 0; i < m; i++) {
                float v = (float)(a * sin(2.0 * PI * f * (double)(done + i) / FS));
                if ((done + i) & 1u) {
                    dec.s[NPIQ_HB_ODD] = v;
                    x[2u * i] = up.s[NPIQ_HB_ODD];
                } else {
                    h = npiq_hb_down(&dec, v);
                    x[2u * i] = npiq_hb_up(&up, h);
                }
            }
        } else {
            npiq_fx_run(&X, x, se, sr, (uint32_t)m);
        }
        for (i = 0; i < m; i++)
            if (done + i >= set)
                fwrite(&x[2u * i], sizeof(float), 1, o);
        done += m;
    }
    fclose(o);
    return 0;
}
