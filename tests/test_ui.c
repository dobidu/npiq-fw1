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

/* SOUND (plan 04-08): the whole screen drawn band by band into one picture */
static uint16_t SC[UI_W * UI_BAND_H * UI_BANDS];
static ui_stage SM;

static void sound_screen(void)
{
    int k;
    for (k = 0; k < UI_BANDS; k++) {
        guard_set(k * UI_BAND_H);
        ui_stage_band(&SM, k, &GB);
        T_CHECK(guard_ok(k * UI_BAND_H), "SOUND band %d in bounds", k);
        memcpy(SC + k * UI_BAND_PX, G.px, sizeof G.px);
    }
}

#define SPX(x, y) SC[(y) * UI_W + (x)]

static void sound_base(int kind, int page)
{
    int k;
    memset(&SM, 0, sizeof SM);
    SM.screen = UI_SCREEN_SOUND;
    SM.page = (uint8_t)page;
    SM.edit = -1;
    SM.sound.kind = (uint8_t)kind;
    SM.sound.track = kind == UI_SND_CLOUD ? UI_TRK_CLOUD : UI_TRK_FM;
    for (k = 0; k < 4; k++)
        SM.knob_label[k] = UI_KNOB_BLANK;
    for (k = 0; k < UI_SOUND_ROWS; k++)
        SM.sound.row[k].label = UI_KNOB_BLANK;
}

/* the algorithms as docs/FM.md lists them, retyped here: the wires (modulator, target; operator 1 = 0), the carriers */
static const int want_wires[8][3][2] = {
    { { 3, 2 }, { 2, 1 }, { 1, 0 } }, { { 3, 1 }, { 2, 1 }, { 1, 0 } }, { { 3, 2 }, { 2, 0 }, { 1, 0 } },
    { { 2, 1 }, { 1, 0 }, { 3, 0 } }, { { 3, 2 }, { 1, 0 }, { -1, 0 } }, { { 3, 0 }, { 3, 1 }, { 3, 2 } },
    { { 3, 2 }, { -1, 0 }, { -1, 0 } }, { { -1, 0 }, { -1, 0 }, { -1, 0 } },
};
static const int want_carriers[8] = { 1, 1, 1, 1, 5, 7, 7, 15 };

static void test_sound_fm(void)
{
    uint16_t c = UI_C_FM;
    int alg, k, x, y, x2, y2, ys, xa, xd, xr, xs[4], n;
    sound_base(UI_SND_FM, 1);
    SM.sound.op = 1;
    for (alg = 0; alg < 8; alg++) {
        SM.sound.alg = (uint8_t)alg;
        sound_screen();
        /* boxes: no two overlap, each outlined in its colour; carriers drop to the output line, the others do not */
        for (k = 0; k < 4; k++) {
            uint16_t oc = k == 1 ? c : UI_C_GRID;
            ui_alg_op(alg, k, &x, &y);
            xs[k] = x * 2 + (y == UI_ALG_ROW1_Y);
            T_CHECK(SPX(x, y) == oc && SPX(x + UI_OP_W - 1, y + UI_OP_H - 1) == oc, "alg %d op %d box", alg + 1, k + 1);
            if (y == UI_ALG_ROW1_Y)
                T_CHECK((SPX(x + 1, UI_ALG_OUT_Y - 1) == oc) == ((want_carriers[alg] >> k) & 1),
                        "alg %d op %d: carrier %d", alg + 1, k + 1, (want_carriers[alg] >> k) & 1);
            else
                T_CHECK(!((want_carriers[alg] >> k) & 1), "alg %d op %d: a carrier in the modulators' row", alg + 1,
                        k + 1);
        }
        for (k = 0; k < 4; k++)
            for (n = k + 1; n < 4; n++)
                T_CHECK(xs[k] != xs[n], "alg %d: operators %d and %d at one place", alg + 1, k + 1, n + 1);
        /* wires: a row's from the source's right edge to the target, a drop from row 0 along the bus */
        n = 0;
        for (k = 0; k < 3; k++) {
            int s = want_wires[alg][k][0], d = want_wires[alg][k][1];
            if (s < 0)
                continue;
            n++;
            ui_alg_op(alg, s, &x, &y);
            ui_alg_op(alg, d, &x2, &y2);
            if (y == y2)
                T_CHECK(x < x2 && SPX(x + UI_OP_W + 1, y + UI_OP_H / 2) == UI_C_GRID &&
                        SPX(x2 - 4, y + UI_OP_H / 2) == UI_C_GRID, "alg %d wire %d>%d in its row", alg + 1, s + 1, d + 1);
            else
                T_CHECK(y < y2 && SPX(x2 + 1, UI_ALG_BUS_Y) == UI_C_GRID && SPX(x2 + 1, y2 - 2) == UI_C_GRID &&
                        SPX(x + 1, y + UI_OP_H + 1) == UI_C_GRID, "alg %d wire %d>%d dropped", alg + 1, s + 1, d + 1);
        }
        T_CHECK(n == 3 - (alg == 4) - 2 * (alg == 6) - 3 * (alg == 7), "alg %d: %d wires", alg + 1, n);
    }
    /* levels: the box's fill, to 1 px; feedback: a loop fb px over operator 4 */
    for (k = 0; k <= 99; k += 11) {
        int rows = 0;
        SM.sound.alg = 7;
        SM.sound.level[1] = (uint8_t)k;
        SM.sound.fb = (uint8_t)(k / 15);
        sound_screen();
        ui_alg_op(7, 1, &x, &y);
        for (y2 = y + 1; y2 < y + UI_OP_H - 1; y2++)
            rows += SPX(x + 5, y2) == c;
        T_CHECK(abs(rows - (k * UI_OP_FILL + 49) / 99) <= 1 && (k == 0) == (rows == 0), "level %d: %d rows", k, rows);
        ui_alg_op(7, 3, &x, &y);
        for (y2 = y - 1; y2 >= UI_BAND_H && SPX(x + 4, y2) == UI_C_GRID; y2--)
            ;
        T_CHECK(y - 1 - y2 == k / 15, "fb %d: loop %d px", k / 15, y - 1 - y2);
    }
    /* page 2: the envelope's corners to 1 px on the ms ruler (a + d + r = 900 ms: the 1 s span) */
    sound_base(UI_SND_FM, 2);
    SM.sound.env[0].a = 200;
    SM.sound.env[0].d = 300;
    SM.sound.env[0].s = 50;
    SM.sound.env[0].r = 400;
    T_CHECK(ui_env_span(900) == 1000 && ui_env_span(100) == 100 && ui_env_span(1001) == 10000 &&
            ui_env_span(30000) == 40000, "span rule");
    sound_screen();
    xa = UI_ENV_X0 + (200 * UI_ENV_W + 500) / 1000;
    xd = UI_ENV_X0 + (500 * UI_ENV_W + 500) / 1000;
    xr = xd + UI_ENV_HOLD + (400 * UI_ENV_W + 500) / 1000;
    ys = UI_ENV_BASE - (50 * UI_ENV_H + 49) / 99;
    T_CHECK(SPX(xa, UI_ENV_BASE - UI_ENV_H) == c, "attack's corner (%d)", xa);
    T_CHECK(SPX(xd, ys) == c && SPX(xd + UI_ENV_HOLD, ys) == c && SPX(xd + UI_ENV_HOLD / 2, ys) == c, "sustain's hold");
    T_CHECK(SPX(xr, UI_ENV_BASE) == c && SPX(xr + 2, UI_ENV_BASE) != c, "release's end (%d)", xr);
}

static void test_sound_cloud(void)
{
    uint16_t c = UI_C_CLOUD;
    int cut, reso, x, y, best, bx, k;
    sound_base(UI_SND_CLOUD, 1);
    SM.sound.osc = 2;
    T_CHECK(ui_flt_x(1551) == UI_FLT_X0 && ui_flt_x(13509) == UI_FLT_X0 + UI_FLT_W, "20 Hz .. 20 kHz");
    for (cut = 40; cut <= 110; cut += 35)
        for (reso = 0; reso <= 99; reso += 33) {
            SM.sound.cutoff = (uint8_t)cut;
            SM.sound.reso = (uint8_t)reso;
            sound_screen();
            best = UI_W;
            bx = -1;
            for (x = UI_FLT_X0; x <= UI_FLT_X0 + UI_FLT_W; x++)
                for (y = UI_FLT_TOP; y < UI_FLT_RULER_Y; y++)
                    if (SPX(x, y) == c && y < best) {
                        best = y;
                        bx = x;
                    }
            if (reso) {
                T_CHECK(abs(bx - ui_flt_x(cut * 100)) <= 1, "cutoff %d reso %d: peak at %d, want %d", cut, reso, bx,
                        ui_flt_x(cut * 100));
                T_CHECK(abs(best - (UI_FLT_ZERO - (reso * 26 + 49) / 99)) <= 1, "reso %d: peak row %d", reso, best);
            } else {
                T_CHECK(best == UI_FLT_ZERO, "reso 0: flat at 0 dB (%d)", best);
            }
            T_CHECK(SPX(ui_flt_x(cut * 100), UI_FLT_RULER_Y - 2) == c, "cutoff marked on the ruler");
            /* an octave over the cutoff: 12 dB under the peak */
            k = ui_flt_db10(cut * 100 + 1200, cut, reso);
            T_CHECK(k == ui_flt_db10(cut * 100, cut, reso) - 120, "12 dB an octave");
        }
    /* page 2: two envelopes, the amplitude's in the TRACK colour, the filter's grey */
    sound_base(UI_SND_CLOUD, 2);
    SM.sound.env[0].a = 50;
    SM.sound.env[0].s = 99;
    SM.sound.env[1].a = 90;
    SM.sound.env[1].s = 20;
    sound_screen();
    T_CHECK(SPX(UI_ENV_X0 + (50 * UI_ENV_W + 50) / 100, UI_ENV_BASE - UI_ENV_H) == c &&
            SPX(UI_ENV_X0 + (90 * UI_ENV_W + 50) / 100, UI_ENV_BASE - UI_ENV_H) == UI_C_GRID, "both envelopes drawn");
}

/* KIT and TAPE: every band empty but one label */
static void test_sound_empty(void)
{
    int k, x, y, n;
    sound_base(UI_SND_FM, 1);
    SM.sound.empty = 1;
    SM.sound.track = UI_TRK_KIT;
    sound_screen();
    for (k = 1; k <= 4; k++) {
        n = 0;
        for (y = k * UI_BAND_H; y < (k + 1) * UI_BAND_H; y++)
            for (x = 0; x < UI_W; x++)
                n += SPX(x, y) != UI_C_BLACK;
        T_CHECK((n > 0) == (k == 2), "empty SOUND band %d ink %d", k, n);
    }
}

/* SIGNAL (plan 05-05): the helpers by hand, then the screen: bands in bounds, the residual's column at its px, the
 * ZERO-LINE in GRID, an over-range mark in TEXT, the PUMP piston's stroke */
static void test_signal_helpers(void)
{
    int over;
    T_CHECK(ui_scope_px(0, UI_SLENS_100, &over) == 0 && over == 0, "scope 0");
    T_CHECK(ui_scope_px(32767, UI_SLENS_100, &over) == -UI_SIG_REACH && over == 0, "scope full up %d",
            ui_scope_px(32767, UI_SLENS_100, &over));
    T_CHECK(ui_scope_px(-32768, UI_SLENS_100, &over) == UI_SIG_REACH && over == 0, "scope full down");
    T_CHECK(ui_scope_px(4096, UI_SLENS_25, &over) == -18 && over == 0, "scope half of +-25%%");
    T_CHECK(ui_scope_px(2048, UI_SLENS_6, &over) == -UI_SIG_REACH && over == 0, "scope at +-6%%'s edge");
    T_CHECK(ui_scope_px(2200, UI_SLENS_6, &over) == -UI_SIG_REACH && over == 1, "scope past +-6%% up");
    T_CHECK(ui_scope_px(-9000, UI_SLENS_25, &over) == UI_SIG_REACH && over == -1, "scope past +-25%% down");
    T_CHECK(ui_scope_px(57, UI_SLENS_6, &over) == -1 && ui_scope_px(56, UI_SLENS_6, &over) == -1 &&
                ui_scope_px(28, UI_SLENS_6, &over) == 0,
            "scope rounds half away (57 %d, 28 %d)", ui_scope_px(57, UI_SLENS_6, &over),
            ui_scope_px(28, UI_SLENS_6, &over));
    T_CHECK(ui_pump_stroke(0) == 0 && ui_pump_stroke(100) == UI_PUMP_STROKE && ui_pump_stroke(50) == 22 &&
                ui_pump_stroke(150) == UI_PUMP_STROKE && ui_pump_stroke(-5) == 0,
            "pump stroke");
    T_CHECK(ui_scope_lens_for(0) == UI_SLENS_6 && ui_scope_lens_for(2048) == UI_SLENS_6 &&
                ui_scope_lens_for(2049) == UI_SLENS_25 && ui_scope_lens_for(-8192) == UI_SLENS_25 &&
                ui_scope_lens_for(8193) == UI_SLENS_100 && ui_scope_lens_for(40000) == UI_SLENS_100,
            "scope LENS for a peak");
}

static void signal_base(int page)
{
    int k;
    memset(&SM, 0, sizeof SM);
    SM.screen = UI_SCREEN_SIGNAL;
    SM.page = (uint8_t)page;
    SM.edit = -1;
    SM.signal.track = UI_TRK_FM;
    SM.signal.lens = UI_SLENS_6;
    SM.signal.depth = 100;
    for (k = 0; k < 4; k++)
        SM.knob_label[k] = UI_KNOB_BLANK;
    for (k = 0; k < UI_SIG_ROWS; k++)
        SM.signal.row[k].label = UI_KNOB_BLANK;
}

static void test_signal_screen(void)
{
    int x, n;
    signal_base(1);
    SM.signal.res[0] = 1024;                     /* half of +-6%: 18 px up */
    SM.signal.res[1] = -4096;                    /* past it: clamped down, marked */
    sound_screen();
    for (x = UI_LANE_X0 + 2; x < UI_W; x++)
        T_CHECK(SPX(x, UI_SIG_ZERO) == UI_C_GRID, "ZERO-LINE at %d", x);
    T_CHECK(SPX(UI_LANE_X0, UI_SIG_ZERO - 18) != UI_C_BLACK && SPX(UI_LANE_X0, UI_SIG_ZERO - 19) == UI_C_BLACK,
            "residual column 0 at 18 px");
    T_CHECK(SPX(UI_LANE_X0 + 1, UI_SIG_ZERO + UI_SIG_REACH) == UI_C_TEXT, "over-range mark");
    for (n = 0, x = UI_LANE_X0 + 2; x < UI_W; x++)
        n += SPX(x, UI_SIG_ZERO - 1) != UI_C_BLACK || SPX(x, UI_SIG_ZERO + 1) != UI_C_BLACK;
    T_CHECK(n == 0, "flat residual off the ZERO-LINE: %d columns", n);
    /* page 2: the piston's stroke; at depth 0 the piston sits at the top */
    signal_base(2);
    SM.signal.depth = 0;
    sound_screen();
    T_CHECK(SPX((UI_PUMP_CYL_X0 + UI_PUMP_CYL_X1) / 2, UI_PUMP_TOP) != UI_C_BLACK, "piston at the top at depth 0");
    signal_base(2);
    sound_screen();
    T_CHECK(SPX((UI_PUMP_CYL_X0 + UI_PUMP_CYL_X1) / 2, UI_PUMP_TOP + UI_PUMP_STROKE) != UI_C_BLACK,
            "piston at the stroke at depth 100");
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
    T_RUN(test_sound_fm);
    T_RUN(test_sound_cloud);
    T_RUN(test_sound_empty);
    T_RUN(test_signal_helpers);
    T_RUN(test_signal_screen);
    return T_EXIT();
}
