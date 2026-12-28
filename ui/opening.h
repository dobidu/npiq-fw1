/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the opening (plan 07-06 decision 5, HANDOFF 5.5.2): "bidu" turns 180 degrees in-plane and is "npiq";
 * then the m of "fm-1" turns the same way and it is "fw-1". White label glyphs scaled 4x on black, nearest-neighbour,
 * drawn band by band from a pure function of the time t (ms since the opening began). No libm, no writable state.
 *
 * The label i is not symmetric under a half turn (its dot goes below), so the bidu turn's last step is "bidu" turned
 * exactly (the i's dot below) and the hold after it is "npiq" drawn plainly: the two differ in the i's dot only.
 * w is m turned (decision 4 (a)), so the m's last step and "fw-1" drawn plainly are the same pixels. */
#ifndef NPIQ_UI_OPENING_H
#define NPIQ_UI_OPENING_H

#include <stdint.h>
#include "target.h"

#define UI_OPEN_SCALE   4
#define UI_OPEN_STEPS   12            /* a half turn in 12 steps of 15 degrees */
/* the layout (240 x 240): each word 4 glyphs, (4 x 8 - 1) x 4 = 124 px wide, 48 px tall */
#define UI_OPEN_WORD_W  124
#define UI_OPEN_WORD_H  48
#define UI_OPEN_X       58            /* (240 - 124) / 2 */
#define UI_OPEN_Y_A     56            /* "bidu": its turning circle (radius < 67) spans rows 13..147 */
#define UI_OPEN_Y_B     170           /* "fm-1": rows 170..217; its m turns about the m's own centre */
/* the time line, ms */
#define UI_OPEN_T_A     200           /* the bidu turn starts */
#define UI_OPEN_STEP_A  80            /* 12 x 80 = 960 ms */
#define UI_OPEN_T_B     1320          /* the m's turn starts */
#define UI_OPEN_STEP_B  50            /* 12 x 50 = 600 ms */
#define UI_OPEN_LEN     2200          /* then the STAGE */

/* the opening's length, ms */
uint32_t ui_opening_len(void);

/* the turn steps at time t: *ka for "bidu", *kb for the m of "fm-1", 0..UI_OPEN_STEPS; *plain_a = 1 once the hold
 * draws "npiq" plainly (after the last step), *plain_b likewise for "fw-1". t past the end is the end. */
void ui_opening_steps(uint32_t t, int *ka, int *plain_a, int *kb, int *plain_b);

/* the band b (b->y0 says which) of the opening at time t: cleared to black, then the words */
void ui_opening_band(ui_band *b, uint32_t t);

#endif
