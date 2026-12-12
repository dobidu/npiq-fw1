/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - a minimal PNG writer for the host (png.h). PNG spec (W3C, 2003): IHDR/IDAT/IEND, CRC-32;
 * RFC 1950/1951: zlib stream of stored blocks with Adler-32. */
#include "png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc_table[256];

static void crc_init(void)
{
    uint32_t n, k, c;
    for (n = 0; n < 256; n++) {
        c = n;
        for (k = 0; k < 8; k++)
            c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_table[n] = c;
    }
}

static uint32_t crc_update(uint32_t c, const uint8_t *p, size_t n)
{
    while (n--)
        c = crc_table[(c ^ *p++) & 0xFFu] ^ (c >> 8);
    return c;
}

static void be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static int chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n)
{
    uint8_t hdr[8], tail[4];
    uint32_t c;
    be32(hdr, n);
    memcpy(hdr + 4, type, 4);
    c = crc_update(0xFFFFFFFFu, hdr + 4, 4);
    c = crc_update(c, data, n) ^ 0xFFFFFFFFu;
    be32(tail, c);
    return (fwrite(hdr, 1, 8, f) == 8 && (n == 0 || fwrite(data, 1, n, f) == n) && fwrite(tail, 1, 4, f) == 4) ? 0 : -1;
}

void png_rgb565_to_rgb8(uint16_t c, uint8_t rgb[3])
{
    uint8_t r = (uint8_t)((c >> 11) & 0x1Fu), g = (uint8_t)((c >> 5) & 0x3Fu), b = (uint8_t)(c & 0x1Fu);
    rgb[0] = (uint8_t)((r << 3) | (r >> 2));
    rgb[1] = (uint8_t)((g << 2) | (g >> 4));
    rgb[2] = (uint8_t)((b << 3) | (b >> 2));
}

int png_write_rgb565(const char *path, const uint16_t *px, int w, int h, int scale)
{
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    int W = w * scale, H = h * scale, x, y;
    size_t row = (size_t)W * 3u + 1u, raw_n = row * (size_t)H;
    size_t blocks = (raw_n + 65534u) / 65535u, z_n = 2u + raw_n + 5u * blocks + 4u, i, o = 0;
    uint8_t *raw, *z, ihdr[13];
    uint32_t a = 1, b = 0;
    FILE *f;
    int rc = -1;

    if (w <= 0 || h <= 0 || scale <= 0)
        return -1;
    raw = malloc(raw_n);
    z = malloc(z_n);
    if (!raw || !z)
        goto out;
    for (y = 0; y < H; y++) {
        uint8_t *p = raw + (size_t)y * row;
        *p++ = 0;   /* filter: none */
        for (x = 0; x < W; x++, p += 3)
            png_rgb565_to_rgb8(px[(y / scale) * w + x / scale], p);
    }
    z[o++] = 0x78;   /* deflate, 32 KiB window */
    z[o++] = 0x01;   /* (0x7801 % 31 == 0), no dictionary, fastest */
    for (i = 0; i < raw_n; i += 65535u) {
        size_t n = raw_n - i < 65535u ? raw_n - i : 65535u;
        z[o++] = (uint8_t)(i + n == raw_n);   /* BFINAL, BTYPE 00 = stored */
        z[o++] = (uint8_t)n;
        z[o++] = (uint8_t)(n >> 8);
        z[o++] = (uint8_t)~n;
        z[o++] = (uint8_t)(~n >> 8);
        memcpy(z + o, raw + i, n);
        o += n;
    }
    for (i = 0; i < raw_n; i++) {
        a = (a + raw[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    be32(z + o, (b << 16) | a);
    o += 4;

    crc_init();
    be32(ihdr, (uint32_t)W);
    be32(ihdr + 4, (uint32_t)H);
    ihdr[8] = 8;    /* bit depth */
    ihdr[9] = 2;    /* truecolour */
    ihdr[10] = 0;   /* deflate */
    ihdr[11] = 0;   /* adaptive filtering */
    ihdr[12] = 0;   /* no interlace */
    f = fopen(path, "wb");
    if (!f)
        goto out;
    rc = (fwrite(sig, 1, 8, f) == 8 && chunk(f, "IHDR", ihdr, 13) == 0 && chunk(f, "IDAT", z, (uint32_t)o) == 0
          && chunk(f, "IEND", z, 0) == 0) ? 0 : -1;
    if (fclose(f) != 0)
        rc = -1;
out:
    free(raw);
    free(z);
    return rc;
}
