/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE screen (stage.h). */
#include "stage.h"
#include "draw.h"
#include "font.h"
#include "palette.h"
#include "strings.h"

static const uint16_t ui_track_colour[UI_TRACKS] = { UI_C_KIT, UI_C_FM, UI_C_CLOUD, UI_C_TAPE };
static const uint8_t ui_track_name[UI_TRACKS] = { UI_S_KIT, UI_S_FM, UI_S_CLOUD, UI_S_TAPE };
static const uint8_t ui_lens_name[4] = { UI_S_LENS_10, UI_S_LENS_25, UI_S_LENS_50, UI_S_LENS_HALF };
static const uint8_t ui_clock_name[3] = { UI_S_CLK_INT, UI_S_CLK_USB, UI_S_CLK_TRS };

static int div_round(int num, int den)   /* den > 0; half away from zero */
{
    return num >= 0 ? (num + den / 2) / den : -((-num + den / 2) / den);
}

static int stage_clamp(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

int ui_lens_px(int dev10, int lens10)
{
    if (lens10 <= 0)
        return 0;
    dev10 = stage_clamp(dev10, -32768, 32767);
    return stage_clamp(div_round(dev10 * UI_LANE_REACH, lens10), -UI_LANE_REACH, UI_LANE_REACH);
}

int ui_lens_tenths(const ui_stage *m)
{
    switch (m->lens) {
    case UI_LENS_10: return 100;
    case UI_LENS_50: return 500;
    case UI_LENS_HALF_STEP: return m->step_ms10 >= 2 ? m->step_ms10 / 2 : 1;
    default: return 250;
    }
}

/* ---- band 0: knobs ------------------------------------------------------------------------------------ */

/* +20, -7, 0: at most 4 characters (sign and three digits) */
static void format_value(int v, char out[5])
{
    int n = 0, d = 100, started = 0;
    v = stage_clamp(v, -999, 999);
    if (v > 0)
        out[n++] = '+';
    else if (v < 0) {
        out[n++] = '-';
        v = -v;
    }
    for (; d > 0; d /= 10) {
        int digit = v / d;
        v -= digit * d;
        if (digit || started || d == 1) {
            out[n++] = (char)('0' + digit);
            started = 1;
        }
    }
    out[n] = '\0';
}

static void knob_band(const ui_stage *m, ui_band *b)
{
    int i;
    for (i = 0; i < 4; i++) {
        int x = i * UI_KNOB_COL_W, x1 = x + UI_KNOB_COL_W - 1;
        uint16_t c = m->held && i < 2 ? UI_C_RED : UI_C_TEXT;   /* a held step's lock and chance: red */
        if (m->edit == i) {
            char v[5];
            format_value(m->edit_value, v);
            ui_text(b, x + 1, b->y0 + 2, UI_TEXT_BIG, v, c, UI_C_BLACK, x1);
            if (m->edit_unit < UI_S_COUNT)   /* a count (rico) has no unit */
                ui_text(b, x + 1, b->y0 + 27, UI_TEXT_LABEL, ui_str((enum ui_str_id)m->edit_unit), c, UI_C_BLACK, x1);
        } else if (m->knob_label[i] < UI_S_COUNT) {
            ui_text(b, x + 4, b->y0 + 14, UI_TEXT_LABEL, ui_str((enum ui_str_id)m->knob_label[i]), c, UI_C_BLACK, x1);
        }
    }
}

/* ---- bands 1-4: LANES --------------------------------------------------------------------------------- */

/* 1..255 as decimal digits (a TIME page's first step) */
static void format_count(unsigned v, char out[4])
{
    int n = 0;
    if (v >= 100u)
        out[n++] = (char)('0' + v / 100u);
    if (v >= 10u)
        out[n++] = (char)('0' + v / 10u % 10u);
    out[n++] = (char)('0' + v % 10u);
    out[n] = '\0';
}

static void lane_band(const ui_stage *m, int t, ui_band *b)
{
    const ui_lane *l = &m->lane[t];
    int time = m->screen == UI_SCREEN_TIME;
    int tr = time ? m->band_track[t] % UI_TRACKS : t;
    int focus = time ? m->band_focus == t : m->focus == t;
    uint16_t c = focus ? ui_track_colour[tr] : ui_dim(ui_track_colour[tr]);
    int zero = b->y0 + UI_LANE_ZERO;
    int lens10 = ui_lens_tenths(m);
    int step10 = m->step_ms10 ? m->step_ms10 : 1;
    int ruler = time ? m->band_steps[t] : UI_PAGE_STEPS;
    int s, k;

    if (time && m->band_label[t] >= UI_S_COUNT) {
        char num[4];
        format_count(m->band_num[t], num);
        ui_text(b, 4, b->y0 + 4, UI_TEXT_LABEL, num, UI_C_TEXT, UI_C_BLACK, UI_LANE_X0 - 5);
    } else {
        ui_text(b, 4, b->y0 + 4, UI_TEXT_LABEL,
                ui_str((enum ui_str_id)(time ? m->band_label[t] : ui_track_name[t])), UI_C_TEXT, UI_C_BLACK,
                UI_LANE_X0 - 5);
    }
    if (focus) {
        ui_text(b, 4, b->y0 + 24, UI_TEXT_LABEL, ui_str((enum ui_str_id)ui_lens_name[m->lens & 3u]), UI_C_TEXT, UI_C_BLACK,
                UI_LANE_X0 - 5);
        ui_fill(b, 0, b->y0 + 4, 2, 32, c);   /* focus bar, beside the label */
    }

    /* GRID: ZERO-LINE and a ruler tick at each beat (steps 1, 5, 9, 13); on TIME the ruler stops at the TRACK's
     * length (a page past it: the ZERO-LINE only) */
    ui_hline(b, UI_LANE_X0, UI_W - 1, zero, UI_C_GRID);
    for (s = 0; s < UI_PAGE_STEPS && s < ruler; s += 4)
        ui_vline(b, UI_LANE_X0 + s * UI_STEP_W, zero - 3, zero + 3, UI_C_GRID);

    /* the step cursor: 1 px at the playhead column's left edge, the LANE's colour (never red, HANDOFF 5.5.2); under
     * the dots */
    if (l->cursor >= 1 && l->cursor <= UI_PAGE_STEPS)
        ui_vline(b, UI_LANE_X0 + (l->cursor - 1) * UI_STEP_W + 1, b->y0 + 2, b->y0 + UI_BAND_H - 3, c);

    for (k = 0; k < l->n && k < UI_NOTES_MAX; k++) {
        const ui_note *nt = &l->note[k];
        int cx, cy, r;
        if (nt->step >= UI_PAGE_STEPS)
            continue;
        cx = UI_LANE_X0 + nt->step * UI_STEP_W + UI_STEP_W / 2
           + stage_clamp(div_round(stage_clamp(nt->dev10, -9999, 9999) * UI_STEP_W, step10), -UI_LANE_SHIFT, UI_LANE_SHIFT);
        cy = zero + ui_lens_px(nt->dev10, lens10);
        if (nt->halo)
            ui_dither(b, cx - nt->halo, cy - 1, 2 * nt->halo + 1, 3, c);
        if (focus && cy != zero)
            ui_vline(b, cx, zero, cy, c);   /* the wire: how far from the GRID */
        ui_dot(b, cx, cy, (enum ui_dot_state)nt->state, c);
        for (r = 1; r <= nt->rico && r <= 4; r++) {   /* RICOCHET: smaller and smaller after the dot */
            int side = r < 3 ? 3 - r + 1 : 1;
            ui_fill(b, cx + UI_DOT_R + 4 * r - 2, cy - side / 2, side, side, c);
        }
    }
}

/* ---- TIME page 2: the RICOCHET figure (bands 1-2) and the velocity bars (band 4), plan 03-07 ------------ */

/* 0..65535 as decimal digits */
static void format_u(unsigned v, char out[6])
{
    char tmp[6];
    int n = 0, k = 0;
    do {
        tmp[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v && n < 5);
    while (n)
        out[k++] = tmp[--n];
    out[k] = '\0';
}

/* a time: 412 ms as 412ms; past 9 999 ms tenths of a second, 22.3s (rounded) */
static void format_time(unsigned ms, char num[8], enum ui_str_id *unit)
{
    if (ms <= 9999u) {
        format_u(ms, num);
        *unit = UI_S_MS;
    } else {
        unsigned d = (ms + 50u) / 100u, k;
        format_u(d / 10u, num);
        for (k = 0; num[k]; k++)
            ;
        num[k] = '.';
        num[k + 1u] = (char)('0' + d % 10u);
        num[k + 2u] = '\0';
        *unit = UI_S_SEC;
    }
}

static int time_width(unsigned ms)
{
    char num[8];
    enum ui_str_id u;
    format_time(ms, num, &u);
    return ui_text_width(UI_TEXT_LABEL, num) + ui_text_width(UI_TEXT_LABEL, ui_str(u));
}

/* a time and its unit (ui/strings.h), from x */
static void draw_time(ui_band *b, int x, int y, unsigned ms, int box_x1)
{
    char num[8];
    enum ui_str_id u;
    format_time(ms, num, &u);
    ui_text(b, x, y, UI_TEXT_LABEL, num, UI_C_TEXT, UI_C_BLACK, box_x1);
    ui_text(b, x + ui_text_width(UI_TEXT_LABEL, num), y, UI_TEXT_LABEL, ui_str(u), UI_C_TEXT, UI_C_BLACK, box_x1);
}

/* a ball, radius 2 (5 x 5, corners off): outlined, or filled for the marker */
static void ball(ui_band *b, int cx, int cy, int filled, uint16_t c)
{
    if (filled) {
        ui_fill(b, cx - 1, cy - 2, 3, 5, c);
        ui_fill(b, cx - 2, cy - 1, 5, 3, c);
        return;
    }
    ui_hline(b, cx - 1, cx + 1, cy - 2, c);
    ui_hline(b, cx - 1, cx + 1, cy + 2, c);
    ui_vline(b, cx - 2, cy - 1, cy + 1, c);
    ui_vline(b, cx + 2, cy - 1, cy + 1, c);
    ui_hline(b, cx - 1, cx + 1, cy - 1, UI_C_BLACK);   /* the inside cleared: an arc does not fill an outlined ball */
    ui_hline(b, cx - 1, cx + 1, cy, UI_C_BLACK);
    ui_hline(b, cx - 1, cx + 1, cy + 1, UI_C_BLACK);
}

/* The figure is drawn whole into each of bands 1 and 2: the primitives clip to the band. A ball sits on the ruler;
 * arc k rises from landing k to landing k + 1, h[k] px at its middle (a parabola: the body's flight); landings
 * closer than a ball are drawn where they fall, overlapping (the spacing is the measurement). */
static void fig_band(const ui_stage *m, ui_band *b)
{
    const ui_rico *r = &m->rico;
    uint16_t c = ui_track_colour[r->track % UI_TRACKS];
    int n = r->n > UI_RICO_MAX ? UI_RICO_MAX : r->n, cy = UI_FIG_BASE - UI_FIG_BALL - 1, k, x;
    char num[7];   /* a sign and up to 5 digits */

    /* the voice, and what this page does not edit: inv, rise */
    ui_text(b, 4, UI_BAND_H + 4, UI_TEXT_LABEL, ui_str((enum ui_str_id)(r->label < UI_S_COUNT ? r->label : UI_S_RICO)),
            UI_C_TEXT, UI_C_BLACK, UI_LANE_X0 - 5);
    ui_fill(b, 0, UI_BAND_H + 4, 2, 32, c);   /* focus bar, as a focus LANE's */
    if (r->inv)
        ui_text(b, 4, UI_BAND_H + 20, UI_TEXT_LABEL, ui_str(UI_S_INV), UI_C_TEXT, UI_C_BLACK, UI_LANE_X0 - 5);
    if (r->rise) {
        int v = r->rise < 0 ? -r->rise : r->rise;
        num[0] = r->rise < 0 ? '-' : '+';
        format_u((unsigned)v, num + 1);
        ui_text(b, 4, UI_BAND_H + 44, UI_TEXT_LABEL, num, UI_C_TEXT, UI_C_BLACK, UI_LANE_X0 - 5);
        ui_text(b, 4, UI_BAND_H + 56, UI_TEXT_LABEL, ui_str(UI_S_CT), UI_C_TEXT, UI_C_BLACK, UI_LANE_X0 - 5);
    }

    /* the ruler: a baseline from the hit, a tick at the hit and every tick_ms, the spacing and the total in ms */
    ui_hline(b, UI_FIG_X0, UI_FIG_X1, UI_FIG_BASE, UI_C_GRID);
    ui_vline(b, UI_FIG_X0, UI_FIG_BASE, UI_FIG_BASE + 3, UI_C_TEXT);
    for (k = 0; k < r->ticks && k < UI_FIG_TICKS; k++)
        ui_vline(b, r->tick_x[k], UI_FIG_BASE, UI_FIG_BASE + 3, UI_C_TEXT);
    if (r->ticks)
        draw_time(b, UI_FIG_X0, UI_FIG_BASE + 5, r->tick_ms, 140);
    draw_time(b, UI_FIG_X1 + 1 - time_width(r->total_ms), UI_FIG_BASE + 5, r->total_ms, UI_W - 1);

    /* the arcs, then the balls on top */
    for (k = 0; k < n; k++) {
        int xa = r->x[k], xb = r->x[k + 1], w = xb - xa, h = r->h[k], px = xa, py = cy;
        if (w <= 0) {
            ui_vline(b, xa, cy - h, cy, c);   /* a gap under a pixel: straight up and down */
            continue;
        }
        for (x = xa + 1; x <= xb; x++) {
            int y = cy - (4 * h * (x - xa) * (xb - x) + w * w / 2) / (w * w);
            ui_line(b, (int16_t)px, (int16_t)py, (int16_t)x, (int16_t)y, c);
            px = x;
            py = y;
        }
    }
    for (k = 0; k <= n; k++)
        ball(b, r->x[k], cy, k == r->mark, c);
}

/* band 4: a bar under each landing, its height the velocity left (UI_BAR_H = the hit's); 100 % and 50 % lines */
static void bars_band(const ui_stage *m, ui_band *b)
{
    const ui_rico *r = &m->rico;
    uint16_t c = ui_track_colour[r->track % UI_TRACKS];
    int n = r->n > UI_RICO_MAX ? UI_RICO_MAX : r->n, k;
    char num[6];
    ui_hline(b, UI_FIG_X0, UI_FIG_X1, UI_BAR_BOTTOM - UI_BAR_H + 1, UI_C_GRID);
    ui_hline(b, UI_FIG_X0, UI_FIG_X1, UI_BAR_BOTTOM - UI_BAR_H / 2 + 1, UI_C_GRID);
    ui_hline(b, UI_FIG_X0, UI_FIG_X1, UI_BAR_BOTTOM + 1, UI_C_GRID);
    format_u(100u, num);
    ui_text(b, 4, UI_BAR_BOTTOM - UI_BAR_H - 5, UI_TEXT_LABEL, num, UI_C_TEXT, UI_C_BLACK, UI_LANE_X0 - 5);
    ui_text(b, 4 + ui_text_width(UI_TEXT_LABEL, num), UI_BAR_BOTTOM - UI_BAR_H - 5, UI_TEXT_LABEL, ui_str(UI_S_PCT),
            UI_C_TEXT, UI_C_BLACK, UI_LANE_X0 - 5);
    for (k = 0; k <= n; k++) {
        int h = r->bar[k] > UI_BAR_H ? UI_BAR_H : r->bar[k];
        ui_fill(b, r->x[k] - 1, UI_BAR_BOTTOM - h + 1, 3, h, c);
    }
}

/* ---- band 5: status ----------------------------------------------------------------------------------- */

static void disc(ui_band *b, int cx, int cy, int r, uint16_t c)
{
    int dy;
    for (dy = -r; dy <= r; dy++) {
        int dx = 0;
        while ((dx + 1) * (dx + 1) + dy * dy <= r * r)
            dx++;
        ui_hline(b, cx - dx, cx + dx, cy + dy, c);
    }
}

static void status_band(const ui_stage *m, ui_band *b)
{
    int cy = b->y0 + 20, i;
    char bpm[5];
    uint16_t lit = UI_C_TEXT, off = UI_C_GRID;

    format_value(m->bpm, bpm);   /* bpm > 0: no sign */
    ui_text(b, 2, b->y0 + 2, UI_TEXT_BIG, bpm[0] == '+' ? bpm + 1 : bpm, UI_C_TEXT, UI_C_BLACK, 49);
    ui_text(b, 2, b->y0 + 27, UI_TEXT_LABEL, ui_str(UI_S_BPM), UI_C_TEXT, UI_C_BLACK, 49);

    /* play: a triangle, x 56..65 */
    for (i = 0; i < 10; i++)
        ui_vline(b, 56 + i, cy - 5 + i / 2, cy + 5 - i / 2, m->play ? lit : off);
    /* rec: a disc, x 71..81, red only when recording */
    disc(b, 76, cy, 5, m->rec ? UI_C_RED : off);
    /* SCENE: the active letter in a box, x 88..100 */
    ui_rect(b, 88, cy - 9, 13, 18, lit);
    ui_text(b, 91, cy - 6, UI_TEXT_LABEL, ui_str(m->scene_b ? UI_S_SCENE_B : UI_S_SCENE_A), UI_C_TEXT, UI_C_BLACK, 98);
    /* clock source, x 106..128, underlined when locked */
    ui_text(b, 106, cy - 6, UI_TEXT_LABEL, ui_str((enum ui_str_id)ui_clock_name[m->clock % 3u]), UI_C_TEXT, UI_C_BLACK, 130);
    ui_hline(b, 106, 128, cy + 8, m->clock_locked ? lit : off);
    /* mutes: one square per TRACK in LANE order, x 138..175; filled = muted */
    for (i = 0; i < UI_TRACKS; i++) {
        int x = 138 + 10 * i;
        if (m->mute_mask & (1u << i))
            ui_fill(b, x, cy - 3, 7, 7, lit);
        else
            ui_rect(b, x, cy - 3, 7, 7, off);
    }
    /* step lock: a padlock, x 182..190, red only when a lock is active */
    {
        uint16_t c = m->step_lock ? UI_C_RED : off;
        ui_rect(b, 184, cy - 7, 5, 6, c);
        ui_fill(b, 182, cy - 2, 9, 7, c);
    }
    /* TAPE recording: a reel, x 197..207, red only when recording */
    {
        uint16_t c = m->tape_rec ? UI_C_RED : off;
        disc(b, 202, cy, 5, c);
        disc(b, 202, cy, 1, UI_C_BLACK);
    }
    /* low battery: x 216..233 */
    {
        uint16_t c = m->batt_low ? lit : off;
        ui_rect(b, 216, cy - 4, 16, 9, c);
        ui_fill(b, 232, cy - 2, 2, 5, c);
        if (m->batt_low)
            ui_fill(b, 218, cy - 2, 3, 5, c);
    }
}

void ui_stage_band(const ui_stage *m, int band, ui_band *out)
{
    out->y0 = band * UI_BAND_H;
    ui_clear(out, UI_C_BLACK);
    if (band == 0)
        knob_band(m, out);
    else if (band >= 1 && band <= 4) {
        if (m->screen == UI_SCREEN_TIME && m->page == 2 && band != 3)
            (band == 4 ? bars_band : fig_band)(m, out);
        else
            lane_band(m, band - 1, out);
    }
    else if (band == 5)
        status_band(m, out);
}
