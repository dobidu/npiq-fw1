/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE's LANES from the pattern (plan 03-03, docs/APP.md): what the UI draws is what the
 * sequencer plays. No platform call: tests/test_live.c runs it on the host, host/ui_render --demo draws it. */
#ifndef NPIQ_APP_LIVE_H
#define NPIQ_APP_LIVE_H

#include <stdint.h>
#include "../../core/seq/seq.h"
#include "../../ui/stage.h"

/* One step of TRACK t at bpm100, in tenths of ms (rounded). */
uint16_t live_step_ms10(const npiq_pattern *p, uint32_t t, uint32_t bpm100);

/* TRACK t's LANE: the 16-step page that holds playhead ph (NPIQ_PLAYHEAD_NONE or past the length: page 0, no
 * cursor). Each step that is on gets a dot per instrument it plays (one off the KIT), at the DEVIATION the
 * sequencer applies without JITTER (npiq_seq_planned_dev); JITTER is a halo of its reach (JITTER % of half a step)
 * at lens10 (tenths of ms per UI_LANE_REACH px), at most 5 px; a RICOCHET step shows up to 4 bounces; probability
 * below 100 % (or a condition, or a fill step) gives a half dot, below 50 % a hollow one, 0 % a muted one. */
void live_lane(const npiq_pattern *p, uint32_t t, uint32_t ph, uint32_t bpm100, int lens10, ui_lane *out);

/* The same on a given 16-step page (STEPS mode: the page being edited); the cursor only if the playhead is on it. */
void live_lane_page(const npiq_pattern *p, uint32_t t, uint32_t ph, uint32_t page, uint32_t bpm100, int lens10,
                    ui_lane *out);

/* The STAGE as the app boots: focus KIT, LENS +-25 ms, the knob labels, stopped, every LANE from p with no cursor
 * (host/ui_render --demo draws the same, for the simulator's boot screen to be compared with). */
void live_stage_init(ui_stage *m, const npiq_pattern *p, uint32_t bpm100);

/* samples -> tenths of ms, half away from zero (Fs / 10 000 = 75 / 17 samples) */
int32_t live_ms10(int32_t samples);

#endif
