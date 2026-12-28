/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE screen and its TIME, PITCH and SOUND screens (stage.h). */
#include "stage.h"
#include "wear.h"
#include "draw.h"
#include "font.h"
#include "palette.h"
#include "strings.h"

static const uint16_t ui_track_colour[UI_TRACKS] = { UI_C_KIT, UI_C_FM, UI_C_CLOUD, UI_C_TAPE };
static const uint8_t ui_track_name[UI_TRACKS] = { UI_S_KIT, UI_S_FM, UI_S_CLOUD, UI_S_TAPE };
static const uint8_t ui_lens_name[4] = { UI_S_LENS_10, UI_S_LENS_25, UI_S_LENS_50, UI_S_LENS_HALF };
static const uint8_t ui_clock_name[UI_CLOCKS] = { UI_S_CLK_INT, UI_S_CLK_USB, UI_S_CLK_TRS, UI_S_CLK_EXT, UI_S_CLK_LOST };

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

/* +20, -7, 0: at most 4 characters (sign and three digits); unsigned (the tempo, plan 07-06): no + */
static void format_value(int v, char out[5], int plus)
{
    int n = 0, d = 100, started = 0;
    v = stage_clamp(v, -999, 999);
    if (v > 0 && plus)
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
            format_value(m->edit_value, v, m->edit_unit != UI_S_BPM);
            ui_text(b, x + 1, b->y0 + 2, UI_TEXT_BIG, v, c, UI_C_BLACK, x1);
            if (m->edit_unit < UI_S_COUNT)   /* a count (rico) has no unit */
                ui_text(b, x + 1, b->y0 + 27, UI_TEXT_LABEL, ui_str((enum ui_str_id)m->edit_unit), c, UI_C_BLACK, x1);
        } else if (m->knob_label[i] < UI_S_COUNT) {
            ui_text(b, x + 4, b->y0 + 14, UI_TEXT_LABEL, ui_str((enum ui_str_id)m->knob_label[i]), c, UI_C_BLACK, x1);
        }
    }
    if (m->screen == UI_SCREEN_STAGE && m->page == 2) {   /* page 2 (plan 07-01): the morph's bar, a toward b */
        int w = (stage_clamp(m->morph, 0, 100) + 1) / 2;
        ui_rect(b, UI_MORPH_X, b->y0 + UI_MORPH_Y, UI_MORPH_W, UI_MORPH_H, UI_C_GRID);
        if (w)
            ui_fill(b, UI_MORPH_X + 1, b->y0 + UI_MORPH_Y + 1, w, UI_MORPH_H - 2, UI_C_TEXT);
    }
}

/* ---- bands 1-4: SETUP's rows (plan 07-06) ----------------------------------------------------------------- */

/* tenths as 120.5 (0..9999) */
static void format_tenths(unsigned v, char out[7])
{
    int n = 0;
    v = v > 9999u ? 9999u : v;
    if (v >= 1000u)
        out[n++] = (char)('0' + v / 1000u);
    if (v >= 100u)
        out[n++] = (char)('0' + v / 100u % 10u);
    out[n++] = (char)('0' + v / 10u % 10u);
    out[n++] = '.';
    out[n++] = (char)('0' + v % 10u);
    out[n] = '\0';
}

static void setup_band(const ui_stage *m, int band, ui_band *b)
{
    const ui_setup *s = &m->setup;
    int r = band - 1, cur = r == s->cursor;
    uint16_t c = cur ? UI_C_TEXT : UI_C_MUTED;
    if (s->name[r] >= UI_S_COUNT)
        return;
    if (cur)
        ui_rect(b, 2, b->y0 + 2, UI_W - 4, UI_BAND_H - 4, UI_C_TEXT);
    ui_text(b, 10, b->y0 + 14, UI_TEXT_LABEL, ui_str((enum ui_str_id)s->name[r]), c, UI_C_BLACK, UI_W / 2 - 1);
    if (s->val[r] == UI_SETUP_NUM) {
        char v[7];
        format_tenths(s->num, v);
        ui_text(b, UI_W - 10 - ui_text_width(UI_TEXT_BIG, v), b->y0 + 8, UI_TEXT_BIG, v, c, UI_C_BLACK, UI_W - 6);
    } else if (s->val[r] < UI_S_COUNT) {
        const char *w = ui_str((enum ui_str_id)s->val[r]);
        ui_text(b, UI_W - 10 - ui_text_width(UI_TEXT_LABEL, w), b->y0 + 14, UI_TEXT_LABEL, w, c, UI_C_BLACK, UI_W - 6);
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

/* ---- the TAPE (plan 06-04, docs/UI.md) ------------------------------------------------------------------ */

int ui_tape_speed_x(int speed)
{
    return UI_SPEED_X0 + stage_clamp(speed, UI_SPEED_MIN, UI_SPEED_MAX) - UI_SPEED_MIN;
}

int ui_tape_bar_x(int pct)
{
    return UI_BAR_X0 + stage_clamp(pct, 0, 100);
}

int ui_tape_spoke(uint32_t pos)
{
    return (int)((pos % UI_REEL_TURN) * 64u / UI_REEL_TURN);   /* < 44 117 x 64 */
}

int ui_tape_step_px(uint32_t pos, uint32_t len, int steps)
{
    if (!len || steps < 1)
        return 0;
    return (int)(pos * (uint32_t)steps * UI_STEP_W / len);     /* <= 131 071 x 64 x 12 < 2^27 */
}

/* the largest peak over the loop's part [p0, p1) of a whole of n (px, any unit), at least one bucket */
static int tape_peak(const ui_tape *tp, uint32_t p0, uint32_t p1, uint32_t n)
{
    uint32_t b0 = p0 * UI_TAPE_BUCKETS / n, b1 = p1 * UI_TAPE_BUCKETS / n, b;
    int m = 0;
    if (b1 <= b0)
        b1 = b0 + 1u;
    for (b = b0; b < b1 && b < UI_TAPE_BUCKETS; b++)
        if (tp->peak[b] > m)
            m = tp->peak[b];
    return m;
}

/* LANE 4 (STAGE) or a TIME band with focus TAPE: the wave on the steps' axis (decision A: step s of the page at loop
 * fraction s / L), dithered in the LANE's colour (E); the slices' starts as ticks at the band's bottom; the sounding
 * head as a marker at its top, where it really is (audit S3) */
static void tape_lane(const ui_stage *m, const ui_lane *l, ui_band *b, int zero, uint16_t c)
{
    const ui_tape *tp = &m->tape;
    int steps = tp->steps ? tp->steps : 1, k;
    uint32_t whole = (uint32_t)steps * UI_STEP_W, first = (uint32_t)l->page * UI_PAGE_STEPS * UI_STEP_W, x;
    int head = ui_tape_step_px(tp->rd, tp->len, steps) - (int)first;
    for (x = 0; x < UI_PAGE_STEPS * UI_STEP_W && first + x < whole; x++) {
        int h = tape_peak(tp, first + x, first + x + 1u, whole) * UI_LANE_REACH / 255;
        if (h > 0)
            ui_dither(b, UI_LANE_X0 + (int)x, zero - h, 1, 2 * h + 1, c);
    }
    for (k = 0; k < UI_TAPE_SLICES; k++) {
        int px = (int)((uint32_t)k * whole / UI_TAPE_SLICES) - (int)first;
        if (px >= 0 && px < UI_PAGE_STEPS * UI_STEP_W)
            ui_vline(b, UI_LANE_X0 + px, b->y0 + UI_BAND_H - 4, b->y0 + UI_BAND_H - 2, UI_C_GRID);
    }
    if (head >= 0 && head < UI_PAGE_STEPS * UI_STEP_W)
        for (k = 0; k < UI_TAPE_MARK_H; k++)   /* a small triangle pointing down */
            ui_hline(b, UI_LANE_X0 + head - (UI_TAPE_MARK_H - 1 - k), UI_LANE_X0 + head + (UI_TAPE_MARK_H - 1 - k),
                     b->y0 + 1 + k, c);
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

    if (tr == UI_TRK_TAPE && m->tape.len)
        tape_lane(m, l, b, zero, c);     /* the loop's wave behind the GRID and the dots (plan 06-04) */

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

/* ---- PITCH (plan 04-07): pages 1 and 2 ---------------------------------------------------------------- */

int ui_pitch_x(int c)
{
    return UI_LANE_X0 + stage_clamp(c, 0, UI_PITCH_CLASSES - 1) * UI_PITCH_COL_W + UI_PITCH_COL_W / 2;
}

int ui_pitch_px(int dev10, int *over)
{
    *over = dev10 > UI_PITCH_LENS10 ? 1 : (dev10 < -UI_PITCH_LENS10 ? -1 : 0);
    return -ui_lens_px(dev10, UI_PITCH_LENS10);   /* sharp = up */
}

/* hundredths of a Hz as 0.50 (two decimals) */
static void format_hz(unsigned v, char out[8])
{
    int n;
    format_u(v / 100u, out);
    for (n = 0; out[n]; n++)
        ;
    out[n] = '.';
    out[n + 1] = (char)('0' + v / 10u % 10u);
    out[n + 2] = (char)('0' + v % 10u);
    out[n + 3] = '\0';
}

/* a knob column's value, small, from x */
static void pitch_value(const ui_pitch *pt, int i, ui_band *b, int x, int y, int x1, uint16_t c)
{
    char num[8];
    int v = pt->kval[i];
    switch (pt->kfmt[i]) {
    case UI_KF_INT:
        format_value(v, num, 1);
        if (num[0] == '+')   /* a setting, not a DEVIATION: no plus */
            num[0] = ' ';
        ui_text(b, x, y, UI_TEXT_LABEL, num[0] == ' ' ? num + 1 : num, c, UI_C_BLACK, x1);
        if (pt->kunit[i] < UI_S_COUNT)
            ui_text(b, x + ui_text_width(UI_TEXT_LABEL, num[0] == ' ' ? num + 1 : num), y, UI_TEXT_LABEL,
                    ui_str((enum ui_str_id)pt->kunit[i]), c, UI_C_BLACK, x1);
        break;
    case UI_KF_TIME: {
        enum ui_str_id u;
        format_time((unsigned)(v < 0 ? 0 : v), num, &u);
        ui_text(b, x, y, UI_TEXT_LABEL, num, c, UI_C_BLACK, x1);
        ui_text(b, x + ui_text_width(UI_TEXT_LABEL, num), y, UI_TEXT_LABEL, ui_str(u), c, UI_C_BLACK, x1);
        break;
    }
    case UI_KF_HZ:
        format_hz((unsigned)(v < 0 ? 0 : v), num);
        ui_text(b, x, y, UI_TEXT_LABEL, num, c, UI_C_BLACK, x1);
        ui_text(b, x + ui_text_width(UI_TEXT_LABEL, num), y, UI_TEXT_LABEL, ui_str(UI_S_HZ), c, UI_C_BLACK, x1);
        break;
    case UI_KF_NAME:
        if (pt->kunit[i] < UI_S_COUNT) {
            const char *t = ui_str((enum ui_str_id)pt->kunit[i]);
            ui_text(b, x, y, UI_TEXT_LABEL, t, c, UI_C_BLACK, x1);
            if (pt->knum[i]) {
                format_count(pt->knum[i], num);
                ui_text(b, x + ui_text_width(UI_TEXT_LABEL, t), y, UI_TEXT_LABEL, num, c, UI_C_BLACK, x1);
            }
        }
        break;
    default:
        break;
    }
}

/* band 0 on PITCH: each column its label and its value; the patch mark under them while the TRACK plays its patch's pitch */
static void pitch_knob_band(const ui_stage *m, ui_band *b)
{
    const ui_pitch *pt = &m->pitch;
    int i;
    if (pt->empty)
        return;
    for (i = 0; i < 4; i++) {
        int x = i * UI_KNOB_COL_W, x1 = x + UI_KNOB_COL_W - 1;
        if (m->knob_label[i] >= UI_S_COUNT)
            continue;
        ui_text(b, x + 4, b->y0 + 2, UI_TEXT_LABEL, ui_str((enum ui_str_id)m->knob_label[i]), UI_C_TEXT, UI_C_BLACK, x1);
        pitch_value(pt, i, b, x + 4, b->y0 + 15, x1, m->edit == i ? ui_track_colour[pt->track % UI_TRACKS] : UI_C_TEXT);
        if (pt->patch)
            ui_text(b, x + 4, b->y0 + 28, UI_TEXT_LABEL, ui_str(UI_S_PATCH), UI_C_GRID, UI_C_BLACK, x1);
    }
}

/* a pitch dot at column cx, ZERO-LINE zero: the wire in the focus band; past the LENS the dot is hollow at the edge
 * with the over-range mark, a short bar each side of it on its row */
static void pitch_dot(ui_band *b, int cx, int zero, int dev10, int focus, uint16_t c)
{
    int over, cy = zero + ui_pitch_px(dev10, &over);
    if (focus && cy != zero)
        ui_vline(b, cx, zero, cy, c);
    ui_dot(b, cx, cy, over ? UI_DOT_HOLLOW : UI_DOT_FULL, c);
    if (over) {
        ui_hline(b, cx - UI_DOT_R - 1 - UI_PITCH_OVER, cx - UI_DOT_R - 2, cy, c);
        ui_hline(b, cx + UI_DOT_R + 2, cx + UI_DOT_R + 1 + UI_PITCH_OVER, cy, c);
    }
}

/* PITCH page 1 band t (0..3): 1 the TUNING, 2 the voices' whole DEVIATION (the focus band), 3 DRIFT, 4 glide +
 * vibrato + rise. Two voices on one class stand apart by UI_DOT_R + 1 px each side. */
static void pitch_lane_band(const ui_stage *m, int t, ui_band *b)
{
    static const uint8_t label[4] = { UI_KNOB_BLANK, UI_S_PITCH, UI_S_DRIFT, UI_S_MOD };
    static const uint8_t names[UI_PITCH_CLASSES] = { UI_S_N_C, UI_KNOB_BLANK, UI_S_N_D, UI_KNOB_BLANK, UI_S_N_E,
                                                     UI_S_N_F, UI_KNOB_BLANK, UI_S_N_G, UI_KNOB_BLANK, UI_S_N_A,
                                                     UI_KNOB_BLANK, UI_S_N_B };
    const ui_pitch *pt = &m->pitch;
    int focus = t == 1, zero = b->y0 + UI_LANE_ZERO, k, same;
    uint16_t c = focus ? ui_track_colour[pt->track % UI_TRACKS] : ui_dim(ui_track_colour[pt->track % UI_TRACKS]);
    char num[4];

    if (pt->empty) {                     /* one label: band 2 on page 1 (page 2: the figure's band 1 has it) */
        if (t == 1 && m->page != 2)
            ui_text(b, UI_LANE_X0 + 4, b->y0 + 14, UI_TEXT_LABEL, ui_str(UI_S_NONE), UI_C_TEXT, UI_C_BLACK, UI_W - 1);
        return;
    }
    /* label; the LENS and focus bar in band 2 */
    if (t == 0) {
        const char *nm = ui_str((enum ui_str_id)(pt->table_label < UI_S_COUNT ? pt->table_label : UI_S_TUNING));
        ui_text(b, 4, b->y0 + 4, UI_TEXT_LABEL, nm, UI_C_TEXT, UI_C_BLACK, UI_LANE_X0 - 5);
        if (pt->table_num) {
            format_count(pt->table_num, num);
            ui_text(b, 4 + ui_text_width(UI_TEXT_LABEL, nm), b->y0 + 4, UI_TEXT_LABEL, num, UI_C_TEXT, UI_C_BLACK,
                    UI_LANE_X0 - 5);
        }
        ui_text(b, 4, b->y0 + 24, UI_TEXT_LABEL, ui_str(UI_S_REF), UI_C_GRID, UI_C_BLACK, UI_LANE_X0 - 5);
    } else {
        ui_text(b, 4, b->y0 + 4, UI_TEXT_LABEL, ui_str((enum ui_str_id)label[t]), UI_C_TEXT, UI_C_BLACK,
                UI_LANE_X0 - 5);
    }
    if (focus) {
        ui_text(b, 4, b->y0 + 24, UI_TEXT_LABEL, ui_str(UI_S_LENS_CT), UI_C_TEXT, UI_C_BLACK, UI_LANE_X0 - 5);
        ui_fill(b, 0, b->y0 + 4, 2, 32, c);
    }
    /* GRID: the ZERO-LINE and a tick at each class's left edge, a taller one at C */
    ui_hline(b, UI_LANE_X0, UI_W - 1, zero, UI_C_GRID);
    for (k = 0; k < UI_PITCH_CLASSES; k++)
        ui_vline(b, UI_LANE_X0 + k * UI_PITCH_COL_W, zero - (k ? 2 : 4), zero + (k ? 2 : 4), UI_C_GRID);

    if (t == 0) {
        /* the natural classes' names on top; the reference class underlined at the bottom */
        for (k = 0; k < UI_PITCH_CLASSES; k++)
            if (names[k] < UI_S_COUNT)
                ui_text(b, ui_pitch_x(k) - 3, b->y0 + 1, UI_TEXT_LABEL, ui_str((enum ui_str_id)names[k]), UI_C_GRID,
                        UI_C_BLACK, UI_W - 1);
        ui_hline(b, ui_pitch_x(pt->ref % UI_PITCH_CLASSES) - 5, ui_pitch_x(pt->ref % UI_PITCH_CLASSES) + 5,
                 b->y0 + UI_BAND_H - 2, UI_C_TEXT);
        for (k = 0; k < UI_PITCH_CLASSES; k++)
            pitch_dot(b, ui_pitch_x(k), zero, pt->tun10[k], 0, c);
        return;
    }
    same = pt->v_on[0] && pt->v_on[1] && pt->v_class[0] == pt->v_class[1];
    for (k = 0; k < UI_PITCH_VOICES; k++) {
        int cx, v;
        if (!pt->v_on[k])
            continue;
        cx = ui_pitch_x(pt->v_class[k] % UI_PITCH_CLASSES) + (same ? (k ? UI_DOT_R + 1 : -UI_DOT_R - 1) : 0);
        v = t == 1 ? pt->v_dev10[k] : (t == 2 ? pt->v_drift10[k] : pt->v_mod10[k]);
        pitch_dot(b, cx, zero, v, focus, c);
    }
}

/* PITCH page 2, bands 1-2: the DRIFT figure, drawn whole into each band (the primitives clip). A cents ruler (0,
 * +-50, +-100); the anchor on the ZERO-LINE; dashed limits at +-depth (the cable's length); the float at the focus
 * voice's live DRIFT, tied to the anchor by the cable; hollow and at rest on the ZERO-LINE when nothing sounds. */
static void drift_fig_band(const ui_stage *m, ui_band *b)
{
    static const int16_t marks[5] = { 1000, 500, 0, -500, -1000 };
    const ui_pitch *pt = &m->pitch;
    uint16_t c = ui_track_colour[pt->track % UI_TRACKS];
    int zero = UI_DRIFT_ZERO, k, fx = UI_DRIFT_ANCHOR_X + UI_DRIFT_FLOAT_DX, fy, depth_px, v, on;
    char num[7];

    if (pt->empty) {
        if (b->y0 == UI_BAND_H)
            ui_text(b, UI_LANE_X0 + 4, b->y0 + 14, UI_TEXT_LABEL, ui_str(UI_S_NONE), UI_C_TEXT, UI_C_BLACK, UI_W - 1);
        return;
    }
    ui_text(b, 4, UI_BAND_H + 4, UI_TEXT_LABEL, ui_str(UI_S_DRIFT), UI_C_TEXT, UI_C_BLACK, UI_LANE_X0 - 5);
    ui_fill(b, 0, UI_BAND_H + 4, 2, 32, c);
    format_u(pt->depth, num);
    ui_text(b, 4, UI_BAND_H + 20, UI_TEXT_LABEL, num, UI_C_TEXT, UI_C_BLACK, UI_LANE_X0 - 5);
    ui_text(b, 4 + ui_text_width(UI_TEXT_LABEL, num), UI_BAND_H + 20, UI_TEXT_LABEL, ui_str(UI_S_CT), UI_C_TEXT,
            UI_C_BLACK, UI_LANE_X0 - 5);

    /* the ruler and the ZERO-LINE */
    ui_vline(b, UI_DRIFT_RULER_X, zero - UI_DRIFT_REACH, zero + UI_DRIFT_REACH, UI_C_GRID);
    ui_hline(b, UI_DRIFT_RULER_X, UI_W - 1, zero, UI_C_GRID);
    for (k = 0; k < 5; k++) {
        int y = zero - div_round(marks[k] * UI_DRIFT_REACH, 1000);
        ui_hline(b, UI_DRIFT_RULER_X - 3, UI_DRIFT_RULER_X, y, UI_C_TEXT);
        if (marks[k]) {
            num[0] = marks[k] > 0 ? '+' : '-';
            format_u((unsigned)(marks[k] > 0 ? marks[k] : -marks[k]) / 10u, num + 1);
            ui_text(b, UI_DRIFT_RULER_X + 3, y - 5, UI_TEXT_LABEL, num, UI_C_GRID, UI_C_BLACK, UI_DRIFT_ANCHOR_X - 12);
        }
    }
    /* the cable's reach: dashed lines at +-depth */
    depth_px = div_round(stage_clamp(pt->depth, 0, 100) * UI_DRIFT_REACH, 100);
    for (k = UI_DRIFT_ANCHOR_X - 16; k <= fx + 16; k += 4) {
        ui_hline(b, k, k + 1, zero - depth_px, c);
        ui_hline(b, k, k + 1, zero + depth_px, c);
    }
    /* the anchor: a block on the ZERO-LINE */
    ui_fill(b, UI_DRIFT_ANCHOR_X - 3, zero - 1, 7, 3, c);
    /* the float */
    k = pt->focus_voice % UI_PITCH_VOICES;
    on = pt->v_on[k];
    v = on ? pt->v_drift10[k] : 0;
    fy = zero - div_round(stage_clamp(v, -1000, 1000) * UI_DRIFT_REACH, 1000);
    ui_line(b, (int16_t)UI_DRIFT_ANCHOR_X, (int16_t)zero, (int16_t)fx, (int16_t)fy, c);
    ball(b, fx, fy, on, c);
}

/* ---- SOUND (plan 04-08): pages 1 and 2 ---------------------------------------------------------------- */

/* the algorithms' drawing (docs/FM.md): each operator's column (0..3) and row (0 the modulators, 1 the carriers on the
 * output line), the wires (a modulator, its target; operator 1 = 0), the carriers. A chain runs left to right in a
 * row; a wire from row 0 drops to row 1. */
static const uint8_t alg_pos[8][4][2] = {
    { { 3, 1 }, { 2, 1 }, { 1, 1 }, { 0, 1 } },   /* 4>3>2>[1] */
    { { 3, 1 }, { 2, 1 }, { 2, 0 }, { 1, 1 } },   /* 4>2, 3>2, 2>[1] */
    { { 3, 1 }, { 3, 0 }, { 2, 1 }, { 1, 1 } },   /* 4>3>[1], 2>[1] */
    { { 3, 1 }, { 2, 1 }, { 1, 1 }, { 3, 0 } },   /* 3>2>[1], 4>[1] */
    { { 1, 1 }, { 0, 1 }, { 3, 1 }, { 2, 1 } },   /* 4>[3], 2>[1] */
    { { 1, 1 }, { 2, 1 }, { 3, 1 }, { 2, 0 } },   /* 4>[1], 4>[2], 4>[3] */
    { { 0, 1 }, { 1, 1 }, { 3, 1 }, { 3, 0 } },   /* 4>[3], [2], [1] */
    { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 } },   /* [1] [2] [3] [4] */
};
static const uint8_t alg_wires[8][3][2] = {
    { { 3, 2 }, { 2, 1 }, { 1, 0 } },
    { { 3, 1 }, { 2, 1 }, { 1, 0 } },
    { { 3, 2 }, { 2, 0 }, { 1, 0 } },
    { { 2, 1 }, { 1, 0 }, { 3, 0 } },
    { { 3, 2 }, { 1, 0 }, { 0, 0 } },
    { { 3, 0 }, { 3, 1 }, { 3, 2 } },
    { { 3, 2 }, { 0, 0 }, { 0, 0 } },
    { { 0, 0 }, { 0, 0 }, { 0, 0 } },
};
static const uint8_t alg_nwires[8] = { 3, 3, 3, 3, 2, 3, 1, 0 };
static const uint8_t alg_carriers[8] = { 1, 1, 1, 1, 5, 7, 7, 15 };   /* bit k: operator k + 1 */

void ui_alg_op(int alg, int k, int *x, int *y)
{
    const uint8_t *p = alg_pos[alg & 7][k & 3];
    *x = UI_ALG_X0 + p[0] * UI_ALG_COL_W;
    *y = p[1] ? UI_ALG_ROW1_Y : UI_ALG_ROW0_Y;
}

int ui_env_span(unsigned ms)
{
    return ms <= 100u ? 100 : (ms <= 1000u ? 1000 : (ms <= 10000u ? 10000 : 40000));
}

/* 20 Hz is note 15.51, 20 kHz note 135.09: 119.58 notes over UI_FLT_W px */
int ui_flt_x(int note100)
{
    return UI_FLT_X0 + stage_clamp(div_round((stage_clamp(note100, 0, 20000) - 1551) * UI_FLT_W, 11958), 0, UI_FLT_W);
}

/* flat to half an octave under the cutoff, up to the peak at the cutoff (0 .. +26 dB with reso 0 .. 99), then down
 * 12 dB an octave (1 dB a note) */
int ui_flt_db10(int note100, int cutoff, int reso)
{
    int c = stage_clamp(cutoff, 0, 127) * 100, peak = div_round(stage_clamp(reso, 0, 99) * 260, 99);
    if (note100 <= c - 600)
        return 0;
    if (note100 <= c)
        return div_round(peak * (note100 - (c - 600)), 600);
    return peak - (note100 - c) / 10;
}

/* a signed amount: its sign always (0 has none), up to 5 digits */
static void format_signed(int v, char out[8])
{
    out[0] = v > 0 ? '+' : (v < 0 ? '-' : '\0');
    format_u((unsigned)(v < 0 ? -v : v), out + (v != 0));
}

/* a SOUND value from x: a knob column's or a value row's */
static void sound_value(ui_band *b, int x, int y, int x1, uint16_t c, const ui_kv *kv)
{
    char num[8];
    enum ui_str_id u = UI_S_COUNT;
    int v = kv->v;
    num[0] = '\0';
    switch (kv->fmt) {
    case UI_KF_INT:
        format_u((unsigned)(v < 0 ? 0 : v), num);
        u = (enum ui_str_id)kv->unit;
        break;
    case UI_KF_SINT:
        format_signed(v, num);
        u = (enum ui_str_id)kv->unit;
        break;
    case UI_KF_TIME:
        format_time((unsigned)(v < 0 ? 0 : v), num, &u);
        break;
    case UI_KF_FREQ:
        format_u((unsigned)(v < 0 ? 0 : v), num);
        u = UI_S_HZ;
        break;
    case UI_KF_RATIO:
        format_hz((unsigned)(v < 0 ? 0 : v), num);
        break;
    case UI_KF_NAME:
        if (kv->unit < UI_S_COUNT) {
            const char *t = ui_str((enum ui_str_id)kv->unit);
            ui_text(b, x, y, UI_TEXT_LABEL, t, c, UI_C_BLACK, x1);
            x += ui_text_width(UI_TEXT_LABEL, t);
            if (kv->num)
                format_count(kv->num, num);
        }
        break;
    default:
        return;
    }
    if (num[0]) {
        ui_text(b, x, y, UI_TEXT_LABEL, num, c, UI_C_BLACK, x1);
        x += ui_text_width(UI_TEXT_LABEL, num);
    }
    if (u < UI_S_COUNT)
        ui_text(b, x, y, UI_TEXT_LABEL, ui_str(u), c, UI_C_BLACK, x1);
}

/* band 0 on SOUND: each column its label and its value; the patch mark while the TRACK plays its factory patch */
static void sound_knob_band(const ui_stage *m, ui_band *b)
{
    const ui_sound *sd = &m->sound;
    int i;
    if (sd->empty && sd->kind != UI_SND_TAPE)   /* the TAPE (plan 06-01): its settings, no patch */
        return;
    for (i = 0; i < 4; i++) {
        int x = i * UI_KNOB_COL_W, x1 = x + UI_KNOB_COL_W - 1;
        if (m->knob_label[i] >= UI_S_COUNT)
            continue;
        ui_text(b, x + 4, b->y0 + 2, UI_TEXT_LABEL, ui_str((enum ui_str_id)m->knob_label[i]), UI_C_TEXT, UI_C_BLACK, x1);
        sound_value(b, x + 4, b->y0 + 15, x1, m->edit == i ? ui_track_colour[sd->track % UI_TRACKS] : UI_C_TEXT,
                    &sd->knob[i]);
        if (sd->patch)
            ui_text(b, x + 4, b->y0 + 28, UI_TEXT_LABEL, ui_str(UI_S_PATCH), UI_C_GRID, UI_C_BLACK, x1);
    }
}

/* a word and a number after it, in the figure's left column */
static void word_num(ui_band *b, int y, enum ui_str_id w, int n, uint16_t c)
{
    char num[6];
    ui_text(b, 4, y, UI_TEXT_LABEL, ui_str(w), c, UI_C_BLACK, UI_FIG_X0 - 1);
    if (n >= 0) {
        format_u((unsigned)n, num);
        ui_text(b, 4 + ui_text_width(UI_TEXT_LABEL, ui_str(w)), y, UI_TEXT_LABEL, num, c, UI_C_BLACK, UI_FIG_X0 - 1);
    }
}

/* FM page 1, bands 1-2: the algorithm, drawn whole into each band (the primitives clip). Each operator a box, the
 * 0-99 ruler of its level (filled from the bottom), its ratio under it; the focus operator in the TRACK colour, the
 * others and the wires in GRID grey; operator 4's feedback a loop over its box, fb px tall; the carriers drop to the
 * output line. */
static void alg_fig_band(const ui_stage *m, ui_band *b)
{
    const ui_sound *sd = &m->sound;
    uint16_t c = ui_track_colour[sd->track % UI_TRACKS], dim = ui_dim(UI_C_TEXT);
    int alg = sd->alg & 7, k, x, y, x2, y2;
    char num[8];

    word_num(b, UI_BAND_H + 4, UI_S_ALG, alg + 1, UI_C_TEXT);
    word_num(b, UI_BAND_H + 20, UI_S_FB, sd->fb, UI_C_TEXT);
    if (sd->band)
        word_num(b, UI_BAND_H + 36, UI_S_BAND, -1, UI_C_TEXT);
    ui_fill(b, 0, UI_BAND_H + 4, 2, 32, c);

    ui_hline(b, UI_ALG_X0, UI_W - 5, UI_ALG_OUT_Y, UI_C_GRID);
    for (k = 0; k < alg_nwires[alg]; k++) {
        int s = alg_wires[alg][k][0], d = alg_wires[alg][k][1];
        ui_alg_op(alg, s, &x, &y);
        ui_alg_op(alg, d, &x2, &y2);
        if (y == y2) {                                    /* in a row, left to right, an arrow tip at the target */
            ui_hline(b, x + UI_OP_W, x2 - 2, y + UI_OP_H / 2, UI_C_GRID);
            ui_vline(b, x2 - 3, y + UI_OP_H / 2 - 2, y + UI_OP_H / 2 + 2, UI_C_GRID);
        } else {                                          /* down to the bus, along it, down to the target */
            ui_vline(b, x + 1, y + UI_OP_H, UI_ALG_BUS_Y, UI_C_GRID);
            ui_hline(b, x + 1 < x2 + 1 ? x + 1 : x2 + 1, x + 1 < x2 + 1 ? x2 + 1 : x + 1, UI_ALG_BUS_Y, UI_C_GRID);
            ui_vline(b, x2 + 1, UI_ALG_BUS_Y, y2 - 1, UI_C_GRID);
        }
    }
    for (k = 0; k < 4; k++) {
        int focus = k == (sd->op & 3), fill = div_round(stage_clamp(sd->level[k], 0, 99) * UI_OP_FILL, 99);
        uint16_t oc = focus ? c : UI_C_GRID;
        ui_alg_op(alg, k, &x, &y);
        if (alg_carriers[alg] & (1u << k))
            ui_vline(b, x + 1, y + UI_OP_H, UI_ALG_OUT_Y, oc);
        ui_rect(b, x, y, UI_OP_W, UI_OP_H, oc);
        if (fill)
            ui_fill(b, x + 1, y + UI_OP_H - 1 - fill, UI_OP_W - 2, fill, oc);
        if (k == 3 && sd->fb) {                           /* the feedback loop over operator 4 */
            int top = y - stage_clamp(sd->fb, 0, 7);
            ui_vline(b, x + 4, top, y - 1, oc);
            ui_hline(b, x + 4, x + UI_OP_W - 5, top, oc);
            ui_vline(b, x + UI_OP_W - 5, top, y - 1, oc);
        }
        format_hz(sd->ratio[k], num);
        ui_text(b, x + 4, y + UI_OP_H + 1, UI_TEXT_LABEL, num, focus ? c : dim, UI_C_BLACK, x + UI_ALG_COL_W - 4);
    }
}

/* an envelope on the ms ruler: attack up to 99, decay to the sustain, a fixed hold, the release to 0 */
static void env_draw(ui_band *b, const ui_env *e, int span, uint16_t c)
{
    int xa = UI_ENV_X0 + div_round(e->a * UI_ENV_W, span);
    int xd = UI_ENV_X0 + div_round((e->a + e->d) * UI_ENV_W, span);
    int xr = xd + UI_ENV_HOLD + div_round(e->r * UI_ENV_W, span);
    int top = UI_ENV_BASE - UI_ENV_H, ys = UI_ENV_BASE - div_round(stage_clamp(e->s, 0, 99) * UI_ENV_H, 99);
    ui_line(b, (int16_t)UI_ENV_X0, (int16_t)UI_ENV_BASE, (int16_t)xa, (int16_t)top, c);
    ui_line(b, (int16_t)xa, (int16_t)top, (int16_t)xd, (int16_t)ys, c);
    ui_hline(b, xd, xd + UI_ENV_HOLD, ys, c);
    ui_line(b, (int16_t)(xd + UI_ENV_HOLD), (int16_t)ys, (int16_t)xr, (int16_t)UI_ENV_BASE, c);
}

/* FM and CLOUD page 2, bands 1-2: the envelopes on one ms ruler (the span: the smallest of 100 ms, 1 s, 10 s, 40 s
 * that holds attack + decay + release, written at its end); FM the focus operator's, with the play mode, the voice's
 * level and the band cap; CLOUD the amplitude (TRACK colour) over the filter's (GRID grey) */
static void env_fig_band(const ui_stage *m, ui_band *b)
{
    const ui_sound *sd = &m->sound;
    uint16_t c = ui_track_colour[sd->track % UI_TRACKS];
    int n = sd->kind == UI_SND_CLOUD ? 2 : 1, k, span;
    unsigned most = 0;
    for (k = 0; k < n; k++) {
        unsigned t = (unsigned)sd->env[k].a + sd->env[k].d + sd->env[k].r;
        most = t > most ? t : most;
    }
    span = ui_env_span(most);
    if (sd->kind == UI_SND_CLOUD) {
        word_num(b, UI_BAND_H + 4, UI_S_AMP, -1, c);
        word_num(b, UI_BAND_H + 20, UI_S_FLT, -1, ui_dim(UI_C_TEXT));
    } else {
        word_num(b, UI_BAND_H + 4, UI_S_OP, (sd->op & 3) + 1, c);
        word_num(b, UI_BAND_H + 20, sd->mono ? UI_S_MONO : UI_S_POLY, -1, UI_C_TEXT);
        word_num(b, UI_BAND_H + 36, UI_S_OUT, sd->out, UI_C_TEXT);
        if (sd->band)
            word_num(b, UI_BAND_H + 52, UI_S_BAND, -1, UI_C_TEXT);
    }
    ui_fill(b, 0, UI_BAND_H + 4, 2, 32, c);
    /* the ruler: quarters of the span, the span at its end */
    ui_hline(b, UI_ENV_X0, UI_ENV_X0 + UI_ENV_W + UI_ENV_HOLD, UI_ENV_BASE + 2, UI_C_GRID);
    for (k = 0; k <= 4; k++)
        ui_vline(b, UI_ENV_X0 + k * UI_ENV_W / 4, UI_ENV_BASE + 2, UI_ENV_BASE + 4, UI_C_TEXT);
    draw_time(b, UI_ENV_X0 + UI_ENV_W + UI_ENV_HOLD + 1 - time_width((unsigned)span), UI_ENV_BASE + 5, (unsigned)span,
              UI_W - 1);
    if (n == 2)
        env_draw(b, &sd->env[1], span, UI_C_GRID);
    env_draw(b, &sd->env[0], span, c);
}

/* two cycles of the oscillators' wave, 36 x 10 px from (x, y) */
static void wave_draw(ui_band *b, int x, int y, int pulse, int width, uint16_t c)
{
    int k, hw = stage_clamp(div_round(18 * width, 100), 1, 17);
    for (k = 0; k < 2; k++) {
        int x0 = x + 18 * k;
        if (pulse) {
            ui_hline(b, x0, x0 + hw, y, c);
            ui_vline(b, x0 + hw, y, y + 9, c);
            ui_hline(b, x0 + hw, x0 + 18, y + 9, c);
            ui_vline(b, x0 + 18, y, y + 9, c);
        } else {
            ui_line(b, (int16_t)x0, (int16_t)(y + 9), (int16_t)(x0 + 17), (int16_t)y, c);
            ui_vline(b, x0 + 17, y, y + 9, c);
        }
    }
}

/* CLOUD page 1, bands 1-2: the filter on a Hz ruler (20 Hz .. 20 kHz, an octave a tick) and a dB ruler (1 px a dB):
 * flat, the resonance's peak at the cutoff, 12 dB an octave down; a dashed mark where the filter envelope takes the
 * cutoff; the oscillators as small waves on the left */
static void flt_fig_band(const ui_stage *m, ui_band *b)
{
    const ui_sound *sd = &m->sound;
    uint16_t c = ui_track_colour[sd->track % UI_TRACKS];
    int k, x, px = UI_FLT_X0, py = UI_FLT_ZERO, xc, xe;
    char num[8];

    /* the dB ruler: 0 and +24 written, -24 a tick */
    ui_vline(b, UI_FLT_X0 - 2, UI_FLT_TOP, UI_FLT_RULER_Y, UI_C_GRID);
    for (k = -1; k <= 1; k++)
        ui_hline(b, UI_FLT_X0 - 5, UI_FLT_X0 - 2, UI_FLT_ZERO - 24 * k, UI_C_TEXT);
    ui_text(b, 4, UI_BAND_H + 2, UI_TEXT_LABEL, ui_str(UI_S_DB), UI_C_GRID, UI_C_BLACK, 20);
    num[0] = '+';
    format_u(24u, num + 1);
    ui_text(b, UI_FLT_X0 - 6 - ui_text_width(UI_TEXT_LABEL, num), UI_FLT_ZERO - 24 - 5, UI_TEXT_LABEL, num, UI_C_GRID,
            UI_C_BLACK, UI_FLT_X0 - 6);
    format_u(0u, num);
    ui_text(b, UI_FLT_X0 - 6 - ui_text_width(UI_TEXT_LABEL, num), UI_FLT_ZERO - 5, UI_TEXT_LABEL, num, UI_C_GRID,
            UI_C_BLACK, UI_FLT_X0 - 6);
    ui_fill(b, 0, UI_BAND_H + 4, 2, 32, c);
    /* the oscillators */
    for (k = 0; k < sd->osc && k < 2; k++)
        wave_draw(b, 4, UI_BAND_H + 44 + 16 * k, sd->wave, sd->width, c);
    /* the Hz ruler: a tick an octave from 20 Hz; 20, 1k, 20k written */
    ui_hline(b, UI_FLT_X0, UI_FLT_X0 + UI_FLT_W, UI_FLT_RULER_Y, UI_C_GRID);
    for (k = 0; k < 10; k++)
        ui_vline(b, ui_flt_x(1551 + 1200 * k), UI_FLT_RULER_Y, UI_FLT_RULER_Y + 2, UI_C_TEXT);
    ui_vline(b, UI_FLT_X0 + UI_FLT_W, UI_FLT_RULER_Y, UI_FLT_RULER_Y + 2, UI_C_TEXT);
    format_u(20u, num);
    ui_text(b, UI_FLT_X0, UI_FLT_RULER_Y + 3, UI_TEXT_LABEL, num, UI_C_GRID, UI_C_BLACK, UI_W - 1);
    format_u(1u, num);
    x = ui_flt_x(8321);
    ui_text(b, x - 4, UI_FLT_RULER_Y + 3, UI_TEXT_LABEL, num, UI_C_GRID, UI_C_BLACK, UI_W - 1);
    ui_text(b, x + 4, UI_FLT_RULER_Y + 3, UI_TEXT_LABEL, ui_str(UI_S_KILO), UI_C_GRID, UI_C_BLACK, UI_W - 1);
    format_u(20u, num);
    x = UI_FLT_X0 + UI_FLT_W + 1 - ui_text_width(UI_TEXT_LABEL, num) - ui_text_width(UI_TEXT_LABEL, ui_str(UI_S_KILO));
    ui_text(b, x, UI_FLT_RULER_Y + 3, UI_TEXT_LABEL, num, UI_C_GRID, UI_C_BLACK, UI_W - 1);
    ui_text(b, x + ui_text_width(UI_TEXT_LABEL, num), UI_FLT_RULER_Y + 3, UI_TEXT_LABEL, ui_str(UI_S_KILO), UI_C_GRID,
            UI_C_BLACK, UI_W - 1);
    /* the envelope's reach: dashed */
    xe = ui_flt_x((sd->cutoff + sd->fenv) * 100);
    for (k = UI_FLT_TOP + 4; k < UI_FLT_RULER_Y; k += 4)
        ui_vline(b, xe, k, k + 1, ui_dim(c));
    /* the cutoff on the ruler, then the curve */
    xc = ui_flt_x(sd->cutoff * 100);
    ui_vline(b, xc, UI_FLT_RULER_Y - 3, UI_FLT_RULER_Y + 2, c);
    for (x = UI_FLT_X0; x <= UI_FLT_X0 + UI_FLT_W; x++) {
        int n100 = 1551 + (x - UI_FLT_X0) * 11958 / UI_FLT_W;
        int y = stage_clamp(UI_FLT_ZERO - div_round(ui_flt_db10(n100, sd->cutoff, sd->reso), 10), UI_FLT_TOP,
                            UI_FLT_RULER_Y - 1);
        ui_line(b, (int16_t)px, (int16_t)py, (int16_t)x, (int16_t)y, c);
        px = x;
        py = y;
    }
}

/* bands 3-4: the value rows, two columns of four */
static void rows_band(const ui_stage *m, ui_band *b)
{
    const ui_sound *sd = &m->sound;
    int i;
    for (i = 0; i < UI_SOUND_ROWS; i++) {
        const ui_kv *kv = &sd->row[i];
        int x = (i / 4) * (UI_W / 2), y = 3 * UI_BAND_H + (i % 4) * UI_SOUND_ROW_H + 4;
        if (kv->label >= UI_S_COUNT)
            continue;
        ui_text(b, x + 4, y, UI_TEXT_LABEL, ui_str((enum ui_str_id)kv->label), ui_dim(UI_C_TEXT), UI_C_BLACK,
                x + UI_W / 2 - 1);
        sound_value(b, x + UI_SOUND_VAL_X, y, x + UI_W / 2 - 1, UI_C_TEXT, kv);
    }
}

static void disc(ui_band *b, int cx, int cy, int r, uint16_t c);

static const int8_t tape_sin[64] = {
    0, 12, 25, 37, 49, 60, 71, 81, 90, 98, 106, 112, 117, 122, 125, 126, 127, 126, 125, 122, 117, 112, 106, 98, 90, 81,
    71, 60, 49, 37, 25, 12, 0, -12, -25, -37, -49, -60, -71, -81, -90, -98, -106, -112, -117, -122, -125, -126, -127,
    -126, -125, -122, -117, -112, -106, -98, -90, -81, -71, -60, -49, -37, -25, -12
};

/* a circle's outline, radius r (8-way symmetric) */
static void circle(ui_band *b, int cx, int cy, int r, uint16_t c)
{
    int x = r, y = 0, e = 1 - r;
    while (x >= y) {
        ui_px(b, cx + x, cy + y, c); ui_px(b, cx - x, cy + y, c); ui_px(b, cx + x, cy - y, c); ui_px(b, cx - x, cy - y, c);
        ui_px(b, cx + y, cy + x, c); ui_px(b, cx - y, cy + x, c); ui_px(b, cx + y, cy - x, c); ui_px(b, cx - y, cy - x, c);
        y++;
        if (e < 0) {
            e += 2 * y + 1;
        } else {
            x--;
            e += 2 * (y - x) + 1;
        }
    }
}

/* a reel: the flange (its full radius, GRID: the scale), the tape pack to radius rp (the colour), the hub, and the
 * spokes at angle index a (one turn = 64), black over the pack and coloured past it; spoke 0 marked with a square at
 * its tip, so the reel's symmetry is a whole turn (audit M3) */
static void reel(ui_band *b, int cx, int cy, int rp, int a, uint16_t c)
{
    int k, r;
    circle(b, cx, cy, UI_REEL_R, UI_C_GRID);
    if (rp > UI_REEL_HUB)
        disc(b, cx, cy, rp, c);
    disc(b, cx, cy, UI_REEL_HUB, UI_C_BLACK);
    circle(b, cx, cy, UI_REEL_HUB, c);
    for (k = 0; k < UI_REEL_SPOKE; k++) {
        int i = (a + k * 64 / UI_REEL_SPOKE) & 63, sx = tape_sin[(i + 16) & 63], sy = tape_sin[i], ex = 0, ey = 0;
        for (r = UI_REEL_HUB; r <= UI_REEL_R - 2; r++) {
            ex = cx + (r * sx + (sx < 0 ? -63 : 63)) / 127;
            ey = cy + (r * sy + (sy < 0 ? -63 : 63)) / 127;
            ui_px(b, ex, ey, r <= rp ? UI_C_BLACK : c);
        }
        if (k == 0)
            ui_fill(b, ex - 1, ey - 1, 3, 3, r <= rp + 1 ? UI_C_BLACK : c);
    }
}

/* a number from x (small, the GRID's grey) */
static void tape_num(ui_band *b, int x, int y, unsigned v)
{
    char num[6];
    format_u(v, num);
    ui_text(b, x, y, UI_TEXT_LABEL, num, ui_dim(UI_C_TEXT), UI_C_BLACK, UI_W - 1);
}

/* SOUND page 1 with focus TAPE, bands 1-2 (drawn whole into each band; the primitives clip): the reels (B), the tape
 * path past the head block, the fwd / rev arrow, the speed ruler (25-200 %, 1 px a %) with its marker, the dub and
 * input bars (0-100 %, 1 px a %) */
static void tape_fig_band(const ui_stage *m, ui_band *b)
{
    const ui_tape *tp = &m->tape;
    uint16_t c = ui_track_colour[UI_TRK_TAPE];
    int a = ui_tape_spoke(tp->rd), played = 0, k, x, y;
    if (tp->len)
        played = (int)(tp->rd * (uint32_t)(UI_REEL_R - UI_REEL_HUB) / tp->len);   /* < 2^21 */
    reel(b, UI_REEL_L_X, UI_REEL_Y, tp->len ? UI_REEL_R - played : 0, a, c);   /* supply: what is left to play */
    reel(b, UI_REEL_R_X, UI_REEL_Y, tp->len ? UI_REEL_HUB + played : 0, a, c); /* take-up: what has played */
    /* the tape path under the reels, past the head block */
    ui_hline(b, UI_REEL_L_X, UI_REEL_R_X, UI_REEL_Y + UI_REEL_R, ui_dim(c));
    ui_fill(b, (UI_REEL_L_X + UI_REEL_R_X) / 2 - 5, UI_REEL_Y + UI_REEL_R - 6, 11, 5, UI_C_GRID);
    /* the direction: an arrow between the reels */
    y = UI_REEL_Y - 8;
    x = (UI_REEL_L_X + UI_REEL_R_X) / 2;
    ui_hline(b, x - 14, x + 14, y, c);
    for (k = 1; k <= 4; k++) {
        int tip = tp->rev ? x - 14 + k : x + 14 - k;
        ui_vline(b, tip, y - k, y + k, c);
    }
    /* the speed ruler: its numbers above it, ticks at 25, 50, 100, 150, 200 (100 longer), the marker under it */
    ui_text(b, 4, UI_SPEED_Y - 15, UI_TEXT_LABEL, ui_str(UI_S_SPEED), ui_dim(UI_C_TEXT), UI_C_BLACK, UI_FIG_X0 - 1);
    ui_hline(b, ui_tape_speed_x(UI_SPEED_MIN), ui_tape_speed_x(UI_SPEED_MAX), UI_SPEED_Y, UI_C_GRID);
    {
        static const uint8_t tick[5] = { 25, 50, 100, 150, 200 };
        for (k = 0; k < 5; k++)
            ui_vline(b, ui_tape_speed_x(tick[k]), UI_SPEED_Y - (tick[k] == 100 ? 3 : 2), UI_SPEED_Y, UI_C_GRID);
        tape_num(b, ui_tape_speed_x(25), UI_SPEED_Y - 15, 25);
        tape_num(b, ui_tape_speed_x(100) - 11, UI_SPEED_Y - 15, 100);
        tape_num(b, ui_tape_speed_x(200) - 22, UI_SPEED_Y - 15, 200);
    }
    x = ui_tape_speed_x(tp->speed);
    for (k = 0; k < 4; k++)                  /* a triangle under the ruler, pointing up at the speed */
        ui_hline(b, x - k, x + k, UI_SPEED_Y + 1 + k, c);
    /* dub and input: a frame (the 0-100 % scale, a tick at 50) and the fill */
    for (k = 0; k < 2; k++) {
        int by = UI_BAR_Y + k * UI_BAR_DY, v = k ? tp->input : tp->dub;
        ui_rect(b, ui_tape_bar_x(0) - 1, by - 1, 100 + 3, UI_BAR_HGT + 2, UI_C_GRID);
        ui_vline(b, ui_tape_bar_x(50), by - 1, by + UI_BAR_HGT, UI_C_GRID);
        if (v > 0)
            ui_fill(b, ui_tape_bar_x(0), by, ui_tape_bar_x(v) - ui_tape_bar_x(0), UI_BAR_HGT, c);
    }
    ui_text(b, UI_BAR_X0 - 30, UI_BAR_Y - 2, UI_TEXT_LABEL, ui_str(UI_S_DUB), ui_dim(UI_C_TEXT), UI_C_BLACK,
            UI_BAR_X0 - 3);
    ui_text(b, ui_tape_bar_x(100) + 6, UI_BAR_Y + UI_BAR_DY - 5, UI_TEXT_LABEL, ui_str(UI_S_INPUT), ui_dim(UI_C_TEXT),
            UI_C_BLACK, UI_W - 1);
}

/* a loop position's column in the SOUND wave (192 px the whole loop) */
static int tape_wave_x(const ui_tape *tp, uint32_t pos)
{
    return UI_LANE_X0 + (int)(pos * (uint32_t)UI_SIG_COLS / tp->len);   /* < 131 071 x 192 < 2^25 */
}

/* SOUND page 1 with focus TAPE, bands 3-4: the whole loop's wave around its ZERO-LINE, the 8 slices' starts numbered,
 * the sounding head (white), the write head (red, only while writing), and a gesture's window, flow head (dim) and
 * mode words (C); an empty TAPE: the ZERO-LINE, the slice grid and none */
static void tape_wave_band(const ui_stage *m, ui_band *b)
{
    const ui_tape *tp = &m->tape;
    uint16_t c = ui_track_colour[UI_TRK_TAPE];
    int k, x;
    if (tp->len)
        for (x = 0; x < UI_SIG_COLS; x++) {
            int h = tape_peak(tp, (uint32_t)x, (uint32_t)x + 1u, UI_SIG_COLS) * UI_TWAVE_REACH / 255;
            if (h > 0)
                ui_vline(b, UI_LANE_X0 + x, UI_TWAVE_ZERO - h, UI_TWAVE_ZERO + h, c);
        }
    ui_hline(b, UI_LANE_X0, UI_W - 1, UI_TWAVE_ZERO, UI_C_GRID);
    for (k = 0; k < UI_TAPE_SLICES; k++) {
        x = UI_LANE_X0 + k * (UI_SIG_COLS / UI_TAPE_SLICES);
        ui_vline(b, x, UI_TWAVE_HEAD_Y0, UI_TWAVE_HEAD_Y0 + 3, UI_C_GRID);
        ui_vline(b, x, UI_TWAVE_HEAD_Y1 - 3, UI_TWAVE_HEAD_Y1 - 1, UI_C_GRID);
        tape_num(b, x + 3, UI_TWAVE_NUM_Y - 1, (unsigned)k + 1u);
    }
    if (!tp->len) {
        ui_text(b, UI_LANE_X0 + 4, 3 * UI_BAND_H + 4, UI_TEXT_LABEL, ui_str(UI_S_NONE), UI_C_TEXT, UI_C_BLACK, UI_W - 1);
        return;
    }
    if (tp->gon && tp->gn) {                  /* the window: a bracket over it (in two pieces when it wraps) */
        uint32_t e = tp->gws + tp->gn;
        int x0 = tape_wave_x(tp, tp->gws), y = UI_TWAVE_HEAD_Y0 + 6;
        if (e <= tp->len) {
            int x1 = e == tp->len ? UI_W - 1 : tape_wave_x(tp, e);
            ui_hline(b, x0, x1, y, c);
            ui_vline(b, x0, y, y + 3, c);
            ui_vline(b, x1, y, y + 3, c);
        } else {
            int x1 = tape_wave_x(tp, e - tp->len);
            ui_hline(b, x0, UI_W - 1, y, c);
            ui_vline(b, x0, y, y + 3, c);
            ui_hline(b, UI_LANE_X0, x1, y, c);
            ui_vline(b, x1, y, y + 3, c);
        }
    }
    if (tp->gon)
        ui_vline(b, tape_wave_x(tp, tp->fl), UI_TWAVE_HEAD_Y0 + 10, UI_TWAVE_HEAD_Y1 - 6, ui_dim(UI_C_TEXT));
    ui_vline(b, tape_wave_x(tp, tp->rd), UI_TWAVE_HEAD_Y0 + 10, UI_TWAVE_HEAD_Y1 - 6, UI_C_TEXT);
    if (tp->writing)
        ui_vline(b, tape_wave_x(tp, tp->w), UI_TWAVE_HEAD_Y0 + 10, UI_TWAVE_HEAD_Y1 - 6, UI_C_RED);
    if (tp->gon && tp->mode) {               /* the mode's words, top of band 3 */
        int w = tp->mode & 3, xx = UI_LANE_X0 + 4;
        if (w >= 2) {
            enum ui_str_id s = w == 2 ? UI_S_FREEZE : UI_S_REPEAT;
            ui_text(b, xx, 3 * UI_BAND_H + 2, UI_TEXT_LABEL, ui_str(s), UI_C_TEXT, UI_C_BLACK, UI_W - 1);
            xx += ui_text_width(UI_TEXT_LABEL, ui_str(s)) + 8;
        }
        if (tp->mode & 4) {
            ui_text(b, xx, 3 * UI_BAND_H + 2, UI_TEXT_LABEL, ui_str(UI_S_REV), UI_C_TEXT, UI_C_BLACK, UI_W - 1);
            xx += ui_text_width(UI_TEXT_LABEL, ui_str(UI_S_REV)) + 8;
        }
        if (tp->mode & 8)
            ui_text(b, xx, 3 * UI_BAND_H + 2, UI_TEXT_LABEL, ui_str(UI_S_HALF), UI_C_TEXT, UI_C_BLACK, UI_W - 1);
    }
}

static void sound_band(const ui_stage *m, int band, ui_band *b)
{
    const ui_sound *sd = &m->sound;
    if (sd->kind == UI_SND_TAPE && m->page != 2) {   /* plan 06-04: the reels and the wave */
        (band <= 2 ? tape_fig_band : tape_wave_band)(m, b);
        return;
    }
    if (sd->empty) {
        if (band == 2)
            ui_text(b, UI_LANE_X0 + 4, b->y0 + 14, UI_TEXT_LABEL, ui_str(UI_S_NONE), UI_C_TEXT, UI_C_BLACK, UI_W - 1);
        return;
    }
    if (band >= 3)
        rows_band(m, b);
    else if (m->page == 2)
        env_fig_band(m, b);
    else
        (sd->kind == UI_SND_CLOUD ? flt_fig_band : alg_fig_band)(m, b);
}

/* ---- SIGNAL (plan 05-05) ------------------------------------------------------------------------------ */

static const uint8_t ui_slens_name[UI_SLENSES] = { UI_S_SLENS_100, UI_S_SLENS_25, UI_S_SLENS_6 };
static const int ui_slens_fs[UI_SLENSES] = { 32768, 8192, 2048 };

int ui_scope_px(int v, int lens, int *over)
{
    int px = div_round(v * UI_SIG_REACH, ui_slens_fs[lens >= 0 && lens < UI_SLENSES ? lens : 0]);
    *over = px > UI_SIG_REACH ? 1 : (px < -UI_SIG_REACH ? -1 : 0);
    return -stage_clamp(px, -UI_SIG_REACH, UI_SIG_REACH);
}

int ui_pump_stroke(int depth)
{
    return div_round(stage_clamp(depth, 0, 100) * UI_PUMP_STROKE, 100);
}

int ui_scope_lens_for(int peak)
{
    int k;
    if (peak < 0)
        peak = -peak;
    for (k = UI_SLENSES - 1; k > 0; k--)
        if (peak <= ui_slens_fs[k])
            return k;
    return 0;
}

/* tenths of ms: 0.5 .. 9.9 with a decimal, from 10 ms whole */
static void format_ms10(unsigned v, char out[8])
{
    if (v < 100u) {
        out[0] = (char)('0' + v / 10u);
        out[1] = '.';
        out[2] = (char)('0' + v % 10u);
        out[3] = '\0';
    } else {
        format_u((v + 5u) / 10u, out);
    }
}

/* a SIGNAL value as text: an optional name before the number, the number, an optional unit after it */
static void sig_format(const ui_kv *kv, enum ui_str_id *name, char num[8], enum ui_str_id *unit)
{
    int v = kv->v;
    *name = UI_S_COUNT;
    *unit = UI_S_COUNT;
    num[0] = '\0';
    switch (kv->fmt) {
    case UI_KF_INT:
        format_u((unsigned)(v < 0 ? 0 : v), num);
        *unit = (enum ui_str_id)kv->unit;
        break;
    case UI_KF_TIME:
        format_time((unsigned)(v < 0 ? 0 : v), num, unit);
        break;
    case UI_KF_MS10:
        format_ms10((unsigned)(v < 0 ? 0 : v), num);
        *unit = UI_S_MS;
        break;
    case UI_KF_NAME:
        *name = (enum ui_str_id)kv->unit;
        if (kv->num)
            format_count(kv->num, num);
        break;
    default:
        break;
    }
}

/* a value, small, from x: name, number, unit */
static int sig_value(ui_band *b, int x, int y, int x1, const ui_kv *kv)
{
    enum ui_str_id name, unit;
    char num[8];
    sig_format(kv, &name, num, &unit);
    if (name < UI_S_COUNT) {
        ui_text(b, x, y, UI_TEXT_LABEL, ui_str(name), UI_C_TEXT, UI_C_BLACK, x1);
        x += ui_text_width(UI_TEXT_LABEL, ui_str(name)) + (num[0] ? 4 : 0);
    }
    if (num[0] && kv->fmt != UI_KF_NAME) {
        ui_text(b, x, y, UI_TEXT_LABEL, num, UI_C_TEXT, UI_C_BLACK, x1);
        x += ui_text_width(UI_TEXT_LABEL, num);
    }
    if (unit < UI_S_COUNT) {
        ui_text(b, x, y, UI_TEXT_LABEL, ui_str(unit), UI_C_TEXT, UI_C_BLACK, x1);
        x += ui_text_width(UI_TEXT_LABEL, ui_str(unit));
    }
    return x;
}

/* band 0: each column its label and its value; the column being turned shows its number big (AC-14: 24 px), with the
 * name or the unit under it */
static void sig_knob_band(const ui_stage *m, ui_band *b)
{
    const ui_signal *sg = &m->signal;
    int i;
    for (i = 0; i < 4; i++) {
        int x = i * UI_KNOB_COL_W, x1 = x + UI_KNOB_COL_W - 1;
        const ui_kv *kv = &sg->knob[i];
        if (m->knob_label[i] >= UI_S_COUNT)
            continue;
        if (m->edit == i) {
            enum ui_str_id name, unit;
            char num[8];
            sig_format(kv, &name, num, &unit);
            if (kv->fmt == UI_KF_NAME)   /* a name: its position big (1 ..), the name under it */
                format_count((unsigned)(kv->v < 0 ? 0 : kv->v) + 1u, num);
            ui_text(b, x + 1, b->y0 + 2, UI_TEXT_BIG, num, UI_C_TEXT, UI_C_BLACK, x1);
            if (name < UI_S_COUNT)
                ui_text(b, x + 1, b->y0 + 27, UI_TEXT_LABEL, ui_str(name), UI_C_TEXT, UI_C_BLACK, x1);
            else if (unit < UI_S_COUNT)
                ui_text(b, x + 1, b->y0 + 27, UI_TEXT_LABEL, ui_str(unit), UI_C_TEXT, UI_C_BLACK, x1);
        } else {
            ui_text(b, x + 4, b->y0 + 2, UI_TEXT_LABEL, ui_str((enum ui_str_id)m->knob_label[i]), UI_C_TEXT,
                    UI_C_BLACK, x1);
            (void)sig_value(b, x + 4, b->y0 + 15, x1, kv);
        }
    }
}

/* page 1, bands 1-2: the residual; each column a line from the ZERO-LINE to worn - clean at the LENS, the over-range
 * mark past it; the ZERO-LINE last, so data never covers it; the LENS in the left column */
static void sig_res_band(const ui_stage *m, ui_band *b)
{
    const ui_signal *sg = &m->signal;
    uint16_t c = ui_track_colour[sg->track % UI_TRACKS];
    int i;
    if (b->y0 == UI_BAND_H)
        ui_text(b, 4, UI_BAND_H + 4, UI_TEXT_LABEL, ui_str((enum ui_str_id)ui_slens_name[sg->lens % UI_SLENSES]),
                UI_C_TEXT, UI_C_BLACK, UI_LANE_X0 - 1);
    for (i = 0; i < UI_SIG_COLS; i++) {
        int over, x = UI_LANE_X0 + i, px = ui_scope_px(sg->res[i], sg->lens, &over);
        if (px)
            ui_vline(b, x, UI_SIG_ZERO, UI_SIG_ZERO + px, c);
        if (over)
            ui_hline(b, x - UI_SIG_OVER, x + UI_SIG_OVER, UI_SIG_ZERO + px, UI_C_TEXT);
    }
    ui_hline(b, UI_LANE_X0, UI_W - 1, UI_SIG_ZERO, UI_C_GRID);
}

/* band 3 (both pages): the PUMP curve under its line, or the off label */
static void sig_curve_band(const ui_stage *m, ui_band *b)
{
    const ui_signal *sg = &m->signal;
    uint16_t c = ui_track_colour[sg->track % UI_TRACKS];
    int i;
    ui_text(b, 4, b->y0 + 4, UI_TEXT_LABEL, ui_str(UI_S_PUMP), UI_C_TEXT, UI_C_BLACK, UI_LANE_X0 - 1);
    if (sg->off)
        ui_text(b, UI_LANE_X0 + 4, b->y0 + 14, UI_TEXT_LABEL, ui_str(UI_S_OFF), UI_C_TEXT, UI_C_BLACK, UI_W - 1);
    else
        for (i = 0; i < UI_SIG_COLS; i++) {
            int h = div_round(sg->curve[i] * UI_SIG_CURVE_H, 255);
            if (h > 0)
                ui_vline(b, UI_LANE_X0 + i, UI_SIG_CURVE_Y + 1, UI_SIG_CURVE_Y + h, c);
        }
    ui_hline(b, UI_LANE_X0, UI_W - 1, UI_SIG_CURVE_Y, UI_C_GRID);
}

/* band 4: the values, label and value, in two rows; page 1 two columns, page 2 three */
static void sig_rows_band(const ui_stage *m, ui_band *b)
{
    const ui_signal *sg = &m->signal;
    int cols = m->page == 2 ? 3 : 2, w = UI_W / cols, i;
    for (i = 0; i < UI_SIG_ROWS; i++) {
        const ui_kv *kv = &sg->row[i];
        int x = (i / 2) * w, y = 4 * UI_BAND_H + (i % 2) * UI_SIG_ROW_H + 4;
        if (kv->label >= UI_S_COUNT || i / 2 >= cols)
            continue;
        ui_text(b, x + 4, y, UI_TEXT_LABEL, ui_str((enum ui_str_id)kv->label), UI_C_TEXT, UI_C_BLACK, x + w - 1);
        (void)sig_value(b, x + 8 + ui_text_width(UI_TEXT_LABEL, ui_str((enum ui_str_id)kv->label)), y, x + w - 1, kv);
    }
}

/* page 2, bands 1-2: the plunger (its stroke is the depth, on a ruler of quarters) and the ducking envelope on a ms
 * ruler (attack down to the depth, hold, release back to 1/e at its time and on to 3 release times) */
static const uint16_t sig_exp_half[7] = { 1000, 607, 368, 223, 135, 82, 50 };   /* e^(-k/2), thousandths */

static void sig_pump_band(const ui_stage *m, ui_band *b)
{
    const ui_signal *sg = &m->signal;
    uint16_t c = ui_track_colour[sg->track % UI_TRACKS], wall = ui_dim(UI_C_TEXT);
    int st = ui_pump_stroke(sg->depth), yp = UI_PUMP_TOP + st, yh = yp - UI_PUMP_HANDLE, k, span, xa, xh, yd, xp, yprev;
    unsigned a = (sg->attack10 + 5u) / 10u, total = a + sg->hold + 3u * sg->release;
    ui_text(b, 4, UI_BAND_H + 4, UI_TEXT_LABEL, ui_str(UI_S_PUMP), c, UI_C_BLACK, UI_LANE_X0 - 1);
    /* the cylinder, the piston, its rod and handle */
    ui_vline(b, UI_PUMP_CYL_X0, UI_PUMP_TOP - 2, UI_PUMP_CYL_Y1, wall);
    ui_vline(b, UI_PUMP_CYL_X1, UI_PUMP_TOP - 2, UI_PUMP_CYL_Y1, wall);
    ui_hline(b, UI_PUMP_CYL_X0, UI_PUMP_CYL_X1, UI_PUMP_CYL_Y1, wall);
    ui_fill(b, UI_PUMP_CYL_X0 + 2, yp, UI_PUMP_CYL_X1 - UI_PUMP_CYL_X0 - 3, 4, c);
    ui_vline(b, (UI_PUMP_CYL_X0 + UI_PUMP_CYL_X1) / 2, yh, yp, c);
    ui_hline(b, UI_PUMP_CYL_X0 + 6, UI_PUMP_CYL_X1 - 6, yh, c);
    /* the stroke's ruler: 0, 25, 50, 75, 100 %, and where the piston is */
    ui_vline(b, UI_PUMP_RULER_X, UI_PUMP_TOP, UI_PUMP_TOP + UI_PUMP_STROKE, UI_C_GRID);
    for (k = 0; k <= 4; k++)
        ui_hline(b, UI_PUMP_RULER_X, UI_PUMP_RULER_X + 3, UI_PUMP_TOP + div_round(k * UI_PUMP_STROKE, 4), UI_C_TEXT);
    ui_hline(b, UI_PUMP_RULER_X - 3, UI_PUMP_RULER_X - 1, yp, c);
    /* the envelope */
    span = ui_env_span(total);
    yd = UI_PENV_TOP + div_round(stage_clamp(sg->depth, 0, 100) * UI_PENV_H, 100);
    xa = UI_PENV_X0 + div_round((int)a * UI_PENV_W, span);
    xh = xa + div_round((int)sg->hold * UI_PENV_W, span);
    ui_hline(b, UI_PENV_X0, UI_PENV_X0 + UI_PENV_W, UI_PENV_TOP, UI_C_GRID);
    ui_line(b, (int16_t)UI_PENV_X0, (int16_t)UI_PENV_TOP, (int16_t)xa, (int16_t)yd, c);
    ui_hline(b, xa, xh, yd, c);
    xp = xh;
    yprev = yd;
    for (k = 1; k < 7; k++) {   /* the release: half a release time a segment, to 3 */
        int x = xh + div_round(k * (int)sg->release * UI_PENV_W, 2 * span);
        int y = UI_PENV_TOP + div_round((yd - UI_PENV_TOP) * sig_exp_half[k], 1000);
        ui_line(b, (int16_t)xp, (int16_t)yprev, (int16_t)x, (int16_t)y, c);
        xp = x;
        yprev = y;
    }
    ui_hline(b, UI_PENV_X0, UI_PENV_X0 + UI_PENV_W, UI_PENV_RULER_Y, UI_C_GRID);
    for (k = 0; k <= 4; k++)
        ui_vline(b, UI_PENV_X0 + k * UI_PENV_W / 4, UI_PENV_RULER_Y, UI_PENV_RULER_Y + 2, UI_C_TEXT);
    draw_time(b, UI_PENV_X0 + UI_PENV_W + 1 - time_width((unsigned)span), UI_PENV_RULER_Y + 4, (unsigned)span, UI_W - 1);
}

static void signal_band(const ui_stage *m, int band, ui_band *b)
{
    if (band == 4)
        sig_rows_band(m, b);
    else if (band == 3)
        sig_curve_band(m, b);
    else if (m->page == 2)
        sig_pump_band(m, b);
    else
        sig_res_band(m, b);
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

/* AC-24 (audit M2): each pictogram's box, x, y from the band's top, w, h; status_band draws inside them only */
const uint8_t ui_status_box[UI_STATUS_BOXES][4] = {
    { 2, 2, 48, 24 },     /* BPM digits */
    { 2, 27, 48, 12 },    /* bpm */
    { 56, 15, 10, 11 },   /* play */
    { 71, 15, 11, 11 },   /* rec */
    { 88, 11, 13, 18 },   /* SCENE */
    { 106, 14, 30, 15 },  /* clock and its lock line (the lost state: 4 letters, plan 07-04) */
    { 138, 17, 38, 7 },   /* mutes */
    { 182, 13, 9, 12 },   /* step lock */
    { 197, 15, 11, 11 },  /* TAPE reel */
    { 216, 16, 18, 9 },   /* battery */
};

static void status_band(const ui_stage *m, ui_band *b)
{
    int cy = b->y0 + 20, i;
    char bpm[5];
    uint16_t lit = UI_C_TEXT, off = UI_C_GRID;

    format_value(m->bpm, bpm, 1);   /* bpm > 0: no sign */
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
    /* clock source, x 106..128 (the lost state to 134), underlined when locked */
    ui_text(b, 106, cy - 6, UI_TEXT_LABEL, ui_str((enum ui_str_id)ui_clock_name[m->clock < UI_CLOCKS ? m->clock : 0u]), UI_C_TEXT, UI_C_BLACK, 135);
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
        uint16_t c = m->tape_rec == UI_TAPE_WRITING ? UI_C_RED : (m->tape_rec == UI_TAPE_ARMED ? lit : off);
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

/* ---- the overlay (plan 07-05): legends and help, bands 1-4 ------------------------------------------------- */
int ui_block_text(const ui_block *b, int which, char out[UI_BLOCK_TEXT])
{
    const char *s;
    char num[4];
    int n = 0, i;
    if (b->top == UI_KNOB_BLANK) {
        out[0] = '\0';
        return 0;
    }
    s = ui_str((enum ui_str_id)(which ? b->bot : b->top));
    for (i = 0; s[i] && n < UI_BLOCK_TEXT - 1; i++)
        out[n++] = s[i];
    if (which ? b->bnum : b->n0) {
        format_count(which ? b->bnum : b->n0, num);
        for (i = 0; num[i] && n < UI_BLOCK_TEXT - 1; i++)
            out[n++] = num[i];
        if (!which && b->n1) {
            format_count(b->n1, num);
            if (n < UI_BLOCK_TEXT - 1)
                out[n++] = '-';
            for (i = 0; num[i] && n < UI_BLOCK_TEXT - 1; i++)
                out[n++] = num[i];
        }
    }
    out[n] = '\0';
    return n;
}

/* block i of band b's row: a 1 px frame, the name on UI_BLOCK_TOP, what it does on UI_BLOCK_BOT, each centred.
 * Strong (hi): frame and both texts white; else a grey frame, the name grey, the action white. Never red, never worn */
static void ovl_band(const ui_stage *m, int band, ui_band *b)
{
    int c;
    for (c = 0; c < 4; c++) {
        int i = (band - 1) * 4 + c, x = c * UI_BLOCK_W, w;
        const ui_block *k = &m->blk[i];
        int strong = (int)(m->hi >> i & 1u);
        char t[UI_BLOCK_TEXT];
        if (k->top == UI_KNOB_BLANK)
            continue;
        ui_rect(b, x + 1, b->y0 + 1, UI_BLOCK_W - 2, UI_BAND_H - 2, strong ? UI_C_TEXT : UI_C_GRID);
        w = ui_block_text(k, 0, t) ? ui_text_width(UI_TEXT_LABEL, t) : 0;
        ui_text(b, x + (UI_BLOCK_W - w) / 2, b->y0 + UI_BLOCK_TOP, UI_TEXT_LABEL, t, strong ? UI_C_TEXT : UI_C_MUTED,
                UI_C_BLACK, x + UI_BLOCK_W - 2);
        w = ui_block_text(k, 1, t) ? ui_text_width(UI_TEXT_LABEL, t) : 0;
        ui_text(b, x + (UI_BLOCK_W - w) / 2, b->y0 + UI_BLOCK_BOT, UI_TEXT_LABEL, t, UI_C_TEXT, UI_C_BLACK,
                x + UI_BLOCK_W - 2);
    }
}

void ui_stage_band(const ui_stage *m, int band, ui_band *out)
{
    out->y0 = band * UI_BAND_H;
    ui_clear(out, UI_C_BLACK);
    if (band == 0)
        (m->screen == UI_SCREEN_PITCH ? pitch_knob_band :
         (m->screen == UI_SCREEN_SOUND ? sound_knob_band :
          (m->screen == UI_SCREEN_SIGNAL ? sig_knob_band : knob_band)))(m, out);
    else if (band >= 1 && band <= 4 && m->ovl != UI_OVL_NONE && m->blk) {
        ovl_band(m, band, out);          /* the one gate (07-05 audit M2): every source of a redraw draws this */
        return;                          /* text: never worn (AC-15) */
    }
    else if (band >= 1 && band <= 4 && m->screen == UI_SCREEN_SETUP) {
        setup_band(m, band, out);
        return;                          /* text: never worn */
    }
    else if (band >= 1 && band <= 4 && m->screen == UI_SCREEN_SIGNAL)
        signal_band(m, band, out);
    else if (band >= 1 && band <= 4 && m->screen == UI_SCREEN_SOUND)
        sound_band(m, band, out);
    else if (band >= 1 && band <= 4 && m->screen == UI_SCREEN_PITCH) {
        if (m->page == 2)   /* bands 1-2 the figure, 3-4 page 1's bands 2 and 3 */
            band <= 2 ? drift_fig_band(m, out) : pitch_lane_band(m, band - 2, out);
        else
            pitch_lane_band(m, band - 1, out);
    }
    else if (band >= 1 && band <= 4) {
        if (m->screen == UI_SCREEN_TIME && m->page == 2 && band != 3)
            (band == 4 ? bars_band : fig_band)(m, out);
        else
            lane_band(m, band - 1, out);
    }
    else if (band == 5)
        status_band(m, out);
    if (band >= 1 && band <= 4 && !m->clean)
        (void)ui_wear_band(out, m->wear, m->wear_tick);   /* the data only; below UI_WEAR_CLEAN nothing */
}
