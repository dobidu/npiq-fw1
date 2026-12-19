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

/* p = the PITCH demo (plan 04-07; the golden tests/golden/pitch_beat.sha256): the demo beat with the FM playing C E G
 * Bb C in 5-limit just intonation with DRIFT and a RICOCHET step whose bounces rise 100 cents each, and the CLOUD in
 * 12-TET with a 30-cent unison spread and DRIFT. Returns its tempo. Not for the audio path. */
uint32_t npiq_pattern_pitch_demo(npiq_pattern *p);

#endif
