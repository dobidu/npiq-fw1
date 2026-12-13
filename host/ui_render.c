/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - render a STAGE fixture to a PNG (docs/UI.md).
 *
 *   ui_render --scene NAME --out FILE.png [--scale N] [--text FILE.txt]
 *
 * --scene demo: not a fixture but the app's boot screen, built from the demo pattern through app/npiq/live.c (the
 * simulator's first screen is compared with it, pixel for pixel).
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
