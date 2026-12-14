/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - render a STAGE fixture to a PNG (docs/UI.md).
 *
 *   ui_render --scene NAME --out FILE.png [--scale N] [--text FILE.txt]
 *
 * --scene demo: not a fixture but the app's boot screen, built from the demo pattern through app/npiq/live.c (the
 * simulator's first screen is compared with it, pixel for pixel). --scene time-kit / time-fm: the TIME screen
 * (plan 03-06) from the demo pattern with a few instrument settings, through live_time. --scene time2-kit /
 * time2-fm: TIME page 2 (plan 03-07), the RICOCHET figure, through live_rico.
 *
 * ui/ draws band by band into one 240 x 40 ui_band; only this host tool assembles the 240 x 240 picture.
 * --text writes one line per text draw: x y w h size box_x1 clipped missing fg bg (fg/bg as RGB565 hex). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../ui/stage.h"
#include "png.h"
#include "ui_fixtures.h"
#include "../core/seq/demo.h"
#include "../app/npiq/live.h"
#include "../ui/strings.h"

static void rec_text(void *ctx, const ui_text_rec *r)
{
    FILE *f = ctx;
    fprintf(f, "%d %d %d %d %d %d %d %d %04x %04x\n", r->x, r->y, r->w, r->h, r->size, r->box_x1, r->clipped,
            r->missing, r->fg, r->bg);
}

int main(int argc, char **argv)
{
    const char *scene = NULL, *out = NULL, *text = NULL;
    int scale = 1, i, k;
    static uint16_t screen[UI_W * UI_BAND_H * UI_BANDS];
    static uint16_t band_px[UI_BAND_PX];
    static ui_band band;
    static ui_stage m;
    FILE *tf = NULL;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--scene") && i + 1 < argc)
            scene = argv[++i];
        else if (!strcmp(argv[i], "--out") && i + 1 < argc)
            out = argv[++i];
        else if (!strcmp(argv[i], "--text") && i + 1 < argc)
            text = argv[++i];
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc)
            scale = atoi(argv[++i]);
        else {
            fprintf(stderr, "usage: ui_render --scene NAME --out FILE.png [--scale N] [--text FILE.txt]\n");
            return 2;
        }
    }
    if (!scene || !out || scale < 1 || scale > 8) {
        fprintf(stderr, "ui_render: --scene and --out are required; --scale 1..8\n");
        return 2;
    }
    band.px = band_px;
    if (!strcmp(scene, "demo")) {
        static npiq_pattern p;
        uint32_t bpm100 = npiq_pattern_demo_beat(&p);
        live_stage_init(&m, &p, bpm100);
        k = 0;
    } else if (!strcmp(scene, "time-kit") || !strcmp(scene, "time-fm")) {
        /* TIME (plan 03-06) from the demo beat, playing on step 6: on the KIT the snare in focus with chance 70 %
         * (half dots), the hats JITTER 40 % (halos); on FM a 20-step pattern (pages 3-4 past its length) with
         * JITTER 30 and chance 40 % (hollow) */
        static npiq_pattern p;
        uint32_t bpm100 = npiq_pattern_demo_beat(&p), s;
        live_stage_init(&m, &p, bpm100);
        m.play = 1;
        if (scene[5] == 'k') {
            p.kit_drop[NPIQ_KIT_SNARE] = 30;
            p.kit_jitter[NPIQ_KIT_CHAT] = 40;
            p.kit_jitter[NPIQ_KIT_OHAT] = 40;
            live_time(&p, NPIQ_TRACK_KIT, NPIQ_KIT_SNARE, 5, LIVE_NO_PAGE, bpm100, ui_lens_tenths(&m), &m);
        } else {
            p.trk[1].length = 20;
            p.trk[1].jitter = 30;
            p.trk[1].drop = 60;
            for (s = 0; s < 20; s += 3)
                p.trk[1].step[s].on = 1;
            live_time(&p, 1, 0, 17, LIVE_NO_PAGE, bpm100, ui_lens_tenths(&m), &m);
        }
        m.knob_label[0] = UI_S_DRAG;
        m.knob_label[1] = UI_S_JITTER;
        m.knob_label[2] = UI_S_CHANCE;
        m.knob_label[3] = UI_S_RICO;
        k = 0;
    } else if (!strcmp(scene, "time2-kit") || !strcmp(scene, "time2-fm")) {
        /* TIME page 2 (plan 03-07) from the demo beat, playing on step 6. KIT: the kick's ball set to the defaults
         * (grav 10, bounce 60, count 8, decay 15; the demo's kick is shorter), the marker on bounce 3. FM: a 20-step pattern with RICOCHET steps,
         * inverted, rise +120 ct, count 5 but at rest after 4 (grav 60, bounce 40: the fifth gap under 2 ms), no
         * marker */
        static npiq_pattern p;
        uint32_t bpm100 = npiq_pattern_demo_beat(&p), s;
        live_stage_init(&m, &p, bpm100);
        m.play = 1;
        if (scene[6] == 'k') {
            npiq_rico r = { 10, 60, 8, 15, 0, NPIQ_RICO_NORMAL, 0 };
            (void)npiq_pattern_rico_set(&p, NPIQ_TRACK_KIT, NPIQ_KIT_KICK, &r);
            live_rico(&p, NPIQ_TRACK_KIT, NPIQ_KIT_KICK, 5, LIVE_NO_PAGE, bpm100, ui_lens_tenths(&m), 3, &m);
        } else {
            npiq_rico r = { 60, 40, 5, 25, 120, NPIQ_RICO_INVERTED, 0 };
            p.trk[1].length = 20;
            for (s = 0; s < 20; s += 3) {
                p.trk[1].step[s].on = 1;
                p.trk[1].step[s].flags = s % 2u ? NPIQ_STEP_RICOCHET : 0u;
            }
            (void)npiq_pattern_rico_set(&p, 1, 0, &r);
            live_rico(&p, 1, 0, 17, LIVE_NO_PAGE, bpm100, ui_lens_tenths(&m), -1, &m);
        }
        m.knob_label[0] = UI_S_GRAV;
        m.knob_label[1] = UI_S_BOUNCE;
        m.knob_label[2] = UI_S_BCOUNT;
        m.knob_label[3] = UI_S_DECAY;
        k = 0;
    } else if ((k = ui_fixture_find(scene)) < 0 || ui_fixture(k, &m) != 0) {
        fprintf(stderr, "ui_render: unknown scene %s\n", scene);
        return 2;
    }
    if (text) {
        tf = fopen(text, "w");
        if (!tf) {
            perror(text);
            return 1;
        }
        band.text_hook = rec_text;
        band.hook_ctx = tf;
    }
    for (i = 0; i < UI_BANDS; i++) {
        ui_stage_band(&m, i, &band);
        memcpy(screen + i * UI_BAND_PX, band.px, sizeof band_px);
    }
    if (tf && fclose(tf) != 0) {
        perror(text);
        return 1;
    }
    if (png_write_rgb565(out, screen, UI_W, UI_BAND_H * UI_BANDS, scale) != 0) {
        fprintf(stderr, "ui_render: cannot write %s\n", out);
        return 1;
    }
    return 0;
}
