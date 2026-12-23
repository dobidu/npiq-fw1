/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - drawing primitives on a band (draw.h). */
#include "draw.h"

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Every input is first brought into [-32768, 32767] (draw.h), so no sum below can overflow an int. */
#define K(v) clampi((v), -32768, 32767)

void ui_clear(ui_band *b, uint16_t c)
{
    int i;
    for (i = 0; i < UI_BAND_PX; i++)
        b->px[i] = c;
    b->nwrect = 0;
    b->wover = 0;
}

void ui_px(ui_band *b, int x, int y, uint16_t c)
{
    int r;
    x = K(x);
    r = K(y) - b->y0;
    if (x < 0 || x >= UI_W || r < 0 || r >= UI_BAND_H)
        return;
    b->px[r * UI_W + x] = c;
}

/* The part of [x, x + w) x [y, y + h) inside this band, as band rows; returns 0 if empty. */
static int span(const ui_band *b, int x, int y, int w, int h, int *x0, int *x1, int *r0, int *r1)
{
    x = K(x);
    y = K(y);
    w = K(w);
    h = K(h);
    if (w <= 0 || h <= 0)
        return 0;
    if (x >= UI_W || y >= b->y0 + UI_BAND_H)
        return 0;
    if (x < 0 && w <= -x)   /* ends before column 0 */
        return 0;
    if (y < b->y0 && h <= b->y0 - y)
        return 0;
    *x0 = clampi(x, 0, UI_W - 1);
    *x1 = (w > UI_W - x) ? UI_W - 1 : x + w - 1;
    *r0 = clampi(y - b->y0, 0, UI_BAND_H - 1);
    *r1 = (h > b->y0 + UI_BAND_H - y) ? UI_BAND_H - 1 : y + h - 1 - b->y0;
    return 1;
}

void ui_fill(ui_band *b, int x, int y, int w, int h, uint16_t c)
{
    int x0, x1, r0, r1, r, i;
    if (!span(b, x, y, w, h, &x0, &x1, &r0, &r1))
        return;
    for (r = r0; r <= r1; r++)
        for (i = x0; i <= x1; i++)
            b->px[r * UI_W + i] = c;
}

void ui_dither(ui_band *b, int x, int y, int w, int h, uint16_t c)
{
    int x0, x1, r0, r1, r, i;
    if (!span(b, x, y, w, h, &x0, &x1, &r0, &r1))
        return;
    for (r = r0; r <= r1; r++)
        for (i = x0; i <= x1; i++)
            if (((i + r + b->y0) & 1) == 0)
                b->px[r * UI_W + i] = c;
}

void ui_hline(ui_band *b, int x0, int x1, int y, uint16_t c)
{
    x0 = K(x0);
    x1 = K(x1);
    if (x1 < x0) {
        int t = x0;
        x0 = x1;
        x1 = t;
    }
    if (x1 < 0 || x0 >= UI_W)
        return;
    x0 = clampi(x0, 0, UI_W - 1);
    x1 = clampi(x1, 0, UI_W - 1);
    ui_fill(b, x0, y, x1 - x0 + 1, 1, c);
}

void ui_vline(ui_band *b, int x, int y0, int y1, uint16_t c)
{
    y0 = K(y0);
    y1 = K(y1);
    if (y1 < y0) {
        int t = y0;
        y0 = y1;
        y1 = t;
    }
    if (y1 < b->y0 || y0 >= b->y0 + UI_BAND_H)
        return;
    y0 = clampi(y0, b->y0, b->y0 + UI_BAND_H - 1);
    y1 = clampi(y1, b->y0, b->y0 + UI_BAND_H - 1);
    ui_fill(b, x, y0, 1, y1 - y0 + 1, c);
}

void ui_rect(ui_band *b, int x, int y, int w, int h, uint16_t c)
{
    x = K(x);
    y = K(y);
    w = K(w);
    h = K(h);
    if (w <= 0 || h <= 0)
        return;
    ui_fill(b, x, y, w, 1, c);
    ui_fill(b, x, y + h - 1, w, 1, c);
    ui_fill(b, x, y, 1, h, c);
    ui_fill(b, x + w - 1, y, 1, h, c);
}

/* Bresenham over the whole line (not clipped endpoints), so every band plots the same pixels. */
void ui_line(ui_band *b, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t c)
{
    int x = x0, y = y0;
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;   /* negative */
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    /* nothing to do if the line misses the band or the screen entirely */
    if ((x0 < 0 && x1 < 0) || (x0 >= UI_W && x1 >= UI_W))
        return;
    if ((y0 < b->y0 && y1 < b->y0) || (y0 >= b->y0 + UI_BAND_H && y1 >= b->y0 + UI_BAND_H))
        return;
    for (;;) {
        int e2;
        ui_px(b, x, y, c);
        if (x == x1 && y == y1)
            break;
        e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y += sy;
        }
    }
}

/* 7 x 7 masks, bit 6 = leftmost column. Four different shapes, so the state reads without colour (AC-18). */
static const uint8_t ui_dot_mask[UI_DOT_STATES][7] = {
    { 0x1C, 0x3E, 0x7F, 0x7F, 0x7F, 0x3E, 0x1C },   /* full: disc */
    { 0x1C, 0x22, 0x41, 0x7F, 0x7F, 0x3E, 0x1C },   /* half: ring, lower half filled */
    { 0x1C, 0x22, 0x41, 0x41, 0x41, 0x22, 0x1C },   /* hollow: ring */
    { 0x14, 0x00, 0x41, 0x00, 0x41, 0x00, 0x14 },   /* mute: dotted ring */
};

void ui_dot(ui_band *b, int cx, int cy, enum ui_dot_state s, uint16_t c)
{
    int r, i;
    if ((unsigned)s >= (unsigned)UI_DOT_STATES)
        s = UI_DOT_FULL;
    cx = K(cx);
    cy = K(cy);
    if (cy + UI_DOT_R < b->y0 || cy - UI_DOT_R >= b->y0 + UI_BAND_H)
        return;
    for (r = 0; r < 7; r++)
        for (i = 0; i < 7; i++)
            if (ui_dot_mask[s][r] & (0x40u >> i))
                ui_px(b, cx - UI_DOT_R + i, cy - UI_DOT_R + r, c);
}
