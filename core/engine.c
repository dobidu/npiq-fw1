/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the engine: probe -> output stage. Runs in the audio interrupt on the target. */
#include "npiq.h"
#include "mix/out.h"

void npiq_init(npiq_engine *e, uint32_t seed)
{
    npiq_probe_init(&e->probe, seed);
}

NPIQ_HOT void npiq_render(npiq_engine *e, int32_t *lr, uint32_t n, uint32_t master_q12)
{
    float gain = npiq_out_gain(master_q12);   /* once per call, like fm1-base's template */
    uint32_t i;

    for (i = 0u; i < n; i++) {
        float l, r;
        npiq_probe_tick(&e->probe, &l, &r);
        lr[2u * i]      = npiq_out_sample(l, gain);
        lr[2u * i + 1u] = npiq_out_sample(r, gain);
    }
}
