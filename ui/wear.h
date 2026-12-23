/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the wear visual (HANDOFF 5.5.2 "the screen wears with the sound", plan 05-06, docs/UI.md).
 *
 * ui_wear_band runs over a band 1-4 after it is drawn and changes only its data pixels, by the master WEAR macro:
 *   0-32 %   nothing (clean trace)
 *   33-65 %  a trail (the data colour at 1/2, then 1/4, up to UI_WEAR_TRAIL px left of the data) and a ghost (the
 *            data 1 px (< 50 %) or 2 px to the right, in the partner colour, ui_wear_partner), both on black only
 *   66-100 % as above, plus a ripple (each row shifted by a small sine-like table, up to 3 px), a palette rotation
 *            (one step through the four TRACK colours every 8 ticks) and, from 83 %, a checkerboard knock-out
 * Data = a pixel at x >= UI_WEAR_X0 whose colour is in the data set (palette.h, a whitelist) and that lies in no
 * text box the band recorded. Nothing else is ever written: GRID, ZERO-LINE, TEXT, RED, greys and text boxes stay
 * exact (AC-15). Every step reads the band as drawn (row by row), never another step's output. Integers only; two
 * 240-byte rows on the stack; no state. */
#ifndef NPIQ_UI_WEAR_H
#define NPIQ_UI_WEAR_H

#include <stdint.h>
#include "target.h"

#define UI_WEAR_X0     44     /* UI_LANE_X0 - 4: the labels' column is never worn */
#define UI_WEAR_TRAIL  6      /* the trail's length, px: 1/2 for the nearest 3, 1/4 for the next 3 */
#define UI_WEAR_CLEAN  33     /* below this the pass does nothing */
#define UI_WEAR_HOT    66     /* ripple, rotation */
#define UI_WEAR_DITHER 83     /* the knock-out */

/* wear 0..100, tick the animation's counter. Returns 1 if the pass ran, 0 if wear < UI_WEAR_CLEAN, -1 if the band
 * recorded more than UI_WEAR_RECTS text boxes (b->wover: left alone). */
int ui_wear_band(ui_band *b, int wear, unsigned tick);

/* A band's mean relative luminance, 0..10 000 (sRGB -> linear, weights 0.2126 / 0.7152 / 0.0722), for the strobe
 * meter (AC-19). */
uint32_t ui_lum_band(const ui_band *b);

#endif
