/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the band: the only drawing target in ui/ (HANDOFF 5.5.8, docs/UI.md).
 *
 * A screen is six horizontal bands of 240 x 40. ui/ redraws one band at a time from state into a caller-owned
 * ui_band, whose px[] is row-major native RGB565: exactly what fm1-base's lcd_blit / fm1_lcd_blit take for a
 * 240 x 40 window at (0, y0). No full-screen framebuffer exists in ui/. */
#ifndef NPIQ_UI_TARGET_H
#define NPIQ_UI_TARGET_H

#include <stdint.h>

#define UI_W        240
#define UI_BAND_H   40
#define UI_BANDS    6
#define UI_BAND_PX  (UI_W * UI_BAND_H)       /* 9 600 pixels = 19 200 bytes */

/* Text sizes. LABEL: 7 x 12 cells, x-height 8, advance 8. BIG: the digit cells doubled, 14 x 24, advance 15. */
#define UI_TEXT_LABEL 1
#define UI_TEXT_BIG   2

/* A record of one text draw, for host tests (AC-14). On the device text_hook stays NULL. */
typedef struct ui_text_rec {
    int x, y, w, h;        /* screen coordinates of the opaque text box */
    int size;              /* UI_TEXT_LABEL or UI_TEXT_BIG */
    int box_x0, box_x1;    /* the space the layout gave this text (inclusive) */
    int clipped;           /* 1 if the text ran past box_x1 or the screen */
    int missing;           /* 1 if a character had no glyph */
    uint16_t fg, bg;
} ui_text_rec;

typedef void (*ui_text_hook)(void *ctx, const ui_text_rec *rec);

typedef struct ui_band {
    uint16_t px[UI_BAND_PX];
    int y0;                    /* screen row of px[0]: 0, 40, ... 200 */
    ui_text_hook text_hook;    /* NULL on the device */
    void *hook_ctx;
} ui_band;

#endif
