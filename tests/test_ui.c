/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host tests for ui/: clipping, font, strings, LENS, and AC-14 on every STAGE fixture (plan 02-03). */
#include <limits.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

#include "t.h"
#include "../ui/draw.h"
#include "../ui/font.h"
#include "../ui/palette.h"
#include "../ui/stage.h"
#include "../ui/strings.h"
#include "../host/png.h"
#include "../host/ui_fixtures.h"

#define GUARD 0xA5A5A5A5u

static struct {
    uint32_t g0[16];
    uint16_t px[UI_BAND_PX];
    uint32_t g1[16];
} G;
static ui_band GB;

static void guard_set(int y0)
{
    int i;
    for (i = 0; i < 16; i++)
        G.g0[i] = G.g1[i] = GUARD;
    memset(G.px, 0, sizeof G.px);
    memset(&GB, 0, sizeof GB);
    GB.px = G.px;
    GB.y0 = y0;
}

static int guard_ok(int y0)
{
    int i;
    for (i = 0; i < 16; i++)
        if (G.g0[i] != GUARD || G.g1[i] != GUARD)
            return 0;
    return GB.px == G.px && GB.y0 == y0 && GB.text_hook == NULL && GB.hook_ctx == NULL;
}

/* AC-1: every primitive at extreme coordinates stays inside the band */
static void test_clip(void)
{
    static const int v[] = { INT_MIN, -40000, -32768, -1000, -8, -1, 0, 1, 39, 40, 119, 199, 238, 239, 240, 1000, 32767, 40000, INT_MAX };
    static const int16_t lv[] = { -32768, -3, 0, 120, 239, 242, 32767 };
    static const int bands[] = { 0, 80, 200 };
    const int nv = (int)(sizeof v / sizeof v[0]), nl = (int)(sizeof lv / sizeof lv[0]);
    int bi, a, c, d, e, bad = 0;
    for (bi = 0; bi < 3; bi++) {
        int y0 = bands[bi];
        guard_set(y0);
        for (a = 0; a < nv; a++)
            for (c = 0; c < nv; c++) {
                ui_px(&GB, v[a], v[c], 0xFFFF);
                ui_dot(&GB, v[a], v[c], (enum ui_dot_state)(a & 3), 0xFFFF);
                ui_text(&GB, v[a], v[c], 1 + (c & 1), "bidu 118", 0xFFFF, 0, v[(a + c) % nv]);
                ui_hline(&GB, v[a], v[c], v[(a + 3) % nv], 0xFFFF);
                ui_vline(&GB, v[a], v[c], v[(c + 5) % nv], 0xFFFF);
                for (d = 0; d < nv; d += 3) {
                    ui_fill(&GB, v[a], v[c], v[d], v[(d + 1) % nv], 0xFFFF);
                    ui_dither(&GB, v[a], v[c], v[d], v[(d + 2) % nv], 0xFFFF);
                    ui_rect(&GB, v[a], v[c], v[d], v[(d + 4) % nv], 0xFFFF);
                }
            }
        for (a = 0; a < nl; a++)
            for (c = 0; c < nl; c++)
                for (d = 0; d < nl; d++)
                    for (e = 0; e < nl; e++)
                        ui_line(&GB, lv[a], lv[c], lv[d], lv[e], 0xFFFF);
        bad += !guard_ok(y0);
    }
    T_CHECK(bad == 0, "%d bands had writes outside the buffer", bad);
}

/* A diagonal drawn band by band plots exactly one pixel per row, the same as one continuous line. */
static void test_band_seams(void)
{
    int band, r, x, lit = 0, wrong = 0;
    static uint16_t px[UI_BAND_PX];
    static ui_band b;
    b.px = px;
    for (band = 0; band < UI_BANDS; band++) {
        b.y0 = band * UI_BAND_H;
        ui_clear(&b, 0);
        ui_line(&b, 0, 0, 239, 239, 0xFFFF);
        for (r = 0; r < UI_BAND_H; r++)
            for (x = 0; x < UI_W; x++)
                if (b.px[r * UI_W + x]) {
                    lit++;
                    wrong += (x != b.y0 + r);
                }
    }
    T_CHECK(lit == 240 && wrong == 0, "diagonal: %d pixels, %d off the line", lit, wrong);
}

static void ink_rows(const unsigned char *g, int *top, int *bot)
{
    int r;
    *top = -1;
    *bot = -1;
    for (r = 0; r < 12; r++)
        if (g[r]) {
            if (*top < 0)
                *top = r;
            *bot = r;
        }
}

static int is_rot180(const unsigned char *a, const unsigned char *b)
{
    int r, i;
    for (r = 0; r < 12; r++)
        for (i = 0; i < 7; i++)
            if (!!(a[r] & (0x40u >> i)) != !!(b[11 - r] & (0x40u >> (6 - i))))
                return 0;
    return 1;
}

/* AC-2: metrics, rotation pairs, digits, the opening */
static void test_font(void)
{
    static const char xh[] = "xno";
    static const char pairs[][2] = { { 'b', 'q' }, { 'd', 'p' }, { 'n', 'u' } };
    int k, top, bot;
    T_CHECK(ui_text_height(UI_TEXT_LABEL) == 12, "label height %d", ui_text_height(UI_TEXT_LABEL));
    T_CHECK(ui_text_height(UI_TEXT_BIG) == 24, "big height %d", ui_text_height(UI_TEXT_BIG));
    for (k = 0; xh[k]; k++) {
        const unsigned char *g = ui_font_glyph(UI_TEXT_LABEL, (unsigned char)xh[k]);
        T_CHECK(g != NULL, "no glyph %c", xh[k]);
        if (!g)
            continue;
        ink_rows(g, &top, &bot);
        T_CHECK(top == UI_LABEL_XTOP && bot - top + 1 == UI_LABEL_XHEIGHT, "x-height of %c: rows %d..%d", xh[k], top, bot);
    }
    for (k = 0; k < 3; k++) {
        const unsigned char *a = ui_font_glyph(UI_TEXT_LABEL, (unsigned char)pairs[k][0]);
        const unsigned char *b = ui_font_glyph(UI_TEXT_LABEL, (unsigned char)pairs[k][1]);
        T_CHECK(a && b && is_rot180(a, b) && is_rot180(b, a), "%c/%c are not 180-degree rotations", pairs[k][0], pairs[k][1]);
    }
    for (k = '0'; k <= '9'; k++) {
        const unsigned char *g = ui_font_glyph(UI_TEXT_BIG, (unsigned char)k);
        T_CHECK(g != NULL, "no big digit %c", k);
        if (!g)
            continue;
        ink_rows(g, &top, &bot);
        T_CHECK(top == 0 && bot == 11, "big digit %c spans rows %d..%d of 12 (24 px drawn)", k, top, bot);
    }
    T_CHECK(ui_font_glyph(UI_TEXT_BIG, '+') && ui_font_glyph(UI_TEXT_BIG, '-'), "big sign missing");
    /* the opening: "bidu" turned 180 degrees is "npiq" - b, d, u become q, p, n exactly; i keeps its stem and its
     * dot lands below (the animation moves the dot; docs/UI.md) */
    {
        const char *from = "bidu", *to = "npiq";
        int r, stem_ok = 1;
        const unsigned char *i0 = ui_font_glyph(UI_TEXT_LABEL, 'i');
        for (k = 0; k < 4; k++) {
            const unsigned char *a = ui_font_glyph(UI_TEXT_LABEL, (unsigned char)from[3 - k]);
            const unsigned char *b = ui_font_glyph(UI_TEXT_LABEL, (unsigned char)to[k]);
            if (to[k] == 'i')
                continue;
            T_CHECK(a && b && is_rot180(a, b), "rot180(%c) != %c", from[3 - k], to[k]);
        }
        for (r = UI_LABEL_XTOP; r < UI_LABEL_XTOP + UI_LABEL_XHEIGHT; r++) {
            int i;
            for (i = 0; i < 7; i++)
                if (!!(i0[r] & (0x40u >> i)) != !!(i0[11 - r] & (0x40u >> (6 - i))))
                    stem_ok = 0;
        }
        T_CHECK(stem_ok, "the stem of i is not symmetric under rotation");
    }
}

/* AC-2: every character of every string has a glyph; strings fit UI_STR_MAX */
static void test_strings(void)
{
    int id, missing = 0, toolong = 0;
    for (id = 0; id < UI_S_COUNT; id++) {
        const char *s = ui_str((enum ui_str_id)id);
        int n = 0;
        while (n <= UI_STR_MAX && s[n])
            n++;
        if (n > UI_STR_MAX || n == 0) {
            toolong++;
            continue;
        }
        for (n = 0; s[n]; n++)
            if (!ui_font_glyph(UI_TEXT_LABEL, (unsigned char)s[n])) {
                missing++;
                fprintf(stderr, "  no glyph for byte 0x%02X in string %d\n", (unsigned char)s[n], id);
            }
    }
    T_CHECK(missing == 0, "%d characters without a glyph", missing);
    T_CHECK(toolong == 0, "%d strings empty or longer than %d bytes", toolong, UI_STR_MAX);
}

/* AC-13's arithmetic */
static void test_lens(void)
{
    T_CHECK(ui_lens_px(200, 250) == 14, "20 ms at +-25 ms: %d", ui_lens_px(200, 250));
    T_CHECK(ui_lens_px(-200, 250) == -14, "-20 ms: %d", ui_lens_px(-200, 250));
    T_CHECK(ui_lens_px(0, 250) == 0, "0 ms: %d", ui_lens_px(0, 250));
    T_CHECK(ui_lens_px(25, 100) == 5 && ui_lens_px(-25, 100) == -5, "half away from zero: %d %d", ui_lens_px(25, 100), ui_lens_px(-25, 100));
    T_CHECK(ui_lens_px(30000, 100) == 18 && ui_lens_px(-30000, 100) == -18, "clamp");
    T_CHECK(ui_lens_px(INT_MAX, 250) == 18 && ui_lens_px(INT_MIN, 250) == -18, "extreme input");
}

/* ---- AC-14 on the fixtures ------------------------------------------------------------------------- */

static double lum(uint16_t c)
{
    uint8_t rgb[3];
    double v[3];
    int k;
    png_rgb565_to_rgb8(c, rgb);
    for (k = 0; k < 3; k++) {
        double s = rgb[k] / 255.0;
        v[k] = s <= 0.04045 ? s / 12.92 : pow((s + 0.055) / 1.055, 2.4);
    }
    return 0.2126 * v[0] + 0.7152 * v[1] + 0.0722 * v[2];
}

static double contrast(uint16_t a, uint16_t b)
{
    double la = lum(a), lb = lum(b);
    return la > lb ? (la + 0.05) / (lb + 0.05) : (lb + 0.05) / (la + 0.05);
}

typedef struct {
    int n, big_in_knobs, bad_size, bad_contrast, clipped, missing, dimmed;
} text_stats;

static void on_text(void *ctx, const ui_text_rec *r)
{
    text_stats *s = ctx;
    s->n++;
    if (r->size == UI_TEXT_BIG && r->y < UI_BAND_H)
        s->big_in_knobs++;
    if ((r->size == UI_TEXT_LABEL && r->h != 12) || (r->size == UI_TEXT_BIG && r->h < 24))
        s->bad_size++;
    if (contrast(r->fg, r->bg) < 7.0)
        s->bad_contrast++;
    s->clipped += r->clipped;
    s->missing += r->missing;
    s->dimmed += (r->fg != UI_C_TEXT);
}

static void test_stage_text(void)
{
    int f, band;
    static uint16_t px[UI_BAND_PX];
    static ui_band b;
    static ui_stage m;
    b.px = px;
    for (f = 0; f < UI_FIXTURES; f++) {
        text_stats s;
        memset(&s, 0, sizeof s);
        T_CHECK(ui_fixture(f, &m) == 0, "fixture %d", f);
        b.text_hook = on_text;
        b.hook_ctx = &s;
        for (band = 0; band < UI_BANDS; band++)
            ui_stage_band(&m, band, &b);
        T_CHECK(s.n >= 8, "%s: only %d texts", ui_fixture_name[f], s.n);
        T_CHECK(s.bad_size == 0, "%s: %d texts below size", ui_fixture_name[f], s.bad_size);
        T_CHECK(s.bad_contrast == 0, "%s: %d texts under 7:1", ui_fixture_name[f], s.bad_contrast);
        T_CHECK(s.clipped == 0, "%s: %d texts clipped by their box", ui_fixture_name[f], s.clipped);
        T_CHECK(s.missing == 0, "%s: %d texts with missing glyphs", ui_fixture_name[f], s.missing);
        T_CHECK(s.dimmed == 0, "%s: %d texts not in the text colour", ui_fixture_name[f], s.dimmed);
        if (m.edit >= 0)
            T_CHECK(s.big_in_knobs == 1, "%s: the edited value is not drawn in big digits", ui_fixture_name[f]);
    }
    T_CHECK(contrast(UI_C_TEXT, UI_C_BLACK) > 20.0, "white on black %.2f", contrast(UI_C_TEXT, UI_C_BLACK));
    /* the worst case allowed: the longest edited value in a knob column */
    T_CHECK(ui_text_width(UI_TEXT_BIG, "-999") <= UI_KNOB_COL_W - 1, "-999 is %d px", ui_text_width(UI_TEXT_BIG, "-999"));
}

/* plan 03-06: a knob value with no unit (rico's count): the unit row stays empty */
static void test_blank_unit(void)
{
    static uint16_t px[UI_BAND_PX];
    static ui_band b;
    static ui_stage m;
    text_stats s;
    b.px = px;
    T_CHECK(ui_fixture(3, &m) == 0, "editing fixture");
    m.edit = 3;
    m.edit_value = 4;
    m.edit_unit = UI_KNOB_BLANK;
    memset(&s, 0, sizeof s);
    b.text_hook = on_text;
    b.hook_ctx = &s;
    ui_stage_band(&m, 0, &b);
    T_CHECK(s.big_in_knobs == 1 && s.n == 4, "knob band: %d texts (want 3 labels + the value), %d big", s.n,
            s.big_in_knobs);
}

/* PITCH (plan 04-07): a dot's centre row from its cents (LENS +-50, sharp = up) to 1 px, clipped at the edge with the
 * over-range mark past +-50; band 2 lit only at the sounding voices' classes */
static ui_stage PM;

static int col_ink(const ui_band *b, int x, uint16_t c, int *top, int *bot)
{
    int y, n = 0;
    *top = UI_BAND_H;
    *bot = -1;
    for (y = 0; y < UI_BAND_H; y++)
        if (b->px[y * UI_W + x] == c) {
            if (y < *top) *top = y;
            *bot = y;
            n++;
        }
    return n;
}

static void test_pitch(void)
{
    static const int dev[6] = { 0, 125, -250, 500, -499, 800 };
    uint16_t c = ui_dim(UI_C_FM);
    int k, top, bot, over;
    memset(&PM, 0, sizeof PM);
    PM.screen = UI_SCREEN_PITCH;
    PM.page = 1;
    PM.pitch.track = UI_TRK_FM;
    for (k = 0; k < 4; k++)
        PM.knob_label[k] = UI_KNOB_BLANK;
    /* band 1: one dot a class at the TUNING offsets */
    for (k = 0; k < UI_PITCH_CLASSES; k++)
        PM.pitch.tun10[k] = (int16_t)dev[k % 6];
    guard_set(UI_BAND_H);
    ui_stage_band(&PM, 1, &GB);
    T_CHECK(guard_ok(UI_BAND_H), "band 1 in bounds");
    for (k = 0; k < UI_PITCH_CLASSES; k++) {
        int x = ui_pitch_x(k), want = UI_LANE_ZERO + ui_pitch_px(dev[k % 6], &over);
        T_CHECK(x == UI_LANE_X0 + 16 * k + 8, "class %d at x %d", k, x);
        col_ink(&GB, x, c, &top, &bot);
        if (!over)
            T_CHECK(abs((top + bot) / 2 - want) <= 1, "class %d: dot centre %d, want %d (%d tenths)", k,
                    (top + bot) / 2, want, dev[k % 6]);
        else
            T_CHECK(top <= UI_LANE_ZERO - UI_LANE_REACH + UI_DOT_R + 1 && GB.px[want * UI_W + x - UI_DOT_R - 2] == c,
                    "class %d: past the LENS, at the edge with the mark", k);
    }
    T_CHECK(ui_pitch_px(250, &over) == -9 && !over, "+25 cents = 9 px up");
    T_CHECK(ui_pitch_px(-500, &over) == UI_LANE_REACH && !over, "-50 cents = the reach, not over");
    T_CHECK(ui_pitch_px(-501, &over) == UI_LANE_REACH && over == -1, "-50.1 cents: over");
    /* band 2: lit columns = the sounding voices' classes */
    PM.pitch.v_on[0] = 1;
    PM.pitch.v_class[0] = 4;
    PM.pitch.v_dev10[0] = -137;
    PM.pitch.v_on[1] = 0;
    PM.pitch.v_class[1] = 9;
    guard_set(2 * UI_BAND_H);
    ui_stage_band(&PM, 2, &GB);
    for (k = 0; k < UI_PITCH_CLASSES; k++) {
        int n = col_ink(&GB, ui_pitch_x(k), UI_C_FM, &top, &bot);
        T_CHECK((n > 0) == (k == 4), "band 2 class %d lit %d", k, n);
    }
    col_ink(&GB, ui_pitch_x(4) + 2, UI_C_FM, &top, &bot);   /* beside the wire: the dot alone */
    T_CHECK(abs((top + bot) / 2 - (UI_LANE_ZERO + ui_pitch_px(-137, &over))) <= 1, "voice dot to 1 px");
    /* KIT: every band empty but one label */
    PM.pitch.empty = 1;
    for (k = 1; k <= 4; k++) {
        int y, x, n = 0;
        guard_set(k * UI_BAND_H);
        ui_stage_band(&PM, k, &GB);
        for (y = 0; y < UI_BAND_H; y++)
            for (x = UI_LANE_X0; x < UI_W; x++)
                n += GB.px[y * UI_W + x] != UI_C_BLACK;
        T_CHECK((n > 0) == (k == 2), "empty PITCH band %d ink %d", k, n);
    }
}

int main(void)
{
    T_RUN(test_clip);
    T_RUN(test_band_seams);
    T_RUN(test_font);
    T_RUN(test_strings);
    T_RUN(test_lens);
    T_RUN(test_stage_text);
    T_RUN(test_blank_unit);
    T_RUN(test_pitch);
    return T_EXIT();
}
