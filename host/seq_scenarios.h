/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: sequencer scenarios shared by tests/test_seq.c and host/seq_render.c (docs/SEQ.md). */
#ifndef NPIQ_HOST_SEQ_SCENARIOS_H
#define NPIQ_HOST_SEQ_SCENARIOS_H

#include "../core/seq/seq.h"
#include "../core/seq/demo.h"

/* AC-04: 120 BPM, 1/16. KIT kick (instrument 0) on steps 0 4 8 12; snare (instrument 1) on steps 4 and 12, the same
 * steps as the kick, with DRAG +20 ms on the snare alone. All at velocity 127. Nothing on the other TRACKS. */
#define SCEN_DRAG_BPM100      12000u
#define SCEN_DRAG_SNARE_MS10  200

/* AC-06: 120 BPM, 1/16, one bar (2 s). KIT kick (instrument 0) on step 0, RICOCHET normal; snare (instrument 1) on
 * step 8 with DRAG +10 ms, RICOCHET inverted with a pitch rise. All at velocity 127, no JITTER. */
#define SCEN_RICO_BPM100       12000u
#define SCEN_RICO_KICK_GRAV    10u
#define SCEN_RICO_KICK_BOUNCE  70u
#define SCEN_RICO_KICK_COUNT   8u
#define SCEN_RICO_KICK_DECAY   20u
#define SCEN_RICO_SNARE_GRAV   25u
#define SCEN_RICO_SNARE_BOUNCE 60u
#define SCEN_RICO_SNARE_COUNT  6u
#define SCEN_RICO_SNARE_DECAY  15u
#define SCEN_RICO_SNARE_RISE   100
#define SCEN_RICO_SNARE_MS10   100

/* Returns 0, or -1 for an unknown name. Names: "drag" (above), "beat" (all four TRACKS: DRAG, JITTER live,
 * probability, conditions, polymeter 16/5/12/7, a time lock, a RICOCHET kick on step 0: core/seq/demo.c), "rico"
 * (above). The pattern is p (set up from scratch); s plays it. */
int seq_scenario(npiq_seq *s, npiq_pattern *p, const char *name);

#endif
