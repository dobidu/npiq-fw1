/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - one steady FM tone as raw float32 (host only; plan 04-02 aliasing audit, tools/alias/fm_aliasing.py).
 *
 *   fm_tone OUT.f32 ALG FB NOTE RATIO LEVEL [BANDLIMIT]
 *
 * ALG 0..7, FB 0..7; RATIO = the modulators' coarse ratio (carriers at 1; RATIO 0 = every operator at 1); LEVEL = the
 * modulators' level. ALG 0 with RATIO > 0 is the 2-operator case: operator 2 (ratio RATIO, level LEVEL) on operator 1,
 * operators 3 and 4 off. No DRIFT, no vibrato, sustain 99: a steady tone. Writes 1.5 s after a 0.1 s settle. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/voice/fm.h"

int main(int argc, char **argv)
{
    static npiq_fm fm;
    static float y[256];
    npiq_fm_patch p;
    npiq_fm_event e;
    uint32_t alg, fb, note, ratio, level, k, n, skip, total;
    FILE *f;
    if (argc < 7) {
        fprintf(stderr, "usage: fm_tone OUT.f32 ALG FB NOTE RATIO LEVEL\n");
        return 2;
    }
    alg = (uint32_t)atoi(argv[2]);
    fb = (uint32_t)atoi(argv[3]);
    note = (uint32_t)atoi(argv[4]);
    ratio = (uint32_t)atoi(argv[5]);
    level = (uint32_t)atoi(argv[6]);
    memset(&p, 0, sizeof p);
    for (k = 0; k < NPIQ_FM_OPS; k++) {
        p.op[k].coarse = 1;
        p.op[k].level = (uint8_t)level;
        p.op[k].sustain = 99;
    }
    p.alg = (uint8_t)alg;
    p.fb = (uint8_t)fb;
    p.level = 99;
    p.bandlimit = (uint8_t)(argc > 7 ? atoi(argv[7]) : 0);
    p.pmod.vib_rate = 550;   /* rates in range (npiq_pmod_cfg_clamp); depths 0: no vibrato, no DRIFT */
    p.pmod.drift_rate = 30;
    if (ratio) {
        if (alg == 0) {
            p.op[2].level = p.op[3].level = 0;
            p.op[0].level = 99;
        }
        for (k = 1; k < NPIQ_FM_OPS; k++)
            p.op[k].coarse = (uint8_t)ratio;
    }
    if (npiq_fm_patch_clamp(&p))
        fprintf(stderr, "fm_tone: settings clamped\n");
    npiq_fm_init(&fm, 1, &p, NULL, 1);
    memset(&e, 0, sizeof e);
    e.type = NPIQ_FM_EV_ON;
    e.note = (uint8_t)note;
    e.vel = 127;
    f = fopen(argv[1], "wb");
    if (!f)
        return 1;
    skip = 4410u;
    total = skip + 66150u;
    for (n = 0; n < total; n += 256) {
        uint32_t m = total - n < 256u ? total - n : 256u;
        memset(y, 0, sizeof y);
        npiq_fm_render(&fm, &e, n == 0, m, y);
        if (n + m > skip) {
            uint32_t o = n >= skip ? 0 : skip - n;
            fwrite(y + o, sizeof *y, m - o, f);
        }
    }
    fclose(f);
    return 0;
}
