/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: sequencer scenarios shared by tests/test_seq.c and host/seq_render.c (docs/SEQ.md). */
#ifndef NPIQ_HOST_SEQ_SCENARIOS_H
#define NPIQ_HOST_SEQ_SCENARIOS_H

#include "../core/seq/seq.h"

/* AC-04: 120 BPM, 1/16. KIT kick (instrument 0) on steps 0 4 8 12; snare (instrument 1) on steps 4 and 12, the same
 * steps as the kick, with DRAG +20 ms on the snare alone. All at velocity 127. Nothing on the other TRACKS. */
#define SCEN_DRAG_BPM100      12000u
#define SCEN_DRAG_SNARE_MS10  200

/* Returns 0, or -1 for an unknown name. Names: "drag" (above), "beat" (all four TRACKS: DRAG, JITTER live,
 * probability, conditions, polymeter 16/5/12/7, a time lock) */
int seq_scenario(npiq_seq *s, const char *name);

#endif
