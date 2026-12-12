/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the screen's colours (HANDOFF 5.5.2), as RGB565. */
#ifndef NPIQ_UI_PALETTE_H
#define NPIQ_UI_PALETTE_H

#include <stdint.h>

#define UI_RGB(r, g, b) ((uint16_t)((((r) & 0xF8u) << 8) | (((g) & 0xFCu) << 3) | ((b) >> 3)))

#define UI_C_BLACK  UI_RGB(0x00, 0x00, 0x00)
#define UI_C_TEXT   UI_RGB(0xFF, 0xFF, 0xFF)
#define UI_C_GRID   UI_RGB(0x3A, 0x3A, 0x3A)   /* grid, ZERO-LINE, ruler, unlit pictograms */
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

#endif
