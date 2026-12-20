/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - one steady CLOUD tone as raw float32 (host only; plan 04-04 aliasing audit, tools/alias/cloud_aliasing.py).
 *
 *   cloud_tone OUT.f32 WAVE WIDTH NOTE TUNE [CUTOFF RESO [GLIDE_TO GLIDE_MS]]
 *
 * WAVE 0 saw, 1 pulse; WIDTH 5..95 %; NOTE 0..127; TUNE cents (-1200..1200); CUTOFF 0..127
 * (default 127, the filter open), RESO 0..99. One oscillator, no DRIFT, no vibrato, sustain full, velocity 127.
 * Writes 1.5 s after a 0.1 s settle. With GLIDE_TO: a second note GLIDE_TO at 0.1 s gliding over GLIDE_MS (the voice
 * glides from its own last note), and 3 s are written from that note on.
 *
 * Plan 04-09 (phase 4 audit) adds optional name=value arguments after the positional ones:
 *   osc=N spread=S  oscillators (1..2) and their spread in cents
 *   fenv=F          the filter envelope's reach in semitones (sustain full: the cutoff sits at CUTOFF + F)
 *   cents=C         the note-on's pitch offset (a RICOCHET rise; held with the note within MIDI 127)
 *   drift=D vib=V   DRIFT and vibrato depths in cents (rates at their minimum: 0.05 Hz, 0.1 Hz)
 *   dur=S           seconds written (default 1.5)
 *   patch=N   a factory patch instead (the note, rise and depths above still apply; its own DRIFT and
 *             vibrato depths set to 0 unless drift= / vib= are given: a steady tone)
 *   log=PATH        render in 32-sample ticks and write, per tick, each oscillator's phase step (turns a sample,
 *                   float32, 2 a tick) */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/voice/cloud.h"
#include "../core/voice/cloud_patches.h"

int main(int argc, char **argv)
{
    static npiq_cloud cl;
    static float y[256];
    npiq_cloud_patch p;
    npiq_cloud_event e;
    uint32_t n, skip, total, glide_to = 0, chunk = 256u;
    int32_t cents = 0;
    float dur = 1.5f;
    const char *logp = NULL;
    FILE *f, *lf = NULL;
    int i, np = argc, pat = -1;
    if (argc < 6) {
        fprintf(stderr, "usage: cloud_tone OUT.f32 WAVE WIDTH NOTE TUNE [CUTOFF RESO [GLIDE_TO GLIDE_MS]]\n");
        return 2;
    }
    for (i = 6; i < argc; i++)   /* the positional arguments end at the first name=value */
        if (strchr(argv[i], '=')) {
            np = i;
            break;
        }
    npiq_cloud_patch_init(&p);
    p.wave = (uint8_t)atoi(argv[2]);
    p.width = (uint8_t)atoi(argv[3]);
    p.tune = (int16_t)atoi(argv[5]);
    p.cutoff = (uint8_t)(np > 6 ? atoi(argv[6]) : 127);
    p.reso = (uint8_t)(np > 7 ? atoi(argv[7]) : 0);
    p.pmod.drift_rate = 30;
    p.pmod.vib_rate = 450;
    for (i = np; i < argc; i++) {
        const char *a = argv[i];
        if (!strncmp(a, "osc=", 4)) p.osc = (uint8_t)atoi(a + 4);
        else if (!strncmp(a, "spread=", 7)) p.spread = (uint8_t)atoi(a + 7);
        else if (!strncmp(a, "fenv=", 5)) p.fenv = (int8_t)atoi(a + 5);
        else if (!strncmp(a, "cents=", 6)) cents = atoi(a + 6);
        else if (!strncmp(a, "drift=", 6)) {
            p.pmod.drift_depth = (uint8_t)atoi(a + 6);
            p.pmod.drift_rate = NPIQ_PMOD_DRIFT_RATE_MIN;
            p.pmod.seed = 1u;
        } else if (!strncmp(a, "vib=", 4)) {
            p.pmod.vib_depth = (uint8_t)atoi(a + 4);
            p.pmod.vib_rate = NPIQ_PMOD_VIB_RATE_MIN;
        } else if (!strncmp(a, "dur=", 4)) dur = (float)atof(a + 4);
        else if (!strncmp(a, "log=", 4)) logp = a + 4;
        else if (!strncmp(a, "patch=", 6)) pat = atoi(a + 6);
    }
    if (np > 9) {
        glide_to = (uint32_t)atoi(argv[8]);
        p.pmod.glide_ms = (uint16_t)atoi(argv[9]);
    }
    if (pat >= 0) {
        uint8_t dd = p.pmod.drift_depth, vd = p.pmod.vib_depth;
        uint16_t dr = p.pmod.drift_rate, vr = p.pmod.vib_rate;
        p = npiq_cloud_factory[pat];
        p.pmod.drift_depth = dd;
        p.pmod.vib_depth = vd;
        p.pmod.drift_rate = dr;
        p.pmod.vib_rate = vr;
        p.pmod.seed = 1u;
    }
    if (npiq_cloud_patch_clamp(&p))
        fprintf(stderr, "cloud_tone: settings clamped\n");
    npiq_cloud_init(&cl, 1, &p, NULL, 1);
    memset(&e, 0, sizeof e);
    e.type = NPIQ_CLOUD_EV_ON;
    e.note = (uint8_t)atoi(argv[4]);
    e.vel = 127;
    e.cents = (int16_t)cents;
    f = fopen(argv[1], "wb");
    if (!f)
        return 1;
    if (logp) {
        lf = fopen(logp, "wb");
        if (!lf)
            return 1;
        chunk = NPIQ_PMOD_TICK;
    }
    skip = 4410u;
    total = skip + (glide_to ? 132300u : (uint32_t)(dur * 44100.0f));
    for (n = 0; n < total; n += chunk) {
        uint32_t m = total - n < chunk ? total - n : chunk;
        npiq_cloud_event g = e;
        memset(y, 0, sizeof y);
        if (glide_to && n == skip - (skip % chunk)) {
            g.note = (uint8_t)glide_to;
            g.offset = (uint16_t)(skip % chunk);
            npiq_cloud_render(&cl, &g, 1, m, y);
        } else {
            npiq_cloud_render(&cl, &e, n == 0, m, y);
        }
        if (lf) {
            float c[2];
            c[0] = cl.v[0].o[0].c;
            c[1] = cl.v[0].o[1].c;
            fwrite(c, sizeof *c, 2, lf);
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
