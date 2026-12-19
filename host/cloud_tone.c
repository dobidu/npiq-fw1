/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - one steady CLOUD tone as raw float32 (host only; plan 04-04 aliasing audit, tools/alias/cloud_aliasing.py).
 *
 *   cloud_tone OUT.f32 METHOD WAVE WIDTH NOTE TUNE [CUTOFF RESO [GLIDE_TO GLIDE_MS]]
 *
 * METHOD 0 table, 1 PolyBLEP; WAVE 0 saw, 1 pulse; WIDTH 5..95 %; NOTE 0..127; TUNE cents (-1200..1200); CUTOFF 0..127
 * (default 127, the filter open), RESO 0..99. One oscillator, no DRIFT, no vibrato, sustain full, velocity 127.
 * Writes 1.5 s after a 0.1 s settle. With GLIDE_TO: a second note GLIDE_TO at 0.1 s gliding over GLIDE_MS (the voice
 * glides from its own last note), and 3 s are written from that note on. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/voice/cloud.h"

int main(int argc, char **argv)
{
    static npiq_cloud cl;
    static float y[256];
    npiq_cloud_patch p;
    npiq_cloud_event e;
    uint32_t n, skip, total, glide_to = 0;
    FILE *f;
    if (argc < 7) {
        fprintf(stderr, "usage: cloud_tone OUT.f32 METHOD WAVE WIDTH NOTE TUNE [CUTOFF RESO [GLIDE_TO GLIDE_MS]]\n");
        return 2;
    }
    npiq_cloud_patch_init(&p);
    p.wave = (uint8_t)atoi(argv[3]);
    p.width = (uint8_t)atoi(argv[4]);
    p.tune = (int16_t)atoi(argv[6]);
    p.cutoff = (uint8_t)(argc > 7 ? atoi(argv[7]) : 127);
    p.reso = (uint8_t)(argc > 8 ? atoi(argv[8]) : 0);
    p.pmod.drift_rate = 30;
    p.pmod.vib_rate = 450;
    if (argc > 10) {
        glide_to = (uint32_t)atoi(argv[9]);
        p.pmod.glide_ms = (uint16_t)atoi(argv[10]);
    }
    if (npiq_cloud_patch_clamp(&p))
        fprintf(stderr, "cloud_tone: settings clamped\n");
    npiq_cloud_init(&cl, 1, &p, NULL, 1);
    npiq_cloud_set_method(&cl, (uint32_t)atoi(argv[2]));
    memset(&e, 0, sizeof e);
    e.type = NPIQ_CLOUD_EV_ON;
    e.note = (uint8_t)atoi(argv[5]);
    e.vel = 127;
    f = fopen(argv[1], "wb");
    if (!f)
        return 1;
    skip = 4410u;
    total = skip + (glide_to ? 132300u : 66150u);
    for (n = 0; n < total; n += 256) {
        uint32_t m = total - n < 256u ? total - n : 256u;
        npiq_cloud_event g = e;
        memset(y, 0, sizeof y);
        if (glide_to && n == skip - (skip % 256u)) {
            g.note = (uint8_t)glide_to;
            g.offset = (uint16_t)(skip % 256u);
            npiq_cloud_render(&cl, &g, 1, m, y);
        } else {
            npiq_cloud_render(&cl, &e, n == 0, m, y);
        }
        if (n + m > skip) {
            uint32_t o = n >= skip ? 0 : skip - n;
            fwrite(y + o, sizeof *y, m - o, f);
        }
    }
    fclose(f);
    return 0;
}
