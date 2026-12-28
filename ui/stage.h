/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE screen (HANDOFF 5.5.3), the TIME screen's pages 1 and 2 (5.5.4, 5.5.7) and the PITCH screen's
 * pages 1 and 2 (5.5.4, plan 04-07) and the SOUND screen's pages 1 and 2 (5.5.4, plan 04-08), docs/UI.md.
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
/* the status band's clock (plan 07-04, docs/MIDI.md "Clock in"): the source's name, underlined when locked; LOST (a
 * clock that stopped sending F8, the tempo held) and EXT (a clock the panel's STOP set aside until FA / FB) by name */
enum ui_clock { UI_CLOCK_INT, UI_CLOCK_USB, UI_CLOCK_TRS, UI_CLOCK_EXT, UI_CLOCK_LOST, UI_CLOCKS };
enum ui_screen { UI_SCREEN_STAGE, UI_SCREEN_TIME, UI_SCREEN_PITCH, UI_SCREEN_SOUND, UI_SCREEN_SIGNAL,
                 UI_SCREEN_SETUP };   /* SETUP: GLO (plan 07-06) */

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

/* PITCH (plan 04-07): four LANES over the 12 pitch classes (C .. B, 16 px a class = the LANE's 192 px), ZERO-LINE =
 * 12-TET, LENS +-50 cents (sharp = up). Page 2: the DRIFT figure over bands 1-2 (screen rows 40..119). */
#define UI_PITCH_CLASSES   12
#define UI_PITCH_COL_W     16
#define UI_PITCH_LENS10    500          /* +-50 cents, tenths */
#define UI_PITCH_VOICES    2
#define UI_PITCH_OVER      3            /* the over-range mark's half-width, px */
#define UI_DRIFT_ZERO      80           /* page 2: the ZERO-LINE's row (screen y) */
#define UI_DRIFT_REACH     36           /* page 2: 100 cents in px */
#define UI_DRIFT_RULER_X   60           /* page 2: the cents ruler */
#define UI_DRIFT_ANCHOR_X  150          /* page 2: the anchor; the float hangs UI_DRIFT_FLOAT_DX to its right */
#define UI_DRIFT_FLOAT_DX  24

/* how a PITCH or SOUND knob column (or a SOUND value row) shows its value: INT a setting (no plus sign), SINT a signed
 * amount (its sign always), TIME ms, HZ hundredths of a Hz, FREQ whole Hz, RATIO hundredths (3.00), NAME a name
 * (and a number after it), NAMEV a name, then the value and its unit when the value is not 0 (pulse 30%) */
enum ui_kfmt { UI_KF_NONE, UI_KF_INT, UI_KF_TIME, UI_KF_HZ, UI_KF_NAME, UI_KF_SINT, UI_KF_FREQ, UI_KF_RATIO,
               UI_KF_NAMEV, UI_KF_MS10 };   /* MS10 (plan 05-05): tenths of ms, 0.5ms below 10 ms, else whole ms */

typedef struct ui_pitch {
    uint8_t track;                     /* enum ui_track: the colour */
    uint8_t empty;                     /* the focus TRACK has no pitch (KIT, TAPE): every band empty, one label */
    uint8_t table_label;               /* enum ui_str_id: band 1's label, the TUNING's name */
    uint8_t table_num;                 /* 0: none; n: drawn after the name (auth1, user3) */
    uint8_t ref;                       /* the TUNING's reference pitch class (marked under band 1) */
    uint8_t patch;                     /* own 0: the knob columns show the patch's values, marked "patch" */
    uint8_t depth;                     /* page 2: DRIFT depth, cents (the cable) */
    uint8_t focus_voice;               /* page 2: the float's voice (0..UI_PITCH_VOICES-1) */
    int16_t tun10[UI_PITCH_CLASSES];   /* band 1: the TUNING's offset per class, tenths of a cent */
    uint8_t v_on[UI_PITCH_VOICES];     /* bands 2-4: a sounding voice */
    uint8_t v_class[UI_PITCH_VOICES];  /* its pitch class 0..11 */
    int16_t v_dev10[UI_PITCH_VOICES];  /* band 2: its whole DEVIATION from 12-TET, tenths of a cent */
    int16_t v_drift10[UI_PITCH_VOICES];/* band 3: DRIFT alone */
    int16_t v_mod10[UI_PITCH_VOICES];  /* band 4: glide + vibrato + rise (whole - TUNING offset - DRIFT) */
    int16_t kval[4];                   /* the knob columns' values */
    uint8_t kfmt[4];                   /* enum ui_kfmt */
    uint8_t kunit[4];                  /* INT: the unit (enum ui_str_id); NAME: the name */
    uint8_t knum[4];                   /* NAME: a number after it (0: none) */
} ui_pitch;

/* SOUND (plan 04-08): the focus TRACK's patch. Bands 1-2 a figure (FM page 1 the algorithm, FM page 2 the focus
 * operator's envelope, CLOUD page 1 the filter and the oscillators, CLOUD page 2 the two envelopes), bands 3-4 up to
 * UI_SOUND_ROWS value rows in two columns of four. Left of the figure (x < UI_FIG_X0) its words. */
#define UI_SOUND_ROWS   8
#define UI_SOUND_ROW_H  20           /* bands 3-4: a value row's height; column 2 starts at UI_W / 2 */
#define UI_SOUND_VAL_X  60           /* a value row: its value from the column's left edge */
#define UI_ALG_X0       52           /* FM page 1: operator column 0's left edge */
#define UI_ALG_COL_W    48
#define UI_ALG_ROW0_Y   48           /* the modulators' row: box top (screen y) */
#define UI_ALG_ROW1_Y   84           /* the carriers' row */
#define UI_ALG_BUS_Y    78           /* a wire from row 0 to row 1 runs along this row */
#define UI_ALG_OUT_Y    115          /* the output line */
#define UI_OP_W         18           /* an operator's box */
#define UI_OP_H         14
#define UI_OP_FILL      12           /* its fill at level 99, px (0 at level 0): the box is the 0-99 ruler */
#define UI_ENV_X0       52           /* page 2: the envelope's start */
#define UI_ENV_W        156          /* px for the ruler's span (attack + decay + release) */
#define UI_ENV_HOLD     24           /* the hold segment, fixed px, between decay and release */
#define UI_ENV_BASE     102          /* level 0's row; the ruler under it */
#define UI_ENV_H        56           /* level 99, px above the base */
#define UI_FLT_X0       52           /* CLOUD page 1: 20 Hz's column */
#define UI_FLT_W        180          /* 20 Hz .. 20 kHz, px (log scale: notes 15.51 .. 135.09) */
#define UI_FLT_ZERO     76           /* the 0 dB row; 1 px a dB */
#define UI_FLT_RULER_Y  104          /* the Hz ruler's row */
#define UI_FLT_TOP      42           /* the curve's highest row */

typedef struct ui_kv {                 /* a value: as ui_pitch's knob columns (enum ui_kfmt) */
    int16_t v;
    uint8_t fmt;
    uint8_t unit;                      /* INT, SINT: the unit; NAME, NAMEV: the name (enum ui_str_id) */
    uint8_t num;                       /* NAME: a number after it (0: none); NAMEV: the unit */
    uint8_t label;                     /* a value row's label (enum ui_str_id); UI_KNOB_BLANK: the row is empty */
} ui_kv;

typedef struct ui_env {
    uint16_t a, d, r;                  /* ms */
    uint8_t s;                         /* 0..99 */
    uint8_t pad;
} ui_env;

/* UI_SND_TAPE (plan 06-01): the TAPE has no patch (bands 1-4 empty, as before) but its knob band shows its four
 * settings on page 1 */
enum ui_sound_kind { UI_SND_FM, UI_SND_CLOUD, UI_SND_TAPE };

typedef struct ui_sound {
    uint8_t track;                     /* enum ui_track: the colour */
    uint8_t empty;                     /* the focus TRACK has no patch (KIT, TAPE): every band empty, one label */
    uint8_t kind;                      /* enum ui_sound_kind */
    uint8_t patch;                     /* own 0: the knob columns show the factory patch's values, marked "patch" */
    /* FM */
    uint8_t alg;                       /* 0..7 (drawn 1..8) */
    uint8_t fb;                        /* 0..7: the loop on operator 4 */
    uint8_t op;                        /* the focus operator 0..3 */
    uint8_t band;                      /* the band cap on: a word on the figure */
    uint8_t mono;                      /* play mode mono: a word on page 2's figure */
    uint8_t out;                       /* the voice's level 0..99, on page 2's figure */
    uint8_t level[4];                  /* each operator's level 0..99 */
    uint16_t ratio[4];                 /* each operator's frequency ratio, hundredths */
    /* CLOUD */
    uint8_t wave;                      /* 0 saw, 1 pulse */
    uint8_t width;                     /* pulse width % */
    uint8_t osc;                       /* oscillators drawn */
    uint8_t cutoff;                    /* 0..127, a note's pitch */
    uint8_t reso;                      /* 0..99: the peak, 0 .. +26 dB */
    int8_t fenv;                       /* semitones: the envelope's reach mark */
    uint8_t pad[2];
    ui_env env[2];                     /* FM: [0] the focus operator's; CLOUD: [0] amplitude, [1] filter */
    ui_kv knob[4];                     /* the knob columns' values (labels in ui_stage.knob_label) */
    ui_kv row[UI_SOUND_ROWS];          /* bands 3-4 */
} ui_sound;

/* SIGNAL (plan 05-05, docs/UI.md): the focus TRACK's SIGNAL. Page 1: bands 1-2 the residual (worn - clean) over a
 * time window, the newest on the right, one column a scope entry (NPIQ_SCOPE_DECIM frames), the ZERO-LINE the clean
 * signal; band 3 the PUMP curve (depth x env, one column a frame, drawn down from its line); band 4 four values.
 * Page 2: bands 1-2 the plunger (stroke = depth) and the ducking envelope on a ms ruler; band 3 the curve; band 4
 * five values. */
#define UI_SIG_COLS      192          /* x = UI_LANE_X0 .. UI_W - 1 */
#define UI_SIG_ZERO      80           /* the residual's ZERO-LINE (screen y) */
#define UI_SIG_REACH     36           /* the LENS's full scale, px above and below */
#define UI_SIG_OVER      1            /* the over-range mark's half-width, px */
#define UI_SIG_CURVE_Y   122          /* band 3: the curve's line (no duck); the curve hangs below it */
#define UI_SIG_CURVE_H   34           /* band 3: 255 (full duck), px */
#define UI_SIG_ROW_H     20           /* band 4: a value row */
#define UI_PUMP_CYL_X0   56           /* page 2: the cylinder's walls */
#define UI_PUMP_CYL_X1   86
#define UI_PUMP_CYL_Y1   112          /* its bottom */
#define UI_PUMP_TOP      60           /* the piston's top at depth 0 */
#define UI_PUMP_STROKE   44           /* the stroke at depth 100 %, px */
#define UI_PUMP_HANDLE   14           /* the rod: the handle sits this far above the piston */
#define UI_PUMP_RULER_X  92           /* the stroke's ruler */
#define UI_PENV_X0       108          /* the envelope: its start; the ruler's span is UI_PENV_W px */
#define UI_PENV_W        120
#define UI_PENV_TOP      50           /* no duck */
#define UI_PENV_H        40           /* a 100 % duck, px below UI_PENV_TOP */
#define UI_PENV_RULER_Y  104
enum ui_sig_lens { UI_SLENS_100, UI_SLENS_25, UI_SLENS_6, UI_SLENSES };
#define UI_SIG_ROWS      5

typedef struct ui_signal {
    uint8_t track;                     /* enum ui_track: the data's colour */
    uint8_t lens;                      /* enum ui_sig_lens */
    uint8_t off;                       /* PUMP depth 0: band 3 says "off" */
    uint8_t depth;                     /* PUMP depth, 0..100 (page 2's stroke) */
    uint16_t attack10;                 /* page 2: attack, tenths of ms */
    uint16_t hold, release;            /* page 2: hold, release (to 1/e), ms */
    int16_t res[UI_SIG_COLS];          /* page 1: worn - clean, int16 full scale (oldest first) */
    uint8_t curve[UI_SIG_COLS];        /* the PUMP word, 0..255 (oldest first) */
    ui_kv knob[4];                     /* the knob columns' values (labels in ui_stage.knob_label) */
    ui_kv row[UI_SIG_ROWS];            /* band 4; label UI_KNOB_BLANK: none */
} ui_signal;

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
    uint8_t page;      /* the 16-step page shown (0..3): the TAPE's wave maps the page's steps to the loop (06-04) */
    uint8_t pad;
    ui_note note[UI_NOTES_MAX];
} ui_lane;

/* The TAPE on the screens (plan 06-04, docs/UI.md). Positions in half-rate samples, each in [0, len); len 0: empty
 * (nothing drawn: a zeroed ui_tape draws every screen as before). peak[b]: max |sample| >> 7 (0..255) over bucket b of
 * UI_TAPE_BUCKETS equal parts of the loop (app/npiq/live.c live_tape_scan). */
#define UI_TAPE_BUCKETS  256
#define UI_TAPE_SLICES   8
/* the LANE (STAGE band 4, TIME with focus TAPE): the wave on the steps' axis, the head's marker at the band's top */
#define UI_TAPE_MARK_H   3
/* SOUND page 1, bands 1-2: the reels (screen y), the speed ruler and the dub / input bars */
#define UI_REEL_L_X      84           /* the left reel's centre (supply) */
#define UI_REEL_R_X      196          /* the right reel's centre (take-up) */
#define UI_REEL_Y        60
#define UI_REEL_R        17           /* a full reel's radius */
#define UI_REEL_HUB      4            /* the hub's radius (an empty reel) */
#define UI_REEL_SPOKE    3            /* spokes (one marked) */
#define UI_REEL_TURN     44117u       /* half-rate samples a turn: half a turn a second at 100 % (audit M3) */
#define UI_SPEED_Y       99           /* the speed ruler's row; its numbers above it, the marker under it */
#define UI_SPEED_X0      52           /* 25 % here, 1 px a % (200 % at UI_SPEED_X0 + 175) */
#define UI_SPEED_MIN     25
#define UI_SPEED_MAX     200
#define UI_BAR_Y         106          /* the dub bar's top row; the input bar's at UI_BAR_Y + UI_BAR_DY */
#define UI_BAR_DY        7
#define UI_BAR_X0        84           /* 0 % here, 1 px a % */
#define UI_BAR_HGT       4
/* SOUND page 1, bands 3-4: the whole loop's wave */
#define UI_TWAVE_ZERO    164          /* the ZERO-LINE (screen y) */
#define UI_TWAVE_REACH   22           /* a peak of 255, px above and below */
#define UI_TWAVE_HEAD_Y0 136          /* the heads' lines span rows y0 .. y1 */
#define UI_TWAVE_HEAD_Y1 188
#define UI_TWAVE_NUM_Y   188          /* the slices' numbers */

enum ui_tape_rec { UI_TAPE_IDLE, UI_TAPE_WRITING, UI_TAPE_ARMED };   /* ui_stage.tape_rec (audit M1: 1 stays red) */

typedef struct ui_tape {
    uint32_t len;                      /* the loop, half-rate samples; 0: empty */
    uint32_t w;                        /* the write head */
    uint32_t rd;                       /* the sounding head (the glitch head during a gesture) */
    uint32_t fl;                       /* the flow head during a gesture */
    uint32_t gws, gn;                  /* the gesture's window: its start and length (gn 0: none) */
    uint8_t writing;                   /* the TAPE writes (first pass or overdub): the write head drawn red */
    uint8_t gon;                       /* a gesture sounds */
    uint8_t mode;                      /* npiq_tape.glitch_mode: 0 the flow, else 1 + mode | 4 rev | 8 half */
    uint8_t steps;                     /* TRACK 4's length L, steps (1..64): the LANE's axis */
    uint8_t speed;                     /* 25..200 % */
    uint8_t rev;                       /* 1: reverse */
    uint8_t dub, input;                /* 0..100 % */
    uint8_t peak[UI_TAPE_BUCKETS];
} ui_tape;

/* a block of the overlay (plan 07-05): bands 1-4 hold UI_BLOCKS of them, 4 a band, UI_BLOCK_W x UI_BAND_H each (block
 * i: band 1 + i / 4, column i % 4). top: the control's name (enum ui_str_id), n0 / n1 the numbers after it (0: none;
 * n1 not 0: a range, n0-n1); bot: what it does (enum ui_str_id), bnum a number after it (0: none). top UI_KNOB_BLANK:
 * an empty block. act, arg, keys are the app's (app/npiq/layers.h: the action, its argument, the keys it covers);
 * ui/ draws top and bot only */
#define UI_BLOCKS     16
#define UI_BLOCK_W    60
#define UI_BLOCK_TOP  8      /* the name's row in the block */
#define UI_BLOCK_BOT  22     /* the action's row */
enum ui_ovl { UI_OVL_NONE, UI_OVL_LEGEND, UI_OVL_HELP };
typedef struct ui_block {
    uint8_t top, n0, n1, bot, bnum;
    uint8_t act, arg;
    uint32_t keys;
} ui_block;

/* SETUP (plan 07-06, docs/UI.md "SETUP"): bands 1-4 are rows of a list, a name left (label glyphs) and its value
 * right (a word in label glyphs, or the number in big digits); the cursor row framed and white, the others grey.
 * Never red, never worn */
#define UI_SETUP_NUM 0xFEu            /* a row's val: the number num instead of a word */
typedef struct ui_setup {
    uint8_t name[4];                  /* enum ui_str_id; UI_KNOB_BLANK: no row in that band */
    uint8_t val[4];                   /* enum ui_str_id, UI_SETUP_NUM (num), UI_KNOB_BLANK (nothing) */
    uint16_t num;                     /* the number row's value in tenths (the tempo: 1205 is 120.5) */
    uint8_t cursor;                   /* the band (0..3) of the cursor row */
} ui_setup;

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
    uint8_t play, rec, scene_b, clock, clock_locked, mute_mask, step_lock, batt_low;
    uint8_t tape_rec;         /* enum ui_tape_rec: the status band's reel grey, red (writing) or white (armed) */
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
    /* PITCH (screen = UI_SCREEN_PITCH; plan 04-07): page 1 or 2 in page, everything else here */
    ui_pitch pitch;
    /* SOUND (screen = UI_SCREEN_SOUND; plan 04-08): page 1 or 2 in page */
    ui_sound sound;
    /* SIGNAL (screen = UI_SCREEN_SIGNAL; plan 05-05): page 1 or 2 in page */
    ui_signal signal;
    /* the wear visual (plan 05-06, ui/wear.h): the master WEAR macro 0..100, the animation's tick, CLEAN SCREEN (1:
     * never worn, the WEAR 0 screen bit for bit). A zeroed model draws as before. */
    uint8_t wear, wear_tick, clean;
    /* the TAPE (plan 06-04): LANE 4's wave (STAGE, TIME with focus TAPE) and SOUND page 1 with focus TAPE */
    ui_tape tape;
    /* the SCENES (plan 07-01): the STAGE's page 2 (page = 2) shows the morph 0..100 as a bar under KNOB 1's column */
    uint8_t morph;
    /* the overlay (plan 07-05, docs/UI.md "Legends and help"): ovl UI_OVL_LEGEND or UI_OVL_HELP draws bands 1-4 as
     * a grid of UI_BLOCKS blocks (blk, a const table in flash; hi: a bit per block drawn strong). UI_OVL_NONE (a
     * zeroed model): the screen as before */
    uint8_t ovl;
    uint16_t hi;
    const ui_block *blk;
    /* SETUP (screen = UI_SCREEN_SETUP; plan 07-06) */
    ui_setup setup;
} ui_stage;

#define UI_KNOB_BLANK 0xFFu       /* a knob with no meaning now: its column is left empty; as edit_unit: no unit */
/* the STAGE's page 2 (plan 07-01): the morph's bar under KNOB 1's column, 1 px a 2 % (0..50 px) in a 52 x 4 box */
#define UI_MORPH_X     4
#define UI_MORPH_Y     35
#define UI_MORPH_W     52
#define UI_MORPH_H     4

/* PITCH: the column centre of pitch class c (0..11), and a dot's row offset for a DEVIATION in tenths of a cent at
 * LENS +-50 cents (sharp = up: negative px), clamped to the reach; *over is set to -1 / +1 past the LENS, else 0. */
int ui_pitch_x(int c);
int ui_pitch_px(int dev10, int *over);

/* SOUND: an operator's box (left, top) for algorithm alg (0..7) and operator k (0..3); an envelope's ruler span in ms
 * (the smallest of 100, 1 000, 10 000, 40 000 that holds ms); a note's column (hundredths of a note, 20 Hz .. 20 kHz
 * on the filter's Hz ruler), clamped to the figure; the filter's level in tenths of a dB at a note (hundredths). */
void ui_alg_op(int alg, int k, int *x, int *y);
int ui_env_span(unsigned ms);
int ui_flt_x(int note100);
int ui_flt_db10(int note100, int cutoff, int reso);

/* SIGNAL: a residual value's row offset (up = positive: negative px) for a LENS (enum ui_sig_lens: full scale 32 768,
 * 8 192, 2 048), clamped to the reach; *over is -1 / +1 past it, else 0. The plunger's stroke in px for a depth
 * (0..100 %). The smallest LENS that holds a peak (absolute value). */
int ui_scope_px(int v, int lens, int *over);
int ui_pump_stroke(int depth);
int ui_scope_lens_for(int peak);

/* TAPE (plan 06-04): the speed ruler's column for a speed (25..200 %), a bar's end column for 0..100 %, the spokes'
 * angle index (0..63, a turn) for a head position, a step position's column offset for a loop position (px from the
 * first step of page 0: pos * steps * UI_STEP_W / len), and the status band's pictogram boxes (AC-24, audit M2):
 * UI_STATUS_BOXES rectangles x, y (from the band's top), w, h; every lit or unlit pixel of band 5 lies in one. */
int ui_tape_speed_x(int speed);
int ui_tape_bar_x(int pct);
int ui_tape_spoke(uint32_t pos);
int ui_tape_step_px(uint32_t pos, uint32_t len, int steps);
#define UI_STATUS_BOXES 10
extern const uint8_t ui_status_box[UI_STATUS_BOXES][4];

/* Vertical offset of a DEVIATION in px for a LENS: round half away from zero, clamped to the reach. */
int ui_lens_px(int dev10, int lens10);
int ui_lens_tenths(const ui_stage *m);

/* the overlay (plan 07-05): block b's name (which 0: top, n0, n1) or action (1: bot, bnum) as drawn; its length (0:
 * an empty block) */
#define UI_BLOCK_TEXT 16
int ui_block_text(const ui_block *b, int which, char out[UI_BLOCK_TEXT]);

/* Draw band 0..5 of the STAGE into out (out->y0 is set to 40 * band). */
void ui_stage_band(const ui_stage *m, int band, ui_band *out);

#endif
