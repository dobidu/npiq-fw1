/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE's LANES from the pattern (app/npiq/live.c, plan 03-03 AC-5): hand-computed dots for the
 * demo beat, and a cross-check that a dot's DEVIATION is the one the sequencer applies. Host only. */
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "t.h"
#include "../app/npiq/live.h"
#include "../core/engine.h"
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

/* ---- TIME page 2: the RICOCHET figure (plan 03-07 AC-2, AC-3) ------------------------------------------------ */

static uint32_t rnd_state = 12345u;
static uint32_t rnd(uint32_t n)
{
    rnd_state = rnd_state * 1664525u + 1013904223u;
    return (rnd_state >> 8) % n;
}

static int iabs(int v)
{
    return v < 0 ? -v : v;
}

/* One figure against the physics in float, written from docs/SEQ.md and not from live.c: the first gap 2 s / grav,
 * each next x r = round(256 bounce / 100) / 256 (the restitution as the
 * sequencer holds it), the ball at rest once a gap is under 88 samples (2 ms), reversed when inverted; landing
 * x at UI_FIG_X0 + cum_ms x (UI_FIG_X1 - UI_FIG_X0) / total_ms; arc k H (g_k / g_max)^2; a tick every T ms, T the
 * smallest that gives at most 10; bars the velocity left, 30 px = the hit's. Returns the number of landings that
 * share a column with the one before (drawn where they fall). */
static int check_figure(const npiq_rico *rs, int mark, const char *what)
{
    static const double ticks_set[] = { 10, 20, 50, 100, 200, 500, 1000, 2000, 5000 };
    const double fs = 24000000.0 / 544.0;
    double g[16], cum[17], gmax = 0, total;
    uint32_t n = 0, k, ti;
    int shared = 0;
    ui_stage m;
    const ui_rico *r = &m.rico;
    double gap = 2000.0 / rs->grav;
    memset(&m, 0, sizeof m);
    (void)npiq_pattern_rico_set(&P, NPIQ_TRACK_KIT, NPIQ_KIT_KICK, rs);
    live_rico(&P, NPIQ_TRACK_KIT, NPIQ_KIT_KICK, 0xFFu, LIVE_NO_PAGE, bpm, 250, mark, &m);
    while (n < rs->count && gap * fs / 1000.0 >= 88.0) {
        g[n++] = gap;
        gap *= (double)((256u * rs->bounce + 50u) / 100u) / 256.0;
    }
    /* the integer rule sits on the 2 ms edge with its own rounding: the float count may differ by one only there */
    if (r->n != n) {
        double edge = (r->n > n ? gap : g[n - 1u]) * fs / 1000.0;
        T_CHECK(iabs((int)r->n - (int)n) == 1 && edge > 87.0 && edge < 89.0, "%s: n %u, float %u (edge %.2f samples)",
                what, r->n, n, edge);
        if (r->n > n)
            g[n++] = gap;
        else
            n--;
    }
    if (rs->dir == NPIQ_RICO_INVERTED)
        for (k = 0; k < n / 2u; k++) {
            double t = g[k];
            g[k] = g[n - 1u - k];
            g[n - 1u - k] = t;
        }
    cum[0] = 0;
    for (k = 0; k < n; k++) {
        cum[k + 1u] = cum[k] + g[k];
        if (g[k] > gmax)
            gmax = g[k];
    }
    total = n ? cum[n] : 0.0;
    T_CHECK(m.page == 2u && m.screen == UI_SCREEN_TIME, "%s: page", what);
    T_CHECK(r->inv == (rs->dir == NPIQ_RICO_INVERTED) && r->rise == rs->rise, "%s: inv / rise", what);
    T_CHECK(r->track == UI_TRK_KIT && r->label == UI_S_KICK, "%s: voice", what);
    T_CHECK(iabs((int)r->total_ms - (int)(total + 0.5)) <= 1, "%s: total %u ms, physics %.1f", what, r->total_ms, total);
    T_CHECK(r->mark == (mark >= 0 && mark <= (int)n ? mark : -1), "%s: mark %d of %d", what, r->mark, mark);
    for (k = 0; k <= n && n; k++) {
        double x = UI_FIG_X0 + cum[k] * (UI_FIG_X1 - UI_FIG_X0) / total;
        T_CHECK(fabs(r->x[k] - x) <= 1.0, "%s: landing %u at %u, physics %.2f", what, k, r->x[k], x);
        if (k > 0u) {
            T_CHECK(r->x[k] >= r->x[k - 1u], "%s: landings out of order at %u", what, k);
            shared += r->x[k] == r->x[k - 1u];
        }
    }
    T_CHECK(n == 0u || (r->x[0] == UI_FIG_X0 && r->x[n] == UI_FIG_X1), "%s: the ball spans the ruler", what);
    for (k = 0; k < n; k++) {
        double h = UI_FIG_H * (g[k] / gmax) * (g[k] / gmax);
        T_CHECK(r->h[k] >= 1u && fabs(r->h[k] - (h < 1.0 ? 1.0 : h)) <= 1.0, "%s: arc %u %u px, physics %.2f", what, k,
                r->h[k], h);
    }
    for (ti = 0; ti + 1u < 9u && total / ticks_set[ti] >= 11.0; ti++)
        ;
    T_CHECK(r->tick_ms == ticks_set[ti] && r->ticks <= UI_FIG_TICKS, "%s: T %u ms (%u ticks), expected %.0f", what,
            r->tick_ms, r->ticks, ticks_set[ti]);
    T_CHECK(ti == 0u || total / ticks_set[ti - 1u] >= 11.0 - 1e-6, "%s: T not the smallest", what);
    /* the ticks inside the ball: floor(total / T); a tick on the end itself may fall either side of the played ball
     * (whole samples): within 0.05 of a multiple m, m - 1 or m */
    {
        double q = total / r->tick_ms, m_ = floor(q + 0.5);
        T_CHECK(n == 0u || r->ticks == (uint32_t)q
                || (fabs(q - m_) < 0.05 && (r->ticks == (uint32_t)m_ || r->ticks + 1u == (uint32_t)m_)),
                "%s: %u ticks in %.2f ms", what, r->ticks, total);
    }
    for (k = 0; k < r->ticks; k++) {
        double x = UI_FIG_X0 + (k + 1.0) * r->tick_ms * (UI_FIG_X1 - UI_FIG_X0) / total;
        T_CHECK(fabs(r->tick_x[k] - x) <= 1.0, "%s: tick %u at %u, %.2f", what, k, r->tick_x[k], x);
    }
    {
        /* the bars: the render's iteration (docs/SEQ.md: vel8 x keep16 >> 16 a bounce, from 127 << 8) */
        uint32_t vel8 = 127u << 8, keep = (uint32_t)(((100u - (rs->decay > 100u ? 100u : rs->decay)) * 65536u + 50u) / 100u);
        for (k = 0; k <= n; k++) {
            double want, f = UI_BAR_H * pow(keep / 65536.0, (double)k);
            if (k)
                vel8 = (vel8 * keep) >> 16;
            want = UI_BAR_H * (double)vel8 / (127.0 * 256.0);
            T_CHECK(r->bar[k] >= 1u && fabs(r->bar[k] - (want < 1.0 ? 1.0 : want)) <= 0.5 + 1e-9,
                    "%s: bar %u %u px, iteration %.2f", what, k, r->bar[k], want);
            T_CHECK(fabs(r->bar[k] - (f < 1.0 ? 1.0 : f)) <= 1.0 + 1e-9, "%s: bar %u %u px, (1 - decay)^k %.2f", what, k,
                    r->bar[k], f);
        }
    }
    return shared;
}

/* two LANES the same: the dots drawn (the notes past n are not drawn) */
static int lane_eq(const ui_lane *a, const ui_lane *b)
{
    return a->n == b->n && a->cursor == b->cursor && !memcmp(a->note, b->note, a->n * sizeof a->note[0]);
}

static void test_rico_figure(void)
{
    npiq_rico r;
    ui_stage m, m1;
    int i, shared;
    bpm = npiq_pattern_demo_beat(&P);

    /* the defaults: 8 bounces, the marker on 3 */
    r = (npiq_rico){ 10, 60, 8, 15, 0, NPIQ_RICO_NORMAL, 0 };
    check_figure(&r, 3, "defaults");
    /* the longest: grav 1, bounce 95, count 16 = 22.3 s, T 5 s */
    r = (npiq_rico){ 1, 95, 16, 0, 0, NPIQ_RICO_NORMAL, 0 };
    check_figure(&r, -1, "longest");
    memset(&m, 0, sizeof m);
    live_rico(&P, NPIQ_TRACK_KIT, NPIQ_KIT_KICK, 0xFFu, LIVE_NO_PAGE, bpm, 250, -1, &m);
    T_CHECK(m.rico.n == 16u && m.rico.total_ms >= 22270u && m.rico.total_ms <= 22285u && m.rico.tick_ms == 5000u
            && m.rico.ticks == 4u, "longest: %u bounces, %u ms, T %u x %u", m.rico.n, m.rico.total_ms, m.rico.tick_ms,
            m.rico.ticks);
    /* the shortest: grav 100, bounce 1 = one 20 ms gap (882 samples, 19.99 ms), then rest; T 10 ms, one tick inside */
    r = (npiq_rico){ 100, 1, 16, 50, 0, NPIQ_RICO_NORMAL, 0 };
    check_figure(&r, 1, "shortest");
    live_rico(&P, NPIQ_TRACK_KIT, NPIQ_KIT_KICK, 0xFFu, LIVE_NO_PAGE, bpm, 250, 5, &m);
    T_CHECK(m.rico.n == 1u && m.rico.total_ms == 20u && m.rico.tick_ms == 10u && m.rico.ticks == 1u
            && m.rico.mark == -1, "shortest: %u bounces, %u ms, T %u x %u, mark %d past the ball", m.rico.n,
            m.rico.total_ms, m.rico.tick_ms, m.rico.ticks, m.rico.mark);
    /* inverted, rise, a rest before count (grav 60, bounce 40: 33 ms, 13, 5.3, 2.1, then under 2 ms) */
    r = (npiq_rico){ 60, 40, 5, 25, 120, NPIQ_RICO_INVERTED, 0 };
    check_figure(&r, 2, "inverted");
    live_rico(&P, NPIQ_TRACK_KIT, NPIQ_KIT_KICK, 0xFFu, LIVE_NO_PAGE, bpm, 250, 2, &m);
    T_CHECK(m.rico.n == 4u && m.rico.inv && m.rico.rise == 120 && m.rico.h[3] == UI_FIG_H && m.rico.h[0] < m.rico.h[3],
            "inverted: n %u, arcs %u..%u", m.rico.n, m.rico.h[0], m.rico.h[3]);
    /* landings closer than a pixel are drawn where they fall, sharing a column, not spread */
    r = (npiq_rico){ 1, 30, 16, 15, 0, NPIQ_RICO_NORMAL, 0 };
    shared = check_figure(&r, -1, "crowded");
    T_CHECK(shared >= 1, "crowded: %d landings share a column", shared);
    /* 2 000 random settings */
    for (i = 0; i < 2000; i++) {
        r = (npiq_rico){ (uint8_t)(1u + rnd(100u)), (uint8_t)(1u + rnd(95u)), (uint8_t)(1u + rnd(16u)),
                         (uint8_t)rnd(101u), (int16_t)((int)rnd(2401u) - 1200), (uint8_t)rnd(2u), 0 };
        check_figure(&r, (int)rnd(19u) - 1, "random");
    }

    /* the other TRACKS: the TRACK's own ball, its colour and name */
    live_rico(&P, 2, 0, 0xFFu, LIVE_NO_PAGE, bpm, 250, -1, &m);
    T_CHECK(m.rico.track == UI_TRK_CLOUD && m.rico.label == UI_S_CLOUD && m.focus == 2u, "cloud's figure");

    /* band 3 = page 1's focus band, band_focus 2 (AC-3): the KIT with the snare (group 1), FM on page 2 */
    bpm = npiq_pattern_demo_beat(&P);
    memset(&m1, 0, sizeof m1);
    live_time(&P, NPIQ_TRACK_KIT, NPIQ_KIT_SNARE, 5, LIVE_NO_PAGE, bpm, 250, &m1);
    live_rico(&P, NPIQ_TRACK_KIT, NPIQ_KIT_SNARE, 5, LIVE_NO_PAGE, bpm, 250, -1, &m);
    T_CHECK(m1.page == 1u && m1.band_focus == 1u && m.band_focus == 2u, "KIT: page 1 focus %u, page 2 %u", m1.band_focus,
            m.band_focus);
    T_CHECK(lane_eq(&m.lane[2], &m1.lane[1]) && m.band_label[2] == m1.band_label[1]
            && m.band_steps[2] == m1.band_steps[1] && m.band_track[2] == m1.band_track[1], "KIT: band 3 = page 1 band 2");
    T_CHECK(m.rico.label == UI_S_SNARE, "KIT: the snare's ball");
    P.trk[1].length = 40;
    live_time(&P, 1, 0, 20, LIVE_NO_PAGE, bpm, 250, &m1);
    live_rico(&P, 1, 0, 20, LIVE_NO_PAGE, bpm, 250, -1, &m);
    T_CHECK(m1.band_focus == 1u && lane_eq(&m.lane[2], &m1.lane[1]) && m.band_num[2] == 17u,
            "FM: band 3 = page 1 band 2 (steps 17..32)");
    live_time(&P, 1, 0, 37, LIVE_NO_PAGE, bpm, 250, &m1);
    live_rico(&P, 1, 0, 37, LIVE_NO_PAGE, bpm, 250, -1, &m);
    T_CHECK(m1.band_focus == 2u && m.band_focus == 2u && lane_eq(&m.lane[2], &m1.lane[2]),
            "FM: page 3 in focus stays band 3");
    /* pixels: band 3 on page 2 = the focus band on page 1, every pixel (AC-3); bands 1, 2, 4 differ from page 1 */
    {
        static uint16_t px2[UI_BAND_PX], px1[UI_BAND_PX];
        ui_band b2, b1;
        int band;
        memset(&b2, 0, sizeof b2);
        memset(&b1, 0, sizeof b1);
        b2.px = px2;
        b1.px = px1;
        live_time(&P, NPIQ_TRACK_KIT, NPIQ_KIT_SNARE, 5, LIVE_NO_PAGE, bpm, 250, &m1);
        live_rico(&P, NPIQ_TRACK_KIT, NPIQ_KIT_SNARE, 5, LIVE_NO_PAGE, bpm, 250, 2, &m);
        m.lens = m1.lens = UI_LENS_25;
        ui_stage_band(&m, 3, &b2);
        ui_stage_band(&m1, 2, &b1);
        T_CHECK(!memcmp(px2, px1, sizeof px2), "KIT: band 3 on page 2 is not page 1's band 2, pixel for pixel");
        for (band = 1; band <= 4; band += band == 2 ? 2 : 1) {
            ui_stage_band(&m, band, &b2);
            ui_stage_band(&m1, band, &b1);
            T_CHECK(memcmp(px2, px1, sizeof px2) != 0, "page 2 band %d is page 1's", band);
        }
        /* a page-1 model with a figure in it still draws page 1 (page != 2) */
        m1.rico = m.rico;
        ui_stage_band(&m1, 1, &b1);
        live_time(&P, NPIQ_TRACK_KIT, NPIQ_KIT_SNARE, 5, LIVE_NO_PAGE, bpm, 250, &m);
        m.lens = UI_LENS_25;
        ui_stage_band(&m, 1, &b2);
        T_CHECK(!memcmp(px2, px1, sizeof px2), "page 1 draws the figure");
    }
    /* live_time after live_rico draws page 1 again */
    live_time(&P, 1, 0, 37, LIVE_NO_PAGE, bpm, 250, &m);
    T_CHECK(m.page == 1u, "live_time sets page 1");
}

/* SIGNAL (plan 05-05): the torn-safe window, the residual from the rings, the LENS hold, the echo time ruler */
static void test_signal_scope(void)
{
    static int16_t clean[NPIQ_SCOPE_LEN], worn[NPIQ_SCOPE_LEN], res[UI_SIG_COLS];
    uint32_t i, since = 0;
    int peak;
    T_CHECK(live_scope_keep(100u, 100u) && live_scope_keep(100u, 164u) && !live_scope_keep(100u, 165u) &&
                !live_scope_keep(100u, 400u),
            "keep: 0 and 64 entries written meanwhile, not 65 or 300");
    T_CHECK(live_scope_keep(0xFFFFFFF0u, 0x30u), "keep across the index's wrap");
    for (i = 0; i < NPIQ_SCOPE_LEN; i++) {
        clean[i] = (int16_t)(i * 100u);
        worn[i] = (int16_t)(i * 100u + (i & 1u ? 7 : -3));
    }
    worn[255] = 32767;
    clean[255] = -32768;
    peak = live_scope_snap(clean, worn, 256u + 256u, res);   /* the last 192 written: entries 64..255 */
    T_CHECK(res[0] == -3 && res[1] == 7 && res[UI_SIG_COLS - 1] == 32767 && peak == 32767,
            "snap: entries 64.. (%d %d %d, peak %d)", res[0], res[1], res[UI_SIG_COLS - 1], peak);
    peak = live_scope_snap(clean, worn, 200u, res);          /* wraps: entries 8..199 */
    T_CHECK(res[0] == -3 && res[UI_SIG_COLS - 1] == 7 && peak == 7, "snap wraps (%d %d %d)", res[0],
            res[UI_SIG_COLS - 1], peak);
    T_CHECK(live_scope_lens(UI_SLENS_6, 100, 500u, &since) == UI_SLENS_6 && since == 0u, "LENS stays");
    T_CHECK(live_scope_lens(UI_SLENS_6, 9000, 999u, &since) == UI_SLENS_6, "LENS holds a second");
    T_CHECK(live_scope_lens(UI_SLENS_6, 9000, 1000u, &since) == UI_SLENS_100 && since == 1000u, "LENS changes");
    T_CHECK(live_scope_lens(UI_SLENS_100, 10, 1500u, &since) == UI_SLENS_100, "LENS holds again");
    T_CHECK(live_scope_lens(UI_SLENS_100, 10, 2000u, &since) == UI_SLENS_6, "LENS back");
}

static void test_signal_echo_ruler(void)
{
    npiq_fx_signal f;
    uint32_t pos;
    memset(&f, 0, sizeof f);
    T_CHECK(LIVE_ECHO_POSITIONS == NPIQ_FX_SYNC_MAX + 256u, "positions");
    for (pos = 0; pos < LIVE_ECHO_POSITIONS; pos++) {
        live_echo_set(&f, pos);
        T_CHECK(live_echo_pos(&f) == pos, "round trip %u", pos);
    }
    live_echo_set(&f, NPIQ_FX_SYNC_MAX - 1u);
    T_CHECK(f.echo_sync == NPIQ_FX_SYNC_MAX, "the last note value");
    live_echo_set(&f, NPIQ_FX_SYNC_MAX);
    T_CHECK(f.echo_sync == 0u && f.echo_time == 0u, "the seam: ms from 0");
    live_echo_set(&f, 100000u);
    T_CHECK(f.echo_sync == 0u && f.echo_time == 255u, "the end holds");
    live_echo_set(&f, 0u);
    T_CHECK(f.echo_sync == 1u, "the first note value");
}

/* ---- the TAPE on the screens (plan 06-04, audit M5) ---- */

static int16_t tl[NPIQ_TAPE_LEN];
static npiq_tape TT;
static ui_tape TU;

static uint32_t lcg = 777u;
static int16_t rs(void)
{
    lcg = lcg * 1664525u + 1013904223u;
    return (int16_t)(lcg >> 16);
}

/* the reference: max |s| >> 7 over [b len / 256, (b + 1) len / 256), clamped to 255 */
static int ref_peak(uint32_t len, uint32_t b)
{
    uint32_t lo = (uint32_t)((uint64_t)b * len / 256u), hi = (uint32_t)((uint64_t)(b + 1u) * len / 256u), i;
    int m = 0;
    for (i = lo; i < hi; i++) {
        int a = tl[i] < 0 ? -tl[i] : tl[i];
        if (a > m)
            m = a;
    }
    m >>= 7;
    return m > 255 ? 255 : m;
}

static void test_tape_scan(void)
{
    static const uint32_t lens[4] = { NPIQ_TAPE_MIN_LEN, 1000u, 42695u, NPIQ_TAPE_LEN };
    live_tscan s;
    uint32_t k, i, b, cover;
    for (k = 0; k < 4u; k++) {
        uint32_t len = lens[k];
        memset(&TT, 0, sizeof TT);
        memset(&TU, 0, sizeof TU);
        memset(&s, 0, sizeof s);
        for (i = 0; i < NPIQ_TAPE_LEN; i++)
            tl[i] = (int16_t)(i < len ? rs() >> (i / 97u % 8u) : 30000);   /* past len: never read */
        tl[len - 1u] = -32768;                       /* the last sample: |s| = 32768 -> 255 */
        TT.line = tl;
        TT.len = len;
        TT.firsts = 1;
        for (cover = 0, b = 0; b < 256u; b++)        /* the buckets cover [0, len) once, no gap, no overlap */
            cover += (uint32_t)((uint64_t)(b + 1u) * len / 256u - (uint64_t)b * len / 256u);
        T_CHECK(cover == len, "len %u: the buckets cover %u", (unsigned)len, (unsigned)cover);
        for (i = 0; i < 8u; i++) {
            T_CHECK(s.next == (i * LIVE_TAPE_SCAN) % 256u, "len %u: call %u starts at %u", (unsigned)len, (unsigned)i,
                    (unsigned)s.next);
            (void)live_tape_scan(&TT, &TU, &s);
            for (b = (i + 1u) * LIVE_TAPE_SCAN; b < 256u; b++)   /* at most 32 a call: the rest still zero */
                T_CHECK(TU.peak[b] == 0u || ref_peak(len, b) == 0, "len %u: bucket %u early", (unsigned)len, (unsigned)b);
        }
        for (b = 0; b < 256u; b++)
            T_CHECK(TU.peak[b] == ref_peak(len, b), "len %u: bucket %u %u, reference %d", (unsigned)len, (unsigned)b,
                    TU.peak[b], ref_peak(len, b));
        T_CHECK(TU.peak[255] == 255u, "len %u: the last bucket holds -32768 as 255", (unsigned)len);
        T_CHECK(s.next == 0u, "len %u: 8 calls of 32 cover the 256 buckets once and end where they began (next %u)",
                (unsigned)len, (unsigned)s.next);
        T_CHECK(live_tape_scan(&TT, &TU, &s) == 0u, "len %u: a second pass changes nothing", (unsigned)len);
    }
    /* restarts: an erase, a new first pass, a changed len; and an empty TAPE keeps the table zero */
    {
        uint32_t n;
        TT.erase_ack++;
        (void)live_tape_scan(&TT, &TU, &s);
        for (n = 0, b = 0; b < 256u; b++)
            n += TU.peak[b] != 0u;
        T_CHECK(n <= LIVE_TAPE_SCAN && s.next == LIVE_TAPE_SCAN, "erase: restarted (%u buckets, next %u)", (unsigned)n,
                (unsigned)s.next);
        for (i = 0; i < 8u; i++)
            (void)live_tape_scan(&TT, &TU, &s);
        TT.firsts++;
        (void)live_tape_scan(&TT, &TU, &s);
        T_CHECK(s.next == LIVE_TAPE_SCAN && s.firsts == TT.firsts, "first pass: restarted");
        TT.len = 5000u;
        (void)live_tape_scan(&TT, &TU, &s);
        T_CHECK(s.len == 5000u && s.next == LIVE_TAPE_SCAN, "len change: restarted");
        TT.len = 0;
        T_CHECK(live_tape_scan(&TT, &TU, &s) == 1u, "emptied: changed");
        for (n = 0, b = 0; b < 256u; b++)
            n += TU.peak[b] != 0u;
        T_CHECK(n == 0 && s.next == 0 && live_tape_scan(&TT, &TU, &s) == 0u, "empty: zero, no work");
        TT.line = 0;
        TT.len = 1000u;
        T_CHECK(live_tape_scan(&TT, &TU, &s) == 0u, "off (no line): nothing");
    }
}

static void test_tape_fill(void)
{
    npiq_tape_cfg c;
    uint32_t r;
    memset(&TT, 0, sizeof TT);
    memset(&TU, 0, sizeof TU);
    memset(&c, 0, sizeof c);
    TT.line = tl;
    TT.len = 10000u;
    TT.rd.i = 25000u;                    /* past len: clamped to 0 */
    TT.w = 9999u;
    TT.rec = NPIQ_TAPE_DUB;
    TT.fl.i = 300u;
    TT.gws = 400u;
    TT.gn = 500u;
    c.speed = -75;
    c.rev = 1;
    c.dub = 120;                         /* past 100: shown 100 */
    c.input_off = 30;
    r = live_tape_fill(&TT, &c, 16u, &TU);
    T_CHECK(r == (LIVE_TAPE_MOVED | LIVE_TAPE_SET), "first fill: moved and set (%u)", (unsigned)r);
    T_CHECK(TU.rd == 0u && TU.w == 9999u && TU.writing == 1u, "rd clamped, w kept, writing");
    T_CHECK(TU.gon == 0u && TU.fl == 0u && TU.gws == 0u && TU.gn == 0u && TU.mode == 0u, "no gesture: zeros");
    T_CHECK(TU.speed == 25u && TU.rev == 1u && TU.dub == 100u && TU.input == 70u, "settings %u %u %u %u", TU.speed,
            TU.rev, TU.dub, TU.input);
    T_CHECK(live_tape_fill(&TT, &c, 16u, &TU) == 0u, "the same state: nothing changed");
    TT.w = 10000u;                       /* the write head standing at len (past the loop's end): drawn at 0 */
    r = live_tape_fill(&TT, &c, 16u, &TU);
    T_CHECK(r == LIVE_TAPE_MOVED && TU.w == 0u, "w at len: clamped to 0 (w %u)", (unsigned)TU.w);
    TT.w = 9999u;
    (void)live_tape_fill(&TT, &c, 16u, &TU);
    TT.gon = 1;
    TT.glitch_mode = 3u | 4u;
    TT.gn = 20000u;                      /* past len: clamped to len */
    r = live_tape_fill(&TT, &c, 16u, &TU);
    T_CHECK(r == LIVE_TAPE_MOVED && TU.gon && TU.mode == 7u && TU.fl == 300u && TU.gws == 400u && TU.gn == 10000u,
            "a gesture: window and flow (r %u, gn %u)", (unsigned)r, (unsigned)TU.gn);
    TT.rec = NPIQ_TAPE_WAIT;
    (void)live_tape_fill(&TT, &c, 0u, &TU);
    T_CHECK(TU.writing == 0u && TU.steps == 1u, "waiting: not writing; steps at least 1");
    (void)live_tape_fill(&TT, 0, 200u, &TU);
    T_CHECK(TU.speed == 100u && TU.rev == 0u && TU.dub == 0u && TU.input == 100u && TU.steps == NPIQ_STEPS_MAX,
            "no settings: 100 %%, fwd, dub 0, input 100; steps at most 64");
    /* the LANE's axis (decision A): step px of a position = pos x L x 12 / len, at L = 16, 32, 64 */
    T_CHECK(ui_tape_step_px(5000u, 10000u, 16) == 96 && ui_tape_step_px(5000u, 10000u, 32) == 192 &&
            ui_tape_step_px(9999u, 10000u, 64) == 767 && ui_tape_step_px(0u, 0u, 16) == 0, "step px");
    /* page 1 of L = 32 starts at px 192: a head at 3/4 of the loop is at step 24 (page 1, column 8 -> px 96 past it);
     * a head at 1/8 is on page 0 (no marker on page 1) */
    T_CHECK(ui_tape_step_px(7500u, 10000u, 32) - 192 == 96 && ui_tape_step_px(1250u, 10000u, 32) - 192 < 0, "pages");
    T_CHECK(ui_tape_speed_x(25) == UI_SPEED_X0 && ui_tape_speed_x(200) == UI_SPEED_X0 + 175 &&
            ui_tape_speed_x(10) == UI_SPEED_X0 && ui_tape_bar_x(-3) == UI_BAR_X0 && ui_tape_bar_x(100) == UI_BAR_X0 + 100,
            "rulers: 1 px a %%, clamped");
    /* audit M3: one turn = UI_REEL_TURN samples (half a turn a second at 100 %); at 200 % and a 100 ms redraw the
     * head moves 4 412 samples: 6 of 64 steps (34 degrees), under half a turn either way */
    T_CHECK(ui_tape_spoke(0u) == 0 && ui_tape_spoke(UI_REEL_TURN) == 0 && ui_tape_spoke((UI_REEL_TURN + 1u) / 2u) == 32,
            "spoke angle");
    T_CHECK(ui_tape_spoke(4412u) - ui_tape_spoke(0u) < 32, "200 %% at 100 ms: %d steps", ui_tape_spoke(4412u));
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
    T_RUN(test_rico_figure);
    T_RUN(test_signal_scope);
    T_RUN(test_signal_echo_ruler);
    T_RUN(test_tape_scan);
    T_RUN(test_tape_fill);
    return T_EXIT();
}
