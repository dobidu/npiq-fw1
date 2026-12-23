/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the wear visual and a band's luminance (wear.h). */
#include "wear.h"
#include "palette.h"

#define NONE  0x80u   /* a writable pixel with no data (black, or data moved away by the ripple) */
#define PROT  0xFFu   /* a protected pixel: measure colour, text box, or left of UI_WEAR_X0 */

/* sine-like, one period over 16 rows; scaled by the ripple's amplitude / 3 */
static const int8_t ripple[16] = { 0, 1, 2, 3, 3, 2, 1, 0, 0, -1, -2, -3, -3, -2, -1, 0 };

static uint16_t shade(int i, int k)
{
    uint16_t c = ui_wear_data_colour(i);
    return k <= UI_WEAR_TRAIL / 2 ? UI_SCALE(c, 1u, 2u) : UI_SCALE(c, 1u, 4u);
}

int ui_wear_band(ui_band *b, int wear, unsigned tick)
{
    uint8_t cls[UI_W], lay[UI_W];
    int r, x, k, s, amp, dx;
    unsigned rot;
    if (wear < UI_WEAR_CLEAN)
        return 0;
    if (b->wover)
        return -1;
    if (wear > 100)
        wear = 100;
    dx = wear < 50 ? 1 : 2;
    amp = wear < UI_WEAR_HOT ? 0 : 1 + (wear - UI_WEAR_HOT) / 17;
    if (amp > 3)
        amp = 3;
    rot = wear < UI_WEAR_HOT ? 0u : (tick >> 3) & 3u;
    for (r = 0; r < UI_BAND_H; r++) {
        uint16_t *row = b->px + r * UI_W;
        int y = b->y0 + r, any = 0, near = NONE, dist = 0;
        /* classify the row as drawn (black first: most of a band) */
        for (x = 0; x < UI_W; x++) {
            uint16_t c = row[x];
            int i;
            if (c == UI_C_BLACK) {
                cls[x] = x < UI_WEAR_X0 ? PROT : NONE;
                continue;
            }
            i = x < UI_WEAR_X0 ? -1 : ui_wear_data_index(c);
            cls[x] = (uint8_t)(i >= 0 ? (unsigned)i : PROT);
            any |= i >= 0;
        }
        if (!any)
            continue;                    /* no data on this row: nothing to wear (data never moves between rows) */
        for (k = 0; k < b->nwrect; k++) {
            const int16_t *q = b->wrect[k];
            volatile uint8_t *vc = cls;   /* a fill loop would become a memset call (no libc in ui/) */
            if (y < q[1] || y > q[3])
                continue;
            for (x = q[0] < 0 ? 0 : q[0]; x <= q[2] && x < UI_W; x++)
                vc[x] = PROT;
        }
        /* the data layer: shifted by the ripple, rotated */
        s = amp ? ripple[(unsigned)(y + (int)(tick & 15u)) & 15u] * amp / 3 : 0;
        for (x = 0; x < UI_W; x++) {
            int sx = x - s;
            uint8_t v = (sx >= 0 && sx < UI_W && cls[sx] < UI_WEAR_DATA) ? cls[sx] : NONE;
            if (v != NONE && rot)
                v = (uint8_t)((v & 4u) | ((v + rot) & 3u));
            lay[x] = v;
        }
        /* write, right to left (the trail looks right): data, else ghost, else trail, else black; only where
         * writable */
        for (x = UI_W - 1; x >= 0; x--) {
            uint16_t c = UI_C_BLACK;
            uint8_t v = lay[x];
            if (v != NONE) {
                near = v;
                dist = 0;
            } else if (near != NONE && ++dist > UI_WEAR_TRAIL)
                near = NONE;
            if (cls[x] == PROT)
                continue;
            if (v != NONE) {
                if (!(wear >= UI_WEAR_DITHER && ((unsigned)(x + y) + tick) & 1u))
                    c = ui_wear_data_colour(v);
            } else if (x - dx >= 0 && lay[x - dx] != NONE)
                c = ui_wear_data_colour(lay[x - dx] ^ 1);
            else if (near != NONE)
                c = shade(near, dist);
            if (row[x] != c)
                row[x] = c;
        }
    }
    return 1;
}

/* linear light of a 5- or 6-bit channel (expanded to 8 bits as the panel shows it), pre-weighted: r + g + b of white
 * is 10 000 */
static const uint16_t lum_r[32] = {
    0, 5, 11, 19, 32, 47, 65, 87, 116, 146, 179, 217, 265, 313, 364, 421,
    491, 558, 630, 707, 800, 888, 982, 1082, 1201, 1312, 1430, 1553, 1699, 1835, 1977, 2126,
};
static const uint16_t lum_g[64] = {
    0, 9, 17, 26, 37, 50, 65, 83, 103, 126, 152, 180, 211, 246, 283, 323,
    378, 426, 477, 531, 588, 650, 714, 783, 855, 931, 1010, 1094, 1181, 1272, 1367, 1467,
    1597, 1705, 1818, 1935, 2056, 2181, 2311, 2445, 2584, 2727, 2875, 3027, 3184, 3346, 3512, 3683,
    3903, 4085, 4271, 4463, 4659, 4860, 5066, 5278, 5494, 5715, 5942, 6173, 6410, 6652, 6899, 7152,
};
static const uint16_t lum_b[32] = {
    0, 2, 4, 7, 11, 16, 22, 30, 39, 49, 61, 74, 90, 106, 124, 143,
    167, 189, 214, 240, 272, 302, 334, 367, 408, 446, 486, 527, 577, 623, 672, 722,
};

uint32_t ui_lum_band(const ui_band *b)
{
    uint32_t sum = 0;
    int i;
    for (i = 0; i < UI_BAND_PX; i++) {
        uint16_t c = b->px[i];
        sum += (uint32_t)lum_r[(c >> 11) & 0x1Fu] + lum_g[(c >> 5) & 0x3Fu] + lum_b[c & 0x1Fu];
    }
    return (sum + UI_BAND_PX / 2) / UI_BAND_PX;
}
