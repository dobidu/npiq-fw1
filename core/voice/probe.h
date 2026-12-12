/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the test probe: a fixture for core/'s tests, not an instrument.
 *
 * A quiet sine plus seeded noise clicks. The clicks fall at sample positions that ignore block
 * boundaries, so a render split into any block sizes must come out bit for bit the same (AC-03). */
#ifndef NPIQ_PROBE_H
#define NPIQ_PROBE_H

#include <stdint.h>
#include "../util/rng.h"

typedef struct {
    uint32_t phase;            /* sine phase, 2^32 = one cycle */
    uint32_t phase_inc;        /* per sample */
    uint32_t samples_to_next;  /* countdown to the next click: no absolute sample counter, so no wrap */
    float    env;              /* click envelope, 0 when idle */
    npiq_rng sched;            /* click times and levels */
    npiq_rng noise;            /* click noise, one value per sample while a click sounds */
} npiq_probe;

/* Base interval between clicks, in samples (~125 ms), and the random extra on top (0..1023). */
#define NPIQ_PROBE_CLICK_BASE   5513u
#define NPIQ_PROBE_CLICK_JITTER 1023u

void npiq_probe_init(npiq_probe *p, uint32_t seed);

/* One stereo frame, full scale +-1.0f. Never NaN or Inf. */
void npiq_probe_tick(npiq_probe *p, float *l, float *r);

#endif
