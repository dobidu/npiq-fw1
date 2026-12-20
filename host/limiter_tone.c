/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: a test signal through the master limiter (core/mix/limiter.c), for its aliasing measurement
 * (tools/alias/limiter_aliasing.py, plan 05-01). Writes the left channel as raw little-endian float32.
 *
 *   limiter_tone sine F DB SECONDS OUT     a sine at F Hz, DB over the threshold, the same on L and R
 *   limiter_tone kick DB SECONDS OUT       55 Hz, exponential decay tau = 150 ms, peak DB over the threshold
 *   (append "bypass" to write the signal without the limiter) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/mix/limiter.h"

#define FS (24e6 / 544.0)
#define BLK 256u

int main(int argc, char **argv)
{
    static float x[2u * BLK];
    npiq_limiter l;
    double f = 55.0, db, a, ph = 0.0;
    unsigned long n, i, done = 0;
    int kick, bypass, k = 2;
    FILE *o;
    if (argc < 5)
        return 2;
    kick = strcmp(argv[1], "kick") == 0;
    if (!kick) {
        if (argc < 6)
            return 2;
        f = atof(argv[k++]);
    }
    db = atof(argv[k++]);
    n = (unsigned long)(atof(argv[k++]) * FS);
    o = fopen(argv[k++], "wb");
    bypass = argc > k && strcmp(argv[k], "bypass") == 0;
    if (!o)
        return 1;
    a = NPIQ_LIM_THR * pow(10.0, db / 20.0);
    npiq_limit_init(&l);
    while (done < n) {
        unsigned long m = n - done < BLK ? n - done : BLK;
        for (i = 0; i < m; i++) {
            double t = (double)(done + i) / FS, env = kick ? exp(-t / 0.150) : 1.0;
            float v = (float)(a * env * sin(ph));
            ph += 2.0 * 3.14159265358979323846 * f / FS;
            if (ph > 2.0 * 3.14159265358979323846)
                ph -= 2.0 * 3.14159265358979323846;
            x[2u * i] = x[2u * i + 1u] = v;
        }
        if (!bypass)
            npiq_limit(&l, x, (uint32_t)m);
        for (i = 0; i < m; i++)
            fwrite(&x[2u * i], sizeof(float), 1, o);
        done += m;
    }
    return fclose(o) != 0;
}
