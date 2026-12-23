/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the strobe meter and guard (strobe.h). */
#include "strobe.h"

/* region r's bands [b0, b1]: r counts the runs by length 2..6, then by start */
static void region(int r, int *b0, int *b1)
{
    int len = 2;
    while (r >= STROBE_BANDS - len + 1) {
        r -= STROBE_BANDS - len + 1;
        len++;
    }
    *b0 = r;
    *b1 = r + len - 1;
}

static int region_of(int b0, int b1)
{
    int len, r = 0;
    for (len = 2; len < b1 - b0 + 1; len++)
        r += STROBE_BANDS - len + 1;
    return r + b0;
}

static uint32_t mean(const strobe *s, int b0, int b1)
{
    uint32_t sum = 0;
    int b;
    for (b = b0; b <= b1; b++)
        sum += s->lum[b];
    return sum / (uint32_t)(b1 - b0 + 1);
}

static int count(const strobe *s, int r, uint32_t ms)
{
    int k, c = 0;
    for (k = 0; k < s->n[r]; k++) {
        uint32_t t = s->at[r][(s->head[r] + STROBE_RING - 1 - k) % STROBE_RING];
        if (ms - t >= STROBE_WIN_MS)
            break;                       /* older ones are older still */
        c++;
    }
    return c;
}

void strobe_init(strobe *s)
{
    int r, k;
    for (k = 0; k < STROBE_BANDS; k++)
        s->lum[k] = 0;
    for (r = 0; r < STROBE_REGIONS; r++) {
        s->anchor[r] = 0;
        s->head[r] = 0;
        s->n[r] = 0;
        for (k = 0; k < STROBE_RING; k++)
            s->at[r][k] = 0;
    }
    s->moved = 0;
    s->seen = 0;
    s->primed = 0;
    s->flash_max = 0;
}

void strobe_note(strobe *s, int band, uint32_t lum)
{
    if (band < 0 || band >= STROBE_BANDS)
        return;
    s->lum[band] = (uint16_t)(lum > 10000u ? 10000u : lum);
    s->seen |= (uint8_t)(1u << band);
    s->moved = 1;
}

void strobe_frame(strobe *s, uint32_t ms)
{
    int r, b0, b1;
    if (!s->moved)
        return;
    s->moved = 0;
    for (r = 0; r < STROBE_REGIONS; r++) {
        uint32_t m, a;
        region(r, &b0, &b1);
        m = mean(s, b0, b1);
        a = s->anchor[r];
        if (!s->primed) {                /* the first screen sets the anchors: drawing it is no change */
            s->anchor[r] = (uint16_t)m;
            continue;
        }
        if ((m > a ? m - a : a - m) >= STROBE_STEP) {
            int c;
            s->anchor[r] = (uint16_t)m;
            s->at[r][s->head[r]] = ms;
            s->head[r] = (uint8_t)((s->head[r] + 1u) % STROBE_RING);
            if (s->n[r] < STROBE_RING)
                s->n[r]++;
            c = count(s, r, ms);
            if (c > s->flash_max)
                s->flash_max = c;
        }
    }
    if (s->seen == (1u << STROBE_BANDS) - 1u)
        s->primed = 1;
}

int strobe_may(const strobe *s, int band, uint32_t ms)
{
    int r, b0, b1;
    for (r = 0; r < STROBE_REGIONS; r++) {
        region(r, &b0, &b1);
        if (band >= b0 && band <= b1 && count(s, r, ms) >= STROBE_MAX)
            return 0;
    }
    return 1;
}

int strobe_count(const strobe *s, int b0, int b1, uint32_t ms)
{
    if (b0 < 0 || b1 >= STROBE_BANDS || b1 <= b0)
        return 0;
    return count(s, region_of(b0, b1), ms);
}
