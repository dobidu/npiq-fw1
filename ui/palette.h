/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the screen's colours (HANDOFF 5.5.2), as RGB565. */
#ifndef NPIQ_UI_PALETTE_H
#define NPIQ_UI_PALETTE_H

#include <stdint.h>

#define UI_RGB(r, g, b) ((uint16_t)((((r) & 0xF8u) << 8) | (((g) & 0xFCu) << 3) | ((b) >> 3)))

#define UI_C_BLACK  UI_RGB(0x00, 0x00, 0x00)
#define UI_C_TEXT   UI_RGB(0xFF, 0xFF, 0xFF)
#define UI_C_GRID   UI_RGB(0x3A, 0x3A, 0x3A)   /* grid, ZERO-LINE, ruler, unlit pictograms */
#define UI_C_MUTED  UI_RGB(0x90, 0x90, 0x90)   /* the overlay's names (plan 07-05): text, between GRID and TEXT */
#define UI_C_KIT    UI_RGB(0xFF, 0x7A, 0x00)
#define UI_C_FM     UI_RGB(0x00, 0xE5, 0xFF)
#define UI_C_CLOUD  UI_RGB(0xFF, 0x2B, 0xD6)
#define UI_C_TAPE   UI_RGB(0xC6, 0xFF, 0x00)
/* Reserved: recording and step lock only, on every screen (HANDOFF 5.5.2). */
#define UI_C_RED    UI_RGB(0xFF, 0x2A, 0x2A)

/* Out-of-focus data at 40 % brightness. Data only: text, grid and ZERO-LINE are never dimmed. */
static inline uint16_t ui_dim(uint16_t c)
{
    uint16_t r = (uint16_t)(((c >> 11) & 0x1Fu) * 2u / 5u);
    uint16_t g = (uint16_t)(((c >> 5) & 0x3Fu) * 2u / 5u);
    uint16_t b = (uint16_t)((c & 0x1Fu) * 2u / 5u);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

/* ---- the wear visual (plan 05-06, docs/UI.md "Wear visual") ----------------------------------------------------
 * A colour scaled by n / d per RGB565 channel, as a constant expression (UI_SCALE(c, 2, 5) == ui_dim(c)). */
#define UI_SCALE(c, n, d) ((uint16_t)(((((c) >> 11) & 0x1Fu) * (n) / (d)) << 11 | \
                                      ((((c) >> 5) & 0x3Fu) * (n) / (d)) << 5 | (((c) & 0x1Fu) * (n) / (d))))
#define UI_C_KIT_DIM    UI_SCALE(UI_C_KIT, 2u, 5u)
#define UI_C_FM_DIM     UI_SCALE(UI_C_FM, 2u, 5u)
#define UI_C_CLOUD_DIM  UI_SCALE(UI_C_CLOUD, 2u, 5u)
#define UI_C_TAPE_DIM   UI_SCALE(UI_C_TAPE, 2u, 5u)

/* The data set: the only colours the wear pass treats as data (a whitelist). Index 0..3 the TRACK colours (KIT, FM,
 * CLOUD, TAPE), 4..7 their ui_dim versions; -1 for every other colour (GRID, TEXT, RED, greys, any future colour):
 * measure, never worn. */
#define UI_WEAR_DATA 8
static inline int ui_wear_data_index(uint16_t c)
{
    switch (c) {
    case UI_C_KIT: return 0;
    case UI_C_FM: return 1;
    case UI_C_CLOUD: return 2;
    case UI_C_TAPE: return 3;
    case UI_C_KIT_DIM: return 4;
    case UI_C_FM_DIM: return 5;
    case UI_C_CLOUD_DIM: return 6;
    case UI_C_TAPE_DIM: return 7;
    default: return -1;
    }
}

static inline int ui_wear_is_data_colour(uint16_t c)
{
    return ui_wear_data_index(c) >= 0;
}

/* data index i's colour (i in 0..7) */
static inline uint16_t ui_wear_data_colour(int i)
{
    switch (i & 7) {
    case 0: return UI_C_KIT;
    case 1: return UI_C_FM;
    case 2: return UI_C_CLOUD;
    case 3: return UI_C_TAPE;
    case 4: return UI_C_KIT_DIM;
    case 5: return UI_C_FM_DIM;
    case 6: return UI_C_CLOUD_DIM;
    default: return UI_C_TAPE_DIM;
    }
}

/* The ghost's partner: KIT <-> FM, CLOUD <-> TAPE (a dimmed colour to the dimmed partner). Not the complementary
 * hue: FM cyan's complement is red, which is reserved (HANDOFF 5.5.2). 0 for a colour outside the data set. */
static inline uint16_t ui_wear_partner(uint16_t c)
{
    int i = ui_wear_data_index(c);
    return i < 0 ? 0u : ui_wear_data_colour(i ^ 1);
}

/* The palette rotation: a data colour moved step places through KIT, FM, CLOUD, TAPE (dim stays dim); a colour
 * outside the data set unchanged. */
static inline uint16_t ui_wear_rotate(uint16_t c, unsigned step)
{
    int i = ui_wear_data_index(c);
    return i < 0 ? c : ui_wear_data_colour((i & 4) | (int)(((unsigned)i + step) & 3u));
}

#endif
