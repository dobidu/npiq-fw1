/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE's LANES from the pattern (plan 03-03, docs/APP.md): what the UI draws is what the
 * sequencer plays. No platform call: tests/test_live.c runs it on the host, host/ui_render --demo draws it. */
#ifndef NPIQ_APP_LIVE_H
#define NPIQ_APP_LIVE_H

#include <stdint.h>
#include "../../core/seq/seq.h"
#include "../../core/pitch/tuning.h"
#include "../../core/seq/pattern.h"
#include "../../ui/stage.h"

/* One step of TRACK t at bpm100, in tenths of ms (rounded). */
uint16_t live_step_ms10(const npiq_pattern *p, uint32_t t, uint32_t bpm100);

/* TRACK t's LANE: the 16-step page that holds playhead ph (NPIQ_PLAYHEAD_NONE or past the length: page 0, no
 * cursor). Each step that is on gets a dot per instrument it plays (one off the KIT), at the DEVIATION the
 * sequencer applies without JITTER (npiq_seq_planned_dev); JITTER is a halo of its reach (min(100, TRACK +
 * instrument JITTER) % of half a step, 03-06) at lens10 (tenths of ms per UI_LANE_REACH px), at most 5 px; a
 * RICOCHET step shows up to 4 bounces. The dot's state is the chance it sounds: the step's probability x the
 * instrument's (off the KIT: the TRACK's) chance; below 100 % (or a condition, or a fill step) a half dot, below
 * 50 % a hollow one, 0 % a muted one. */
void live_lane(const npiq_pattern *p, uint32_t t, uint32_t ph, uint32_t bpm100, int lens10, ui_lane *out);

/* The same on a given 16-step page (STEPS mode: the page being edited); the cursor only if the playhead is on it. */
void live_lane_page(const npiq_pattern *p, uint32_t t, uint32_t ph, uint32_t page, uint32_t bpm100, int lens10,
                    ui_lane *out);

#define LIVE_NO_PAGE 0xFFFFFFFFu   /* live_time: not in STEPS (the bands follow the playhead) */

/* The TIME screen, page 1 (plan 03-06, docs/UI.md), for focus TRACK t and (on the KIT) focus instrument inst:
 * - KIT: band 1 kick, 2 snare, 3 hats (closed + open), 4 rest (clap, low tom, high tom, click), each the KIT's page
 *   holding the playhead (STEPS' page when steps_page is given) with only its group's dots; the focus band is the
 *   focus instrument's group; the cursor in every band.
 * - FM / CLOUD / TAPE: band k = page k (steps 16k+1..16k+16), labelled with its first step; a page past the length
 *   is empty and its ruler gone; the focus band is the playhead's page (STEPS' page when given), the cursor only on
 *   the playhead's.
 * Sets screen, the band_* fields, focus, step_ms10 and the four lanes; the knob and status fields are left alone. */
void live_time(const npiq_pattern *p, uint32_t t, uint32_t inst, uint32_t ph, uint32_t steps_page, uint32_t bpm100,
               int lens10, ui_stage *m);

/* The TIME screen, page 2 (plan 03-07, docs/UI.md): the focus voice's RICOCHET (the KIT's instrument inst, or TRACK
 * t) as a figure, from the sequencer's own rule (npiq_rico_gaps, npiq_rico_keep16): landing k at UI_FIG_X0 + its
 * time x the scale that fits the whole ball (UI_FIG_X0..UI_FIG_X1), arc k round(UI_FIG_H (g_k / g_max)^2) px (at
 * least 1), a ruler tick every T ms (T the smallest of 10, 20, 50, 100, 200, 500, 1000, 2000, 5000 with at most 10
 * ticks), the bars the velocity left (the render's keep16 iteration from 127). mark: the voice's last bounce (the
 * engine's rico_k; -1 or past the ball: none). Band 3 is page 1's focus band (band_focus = 2). Sets page = 2 and
 * everything live_time sets. */
void live_rico(const npiq_pattern *p, uint32_t t, uint32_t inst, uint32_t ph, uint32_t steps_page, uint32_t bpm100,
               int lens10, int mark, ui_stage *m);

/* The KIT instrument's TIME band (0 kick, 1 snare, 2 hats, 3 rest) */
uint32_t live_kit_group(uint32_t inst);

/* The STAGE as the app boots: focus KIT, LENS +-25 ms, the knob labels, stopped, every LANE from p with no cursor
 * (host/ui_render --demo draws the same, for the simulator's boot screen to be compared with). */
void live_stage_init(ui_stage *m, const npiq_pattern *p, uint32_t bpm100);

/* The PITCH screen (plan 04-07, docs/UI.md) of TRACK t, page 1 or 2, from:
 * - shown: the PITCH settings in force as the knobs show them: the TRACK's block when it owns the pitch, else the
 *   patch's values with own = 0 (live_pitch_patch), which marks the columns "patch";
 * - bank: the engine's TUNING bank (the user tables);
 * - word, drift: the render's pitch_word and pitch_drift for t (core/engine.h), one per voice.
 * Band 1 the TUNING's offsets per class (table and reference from shown), bands 2-4 each sounding voice at its class:
 * the whole DEVIATION, DRIFT alone, and the rest (whole - TUNING offset - DRIFT: glide + vibrato + rise). KIT and TAPE
 * (no pitch): empty. Sets screen, page, focus and the knob labels; the status fields are left alone. */
void live_pitch(const npiq_track_pitch *shown, const npiq_tuning_bank *bank, uint32_t t, const volatile uint32_t *word,
                const volatile int32_t *drift, uint32_t page, ui_stage *m);

/* The patch's pitch settings as a PITCH block (own = 0): the FM's patch in force fm for t = 1, the CLOUD's cl for
 * t = 2 (the sound block's own patch, else the factory patch requested: plan 04-08). What the knobs show, and what the
 * first knob turn copies (own = 1). */
void live_pitch_patch(uint32_t t, const npiq_fm_patch *fm, const npiq_cloud_patch *cl, npiq_track_pitch *out);

/* The SOUND screen (plan 04-08, docs/UI.md) of TRACK t, page 1 or 2, from the pattern's sound blocks fm and cl: the
 * block's patch when it owns its sound (own 1), else the factory patch chosen (fm_patch, cloud_patch), whose values
 * the knob columns show marked "patch". op is the FM's focus operator (0..3); sel: the SEL LAYER is held (the knob
 * columns show what SEL + KNOB edits). KIT and TAPE (no patch): empty; the TAPE's page 1 (no SEL) has its four
 * settings in the knob columns, from tp (plan 06-01: speed, direction, dub, input); its page 2 (no SEL) KNOB 1 the source,
 * bus or usb (usb != 0; plan 07-04). Sets screen, page, focus and the knob labels; the status fields are left alone. */
void live_sound(const npiq_fm_sound *fm, const npiq_cloud_sound *cl, const npiq_tape_cfg *tp, uint32_t usb,
                uint32_t fm_patch, uint32_t cloud_patch, uint32_t t, uint32_t page, uint32_t op, uint32_t sel,
                ui_stage *m);

/* A note's pitch (0..127, 69 = 440 Hz) in whole Hz, rounded: the CLOUD's cutoff as the knob shows it. */
uint32_t live_note_hz(uint32_t note);

/* An FM operator's frequency ratio in hundredths: coarse 0 = 0.5, n = n; + fine % (docs/FM.md). */
uint32_t live_ratio100(uint32_t coarse, uint32_t fine);

/* The SIGNAL screen (plan 05-05, docs/UI.md) of TRACK t, page 1 or 2, from its blocks as the knobs show them (ts the
 * TRACK's SIGNAL block, ms the master block, fx, pu): the knob columns and the values of band 4 (sel: the SEL LAYER is held: the knob columns show what SEL + KNOB edits). The residual, the
 * curve and the LENS are the app's (live_scope_snap, live_scope_lens); depth, attack, hold and release for page 2's
 * figure. Sets screen, page, focus and the knob labels; the status fields are left alone. */
void live_signal(const npiq_track_signal *ts, const npiq_master_signal *ms, const npiq_fx_signal *fx,
                 const npiq_pump_signal *pu, uint32_t t, uint32_t page, uint32_t sel, ui_stage *m);
/* The echo time ruler (one knob): positions 0..11 the 12 note values (echo_sync 1..12), then 12..267 the ms range
 * (echo_sync 0, echo_time 0..255). live_echo_pos gives a block's position, live_echo_set writes a position back. */
#define LIVE_ECHO_POSITIONS (NPIQ_FX_SYNC_MAX + 256u)
uint32_t live_echo_pos(const npiq_fx_signal *f);
void live_echo_set(npiq_fx_signal *f, uint32_t pos);
/* The scope's newest UI_SIG_COLS entries as of index n (the clean and worn rings of s, read as they are): worn - clean,
 * clamped to int16, oldest first. Returns the largest absolute value. */
int live_scope_snap(const volatile int16_t *clean, const volatile int16_t *worn, uint32_t n, int16_t *res);
/* A copy made between reading the index n0 and n1 is whole when the render wrote at most NPIQ_SCOPE_LEN - UI_SIG_COLS
 * entries meanwhile (the oldest slots, outside the window): 1 keep, 0 drop. */
int live_scope_keep(uint32_t n0, uint32_t n1);
/* The LENS for a window's peak, changed at most once a second: cur the LENS shown, *since the ms it was set (updated
 * when it changes), now the ms now. */
int live_scope_lens(int cur, int peak, uint32_t now, uint32_t *since);
/* samples -> tenths of ms, half away from zero (Fs / 10 000 = 75 / 17 samples) */
int32_t live_ms10(int32_t samples);

/* the TAPE on the screens (plan 06-04, docs/UI.md). live_tape_scan: LIVE_TAPE_SCAN buckets of ui_tape.peak a call
 * (the whole loop every UI_TAPE_BUCKETS / LIVE_TAPE_SCAN calls), read only through volatile; it restarts from zero
 * when len, firsts or erase_ack change, and keeps the table zero while the TAPE is empty or off. Returns 1 when a
 * bucket changed. live_tape_fill: the render's positions (each clamped to [0, len)), the gesture, the writing state
 * and the settings (c may be NULL: 100 %, forward, dub 0, input 100); returns LIVE_TAPE_MOVED and / or LIVE_TAPE_SET
 * when they changed. live_tape_steps: TRACK 4's length, the LANE's axis. */
#include "../../core/tape/tape.h"
#define LIVE_TAPE_SCAN  32u
#define LIVE_TAPE_MOVED 1u
#define LIVE_TAPE_SET   2u
typedef struct live_tscan {
    uint32_t next, len, firsts, erased;
} live_tscan;
uint32_t live_tape_scan(const npiq_tape *t, ui_tape *u, live_tscan *s);
uint32_t live_tape_fill(const npiq_tape *t, const npiq_tape_cfg *c, uint32_t steps, ui_tape *u);
uint32_t live_tape_steps(const npiq_pattern *p);

#endif
