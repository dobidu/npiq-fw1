/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE's LANES from the pattern (app/npiq/live.c, plan 03-03 AC-5): hand-computed dots for the
 * demo beat, and a cross-check that a dot's DEVIATION is the one the sequencer applies. Host only. */
#include <stdint.h>
#include <string.h>

#include "t.h"
#include "../app/npiq/live.h"
#include "../core/seq/demo.h"
#include "../ui/draw.h"
#include "../ui/strings.h"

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

/* ---- plan 03-06: TIME page 1, and the STAGE with instrument JITTER and chance (AC-2, AC-3, AC-3b) ---- */

static ui_stage M;

static uint32_t inst_count(const ui_lane *l)
{
    return l->n;
}

static void test_time_kit(void)
{
    uint32_t k;
    static const uint8_t want_label[4] = { UI_S_KICK, UI_S_SNARE, UI_S_HATS, UI_S_REST };
    npiq_pattern_init(&P);
    P.trk[0].length = 32;
    for (k = 0; k < 32; k++) {
        P.trk[0].step[k].on = 1;
        P.trk[0].step[k].kit = 0xFFu;               /* all eight instruments on every step */
    }
    P.trk[0].jitter = 4;                            /* under the 5 px cap at +-25 ms: 4 % = 2 px, 8 % = 4 px */
    P.kit_jitter[NPIQ_KIT_CHAT] = 4;
    P.kit_drop[NPIQ_KIT_SNARE] = 40;                /* chance 60 */
    P.kit_drop[NPIQ_KIT_CLAP] = 100;                /* chance 0 */
    P.trk[0].step[3].prob = 50;
    memset(&M, 0, sizeof M);
    live_time(&P, 0, NPIQ_KIT_CHAT, 21, LIVE_NO_PAGE, 12000u, 250, &M);   /* playhead 21: page 1 */
    T_CHECK(M.screen == UI_SCREEN_TIME && M.focus == 0u && M.band_focus == 2u, "screen %u focus %u band_focus %u",
            M.screen, M.focus, M.band_focus);
    for (k = 0; k < 4; k++) {
        T_CHECK(M.band_label[k] == want_label[k] && M.band_track[k] == 0u && M.band_steps[k] == 16u,
                "band %u: label %u track %u steps %u", k, M.band_label[k], M.band_track[k], M.band_steps[k]);
        T_CHECK(M.lane[k].cursor == 6u, "band %u cursor %u (want 6: step 21 on page 1)", k, M.lane[k].cursor);
    }
    T_CHECK(inst_count(&M.lane[0]) == 16u && inst_count(&M.lane[1]) == 16u && inst_count(&M.lane[2]) == 32u
            && inst_count(&M.lane[3]) == 64u, "groups: %u %u %u %u dots (want 16 16 32 64)", M.lane[0].n,
            M.lane[1].n, M.lane[2].n, M.lane[3].n);
    /* halos from TRACK + instrument JITTER: the closed hat's (8 %) wider than the open hat's (4 %) */
    T_CHECK(M.lane[2].note[0].halo > M.lane[2].note[1].halo && M.lane[2].note[1].halo == M.lane[0].note[0].halo,
            "halos chat %u ohat %u kick %u", M.lane[2].note[0].halo, M.lane[2].note[1].halo, M.lane[0].note[0].halo);
    /* the dot state is the chance it sounds: snare 60 % half, step 3 at 50 % x 60 % = 30 % hollow, clap 0 % muted */
    T_CHECK(dot_at(&M.lane[1], 0, 0)->state == UI_DOT_HALF, "snare 60 %%: state %u", dot_at(&M.lane[1], 0, 0)->state);
    live_time(&P, 0, NPIQ_KIT_SNARE, 3, LIVE_NO_PAGE, 12000u, 250, &M);
    T_CHECK(M.band_focus == 1u, "snare focus: band %u", M.band_focus);
    T_CHECK(dot_at(&M.lane[1], 3, 0)->state == UI_DOT_HOLLOW, "50 %% x 60 %%: state %u",
            dot_at(&M.lane[1], 3, 0)->state);
    T_CHECK(dot_at(&M.lane[3], 0, 0)->state == UI_DOT_MUTE && dot_at(&M.lane[3], 0, 1)->state == UI_DOT_FULL,
            "clap 0 %% muted, low tom full: %u %u", dot_at(&M.lane[3], 0, 0)->state, dot_at(&M.lane[3], 0, 1)->state);
    /* in STEPS the bands show STEPS' page, not the playhead's; the cursor only where the playhead is */
    live_time(&P, 0, NPIQ_KIT_KICK, 3, 1u, 12000u, 250, &M);
    T_CHECK(M.lane[0].cursor == 0u && M.lane[0].n == 16u && M.band_focus == 0u, "STEPS page 1: cursor %u, %u dots",
            M.lane[0].cursor, M.lane[0].n);
    for (k = 0; k < NPIQ_KIT_INSTR; k++)
        T_CHECK(live_kit_group(k) == (k == 0 ? 0u : (k == 1 ? 1u : (k < 4 ? 2u : 3u))), "group of %u", k);
}

static void test_time_pages(void)
{
    uint32_t k;
    npiq_pattern_init(&P);
    P.trk[1].length = 20;
    for (k = 0; k < 20; k++)
        P.trk[1].step[k].on = 1;
    P.trk[1].drop = 25;                              /* chance 75: half dots */
    memset(&M, 0, sizeof M);
    live_time(&P, 1, 0, 17, LIVE_NO_PAGE, 12000u, 250, &M);
    T_CHECK(M.band_focus == 1u && M.focus == 1u, "FM: band_focus %u", M.band_focus);
    T_CHECK(M.band_num[0] == 1u && M.band_num[1] == 17u && M.band_num[2] == 33u && M.band_num[3] == 49u
            && M.band_label[0] == UI_KNOB_BLANK, "numbers %u %u %u %u", M.band_num[0], M.band_num[1], M.band_num[2],
            M.band_num[3]);
    T_CHECK(M.band_steps[0] == 16u && M.band_steps[1] == 4u && M.band_steps[2] == 0u && M.band_steps[3] == 0u,
            "steps %u %u %u %u", M.band_steps[0], M.band_steps[1], M.band_steps[2], M.band_steps[3]);
    T_CHECK(M.lane[0].n == 16u && M.lane[1].n == 4u && M.lane[2].n == 0u && M.lane[3].n == 0u,
            "dots %u %u %u %u", M.lane[0].n, M.lane[1].n, M.lane[2].n, M.lane[3].n);
    T_CHECK(M.lane[1].cursor == 2u && M.lane[0].cursor == 0u && M.lane[2].cursor == 0u, "cursor only on page 1");
    T_CHECK(M.lane[0].note[0].state == UI_DOT_HALF && M.band_track[3] == 1u, "TRACK chance 75: state %u",
            M.lane[0].note[0].state);
    live_time(&P, 1, 0, 0xFFu, LIVE_NO_PAGE, 12000u, 250, &M);   /* stopped: page 0 */
    T_CHECK(M.band_focus == 0u, "stopped: band_focus %u", M.band_focus);
    live_time(&P, 1, 0, 3, 3u, 12000u, 250, &M);     /* STEPS page 3, past the length: held to the last page */
    T_CHECK(M.band_focus == 1u && M.lane[0].cursor == 4u, "STEPS page held: band_focus %u cursor %u", M.band_focus,
            M.lane[0].cursor);
}

/* the STAGE at the defaults is what it was (the STAGE references prove the pixels); with an instrument's JITTER or
 * chance the KIT LANE's halo and state follow TIME's rule */
static void test_stage_truthful(void)
{
    static ui_lane A;
    uint32_t k;
    npiq_pattern_init(&P);
    for (k = 0; k < 16; k++) {
        P.trk[0].step[k].on = 1;
        P.trk[0].step[k].kit = 0x03u;
    }
    live_lane(&P, 0, 0xFFu, 12000u, 250, &A);
    T_CHECK(A.note[0].halo == 0u && A.note[0].state == UI_DOT_FULL && A.note[1].state == UI_DOT_FULL, "defaults");
    P.kit_jitter[1] = 60;
    P.kit_drop[1] = 70;                              /* snare chance 30: hollow */
    live_lane(&P, 0, 0xFFu, 12000u, 250, &A);
    T_CHECK(A.note[0].halo == 0u && A.note[1].halo > 0u, "halo kick %u snare %u", A.note[0].halo, A.note[1].halo);
    T_CHECK(A.note[0].state == UI_DOT_FULL && A.note[1].state == UI_DOT_HOLLOW, "states %u %u", A.note[0].state,
            A.note[1].state);
    memset(&M, 0, sizeof M);
    live_time(&P, 0, NPIQ_KIT_SNARE, 0xFFu, LIVE_NO_PAGE, 12000u, 250, &M);
    T_CHECK(M.lane[1].note[0].halo == A.note[1].halo && M.lane[1].note[0].state == A.note[1].state,
            "TIME and STAGE disagree on the snare");
}

int main(void)
{
    T_RUN(test_demo_kit);
    T_RUN(test_demo_others);
    T_RUN(test_page_and_states);
    T_RUN(test_dot_is_sound);
    T_RUN(test_time_kit);
    T_RUN(test_time_pages);
    T_RUN(test_stage_truthful);
    return T_EXIT();
}
