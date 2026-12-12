/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the npiq font's metrics (the bitmaps are generated in font_npiq.h; drawing is in draw.h). */
#ifndef NPIQ_UI_FONT_H
#define NPIQ_UI_FONT_H

#define UI_LABEL_W        7
#define UI_LABEL_H        12
#define UI_LABEL_ADV      8
#define UI_LABEL_XTOP     2    /* x-height rows 2..9 of the cell */
#define UI_LABEL_XHEIGHT  8
#define UI_BIG_SCALE      2
#define UI_BIG_W          (7 * UI_BIG_SCALE)
#define UI_BIG_H          (12 * UI_BIG_SCALE)
#define UI_BIG_ADV        15

/* Glyph rows for host tests (font.c): NULL if the character has no glyph at this size. */
const unsigned char *ui_font_glyph(int size, unsigned char ch);

#endif
