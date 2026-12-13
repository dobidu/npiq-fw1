/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the demo pattern ("beat"): what the app boots with and what host/seq_render plays as "beat" (its KIT
 * sound is the golden tests/golden/kit_beat.sha256). Data only. */
#ifndef NPIQ_DEMO_H
#define NPIQ_DEMO_H

#include <stdint.h>
#include "pattern.h"

#define NPIQ_DEMO_BEAT_BPM100 12400u

/* p = the demo beat (from npiq_pattern_init's defaults); returns its tempo, BPM x 100. Not for the audio path. */
uint32_t npiq_pattern_demo_beat(npiq_pattern *p);

#endif
