/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the test probe (see probe.h). Float only, no libm. */
#include "probe.h"
#include "../util/fixed.h"

#define PROBE_TONE_HZ     220u
#define PROBE_TONE_LEVEL  0.20f
#define PROBE_CLICK_DECAY 0.9990f       /* per sample: about 23 ms to -20 dB at 44.1 kHz */
#define PROBE_ENV_FLOOR   1.0e-6f       /* below this the envelope is 0: no denormals (pi32v2 FTZ unverified) */

/* sin(pi * x) for x in [-1, 1): parabola 4x(1 - |x|) with one refinement step,
 * max error ~0.001 (the classic "fast sine" refinement, coefficient 0.225). Float only, so the result
 * is the same wherever IEEE-754 single precision without fused multiply-add is used. */
static NPIQ_HOT float probe_sin_pi(float x)
{
    float ax = x < 0.0f ? -x : x;
    float y = 4.0f * x * (1.0f - ax);
    float ay = y < 0.0f ? -y : y;
    return 0.225f * (y * ay - y) + y;
}

void npiq_probe_init(npiq_probe *p, uint32_t seed)
{
    p->phase = 0u;
    p->phase_inc = NPIQ_PHASE_INC_CONST(PROBE_TONE_HZ);
    p->env = 0.0f;
    npiq_rng_seed(&p->sched, seed);
    npiq_rng_seed(&p->noise, seed ^ 0xA5A5A5A5u);
    /* the first click comes within the first interval, at a seeded position */
    p->samples_to_next = 1u + (npiq_rng_next(&p->sched) % (NPIQ_PROBE_CLICK_BASE + NPIQ_PROBE_CLICK_JITTER));
}

NPIQ_HOT void npiq_probe_tick(npiq_probe *p, float *l, float *r)
{
    float tone, click = 0.0f;

    /* phase in [0, 2^32) -> x in [-1, 1): one full sine cycle per wrap */
    tone = PROBE_TONE_LEVEL * probe_sin_pi((float)p->phase * (1.0f / 2147483648.0f) - 1.0f);
    p->phase += p->phase_inc;

    if (--p->samples_to_next == 0u) {
        p->env = 0.2f + 0.4f * npiq_rng_unit(&p->sched);   /* 0.2..0.6: peak 0.68, never clips */
        p->samples_to_next = NPIQ_PROBE_CLICK_BASE + (npiq_rng_next(&p->sched) & NPIQ_PROBE_CLICK_JITTER);
    }
    if (p->env != 0.0f) {
        click = p->env * npiq_rng_bipolar(&p->noise);
        p->env *= PROBE_CLICK_DECAY;
        if (p->env < PROBE_ENV_FLOOR)
            p->env = 0.0f;
    }

    /* a little width: the click leans right, the tone left */
    *l = tone + 0.8f * click;
    *r = 0.8f * tone + click;
}
