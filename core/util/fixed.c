/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - integer helpers (see fixed.h for why this multiply lives alone). */
#include "fixed.h"

NPIQ_NOINLINE uint64_t npiq_mul_u32_u32(uint32_t a, uint32_t b)
{
    return (uint64_t)a * (uint64_t)b;
}
