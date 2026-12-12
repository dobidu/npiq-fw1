/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the output stage (see out.h). */
#include "out.h"
#include "../npiq.h"

NPIQ_HOT float npiq_out_gain(uint32_t master_q12)
{
    if (master_q12 > NPIQ_MASTER_UNITY)
        master_q12 = NPIQ_MASTER_UNITY;
    return (float)master_q12 * (1.0f / 4096.0f);
}

NPIQ_HOT int32_t npiq_out_sample(float x, float gain)
{
    float y;
    int32_t q;

    if (!(x == x))                          /* NaN */
        return 0;
    y = x * gain * (float)NPIQ_OUT_MAX;
    if (!(y == y))                          /* Inf * 0 */
        return 0;
    if (y > (float)NPIQ_OUT_MAX)            /* also +Inf */
        y = (float)NPIQ_OUT_MAX;
    else if (y < -(float)NPIQ_OUT_MAX)      /* also -Inf */
        y = -(float)NPIQ_OUT_MAX;
    /* |y| <= 8388607 here; y +- 0.5 may round to 8388608 in a float (24-bit mantissa), still in int32 range */
    q = (int32_t)(y < 0.0f ? y - 0.5f : y + 0.5f);
    if (q > NPIQ_OUT_MAX)
        q = NPIQ_OUT_MAX;
    else if (q < -NPIQ_OUT_MAX)
        q = -NPIQ_OUT_MAX;
    return q;
}
