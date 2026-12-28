/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the opening (opening.h, plan 07-06 decision 5). */
#include "opening.h"
#include "draw.h"
#include "font.h"
#include "palette.h"
#include "strings.h"

/* cos and sin of 15 k degrees, k = 0..12, Q14: cos 0 = 16384 and cos 180 = -16384 exactly, so step 0 is the word
 * drawn plainly and step 12 is it turned exactly (every source pixel mirrored, nothing scaled) */
static const int16_t open_cos[UI_OPEN_STEPS + 1] = { 16384, 15826, 14189, 11585, 8192, 4240, 0,
                                                     -4240, -8192, -11585, -14189, -15826, -16384 };
static const int16_t open_sin[UI_OPEN_STEPS + 1] = { 0, 4240, 8192, 11585, 14189, 15826, 16384,
                                                     15826, 14189, 11585, 8192, 4240, 0 };

uint32_t ui_opening_len(void)
{
    return UI_OPEN_LEN;
}

static int step_at(uint32_t t, uint32_t t0, uint32_t step, int *plain)
{
    uint32_t k;
    *plain = 0;
    if (t < t0)
        return 0;
    k = 1u + (t - t0) / step;
    if (k > UI_OPEN_STEPS) {
        *plain = 1;
        return UI_OPEN_STEPS;
    }
    return (int)k;
}

void ui_opening_steps(uint32_t t, int *ka, int *plain_a, int *kb, int *plain_b)
{
    if (t > UI_OPEN_LEN)
        t = UI_OPEN_LEN;
    *ka = step_at(t, UI_OPEN_T_A, UI_OPEN_STEP_A, plain_a);
    *kb = step_at(t, UI_OPEN_T_B, UI_OPEN_STEP_B, plain_b);
}

/* floor(v / 16384) for either sign (no reliance on the shift of a negative number) */
static int32_t floor_q14(int32_t v)
{
    return v >= 0 ? v >> 14 : -((-v + 16383) >> 14);
}

/* the pixel (u, v) of the glyphs s[first..first + n) laid out at 4x (advance 32): 1 if lit */
static int word_px(const char *s, int first, int n, int u, int v)
{
    int g = u / (UI_LABEL_ADV * UI_OPEN_SCALE), cu = u % (UI_LABEL_ADV * UI_OPEN_SCALE) / UI_OPEN_SCALE;
    const unsigned char *rows;
    if (u < 0 || v < 0 || g >= n || cu >= UI_LABEL_W || v >= UI_LABEL_H * UI_OPEN_SCALE)
        return 0;
    rows = ui_font_glyph(UI_TEXT_LABEL, (unsigned char)s[first + g]);
    return rows && (rows[v / UI_OPEN_SCALE] & (0x40u >> cu)) != 0;
}

/* the glyphs of s drawn plainly at 4x from (x0, y0), but for the one at index skip (-1: none) */
static void glyphs_plain(ui_band *b, const char *s, int x0, int y0, int skip)
{
    int k, r, i;
    for (k = 0; s[k] != '\0' && k < 8; k++) {
        const unsigned char *g = ui_font_glyph(UI_TEXT_LABEL, (unsigned char)s[k]);
        if (k == skip || !g)
            continue;
        for (r = 0; r < UI_LABEL_H; r++)
            for (i = 0; i < UI_LABEL_W; i++)
                if (g[r] & (0x40u >> i))
                    ui_fill(b, x0 + (k * UI_LABEL_ADV + i) * UI_OPEN_SCALE, y0 + r * UI_OPEN_SCALE, UI_OPEN_SCALE,
                            UI_OPEN_SCALE, UI_C_TEXT);
    }
}

/* the glyphs s[first..first + n) as one box at (x0, y0), turned by step k about the box's centre: each screen pixel
 * of the band takes the source pixel its centre maps back to (nearest neighbour). Coordinates in half pixels, so the
 * centre is exact for an even or odd size. Pixels off the screen are clipped (never wrapped). */
static void box_turned(ui_band *b, const char *s, int first, int n, int x0, int y0, int k)
{
    int w = (n * UI_LABEL_ADV - 1) * UI_OPEN_SCALE, h = UI_LABEL_H * UI_OPEN_SCALE;
    int cx2 = 2 * x0 + w, cy2 = 2 * y0 + h, r = (w + h) / 2 + 1;   /* r >= the half diagonal */
    int32_t c = open_cos[k], sn = open_sin[k];
    int ya = cy2 / 2 - r, yb = cy2 / 2 + r, xa = cx2 / 2 - r, xb = cx2 / 2 + r, x, y;
    if (ya < b->y0)
        ya = b->y0;
    if (yb > b->y0 + UI_BAND_H - 1)
        yb = b->y0 + UI_BAND_H - 1;
    if (xa < 0)
        xa = 0;
    if (xb > UI_W - 1)
        xb = UI_W - 1;
    for (y = ya; y <= yb; y++)
        for (x = xa; x <= xb; x++) {
            int32_t dx2 = 2 * x + 1 - cx2, dy2 = 2 * y + 1 - cy2;
            int32_t sx2 = floor_q14(c * dx2 + sn * dy2), sy2 = floor_q14(c * dy2 - sn * dx2);
            int32_t u = sx2 + w, v = sy2 + h;   /* half pixels from the box's corner */
            if (u < 0 || v < 0)
                continue;
            if (word_px(s, first, n, (int)(u >> 1), (int)(v >> 1)))
                ui_px(b, x, y, UI_C_TEXT);
        }
}

void ui_opening_band(ui_band *b, uint32_t t)
{
    int ka, pa, kb, pb;
    ui_opening_steps(t, &ka, &pa, &kb, &pb);
    ui_clear(b, UI_C_BLACK);
    if (pa)
        glyphs_plain(b, ui_str(UI_S_OPN_NPIQ), UI_OPEN_X, UI_OPEN_Y_A, -1);
    else
        box_turned(b, ui_str(UI_S_OPN_BIDU), 0, 4, UI_OPEN_X, UI_OPEN_Y_A, ka);
    if (pb)
        glyphs_plain(b, ui_str(UI_S_OPN_FW1), UI_OPEN_X, UI_OPEN_Y_B, -1);
    else {
        glyphs_plain(b, ui_str(UI_S_OPN_FM1), UI_OPEN_X, UI_OPEN_Y_B, 1);
        box_turned(b, ui_str(UI_S_OPN_FM1), 1, 1, UI_OPEN_X + UI_LABEL_ADV * UI_OPEN_SCALE, UI_OPEN_Y_B, kb);
    }
}
