/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: 24-bit stereo PCM WAV, little-endian. Shared by the renderer and the tests, so
 * the golden hash covers exactly the bytes the renderer writes. */
#ifndef NPIQ_HOST_WAV_H
#define NPIQ_HOST_WAV_H

#include <stddef.h>
#include <stdint.h>

#define WAV_HEADER_BYTES 44u
#define WAV_FRAME_BYTES  6u    /* 2 channels x 3 bytes */

/* The 44-byte RIFF/WAVE header for `frames` stereo 24-bit frames at `rate` Hz. */
void wav_header(uint8_t h[WAV_HEADER_BYTES], uint32_t frames, uint32_t rate);

/* `count` samples (int32 holding 24-bit values) -> 3 bytes each, little-endian two's complement. */
void wav_pack24(uint8_t *dst, const int32_t *src, size_t count);

#endif
