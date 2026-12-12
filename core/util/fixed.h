/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - integer helpers for core/.
 *
 * The AC791N CPU sometimes corrupts a register when a 32x32->64 multiply is inlined next to 16-bit
 * (rarely 32-bit) loads (HANDOFF.md section 3; platform/fm1-base/bsp/docs/CPU.md). Rule (HANDOFF 4.11):
 * every such multiply in core/ goes through a helper the compiler cannot inline. This is the one helper.
 * core/ is float DSP and avoids 64-bit products altogether; use this only where there is no other way. */
#ifndef NPIQ_FIXED_H
#define NPIQ_FIXED_H

#include <stdint.h>

#if defined(__GNUC__) || defined(__clang__)
#define NPIQ_NOINLINE __attribute__((noinline))
#else
#define NPIQ_NOINLINE
#endif

/* a * b as a 64-bit unsigned product, never inlined (core/util/fixed.c). */
NPIQ_NOINLINE uint64_t npiq_mul_u32_u32(uint32_t a, uint32_t b);

/* A phase increment for a 32-bit accumulator at the FM-1's sample rate, 24 MHz / 544, rounded.
 * For compile-time constants only: the 64-bit arithmetic is folded by the compiler and no multiply
 * reaches the binary. Never pass a runtime value. */
#define NPIQ_PHASE_INC_CONST(hz) \
    ((uint32_t)(((uint64_t)(hz) * 4294967296ull * 544ull + 12000000ull) / 24000000ull))

#endif
