/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE screen (HANDOFF 5.5.3, docs/UI.md).
 *
 * Drawn from a view model, one band at a time: band 0 knobs, bands 1-4 the LANES (KIT, FM, CLOUD, TAPE),
 * band 5 status. The view model has no core/ dependency; phase 3 fills it from the sequencer. */
#ifndef NPIQ_UI_STAGE_H
#define NPIQ_UI_STAGE_H

#include <stdint.h>
#include "target.h"

enum ui_track { UI_TRK_KIT, UI_TRK_FM, UI_TRK_CLOUD, UI_TRK_TAPE, UI_TRACKS };
enum ui_lens { UI_LENS_10, UI_LENS_25, UI_LENS_50, UI_LENS_HALF_STEP };
enum ui_clock { UI_CLOCK_INT, UI_CLOCK_USB, UI_CLOCK_TRS };

#define UI_NOTES_MAX   128   /* a KIT page: 16 steps x 8 instruments */
#define UI_PAGE_STEPS  16

/* LANE geometry (screen x; rows relative to the band's top) */
#define UI_LANE_X0      48    /* first step column */
#define UI_STEP_W       12    /* 16 steps x 12 px = 192 px */
#define UI_LANE_ZERO    20    /* ZERO-LINE row */
#define UI_LANE_REACH   18    /* LENS full scale in px, above and below */
#define UI_LANE_SHIFT   2     /* horizontal shift limit in px, keeps a dot inside its step column */
#define UI_KNOB_COL_W   60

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
} ui_stage;

#define UI_KNOB_BLANK 0xFFu       /* a knob with no meaning now: its column is left empty */

/* Vertical offset of a DEVIATION in px for a LENS: round half away from zero, clamped to the reach. */
int ui_lens_px(int dev10, int lens10);
int ui_lens_tenths(const ui_stage *m);

/* Draw band 0..5 of the STAGE into out (out->y0 is set to 40 * band). */
void ui_stage_band(const ui_stage *m, int band, ui_band *out);

#endif
