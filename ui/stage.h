/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE screen (HANDOFF 5.5.3) and the TIME screen's pages 1 and 2 (5.5.4, 5.5.7), docs/UI.md.
 *
 * Drawn from a view model, one band at a time: band 0 knobs, bands 1-4 the LANES, band 5 status. On the STAGE the
 * four LANES are the four TRACKS (KIT, FM, CLOUD, TAPE); on TIME they are the focus TRACK opened (the KIT's
 * instrument groups, or another TRACK's four 16-step pages), described by the band_* fields. The view model has no
 * core/ dependency; app/npiq/live.c fills it from the sequencer's pattern. */
#ifndef NPIQ_UI_STAGE_H
#define NPIQ_UI_STAGE_H

#include <stdint.h>
#include "target.h"

enum ui_track { UI_TRK_KIT, UI_TRK_FM, UI_TRK_CLOUD, UI_TRK_TAPE, UI_TRACKS };
enum ui_lens { UI_LENS_10, UI_LENS_25, UI_LENS_50, UI_LENS_HALF_STEP };
enum ui_clock { UI_CLOCK_INT, UI_CLOCK_USB, UI_CLOCK_TRS };
enum ui_screen { UI_SCREEN_STAGE, UI_SCREEN_TIME };

#define UI_NOTES_MAX   128   /* a KIT page: 16 steps x 8 instruments */
#define UI_PAGE_STEPS  16

/* LANE geometry (screen x; rows relative to the band's top) */
#define UI_LANE_X0      48    /* first step column */
#define UI_STEP_W       12    /* 16 steps x 12 px = 192 px */
#define UI_LANE_ZERO    20    /* ZERO-LINE row */
#define UI_LANE_REACH   18    /* LENS full scale in px, above and below */
#define UI_LANE_SHIFT   2     /* horizontal shift limit in px, keeps a dot inside its step column */
#define UI_KNOB_COL_W   60

/* TIME page 2 (plan 03-07): the RICOCHET figure over bands 1-2 (screen rows 40..119), the velocity bars in band 4 */
#define UI_RICO_MAX     16
#define UI_FIG_X0       UI_LANE_X0   /* the hit's column */
#define UI_FIG_X1       235          /* the ball's last landing at most */
#define UI_FIG_BASE     102          /* the ruler's row (screen y); the balls sit on it */
#define UI_FIG_H        43           /* the tallest arc, px */
#define UI_BAR_BOTTOM   196          /* band 4: a bar's bottom row (screen y) */
#define UI_BAR_H        30           /* band 4: 100 % of the hit's velocity, px */
#define UI_FIG_TICKS    10
#define UI_FIG_BALL     2            /* a ball's radius, px */

typedef struct ui_rico {
    uint8_t n;                         /* bounces drawn (0..16): n + 1 landings */
    int8_t mark;                       /* the filled ball: -1 none, 0 the hit, k bounce k */
    uint8_t inv;                       /* inverted: "inv" drawn */
    uint8_t ticks;                     /* ruler ticks after the hit (0..UI_FIG_TICKS) */
    uint8_t track;                     /* enum ui_track: the colour */
    uint8_t label;                     /* enum ui_str_id: the voice's name */
    int16_t rise;                      /* cents a bounce, drawn when not 0 */
    uint16_t tick_ms;                  /* the ticks' spacing, ms */
    uint16_t total_ms;                 /* the ball's length (hit to last landing), ms */
    uint8_t x[UI_RICO_MAX + 1];        /* landing columns (screen x): the hit, then bounces 1..n */
    uint8_t h[UI_RICO_MAX];            /* arc k's height (landing k to k + 1), px, at least 1 */
    uint8_t bar[UI_RICO_MAX + 1];      /* band 4: velocity left at each landing, px of UI_BAR_H, at least 1 */
    uint8_t tick_x[UI_FIG_TICKS];      /* the ticks' columns */
} ui_rico;

typedef struct ui_note {
    uint8_t step;      /* 0..15, column on the page */
    uint8_t state;     /* enum ui_dot_state */
    uint8_t halo;      /* JITTER halo half-width in px, 0 = none */
    uint8_t rico;      /* RICOCHET repeats drawn after the dot, 0 = none */
    int16_t dev10;     /* DEVIATION in tenths of ms; positive = late = below the ZERO-LINE */
} ui_note;

typedef struct ui_lane {
    uint8_t n;
    uint8_t cursor;    /* the playhead's column + 1 (1..16); 0 = none (stopped, or a scene without one) */
    ui_note note[UI_NOTES_MAX];
} ui_lane;

typedef struct ui_stage {
    ui_lane lane[UI_TRACKS];
    uint8_t focus;            /* enum ui_track */
    uint8_t lens;             /* enum ui_lens */
    uint16_t step_ms10;       /* one step, tenths of ms (for the horizontal position and the half-step LENS) */
    uint8_t knob_label[4];    /* enum ui_str_id, KNOB 1-4; UI_KNOB_BLANK: nothing */
    int8_t edit;              /* knob column being turned, -1 = none */
    int16_t edit_value;       /* shown as a signed integer, -999..999 */
    uint8_t edit_unit;        /* enum ui_str_id */
    uint16_t bpm;
    uint8_t play, rec, scene_b, clock, clock_locked, mute_mask, step_lock, tape_rec, batt_low;
    uint8_t held;             /* a step is held in STEPS: KNOB 1-2's column (label or value) red (HANDOFF 5.5.2) */
    /* TIME (screen = UI_SCREEN_TIME); the STAGE ignores these, so a zeroed model draws the STAGE as before */
    uint8_t screen;           /* enum ui_screen */
    uint8_t band_focus;       /* the band (0..3) drawn as the focus LANE: LENS text, focus bar, wires */
    uint8_t band_track[4];    /* enum ui_track: whose colour the band's dots use */
    uint8_t band_label[4];    /* enum ui_str_id; UI_KNOB_BLANK: band_num is shown instead */
    uint8_t band_num[4];      /* a step number label (1, 17, 33, 49) */
    uint8_t band_steps[4];    /* columns inside the TRACK's length (0..16): the ruler stops there */
    /* TIME page 2 (plan 03-07): bands 1-2 the figure, band 3 the LANE band 2 describes (band_focus = 2), band 4 the
     * bars; page 0 or 1 draws page 1 */
    uint8_t page;
    ui_rico rico;
} ui_stage;

#define UI_KNOB_BLANK 0xFFu       /* a knob with no meaning now: its column is left empty; as edit_unit: no unit */

/* Vertical offset of a DEVIATION in px for a LENS: round half away from zero, clamped to the reach. */
int ui_lens_px(int dev10, int lens10);
int ui_lens_tenths(const ui_stage *m);

/* Draw band 0..5 of the STAGE into out (out->y0 is set to 40 * band). */
void ui_stage_band(const ui_stage *m, int band, ui_band *out);

#endif
