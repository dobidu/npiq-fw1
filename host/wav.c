/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: WAV header and sample packing (see wav.h). */
#include "wav.h"

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

void wav_header(uint8_t h[WAV_HEADER_BYTES], uint32_t frames, uint32_t rate)
{
    uint32_t data = frames * WAV_FRAME_BYTES;

    h[0] = 'R'; h[1] = 'I'; h[2] = 'F'; h[3] = 'F';
    put_u32(h + 4, 36u + data);
    h[8] = 'W'; h[9] = 'A'; h[10] = 'V'; h[11] = 'E';
    h[12] = 'f'; h[13] = 'm'; h[14] = 't'; h[15] = ' ';
    put_u32(h + 16, 16u);                     /* fmt chunk size */
    put_u16(h + 20, 1u);                      /* PCM */
    put_u16(h + 22, 2u);                      /* channels */
    put_u32(h + 24, rate);
    put_u32(h + 28, rate * WAV_FRAME_BYTES);  /* byte rate */
    put_u16(h + 32, (uint16_t)WAV_FRAME_BYTES);
    put_u16(h + 34, 24u);                     /* bits per sample */
    h[36] = 'd'; h[37] = 'a'; h[38] = 't'; h[39] = 'a';
    put_u32(h + 40, data);
}

void wav_pack24(uint8_t *dst, const int32_t *src, size_t count)
{
    size_t i;
    for (i = 0; i < count; i++) {
        uint32_t v = (uint32_t)src[i];
        dst[3 * i]     = (uint8_t)v;
        dst[3 * i + 1] = (uint8_t)(v >> 8);
        dst[3 * i + 2] = (uint8_t)(v >> 16);
    }
}
