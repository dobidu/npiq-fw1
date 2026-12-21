/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: PUMP's gain on a TRACK alone (core/pump), for the sideband measurement
 * (tools/alias/pump_aliasing.py, plan 05-04, docs/PUMP.md "Aliasing"). The KIT's kick is the key, the FM TRACK is
 * ducked (amount 100 %); its input is 1.0 every sample, so the output is the gain itself. Writes raw little-endian
 * float32, after 0.5 s (the hits in a steady state).
 *
 *   pump_tone DEPTH ATTACK HOLD RELEASE HITS_PER_S SECONDS OUT     block values 0..100, hits a second */
#include <stdio.h>
#include <stdlib.h>

#include "../core/pump/pump.h"
#include "../core/seq/seq.h"

#define FS (24e6 / 544.0)
#define BLK 256u

static npiq_pump P;

int main(int argc, char **argv)
{
    static float x[BLK];
    npiq_pump_signal b;
    npiq_pump_mask pm;
    npiq_event ev[BLK];
    uint8_t amt[NPIQ_PUMP_TRACKS] = { 0u, 100u, 0u };
    double hps, next = 0.0, settle = 0.5 * FS;
    unsigned long n, done = 0, i;
    FILE *o;
    if (argc < 8)
        return 2;
    b.key = 0u;
    b.depth = (uint8_t)atoi(argv[1]);
    b.attack = (uint8_t)atoi(argv[2]);
    b.hold = (uint8_t)atoi(argv[3]);
    b.release = (uint8_t)atoi(argv[4]);
    b.pad[0] = b.pad[1] = b.pad[2] = 0u;
    hps = atof(argv[5]);
    n = (unsigned long)(atof(argv[6]) * FS) + (unsigned long)settle;
    if (hps <= 0.0 || (o = fopen(argv[7], "wb")) == NULL)
        return 2;
    npiq_pump_init(&P);
    npiq_pump_set(&P, &b);
    npiq_pump_targets_now(&P, b.depth, amt);
    while (done < n) {
        uint32_t m = n - done < BLK ? (uint32_t)(n - done) : BLK, ne = 0, duck;
        for (i = 0; i < m; i++)
            x[i] = 1.0f;
        while (next < (double)(done + m)) {    /* a kick at each hit's sample */
            npiq_event *e = &ev[ne++];
            e->offset = (uint32_t)((unsigned long)next - done);
            e->track = 0u;
            e->inst = 0u;
            e->note = 36u;
            e->vel = 100u;
            e->step = 0u;
            e->bounce = 0u;
            e->cents = 0;
            e->dev = 0;
            next += FS / hps;
        }
        duck = npiq_pump_begin(&P, pm, ev, ne, 0u, m);
        if (duck & 2u)
            npiq_pump_duck(&P, pm, x, m, 0u, 1u);
        npiq_pump_end(&P, pm, m);
        for (i = 0; i < m; i++)
            if (done + i >= (unsigned long)settle)
                fwrite(&x[i], 4, 1, o);
        done += m;
    }
    return fclose(o) != 0;
}
