/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - text drawing with the npiq font (draw.h, font.h). */
#include "draw.h"
#include "font.h"
#include "font_npiq.h"

const unsigned char *ui_font_glyph(int size, unsigned char ch)
{
    if (size == UI_TEXT_BIG) {
        uint8_t i = npiq_digit_map[ch];
        return i == NPIQ_FONT_NONE ? 0 : npiq_digit_glyph[i];
    }
    {
        uint8_t i = npiq_label_map[ch];
        return i == NPIQ_FONT_NONE ? 0 : npiq_label_glyph[i];
    }
}

static int text_len(const char *s)
{
    int n = 0;
    while (s[n] != '\0' && n < 255)
        n++;
    return n;
}

int ui_text_height(int size)
{
    return size == UI_TEXT_BIG ? UI_BIG_H : UI_LABEL_H;
}

int ui_text_width(int size, const char *s)
{
    int n = text_len(s);
    if (n == 0)
        return 0;
    return size == UI_TEXT_BIG ? n * UI_BIG_ADV - (UI_BIG_ADV - UI_BIG_W) : n * UI_LABEL_ADV - (UI_LABEL_ADV - UI_LABEL_W);
}

int ui_text(ui_band *b, int x, int y, int size, const char *s, uint16_t fg, uint16_t bg, int box_x1)
{
    int n = text_len(s);
    int w = ui_text_width(size, s), h = ui_text_height(size);
    int scale = size == UI_TEXT_BIG ? UI_BIG_SCALE : 1;
    int adv = size == UI_TEXT_BIG ? UI_BIG_ADV : UI_LABEL_ADV;
    int k, missing = 0, clipped;

    x = x < -32768 ? -32768 : (x > 32767 ? 32767 : x);
    y = y < -32768 ? -32768 : (y > 32767 ? 32767 : y);
    box_x1 = box_x1 < -32768 ? -32768 : (box_x1 > UI_W - 1 ? UI_W - 1 : box_x1);
    clipped = (x < 0 || x + w - 1 > box_x1);
    ui_fill(b, x, y, (x + w - 1 > box_x1) ? box_x1 - x + 1 : w, h, bg);   /* never past the box */
    for (k = 0; k < n; k++) {
        const unsigned char *g = ui_font_glyph(size, (unsigned char)s[k]);
        int gx = x + k * adv, r, i;
        if (!g) {
            missing = 1;
            continue;
        }
        for (r = 0; r < 12; r++)
            for (i = 0; i < 7; i++)
                if (g[r] & (0x40u >> i)) {
                    if (gx + i * scale > box_x1)
                        continue;
                    ui_fill(b, gx + i * scale, y + r * scale, scale, scale, fg);
                }
    }
    /* the opaque box (as filled above), clipped to this band, kept for the wear pass: it never writes inside */
    {
        int x0 = x < 0 ? 0 : x, x1 = x + w - 1 > box_x1 ? box_x1 : x + w - 1;
        int y0 = y < b->y0 ? b->y0 : y, y1 = y + h - 1 > b->y0 + UI_BAND_H - 1 ? b->y0 + UI_BAND_H - 1 : y + h - 1;
        if (x1 > UI_W - 1)
            x1 = UI_W - 1;
        if (n > 0 && x0 <= x1 && y0 <= y1) {
            if (b->nwrect < UI_WEAR_RECTS) {
                b->wrect[b->nwrect][0] = (int16_t)x0;
                b->wrect[b->nwrect][1] = (int16_t)y0;
                b->wrect[b->nwrect][2] = (int16_t)x1;
                b->wrect[b->nwrect][3] = (int16_t)y1;
                b->nwrect++;
            } else
                b->wover = 1;
        }
    }
    /* one record per text, from the band holding its top row */
    if (b->text_hook && y >= b->y0 && y < b->y0 + UI_BAND_H) {
        ui_text_rec rec;
        rec.x = x;
        rec.y = y;
        rec.w = w;
        rec.h = h;
        rec.size = size;
        rec.box_x0 = x;
        rec.box_x1 = box_x1;
        rec.clipped = clipped;
        rec.missing = missing;
        rec.fg = fg;
        rec.bg = bg;
        b->text_hook(b->hook_ctx, &rec);
    }
    return (clipped || missing) ? -1 : 0;
}
