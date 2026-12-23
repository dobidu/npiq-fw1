/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host tests for the wear visual (ui/wear.c, plan 05-06): the palette's data set and shades, the pass on
 * hand-made bands (stages, protected pixels, text boxes, red, unknown colours, the 17th box), the luminance. The
 * AC-15 sweep over every scene is host/ui_render --sweep (make test). */
#include <string.h>

#include "t.h"
#include "../ui/draw.h"
#include "../ui/font.h"
#include "../ui/palette.h"
#include "../ui/wear.h"

static uint16_t PX[UI_BAND_PX], REF[UI_BAND_PX];
static ui_band B;

#define ROW0 40          /* band 1 */
#define ZERO (ROW0 + 20) /* a ZERO-LINE */

static uint16_t at(int x, int y)
{
    return PX[(y - ROW0) * UI_W + x];
}

static void band_new(void)
{
    B.px = PX;
    B.y0 = ROW0;
    B.text_hook = 0;
    ui_clear(&B, UI_C_BLACK);
}

static void snap(void)
{
    memcpy(REF, PX, sizeof PX);
}

static int changed(void)
{
    int i, n = 0;
    for (i = 0; i < UI_BAND_PX; i++)
        n += PX[i] != REF[i];
    return n;
}

/* a lane-like band: the ZERO-LINE in GRID, a 5 x 5 KIT block at x 100 on it */
static void lane(void)
{
    band_new();
    ui_hline(&B, 48, UI_W - 1, ZERO, UI_C_GRID);
    ui_fill(&B, 100, ZERO - 2, 5, 5, UI_C_KIT);
}

static int hue_deg(uint16_t c)
{
    int r = ((c >> 11) & 31) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
    int mx = r > g ? (r > b ? r : b) : (g > b ? g : b), mn = r < g ? (r < b ? r : b) : (g < b ? g : b), h;
    if (mx == mn)
        return -1;   /* grey: no hue */
    if (mx == r)
        h = 60 * (g - b) / (mx - mn);
    else if (mx == g)
        h = 120 + 60 * (b - r) / (mx - mn);
    else
        h = 240 + 60 * (r - g) / (mx - mn);
    return (h + 360) % 360;
}

static void test_palette(void)
{
    static const uint16_t measure[] = { UI_C_BLACK, UI_C_GRID, UI_C_TEXT, UI_C_RED };
    uint16_t set[UI_WEAR_DATA * 3];
    int i, j, n = 0;
    for (i = 0; i < 4; i++)
        T_CHECK(ui_wear_data_colour(i + 4) == ui_dim(ui_wear_data_colour(i)), "dim %d", i);
    for (i = 0; i < UI_WEAR_DATA; i++) {
        uint16_t c = ui_wear_data_colour(i);
        T_CHECK(ui_wear_data_index(c) == i, "index %d", i);
        T_CHECK(ui_wear_partner(ui_wear_partner(c)) == c, "partner of partner %d", i);
        T_CHECK(ui_wear_rotate(c, 4u) == c && ui_wear_rotate(c, 1u) != c, "rotate %d", i);
        set[n++] = c;
        set[n++] = UI_SCALE(c, 1u, 2u);
        set[n++] = UI_SCALE(c, 1u, 4u);
    }
    T_CHECK(ui_wear_partner(UI_C_KIT) == UI_C_FM && ui_wear_partner(UI_C_CLOUD) == UI_C_TAPE, "pairs");
    T_CHECK(ui_wear_partner(UI_C_GRID) == 0 && ui_wear_rotate(UI_C_TEXT, 1u) == UI_C_TEXT, "unknown colours");
    T_CHECK(!ui_wear_is_data_colour(ui_dim(UI_C_TEXT)), "dim text is measure");
    /* every colour the pass can write: distinct, none black or measure, none red or near red; the shades out of the
     * data set (so no step re-wears another's output) */
    for (i = 0; i < n; i++) {
        int h = hue_deg(set[i]);
        for (j = 0; j < 4; j++)
            T_CHECK(set[i] != measure[j], "writable colour %04x is measure %04x", set[i], measure[j]);
        for (j = 0; j < n; j++)
            T_CHECK(i == j || set[i] != set[j], "writable colours %d and %d equal (%04x)", i, j, set[i]);
        T_CHECK(h < 0 || (h > 15 && h < 345), "writable colour %04x has a red hue (%d deg)", set[i], h);
        if (i % 3)
            T_CHECK(!ui_wear_is_data_colour(set[i]), "shade %04x is in the data set", set[i]);
    }
}

static void test_stages(void)
{
    int w, t;
    /* 0-32: nothing */
    for (w = 0; w < UI_WEAR_CLEAN; w += 8) {
        lane();
        snap();
        T_CHECK(ui_wear_band(&B, w, 3u) == 0 && changed() == 0, "wear %d changed the band", w);
    }
    /* 33-49: ghost 1 px right in FM, trail left at 1/2 then 1/4; the data and the ZERO-LINE kept */
    lane();
    T_CHECK(ui_wear_band(&B, 40, 0u) == 1, "pass ran");
    T_CHECK(at(100, ZERO - 2) == UI_C_KIT && at(104, ZERO + 2) == UI_C_KIT, "data kept at 40");
    T_CHECK(at(105, ZERO - 2) == UI_C_FM && at(106, ZERO - 2) == UI_C_BLACK, "ghost 1 px at 40");
    T_CHECK(at(99, ZERO - 1) == UI_SCALE(UI_C_KIT, 1u, 2u) && at(97, ZERO - 1) == UI_SCALE(UI_C_KIT, 1u, 2u) &&
            at(96, ZERO - 1) == UI_SCALE(UI_C_KIT, 1u, 4u) && at(94, ZERO - 1) == UI_SCALE(UI_C_KIT, 1u, 4u) &&
            at(93, ZERO - 1) == UI_C_BLACK, "trail at 40");
    T_CHECK(at(50, ZERO) == UI_C_GRID && at(105, ZERO) == UI_C_GRID && at(99, ZERO) == UI_C_GRID,
            "ZERO-LINE kept (ghost and trail only on black)");
    /* 50-65: ghost 2 px */
    lane();
    (void)ui_wear_band(&B, 50, 0u);
    T_CHECK(at(105, ZERO - 2) == UI_C_FM && at(106, ZERO - 2) == UI_C_FM && at(107, ZERO - 2) == UI_C_BLACK,
            "ghost 2 px at 50");
    /* 66: ripple moves rows (some row shifted), rotation at tick 8: KIT -> FM */
    lane();
    (void)ui_wear_band(&B, 66, 8u);
    T_CHECK(at(110, ZERO) == UI_C_GRID && at(95, ZERO) == UI_C_GRID, "ZERO-LINE kept at 66");
    {
        int x, kit = 0, fm = 0;
        for (x = 90; x < 115; x++) {
            kit += at(x, ZERO - 2) == UI_C_KIT;
            fm += at(x, ZERO - 2) == UI_C_FM;
        }
        T_CHECK(kit <= 2 && fm >= 5, "rotation at tick 8: kit %d (the ghost only) fm %d", kit, fm);
    }
    /* ripple: at 82, tick 0 rows 59 and 60 (table index 11, 12: -3, amplitude 1) move 1 px left, row 58 stays */
    lane();
    (void)ui_wear_band(&B, 82, 0u);
    T_CHECK(at(99, ZERO - 1) == UI_C_KIT && at(99, ZERO) == UI_C_GRID /* data never lands on the ZERO-LINE */ && at(103, ZERO - 1) == UI_C_KIT &&
            at(104, ZERO - 1) != UI_C_KIT && at(100, ZERO - 2) == UI_C_KIT && at(99, ZERO - 2) != UI_C_KIT,
            "ripple at 82 tick 0");
    /* 83+: the knock-out: about half of the block black, never the ZERO-LINE */
    for (t = 0; t < 2; t++) {
        int x, y, dark = 0;
        lane();
        (void)ui_wear_band(&B, 83, (unsigned)t * 16u);   /* no ripple shift past 1 px, no rotation (tick 0 / 16) */
        for (y = ZERO - 2; y <= ZERO + 2; y++)
            for (x = 101; x <= 103; x++)
                dark += y != ZERO && at(x, y) == UI_C_BLACK;
        T_CHECK(dark >= 3, "dither at 83 tick %d: %d px dark", t * 16, dark);
    }
    /* deterministic */
    lane();
    (void)ui_wear_band(&B, 100, 9u);
    snap();
    lane();
    (void)ui_wear_band(&B, 100, 9u);
    T_CHECK(changed() == 0, "same band, wear and tick, different pixels");
}

static void test_protected(void)
{
    int x, y, w, t, bad;
    /* a text box over data, a red mark, a dim-text grey, data left of UI_WEAR_X0: never written */
    for (w = 33; w <= 100; w += 67 / 3)
        for (t = 0; t < 16; t += 5) {
            band_new();
            ui_fill(&B, 20, ROW0, 200, 40, UI_C_CLOUD);
            (void)ui_text(&B, 120, ROW0 + 10, UI_TEXT_LABEL, "x", UI_C_TEXT, UI_C_BLACK, UI_W - 1);
            ui_fill(&B, 160, ROW0 + 5, 4, 4, UI_C_RED);
            ui_fill(&B, 180, ROW0 + 5, 4, 4, ui_dim(UI_C_TEXT));
            T_CHECK(B.nwrect == 1, "one text box recorded, %d", B.nwrect);
            snap();
            (void)ui_wear_band(&B, w, (unsigned)t);
            bad = 0;
            for (y = ROW0; y < ROW0 + UI_BAND_H; y++)
                for (x = 0; x < UI_W; x++) {
                    int i = (y - ROW0) * UI_W + x;
                    int prot = x < UI_WEAR_X0 || (x >= 120 && x < 127 && y >= ROW0 + 10 && y < ROW0 + 22) ||
                               REF[i] == UI_C_RED || REF[i] == ui_dim(UI_C_TEXT);
                    bad += prot && PX[i] != REF[i];
                    bad += PX[i] == UI_C_RED && REF[i] != UI_C_RED;
                }
            T_CHECK(bad == 0, "wear %d tick %d: %d protected px written", w, t, bad);
            T_CHECK(changed() > 0, "wear %d tick %d: nothing worn", w, t);
        }
    /* an unknown colour gets no ghost, no trail */
    band_new();
    ui_fill(&B, 100, ROW0 + 10, 5, 5, ui_dim(UI_C_TEXT));
    snap();
    (void)ui_wear_band(&B, 100, 3u);
    T_CHECK(changed() == 0, "a grey was worn or ghosted: %d px", changed());
    /* one text box too many: the band is left alone */
    band_new();
    ui_fill(&B, 50, ROW0, 190, 40, UI_C_TAPE);
    for (x = 0; x < UI_WEAR_RECTS + 1; x++)   /* in rows of 16 */
        (void)ui_text(&B, 48 + (x % 16) * 11, ROW0 + 2 + (x / 16) * 13, UI_TEXT_LABEL, "a", UI_C_TEXT, UI_C_BLACK,
                      UI_W - 1);
    snap();
    T_CHECK(B.wover == 1 && B.nwrect == UI_WEAR_RECTS, "wover %d nwrect %d", B.wover, B.nwrect);
    T_CHECK(ui_wear_band(&B, 100, 3u) == -1 && changed() == 0, "a band with too many boxes was worn");
    ui_clear(&B, UI_C_BLACK);
    T_CHECK(B.wover == 0 && B.nwrect == 0, "ui_clear keeps the boxes");
    /* a text box across two bands is clipped to each */
    band_new();
    (void)ui_text(&B, 60, ROW0 + 34, UI_TEXT_LABEL, "ab", UI_C_TEXT, UI_C_BLACK, UI_W - 1);
    T_CHECK(B.nwrect == 1 && B.wrect[0][1] == ROW0 + 34 && B.wrect[0][3] == ROW0 + UI_BAND_H - 1,
            "box clipped to the band: %d..%d", B.wrect[0][1], B.wrect[0][3]);
}

static void test_lum(void)
{
    band_new();
    T_CHECK(ui_lum_band(&B) == 0, "black %u", (unsigned)ui_lum_band(&B));
    ui_clear(&B, UI_C_TEXT);
    T_CHECK(ui_lum_band(&B) == 10000, "white %u", (unsigned)ui_lum_band(&B));
    ui_clear(&B, UI_C_GRID);
    T_CHECK(ui_lum_band(&B) > 300 && ui_lum_band(&B) < 500, "grid %u", (unsigned)ui_lum_band(&B));   /* 0x3A: 4.2 % */
    band_new();
    ui_fill(&B, 0, ROW0, UI_W, UI_BAND_H / 2, UI_C_TEXT);
    T_CHECK(ui_lum_band(&B) == 5000, "half white %u", (unsigned)ui_lum_band(&B));
}

int main(void)
{
    T_RUN(test_palette);
    T_RUN(test_stages);
    T_RUN(test_protected);
    T_RUN(test_lum);
    return T_EXIT();
}
