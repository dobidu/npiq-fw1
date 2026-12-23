/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the strobe meter and guard (AC-19 "no strobe", plan 05-06, docs/UI.md "Wear visual").
 *
 * AC-19: no area larger than one band changes luminance more than 3 times a second. The meter keeps each band's mean
 * relative luminance as last drawn (ui_lum_band, 0..10 000) and, for every run of >= 2 adjacent bands (the 15
 * regions of 6 bands), the run's mean. A change is counted when a region's mean moves >= STROBE_STEP (10 %) away
 * from its anchor; the anchor then moves to the new mean (hysteresis: a 9 % wobble counts nothing). flash_max is the
 * most changes of any region in any 1 000 ms window. One band alone is never a region (an area of one band is
 * allowed to change as often as it likes).
 *
 * The guard: before an animated redraw of a band, strobe_may says whether some region holding the band already has
 * STROBE_MAX changes in the last STROBE_WIN_MS (the worst case: the band's luminance swings fully, which moves any
 * region holding it by >= 10 000 / 6 > STROBE_STEP). The app then keeps the band waiting. A mean-luminance proxy
 * for "an area changes", documented as such. Pure: no app state, times in ms from the caller. */
#ifndef NPIQ_APP_STROBE_H
#define NPIQ_APP_STROBE_H

#include <stdint.h>

#define STROBE_BANDS    6
#define STROBE_REGIONS  15        /* runs of 2..6 adjacent bands: 5 + 4 + 3 + 2 + 1 */
#define STROBE_STEP     1000u     /* 10 % of full luminance */
#define STROBE_WIN_MS   1000u
#define STROBE_MAX      3         /* changes a window may hold (AC-19) */
#define STROBE_RING     8         /* change times kept per region: counts up to 8 a window */

typedef struct strobe {
    uint16_t lum[STROBE_BANDS];          /* each band's luminance as last drawn */
    uint16_t anchor[STROBE_REGIONS];
    uint32_t at[STROBE_REGIONS][STROBE_RING];   /* the last changes' times, ms (ring) */
    uint8_t head[STROBE_REGIONS], n[STROBE_REGIONS];
    uint8_t moved;                       /* a band noted since the last strobe_frame */
    uint8_t seen;                        /* bands noted since strobe_init (bit per band) */
    uint8_t primed;                      /* the anchors were set from a whole screen (all six bands drawn) */
    int flash_max;                       /* the most changes of a region in a window, since strobe_init */
} strobe;

void strobe_init(strobe *s);
/* a band drawn with luminance lum (0..10 000) */
void strobe_note(strobe *s, int band, uint32_t lum);
/* once a frame after its bands are drawn, at time ms: the regions' changes */
void strobe_frame(strobe *s, uint32_t ms);
/* 1: an animated redraw of band may go at ms; 0: a region holding it has STROBE_MAX changes in the window */
int strobe_may(const strobe *s, int band, uint32_t ms);
/* changes of the region [b0, b1] (b1 > b0) in the window ending at ms */
int strobe_count(const strobe *s, int b0, int b1, uint32_t ms);

#endif
