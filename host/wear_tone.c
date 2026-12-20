/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: a test signal through WEAR alone (core/wear/wear.c), for its aliasing measurement
 * (tools/alias/wear_aliasing.py, plan 05-02). Writes the left channel as raw little-endian float32, after one second
 * of settling (the ramps at rest).
 *
 *   wear_tone WHAT PCT sine F DB SECONDS OUT [plain]
 *   wear_tone WHAT PCT kick DB SECONDS OUT [plain]
 *
 * WHAT: sat, rate, bits, wow, noise, comp (that stage alone at PCT %) or macro (the macro at PCT %, every stage
 * following it). sine: F Hz at DB dBFS, the same on L and R. kick: a 55 Hz burst every 0.5 s, decay tau 150 ms, peak
 * DB dBFS. plain (sat only): the saturation's plain curve, y = dry x + post S(drive x) with the stage's settled
 * coefficients, instead of its ADAA (the side-by-side comparison of docs/WEAR.md "Aliasing"). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/wear/wear.h"

#define FS (24e6 / 544.0)
#define BLK 256u
#define PI 3.14159265358979323846

static float plain(float u)
{
    if (u > 1.5f)
        return 1.0f;
    if (u < -1.5f)
        return -1.0f;
    return u - (4.0f / 27.0f) * u * u * u;
}

int main(int argc, char **argv)
{
    static const char *names[6] = { "sat", "rate", "bits", "wow", "noise", "comp" };
    static float x[2u * BLK];
    static npiq_wear w;
    npiq_master_signal b;
    double f = 55.0, a, ph = 0.0;
    unsigned long n, settle = (unsigned long)FS, i, done = 0;
    int kick, use_plain, k = 3, stage = -1, s;
    unsigned pct;
    FILE *o;
    if (argc < 7)
        return 2;
    for (s = 0; s < 6; s++)
        if (strcmp(argv[1], names[s]) == 0)
            stage = s;
    if (stage < 0 && strcmp(argv[1], "macro") != 0)
        return 2;
    pct = (unsigned)atoi(argv[2]);
    kick = strcmp(argv[3], "kick") == 0;
    k = 4;
    if (!kick) {
        if (argc < 8)
            return 2;
        f = atof(argv[k++]);
    }
    a = pow(10.0, atof(argv[k++]) / 20.0);
    n = (unsigned long)(atof(argv[k++]) * FS);
    o = fopen(argv[k++], "wb");
    use_plain = argc > k && strcmp(argv[k], "plain") == 0;
    if (!o || (use_plain && stage != NPIQ_WEAR_SAT))
        return 1;
    b.wear = (uint8_t)(stage < 0 ? pct : 0u);
    for (s = 0; s < 6; s++)
        b.stage[s] = (uint8_t)(stage < 0 ? NPIQ_WEAR_FOLLOW : (s == stage ? pct : 0u));
    b.pad = 0;
    npiq_wear_init(&w);
    npiq_wear_set(&w, &b);
    while (done < settle + n) {
        unsigned long m = settle + n - done < BLK ? settle + n - done : BLK;
        for (i = 0; i < m; i++) {
            double t = (double)(done + i) / FS, env = 1.0;
            float v;
            if (kick) {
                double tk = fmod(t, 0.5);
                env = exp(-tk / 0.150);
                v = (float)(a * env * sin(2.0 * PI * f * tk));
            } else {
                v = (float)(a * sin(ph));
                ph += 2.0 * PI * f / FS;
                if (ph > 2.0 * PI)
                    ph -= 2.0 * PI;
            }
            x[2u * i] = x[2u * i + 1u] = v;
        }
        if (use_plain && done >= settle) {   /* the settled coefficients, the plain curve */
            for (i = 0; i < 2u * m; i++)
                x[i] = w.s_dry * x[i] + w.s_post * plain(w.s_drive * x[i]);
        } else {
            npiq_wear_run(&w, x, (uint32_t)m);
        }
        if (done >= settle)
            for (i = 0; i < m; i++)
                fwrite(&x[2u * i], sizeof(float), 1, o);
        done += m;
    }
    return fclose(o) != 0;
}
