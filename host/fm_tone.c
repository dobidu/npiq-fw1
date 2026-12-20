/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - one steady FM tone as raw float32 (host only; plan 04-02 aliasing audit, tools/alias/fm_aliasing.py).
 *
 *   fm_tone OUT.f32 ALG FB NOTE RATIO LEVEL [BANDLIMIT]
 *
 * ALG 0..7, FB 0..7; RATIO = the modulators' coarse ratio (carriers at 1; RATIO 0 = every operator at 1); LEVEL = the
 * modulators' level. ALG 0 with RATIO > 0 is the 2-operator case: operator 2 (ratio RATIO, level LEVEL) on operator 1,
 * operators 3 and 4 off. No DRIFT, no vibrato, sustain 99: a steady tone. Writes 1.5 s after a 0.1 s settle.
 *
 * Plan 04-09 (the clamped extremes) adds optional name=value arguments after the positional ones:
 *   cents=C   the note-on's pitch offset in cents (a RICOCHET rise; the voice holds note + rise within MIDI 127)
 *   drift=D   DRIFT depth, cents (rate at its minimum, 0.05 Hz)
 *   vib=V     vibrato depth, cents (rate at its minimum, 0.1 Hz, no delay)
 *   dur=S     seconds written (default 1.5)
 *   patch=N   a factory patch instead (the note, rise and depths above still apply; its own DRIFT and
 *             vibrato depths set to 0 unless drift= / vib= are given: a steady tone)
 *   log=PATH  render in 32-sample ticks and write, per tick, the 4 operators' phase steps in turns a sample (float32) */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/voice/fm.h"
#include "../core/voice/fm_patches.h"

int main(int argc, char **argv)
{
    static npiq_fm fm;
    static float y[256];
    npiq_fm_patch p;
    npiq_fm_event e;
    uint32_t alg, fb, note, ratio, level, k, n, skip, total, chunk = 256u, bl = 0;
    int32_t cents = 0, drift = 0, vib = 0;
    float dur = 1.5f;
    const char *logp = NULL;
    FILE *f, *lf = NULL;
    int i, pat = -1;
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
    for (i = 7; i < argc; i++) {
        const char *a = argv[i];
        if (!strncmp(a, "cents=", 6)) cents = atoi(a + 6);
        else if (!strncmp(a, "drift=", 6)) drift = atoi(a + 6);
        else if (!strncmp(a, "vib=", 4)) vib = atoi(a + 4);
        else if (!strncmp(a, "dur=", 4)) dur = (float)atof(a + 4);
        else if (!strncmp(a, "log=", 4)) logp = a + 4;
        else if (!strncmp(a, "patch=", 6)) pat = atoi(a + 6);
        else bl = (uint32_t)atoi(a);
    }
    p.bandlimit = (uint8_t)bl;
    p.pmod.vib_rate = 550;   /* rates in range (npiq_pmod_cfg_clamp); depths 0: no vibrato, no DRIFT */
    p.pmod.drift_rate = 30;
    if (drift || vib) {
        p.pmod.drift_rate = NPIQ_PMOD_DRIFT_RATE_MIN;
        p.pmod.vib_rate = NPIQ_PMOD_VIB_RATE_MIN;
        p.pmod.drift_depth = (uint8_t)drift;
        p.pmod.vib_depth = (uint8_t)vib;
        p.pmod.seed = 1u;
    }
    if (ratio) {
        if (alg == 0) {
            p.op[2].level = p.op[3].level = 0;
            p.op[0].level = 99;
        }
        for (k = 1; k < NPIQ_FM_OPS; k++)
            p.op[k].coarse = (uint8_t)ratio;
    }
    if (pat >= 0) {
        uint8_t dd = p.pmod.drift_depth, vd = p.pmod.vib_depth;
        uint16_t dr = p.pmod.drift_rate, vr = p.pmod.vib_rate;
        p = npiq_fm_factory[pat];
        p.pmod.drift_depth = dd;
        p.pmod.vib_depth = vd;
        p.pmod.drift_rate = dr;
        p.pmod.vib_rate = vr;
        p.pmod.seed = 1u;
    }
    if (npiq_fm_patch_clamp(&p))
        fprintf(stderr, "fm_tone: settings clamped\n");
    npiq_fm_init(&fm, 1, &p, NULL, 1);
    memset(&e, 0, sizeof e);
    e.type = NPIQ_FM_EV_ON;
    e.note = (uint8_t)note;
    e.vel = 127;
    e.cents = (int16_t)cents;
    f = fopen(argv[1], "wb");
    if (!f)
        return 1;
    if (logp) {
        lf = fopen(logp, "wb");
        if (!lf)
            return 1;
        chunk = NPIQ_PMOD_TICK;   /* one tick a call: each operator's step is the tick's */
    }
    skip = 4410u;
    total = skip + (uint32_t)(dur * 44100.0f);
    for (n = 0; n < total; n += chunk) {
        uint32_t m = total - n < chunk ? total - n : chunk;
        memset(y, 0, sizeof y);
        npiq_fm_render(&fm, &e, n == 0, m, y);
        if (lf) {
            float c[NPIQ_FM_OPS];
            for (k = 0; k < NPIQ_FM_OPS; k++)
                c[k] = fm.v[0].op[k].c / (float)NPIQ_FM_SINE_N;
            fwrite(c, sizeof *c, NPIQ_FM_OPS, lf);
        }
        if (n + m > skip) {
            uint32_t o = n >= skip ? 0 : skip - n;
            fwrite(y + o, sizeof *y, m - o, f);
        }
    }
    fclose(f);
    if (lf)
        fclose(lf);
    return 0;
}
