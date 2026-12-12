/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - a minimal PNG writer for the host (RGB8, stored deflate; no zlib). */
#ifndef NPIQ_HOST_PNG_H
#define NPIQ_HOST_PNG_H

#include <stdint.h>

/* Write w x h RGB565 pixels (row-major) as an 8-bit RGB PNG, each pixel scaled up scale x scale.
 * Only IHDR, IDAT and IEND: the bytes depend on the pixels alone. Returns 0 or -1. */
int png_write_rgb565(const char *path, const uint16_t *px, int w, int h, int scale);

/* RGB565 to 8-bit channels, bit replication (the same expansion the contrast checks use). */
void png_rgb565_to_rgb8(uint16_t c, uint8_t rgb[3]);

#endif
