/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the band: the only drawing target in ui/ (HANDOFF 5.5.8, docs/UI.md).
 *
 * A screen is six horizontal bands of 240 x 40. ui/ redraws one band at a time from state into a caller-owned
 * ui_band, whose px (UI_BAND_PX pixels) is row-major native RGB565 (felucca-bsp fm1_lcd_blit's format; fm1-base's lcd_blit wants
 * the bytes swapped, which the app does before the blit: docs/UI.md). No full-screen framebuffer exists in ui/. */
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

/* The text boxes a band's drawing put down, kept for the wear pass (plan 05-06): it never writes inside one. More
 * than UI_WEAR_RECTS sets wover, and the pass leaves that band alone. */
#define UI_WEAR_RECTS 20   /* the busiest band (SIGNAL page 2) records 14: 6 spare (plan 05-06) */

/* px points at the caller's UI_BAND_PX pixels (on the device: fm1-base's canvas, which the app owns while it draws;
 * no second buffer). ui_clear resets nwrect and wover. */
typedef struct ui_band {
    uint16_t *px;
    int y0;                    /* screen row of px[0]: 0, 40, ... 200 */
    ui_text_hook text_hook;    /* NULL on the device */
    void *hook_ctx;
    int16_t wrect[UI_WEAR_RECTS][4];   /* x0, y0, x1, y1 (screen, inclusive), clipped to this band */
    uint8_t nwrect, wover;
} ui_band;

#endif
