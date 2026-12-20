/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - one KIT hit as raw float32 (host only; plan 04-09 aliasing audit, tools/alias/kit_aliasing.py).
 *
 *   kit_tone OUT.f32 INST TUNE COLOR [CENTS [MS]]
 *
 * INST 0..7 (enum npiq_kit_inst), TUNE cents (-1200..1200), COLOR 0..100, CENTS the hit's pitch offset (a RICOCHET
 * rise; tune + cents is held within +-2400 by the voice). Velocity 127, level 100, decay at its default. Writes the
 * hit's first MS milliseconds (default 200), L + R summed (the pan only scales a mono voice). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/voice/kit.h"

int main(int argc, char **argv)
{
    static npiq_kit k;
    static float lr[512], y[256];
    npiq_kit_set s;
    uint32_t inst, n, total, i;
    FILE *f;
    if (argc < 5) {
        fprintf(stderr, "usage: kit_tone OUT.f32 INST TUNE COLOR [CENTS [MS]]\n");
        return 2;
    }
    inst = (uint32_t)atoi(argv[2]);
    npiq_kit_init(&k, 1u);
    s = k.set[inst < NPIQ_KIT_N ? inst : 0];
    s.tune = (int16_t)atoi(argv[3]);
    s.color = (uint8_t)atoi(argv[4]);
    if (npiq_kit_set_inst(&k, inst, &s))
        return 2;
    npiq_kit_hit(&k, inst, 127u, argc > 5 ? atoi(argv[5]) : 0);
    total = (uint32_t)((argc > 6 ? atof(argv[6]) : 200.0) * 44.117647);
    f = fopen(argv[1], "wb");
    if (!f)
        return 1;
    for (n = 0; n < total; n += 256) {
        uint32_t m = total - n < 256u ? total - n : 256u;
        memset(lr, 0, sizeof lr);
        npiq_kit_render_voice(&k, inst, lr, m);
        for (i = 0; i < m; i++)
            y[i] = lr[2 * i] + lr[2 * i + 1];
        fwrite(y, sizeof *y, m, f);
    }
    fclose(f);
    return 0;
}
