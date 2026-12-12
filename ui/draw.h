/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - drawing primitives on a band (docs/UI.md).
 *
 * All coordinates are screen coordinates (x 0..239, y 0..239). Every primitive clips to the band it draws
 * into, so a shape that crosses bands comes out the same when the screen is drawn band by band. Integer
 * arithmetic only: host and target write the same pixels. Line endpoints are int16_t, which bounds a line's
 * loop at 65 536 steps whatever the input. */
#ifndef NPIQ_UI_DRAW_H
#define NPIQ_UI_DRAW_H

#include <stdint.h>
#include "target.h"

/* Point states (HANDOFF 5.5.3): chance as fill, mute as a dotted outline. */
enum ui_dot_state { UI_DOT_FULL, UI_DOT_HALF, UI_DOT_HOLLOW, UI_DOT_MUTE, UI_DOT_STATES };
#define UI_DOT_R 3   /* dots are 7 x 7 */

void ui_clear(ui_band *b, uint16_t c);
void ui_px(ui_band *b, int x, int y, uint16_t c);
void ui_fill(ui_band *b, int x, int y, int w, int h, uint16_t c);
void ui_dither(ui_band *b, int x, int y, int w, int h, uint16_t c);   /* checkerboard on (x + y) even */
void ui_rect(ui_band *b, int x, int y, int w, int h, uint16_t c);     /* 1 px outline */
void ui_hline(ui_band *b, int x0, int x1, int y, uint16_t c);
void ui_vline(ui_band *b, int x, int y0, int y1, uint16_t c);
void ui_line(ui_band *b, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t c);
void ui_dot(ui_band *b, int cx, int cy, enum ui_dot_state s, uint16_t c);

/* Text (font.c). Draws s at (x, y), opaque: the text box is filled with bg first. box_x1 is the last column
 * the layout allows; returns 0, or -1 if the text ran past box_x1 or the screen edge, or had a missing glyph. */
int ui_text(ui_band *b, int x, int y, int size, const char *s, uint16_t fg, uint16_t bg, int box_x1);
int ui_text_width(int size, const char *s);
int ui_text_height(int size);

#endif
