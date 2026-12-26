/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the NOR flash model (see flash_nor.h). */
#include <string.h>
#include "flash_nor.h"
#include "plat.h"

static uint8_t nor[NOR_END - NOR_BASE];
static uint32_t part, flags, ops, rs;
static int32_t budget = -1;
static int gone, cutnow;                  /* cutnow: this micro-operation is the one the power went in */

static uint32_t rnd(void)
{
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return rs;
}

void nor_reset(uint32_t p, uint32_t f, uint32_t seed)
{
    memset(nor, 0xFF, sizeof nor);
    part = p, flags = f, rs = seed | 1u, ops = 0, budget = -1, gone = cutnow = 0;
}

uint32_t nor_jedec(void) { return part == NOR_PUYA ? 0x856014u : 0xB36014u; }
void nor_cut_after(int32_t n) { budget = n; }
uint32_t nor_ops(void) { return ops; }
int nor_cut(void) { return gone; }
void nor_save(uint8_t *to) { memcpy(to, nor, sizeof nor); }

void nor_load(const uint8_t *from)
{
    memcpy(nor, from, sizeof nor);
    budget = -1, gone = cutnow = 0;
}

/* one micro-operation may run: 1, or 0 with the power gone (counted as the cut one when it is the last) */
static int op(void)
{
    if (gone)
        return 0;
    if (budget == 0) {
        gone = cutnow = 1;
        return 0;
    }
    if (budget > 0)
        budget--;
    ops++;
    return 1;
}

/* a slice cut part way: each byte erased or left, by the draw */
static void torn(uint32_t at, uint32_t n)
{
    uint32_t i;
    if (!cutnow || !(flags & NOR_TORN))
        return;
    cutnow = 0;
    for (i = 0; i < n; i++)
        if (rnd() & 1u)
            nor[at + i] = 0xFFu;
}

const uint8_t *plat_data(uint32_t off)
{
    return off >= NOR_BASE && off < NOR_END && PLAT_DATA_OK(off, 1u) ? &nor[off - NOR_BASE] : 0;
}

int plat_data_erase(uint32_t off)
{
    uint32_t at = off - NOR_BASE, s;
    if ((off & 0xFFFu) || off < NOR_BASE || !PLAT_DATA_OK(off, 0x1000u))
        return -1;
    if (part == NOR_UC25) {                       /* one window */
        if (!op()) {
            torn(at, 0x1000u);
            return 0;
        }
        memset(&nor[at], 0xFF, 0x1000u);
        return 0;
    }
    for (s = 0; s < 16u; s++) {                   /* windows of 256 bytes, in order */
        if (!op()) {
            torn(at + 256u * s, 256u);
            return 0;
        }
        memset(&nor[at + 256u * s], 0xFF, 256u);
    }
    return 0;
}

int plat_data_write(uint32_t off, const void *src, uint32_t n)
{
    const uint8_t *q = (const uint8_t *)src;
    uint32_t i, k;
    if (!PLAT_DATA_OK(off, n) || off < NOR_BASE)
        return -1;
    for (i = 0; i < n; i++) {
        if ((i & 15u) == 0u && !op()) {
            if (cutnow && (flags & NOR_TORN))    /* the chunk cut: some of its bytes programmed */
                for (k = i; k < n && k < i + 16u; k++)
                    if (rnd() & 1u)
                        nor[off - NOR_BASE + k] &= q[k];
            cutnow = 0;
            return 0;                             /* (the power is gone: nothing after reaches the flash) */
        }
        nor[off - NOR_BASE + i] &= q[i];
    }
    return 0;
}
