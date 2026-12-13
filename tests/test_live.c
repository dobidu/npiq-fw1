/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE's LANES from the pattern (app/npiq/live.c, plan 03-03 AC-5): hand-computed dots for the
 * demo beat, and a cross-check that a dot's DEVIATION is the one the sequencer applies. Host only. */
#include <stdint.h>
#include <string.h>

#include "t.h"
#include "../app/npiq/live.h"
#include "../core/seq/demo.h"
#include "../ui/draw.h"

static npiq_pattern P;
static uint32_t bpm;
static ui_lane L;

/* the k-th dot of the LANE on column `step` */
static const ui_note *dot_at(const ui_lane *l, uint32_t step, uint32_t k)
{
    uint32_t i;
    for (i = 0; i < l->n; i++)
        if (l->note[i].step == step && k-- == 0u)
            return &l->note[i];
    return NULL;
}

static uint32_t dots_on(const ui_lane *l, uint32_t step)
{
    uint32_t i, n = 0;
    for (i = 0; i < l->n; i++)
        n += l->note[i].step == step;
    return n;
}

static void test_demo_kit(void)
{
    const ui_note *d;
    bpm = npiq_pattern_demo_beat(&P);
    T_CHECK(bpm == 12400u, "demo tempo %u", bpm);
    T_CHECK(live_step_ms10(&P, 0, bpm) == 1210u, "1/16 at 124 BPM: %u tenths of ms, expected 1210 (120.97 ms)",
            live_step_ms10(&P, 0, bpm));
    live_lane(&P, NPIQ_TRACK_KIT, 0xFFu, bpm, 250, &L);
    /* 16 steps: kick + hat on 0, 8; kick + snare + hat on 4, 12; a hat alone on the other 12 = 4 + 6 + 12 */
    T_CHECK(L.n == 22u, "KIT dots %u, expected 22", L.n);
    T_CHECK(L.cursor == 0u, "stopped: cursor %u", L.cursor);
    T_CHECK(dots_on(&L, 4) == 3u && dots_on(&L, 0) == 2u && dots_on(&L, 1) == 1u, "per-step dots %u %u %u",
            dots_on(&L, 4), dots_on(&L, 0), dots_on(&L, 1));
    /* step 4: kick (DRAG 0), snare (+15 ms), hat (-8 ms), in instrument order */
    d = dot_at(&L, 4, 0);
    T_CHECK(d && d->dev10 == 0 && d->state == UI_DOT_FULL, "kick on 4: dev %d", d ? d->dev10 : -1);
    d = dot_at(&L, 4, 1);
    T_CHECK(d && d->dev10 == 150, "snare on 4: dev %d, expected 150", d ? d->dev10 : -1);
    d = dot_at(&L, 4, 2);
    T_CHECK(d && d->dev10 == -80, "hat on 4: dev %d, expected -80", d ? d->dev10 : -1);
    /* JITTER 20 % of half a step (2 668 samples at 124 BPM 1/16 -> 533 samples = 12.1 ms): 12.1 / 25 x 18 = 8.7
     * px, held at 5 (inside the column); at LENS 50: 4.4 -> 4 px */
    T_CHECK(d && d->halo == 5u, "halo at LENS 25: %u, expected 5", d ? d->halo : 0);
    live_lane(&P, NPIQ_TRACK_KIT, 0xFFu, bpm, 500, &L);
    d = dot_at(&L, 4, 2);
    T_CHECK(d && d->halo == 4u, "halo at LENS 50: %u, expected 4", d ? d->halo : 0);
    /* RICOCHET on step 0: every instrument of the step throws a ball; 4 drawn bounces at most */
    d = dot_at(&L, 0, 0);
    T_CHECK(d && d->rico == 4u, "kick RICOCHET on 0: %u", d ? d->rico : 0);
    T_CHECK(dot_at(&L, 4, 0) && dot_at(&L, 4, 0)->rico == 0u, "no RICOCHET on 4");
    /* probability 50 % on 6, a condition (2 of 4) on 14: half dots; everything else full */
    T_CHECK(dot_at(&L, 6, 0) && dot_at(&L, 6, 0)->state == UI_DOT_HALF, "step 6 (50 %%) not half");
    T_CHECK(dot_at(&L, 14, 0) && dot_at(&L, 14, 0)->state == UI_DOT_HALF, "step 14 (condition) not half");
    T_CHECK(dot_at(&L, 7, 0) && dot_at(&L, 7, 0)->state == UI_DOT_FULL, "step 7 not full");
}

static void test_demo_others(void)
{
    const ui_note *d;
    bpm = npiq_pattern_demo_beat(&P);
    /* FM: 5 steps, DRAG +12 ms; the page ends at the length */
    live_lane(&P, 1, 3, bpm, 250, &L);
    T_CHECK(L.n == 5u && L.cursor == 4u, "FM: %u dots, cursor %u (expected 5, 4)", L.n, L.cursor);
    T_CHECK(L.note[0].dev10 == 120 && L.note[0].halo == 0u, "FM DRAG: %d", L.note[0].dev10);
    /* CLOUD: 1/8T, 12 steps, every other one on; a time lock of +25 ms on step 4; JITTER 60 % */
    live_lane(&P, 2, 0xFFu, bpm, 250, &L);
    T_CHECK(L.n == 6u, "CLOUD dots %u", L.n);
    d = dot_at(&L, 4, 0);
    T_CHECK(d && d->dev10 == 250, "time lock on 4: %d, expected 250", d ? d->dev10 : -1);
    d = dot_at(&L, 2, 0);
    T_CHECK(d && d->dev10 == 0 && d->halo == 5u, "CLOUD step 2: dev %d halo %u", d ? d->dev10 : -1, d ? d->halo : 0);
    /* TAPE: 1/32, DRAG -6 ms; step 3 plays only with fill: half */
    live_lane(&P, 3, 0xFFu, bpm, 100, &L);
    T_CHECK(L.n == 7u && L.note[0].dev10 == -60, "TAPE: %u dots, dev %d", L.n, L.note[0].dev10);
    T_CHECK(dot_at(&L, 3, 0) && dot_at(&L, 3, 0)->state == UI_DOT_HALF, "fill step not half");
}

static void test_page_and_states(void)
{
    uint32_t k;
    npiq_pattern_init(&P);
    P.trk[1].length = 64;
    for (k = 0; k < 64; k++)
        P.trk[1].step[k].on = (uint8_t)(k % 3 == 0);
    P.trk[1].step[33].prob = 30;
    P.trk[1].step[36].prob = 0;
    P.trk[1].step[39].flags = NPIQ_STEP_RICOCHET;
    P.trk[1].rico.count = 2;
    live_lane(&P, 1, 37, 12000u, 250, &L);           /* playhead 37: page 2 (steps 32..47) */
    T_CHECK(L.cursor == 6u, "cursor %u, expected 6 (step 37 = column 5)", L.cursor);
    T_CHECK(L.n == 5u, "page 2 dots %u, expected 5 (33 36 39 42 45)", L.n);
    T_CHECK(dot_at(&L, 1, 0) && dot_at(&L, 1, 0)->state == UI_DOT_HOLLOW, "30 %% not hollow");
    T_CHECK(dot_at(&L, 4, 0) && dot_at(&L, 4, 0)->state == UI_DOT_MUTE, "0 %% not muted");
    T_CHECK(dot_at(&L, 7, 0) && dot_at(&L, 7, 0)->rico == 2u, "RICOCHET count 2 not drawn as 2");
    live_lane(&P, 1, 70, 12000u, 250, &L);           /* past the length: page 0, no cursor */
    T_CHECK(L.cursor == 0u && L.n == 6u, "bad playhead: cursor %u, %u dots", L.cursor, L.n);
    /* a KIT step with three instruments: three dots on one column, in instrument order */
    P.trk[0].step[5].on = 1;
    P.trk[0].step[5].kit = (1u << 1) | (1u << 3) | (1u << 6);
    P.kit_drag10[3] = 50;
    live_lane(&P, 0, 0xFFu, 12000u, 250, &L);
    T_CHECK(L.n == 3u && L.note[0].dev10 == 0 && L.note[1].dev10 == 50 && L.note[2].dev10 == 0,
            "3 instruments: %u dots, devs %d %d %d", L.n, L.note[0].dev10, L.note[1].dev10, L.note[2].dev10);
}

/* what the LANE draws is what the sequencer plays: every hit's DEVIATION (no JITTER) equals the dot's, in samples */
static void test_dot_is_sound(void)
{
    static npiq_seq s;
    static npiq_event ev[256];
    uint32_t done = 0, checked = 0, bad = 0, k;
    npiq_pattern_init(&P);
    for (k = 0; k < 16; k++) {
        P.trk[0].step[k].on = 1;
        P.trk[0].step[k].kit = (uint8_t)(1u | (k & 1u ? 1u << 1 : 1u << 2));
    }
    P.trk[0].drag10 = 70;
    P.kit_drag10[1] = 330;                           /* +40 ms on the snare: past half a 1/32 step, held */
    P.kit_drag10[2] = -125;
    P.trk[0].div = NPIQ_DIV_32;
    (void)npiq_pattern_lock_set(&P, 0, 3, NPIQ_LOCK_TIME, -90);
    (void)npiq_pattern_lock_set(&P, 0, 9, NPIQ_LOCK_TIME, 400);
    npiq_seq_init(&s, &P, 13700u);
    while (done < 44118u * 3u) {
        uint32_t ne = npiq_seq_block(&s, 256u, ev, 256u), i;
        for (i = 0; i < ne; i++) {
            if (ev[i].track != 0u || ev[i].bounce != 0u || done + ev[i].offset < 3000u)
                continue;                            /* (the first steps: a negative offset is held at 0) */
            checked++;
            if (ev[i].dev != npiq_seq_planned_dev(&P, 0, ev[i].inst, ev[i].step, 13700u))
                bad++;
        }
        done += 256u;
    }
    T_CHECK(checked > 100u && bad == 0u, "%u of %u hits off their planned DEVIATION", bad, checked);
    live_lane(&P, 0, 0xFFu, 13700u, 250, &L);
    T_CHECK(dot_at(&L, 1, 1) && dot_at(&L, 1, 1)->dev10 ==
            live_ms10(npiq_seq_planned_dev(&P, 0, 1, 1, 13700u)), "snare dot vs its DEVIATION");
    printf("     %u hits: each at the DEVIATION its dot shows (DRAG held at half a step, time locks)\n", checked);
}

int main(void)
{
    T_RUN(test_demo_kit);
    T_RUN(test_demo_others);
    T_RUN(test_page_and_states);
    T_RUN(test_dot_is_sound);
    return T_EXIT();
}
