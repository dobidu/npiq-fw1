/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - STEPS mode (app/npiq/steps.c, plan 03-04 AC-1..AC-4): step entry, the hold, the queue, per-step time
 * lock and chance, the key LEDs, and the proof on the sequencer's events and the engine's audio that a lock moves
 * that step alone. Host only. */
#include <stdint.h>
#include <string.h>

#include "t.h"
#include "../app/npiq/steps.h"
#include "../app/npiq/live.h"
#include "../core/npiq.h"
#include "../core/seq/demo.h"

static const uint8_t WK[16] = STEPS_WHITE_KEYS;
static const uint8_t BK[11] = STEPS_BLACK_KEYS;

static npiq_pattern P, Q, R;
static steps_state S;
static uint8_t focus;
static uint8_t len[NPIQ_TRACKS];
static uint32_t keys;
static int rec;

#define BPM 12000u

static void lens_from(const npiq_pattern *p)
{
    uint32_t t;
    for (t = 0; t < NPIQ_TRACKS; t++)
        len[t] = p->trk[t].length;
}

static void reset_empty(void)
{
    npiq_pattern_init(&P);
    steps_init(&S);
    focus = 0;
    keys = 0;
    rec = 0;
    lens_from(&P);
}

static void frame(void) { (void)steps_keys(&S, keys, rec, &focus, len); }
static void wdown(int i) { keys |= 1u << WK[i]; frame(); }
static void wup(int i) { keys &= ~(1u << WK[i]); frame(); }
static void wtap(int i) { wdown(i); wup(i); }
static void btap(int i) { keys |= 1u << BK[i]; frame(); keys &= ~(1u << BK[i]); frame(); }
static void apply(void) { (void)steps_apply(&S, &P, BPM); lens_from(&P); }

static int on(uint32_t t, uint32_t s, uint32_t inst) { return steps_step_on(&P, t, s, inst); }

static void test_boot(void)
{
    reset_empty();
    T_CHECK(S.mode == STEPS_MODE_STEPS && S.page == 0 && S.inst == 0 && S.type == STEPS_TYPE_MONO && S.held == -1,
            "boot: mode %u page %u inst %u type %u held %d", S.mode, S.page, S.inst, S.type, S.held);
    steps_toggle_mode(&S);
    T_CHECK(S.mode == STEPS_MODE_KEYS, "SEQ: KEYS");
    wtap(3);
    T_CHECK(S.count == 0, "KEYS: a white key queued %u edits", S.count);
    {
        uint32_t b, m, d;
        steps_leds(&S, &P, 0, NPIQ_PLAYHEAD_NONE, &b, &m, &d);
        T_CHECK(b == 0 && m == 0 && d == 0, "KEYS: every key LED off (%x %x %x)", b, m, d);
    }
    steps_toggle_mode(&S);
    T_CHECK(S.mode == STEPS_MODE_STEPS, "SEQ: back to STEPS");
}

static void test_toggle_kit(void)
{
    reset_empty();
    S.inst = 1;                                   /* snare */
    wtap(3);
    T_CHECK(S.count == 1, "one toggle queued at release, %u", S.count);
    T_CHECK(!on(0, 3, 1), "nothing written before steps_apply");
    apply();
    T_CHECK(P.trk[0].step[3].on && P.trk[0].step[3].kit == 2u, "snare on 3: on %u mask %x", P.trk[0].step[3].on,
            P.trk[0].step[3].kit);
    T_CHECK(P.trk[0].step[3].vel == 100 && P.trk[0].step[3].prob == 100, "fresh step: vel %u prob %u",
            P.trk[0].step[3].vel, P.trk[0].step[3].prob);
    S.inst = 0;
    wtap(3);
    apply();
    T_CHECK(P.trk[0].step[3].kit == 3u, "kick added: mask %x", P.trk[0].step[3].kit);
    S.inst = 1;
    wtap(3);
    apply();
    T_CHECK(P.trk[0].step[3].on && P.trk[0].step[3].kit == 1u, "snare off, kick stays: on %u mask %x",
            P.trk[0].step[3].on, P.trk[0].step[3].kit);
    S.inst = 0;
    wtap(3);
    apply();
    T_CHECK(!P.trk[0].step[3].on && P.trk[0].step[3].kit == 0u, "last instrument off: step off");
}

static void test_toggle_rico(void)
{
    reset_empty();
    btap(STEPS_B_RICO);
    T_CHECK(S.type == STEPS_TYPE_RICO, "the unlabelled key: RICOCHET");
    wtap(5);
    apply();
    T_CHECK(on(0, 5, 0) && (P.trk[0].step[5].flags & NPIQ_STEP_RICOCHET), "RICOCHET step entered");
    btap(STEPS_B_MONO);
    T_CHECK(S.type == STEPS_TYPE_MONO, "MONO");
    wtap(5);
    apply();
    T_CHECK(on(0, 5, 0) && !(P.trk[0].step[5].flags & NPIQ_STEP_RICOCHET), "MONO on RICOCHET: flag off, step on");
    wtap(5);
    apply();
    T_CHECK(!on(0, 5, 0), "MONO on a plain step: off");
    wtap(5);
    apply();
    btap(STEPS_B_RICO);
    wtap(5);
    apply();
    T_CHECK(on(0, 5, 0) && (P.trk[0].step[5].flags & NPIQ_STEP_RICOCHET), "RICOCHET on a plain step: flag on");
    wtap(5);
    apply();
    T_CHECK(!on(0, 5, 0), "RICOCHET on a RICOCHET step: off");
}

static void test_length_and_tracks(void)
{
    reset_empty();
    P.trk[0].length = 20;
    lens_from(&P);
    T_CHECK(steps_page(&S, 1, 20) && S.page == 1, "page 1 of a 20-step TRACK");
    T_CHECK(!steps_page(&S, 1, 20) && S.page == 1, "no page past the end");
    T_CHECK(!steps_page(&S, -5, 20) || S.page == 0, "page clamps at 0");
    T_CHECK(S.page == 0, "page %u", S.page);
    (void)steps_page(&S, 1, 20);
    wtap(4);                                      /* step 20 >= length */
    T_CHECK(S.count == 0 && S.held == -1, "a step past the length: ignored (count %u held %d)", S.count, S.held);
    wtap(3);                                      /* step 19 */
    apply();
    T_CHECK(on(0, 19, 0), "step 19 on page 1");
    /* a length cut leaves the page on the last one */
    P.trk[0].length = 10;
    steps_fit(&S, 10);
    T_CHECK(S.page == 0, "length cut: page %u", S.page);
    /* TRACKS 1-3: note 60, velocity 100 */
    btap(STEPS_B_OP3);
    T_CHECK(focus == 2, "OP3: focus %u", focus);
    P.trk[2].step[1].note = 33;
    wtap(1);
    apply();
    T_CHECK(P.trk[2].step[1].on && P.trk[2].step[1].note == 60 && P.trk[2].step[1].vel == 100,
            "CLOUD step: on %u note %u vel %u", P.trk[2].step[1].on, P.trk[2].step[1].note, P.trk[2].step[1].vel);
}

static void test_queue(void)
{
    int i;
    reset_empty();
    /* a publish PENDING: three presses on one step queue on, off, on: all taken, in order */
    wtap(2);
    wtap(2);
    wtap(2);
    T_CHECK(S.count == 3, "3 queued, %u", S.count);
    steps_preview(&S, &P, &Q, BPM);
    T_CHECK(steps_step_on(&Q, 0, 2, 0), "preview: on");
    apply();
    T_CHECK(on(0, 2, 0) && S.count == 0, "applied in order: on");
    /* 33 edits: the 33rd is refused and counted; nothing queued is overwritten */
    for (i = 0; i < 33; i++)
        wtap(i & 15);
    T_CHECK(S.count == 32 && S.refused == 1, "queue %u refused %u", S.count, S.refused);
    T_CHECK(S.q[(S.head + 31u) % STEPS_QUEUE].step == 15, "the 32nd is step 15, %u",
            S.q[(S.head + 31u) % STEPS_QUEUE].step);
    T_CHECK(steps_apply(&S, &P, BPM) == 32u, "32 applied");
}

static void test_hold(void)
{
    reset_empty();
    wtap(6);
    apply();
    /* hold + turn + release: no toggle */
    wdown(6);
    T_CHECK(S.held == 6, "held %d", S.held);
    T_CHECK(steps_turn(&S, &P, STEPS_KNOB_LOCK, 3) == 1, "lock queued");
    wup(6);
    apply();
    T_CHECK(on(0, 6, 0), "step stays on after a lock gesture");
    T_CHECK(steps_lock10(&P, 0, 6) == 30, "lock 3 ms: %d", (int)steps_lock10(&P, 0, 6));
    /* a turn of zero net detents still cancels the toggle */
    wdown(6);
    (void)steps_turn(&S, &P, STEPS_KNOB_LOCK, 1);
    (void)steps_turn(&S, &P, STEPS_KNOB_LOCK, -1);
    wup(6);
    apply();
    T_CHECK(on(0, 6, 0) && steps_lock10(&P, 0, 6) == 30, "zero net: on %d lock %d", on(0, 6, 0),
            (int)steps_lock10(&P, 0, 6));
    /* a second key while one is held: ignored */
    wdown(6);
    wdown(7);
    wup(7);
    T_CHECK(S.count == 0 && S.held == 6, "second key: count %u held %d", S.count, S.held);
    wup(6);
    apply();
    T_CHECK(!on(0, 6, 0) && !on(0, 7, 0), "first key toggled (off), second not");
    T_CHECK(steps_lock10(&P, 0, 6) == STEPS_LOCK_NONE && P.trk[0].nlocks == 0, "step off: its lock gone (%d, %u)",
            (int)steps_lock10(&P, 0, 6), P.trk[0].nlocks);
    /* the hold ends with no toggle on a focus, page, mode or instrument change */
    wdown(1);
    btap(STEPS_B_OP2);
    wup(1);
    T_CHECK(S.count == 0 && S.held == -1, "focus change ends the hold");
    btap(STEPS_B_OP1);
    P.trk[0].length = 32;
    lens_from(&P);
    wdown(1);
    (void)steps_page(&S, 1, 32);
    wup(1);
    T_CHECK(S.count == 0, "page change ends the hold");
    wdown(1);
    steps_toggle_mode(&S);
    steps_toggle_mode(&S);
    wup(1);
    T_CHECK(S.count == 0, "mode change ends the hold");
    wdown(1);
    steps_inst(&S, 1);
    wup(1);
    T_CHECK(S.count == 0 && S.inst == 1, "instrument change ends the hold");
    /* edges in one frame: releases first, then presses */
    steps_inst(&S, -1);
    wdown(2);
    keys &= ~(1u << WK[2]);
    keys |= 1u << WK[5];
    frame();
    T_CHECK(S.count == 1 && S.q[S.head].step == 16 + 2 && S.held == 5, "one frame: toggle of 2 queued (%u), 5 held (%d)",
            S.count, S.held);
    wup(5);
    apply();
    /* holding an off step: the knobs keep their STAGE meaning, the toggle is still cancelled */
    wdown(9);
    T_CHECK(steps_turn(&S, &P, STEPS_KNOB_LOCK, 4) == 0, "off step: the turn is not a lock");
    T_CHECK(!steps_held_on(&S, &P), "off step: not held-on");
    wup(9);
    T_CHECK(S.count == 0, "off step + turn: no toggle");
}

/* the stored lock v (TRACK 1, step 0) lands DRAG + lock on `edge` samples, and one tenth of ms less does not: the
 * knob's reach is exactly the sequencer's, no dead travel */
static int reach_exact(uint32_t bpm, int32_t edge)
{
    int32_t v = steps_lock10(&P, 1, 0), d;
    int ok = npiq_seq_planned_dev(&P, 1, 0, 0, bpm) == edge;
    T_CHECK(npiq_pattern_lock_set(&P, 1, 0, NPIQ_LOCK_TIME, v - (v > 0 ? 1 : -1)) == 0, "lock set");
    d = npiq_seq_planned_dev(&P, 1, 0, 0, bpm);
    ok &= d != edge;
    T_CHECK(npiq_pattern_lock_set(&P, 1, 0, NPIQ_LOCK_TIME, v) == 0, "lock set");
    return ok;
}

static void test_lock_reach(void)
{
    static const uint32_t divs[2] = { NPIQ_DIV_32, NPIQ_DIV_4 }, bpms[2] = { 6000u, 20000u };
    uint32_t a, b;
    for (a = 0; a < 2; a++)
        for (b = 0; b < 2; b++) {
            int32_t half = (int32_t)npiq_seq_half_step(divs[a], bpms[b]);
            reset_empty();
            P.trk[1].div = (uint8_t)divs[a];
            P.trk[1].drag10 = 0;
            P.trk[1].step[0].on = 1;
            focus = 1;
            wdown(0);
            (void)steps_turn(&S, &P, STEPS_KNOB_LOCK, 3000);
            wup(0);
            (void)steps_apply(&S, &P, bpms[b]);
            T_CHECK(reach_exact(bpms[b], half), "div %u bpm %u: lock %d does not reach half a step (%d) exactly",
                    divs[a], bpms[b], (int)steps_lock10(&P, 1, 0), (int)half);
            /* DRAG +5 ms: DRAG + lock still reaches half a step exactly (the knob stops 5 ms earlier) */
            P.trk[1].drag10 = 50;
            wdown(0);
            (void)steps_turn(&S, &P, STEPS_KNOB_LOCK, 1);
            wup(0);
            (void)steps_apply(&S, &P, bpms[b]);
            T_CHECK(reach_exact(bpms[b], half), "DRAG +5 ms: lock %d", (int)steps_lock10(&P, 1, 0));
            T_CHECK(steps_lock10(&P, 1, 0) < live_ms10(half) - 40, "DRAG +5 ms: the reach is ~5 ms less (%d)",
                    (int)steps_lock10(&P, 1, 0));
            /* the other side */
            wdown(0);
            (void)steps_turn(&S, &P, STEPS_KNOB_LOCK, -6000);
            wup(0);
            (void)steps_apply(&S, &P, bpms[b]);
            T_CHECK(reach_exact(bpms[b], -half), "the other side: lock %d", (int)steps_lock10(&P, 1, 0));
        }
    /* the KIT: the focus instrument's DRAG counts */
    reset_empty();
    P.kit_drag10[1] = 150;
    P.trk[0].step[4].on = 1;
    P.trk[0].step[4].kit = 2;
    S.inst = 1;
    wdown(4);
    (void)steps_turn(&S, &P, STEPS_KNOB_LOCK, 5000);
    wup(4);
    apply();
    T_CHECK(npiq_seq_planned_dev(&P, 0, 1, 4, BPM) == (int32_t)npiq_seq_half_step(NPIQ_DIV_16, BPM) &&
            steps_lock10(&P, 0, 4) < live_ms10((int32_t)npiq_seq_half_step(NPIQ_DIV_16, BPM)) - 140,
            "KIT snare (DRAG +15 ms): lock %d reaches half a step", (int)steps_lock10(&P, 0, 4));
    /* and the low end */
    wdown(4);
    (void)steps_turn(&S, &P, STEPS_KNOB_LOCK, -5000);
    (void)steps_turn(&S, &P, STEPS_KNOB_LOCK, 0);
    wup(4);
    apply();
    T_CHECK(npiq_seq_planned_dev(&P, 0, 1, 4, BPM) == -(int32_t)npiq_seq_half_step(NPIQ_DIV_16, BPM),
            "low end: lock %d", (int)steps_lock10(&P, 0, 4));
    /* back to 0: the lock goes (a lock of 0 holds no slot) */
    P.trk[1].step[0].on = 1;
    focus = 1;
    wdown(0);
    (void)steps_turn(&S, &P, STEPS_KNOB_LOCK, 3);
    wup(0);
    apply();
    T_CHECK(steps_lock10(&P, 1, 0) == 30, "3 ms");
    wdown(0);
    (void)steps_turn(&S, &P, STEPS_KNOB_LOCK, -3);
    wup(0);
    apply();
    T_CHECK(steps_lock10(&P, 1, 0) == STEPS_LOCK_NONE && P.trk[1].nlocks == 0, "back to 0: no lock (%u)",
            P.trk[1].nlocks);
}

static void test_effective(void)
{
    int32_t half16, half32;
    reset_empty();
    P.trk[1].step[2].on = 1;
    focus = 1;
    wdown(2);
    (void)steps_turn(&S, &P, STEPS_KNOB_LOCK, 40);
    wup(2);
    apply();
    half16 = live_ms10((int32_t)npiq_seq_half_step(NPIQ_DIV_16, BPM));
    T_CHECK(steps_lock10(&P, 1, 2) == 400 && 400 < half16, "lock 40 ms at 1/16 (half %d)", (int)half16);
    T_CHECK(steps_effective_lock10(&P, 1, 0, 2, BPM) == 400, "effective %d", (int)steps_effective_lock10(&P, 1, 0, 2, BPM));
    P.trk[1].div = NPIQ_DIV_32;                   /* half a step now ~31 ms: the stored lock stays, the effective one is held */
    half32 = live_ms10((int32_t)npiq_seq_half_step(NPIQ_DIV_32, BPM));
    T_CHECK(steps_lock10(&P, 1, 2) == 400, "stored lock kept");
    T_CHECK(steps_effective_lock10(&P, 1, 0, 2, BPM) == half32, "effective %d, expected %d",
            (int)steps_effective_lock10(&P, 1, 0, 2, BPM), (int)half32);
    T_CHECK(npiq_seq_planned_dev(&P, 1, 0, 2, BPM) == (int32_t)npiq_seq_half_step(NPIQ_DIV_32, BPM),
            "the sequencer holds it at half a step");
    /* a turn starts from the effective value: one detent down from the reach */
    wdown(2);
    (void)steps_turn(&S, &P, STEPS_KNOB_LOCK, -1);
    wup(2);
    apply();
    T_CHECK(steps_lock10(&P, 1, 2) < half32 && steps_lock10(&P, 1, 2) >= half32 - 11, "from the effective value: %d",
            (int)steps_lock10(&P, 1, 2));
    T_CHECK(steps_effective_lock10(&P, 1, 0, 3, BPM) == 0, "no lock: 0");
}

static void test_lock_full_clear_chance(void)
{
    uint32_t i;
    reset_empty();
    P.trk[1].length = 20;
    lens_from(&P);
    for (i = 0; i < 17; i++)
        P.trk[1].step[i].on = 1;
    for (i = 0; i < 16; i++)
        T_CHECK(npiq_pattern_lock_set(&P, 1, i, NPIQ_LOCK_TIME, 10 + (int32_t)i) == 0, "lock %u", i);
    Q = P;
    focus = 1;
    (void)steps_page(&S, 1, 20);
    wdown(0);                                     /* step 16 */
    (void)steps_turn(&S, &P, STEPS_KNOB_LOCK, 5);
    wup(0);
    apply();
    T_CHECK(S.full == 1, "17th lock refused: full %u", S.full);
    T_CHECK(!memcmp(&P, &Q, sizeof P), "nothing overwritten");
    /* REC held + key: the time lock goes, the step and a velocity lock stay */
    (void)steps_page(&S, -1, 20);
    T_CHECK(npiq_pattern_lock_set(&P, 1, 3, NPIQ_LOCK_VEL, 90) == -1, "locks full");
    npiq_pattern_lock_clear(&P, 1, 15, NPIQ_LOCK_TIME);
    T_CHECK(npiq_pattern_lock_set(&P, 1, 3, NPIQ_LOCK_VEL, 90) == 0, "a velocity lock");
    rec = 1;
    wtap(3);
    rec = 0;
    T_CHECK(S.held == -1, "REC + key: no hold");
    apply();
    T_CHECK(P.trk[1].step[3].on && steps_lock10(&P, 1, 3) == STEPS_LOCK_NONE, "REC + key: step on, no time lock");
    {
        int vel = 0;
        for (i = 0; i < P.trk[1].nlocks; i++)
            vel |= P.trk[1].lock[i].step == 3 && P.trk[1].lock[i].param == NPIQ_LOCK_VEL;
        T_CHECK(vel, "the velocity lock stays");
    }
    /* chance 0..100, 1 % a detent */
    wdown(3);
    (void)steps_turn(&S, &P, STEPS_KNOB_CHANCE, -50);
    wup(3);
    apply();
    T_CHECK(P.trk[1].step[3].prob == 50 && P.trk[1].step[3].on, "chance 50: %u", P.trk[1].step[3].prob);
    wdown(3);
    (void)steps_turn(&S, &P, STEPS_KNOB_CHANCE, -80);
    wup(3);
    apply();
    T_CHECK(P.trk[1].step[3].prob == 0, "chance 0: %u", P.trk[1].step[3].prob);
    wdown(3);
    (void)steps_turn(&S, &P, STEPS_KNOB_CHANCE, 300);
    wup(3);
    apply();
    T_CHECK(P.trk[1].step[3].prob == 100, "chance 100: %u", P.trk[1].step[3].prob);
}

static uint32_t wmask(uint32_t k) { return steps_white_mask(k); }

static void test_leds(void)
{
    uint32_t b, m, d;
    reset_empty();
    P.trk[0].step[0].on = 1;                      /* a kick on a guide step: mid, not dim */
    P.trk[0].step[0].kit = 1;
    P.trk[0].step[2].on = 1;                      /* a snare: not the focus instrument's */
    P.trk[0].step[2].kit = 2;
    P.trk[0].step[6].on = 1;
    P.trk[0].step[6].kit = 1;
    steps_leds(&S, &P, 0, NPIQ_PLAYHEAD_NONE, &b, &m, &d);
    T_CHECK(wmask(b) == 0 && wmask(m) == 0x0041u && wmask(d) == 0x1110u, "stopped: bright %x mid %x dim %x", wmask(b),
            wmask(m), wmask(d));
    T_CHECK((b >> BK[STEPS_B_OP1] & 1u) && (d >> BK[STEPS_B_OP2] & 1u) && (d >> BK[STEPS_B_OP4] & 1u) &&
            (b >> BK[STEPS_B_MONO] & 1u) && (d >> BK[STEPS_B_RICO] & 1u), "black: OP1 bright, OP2-4 dim, MONO bright");
    T_CHECK(!((b | m | d) >> BK[STEPS_B_OP5] & 1u) && !((b | m | d) >> BK[STEPS_B_POLY] & 1u) &&
            !((b | m | d) >> BK[STEPS_B_PIT] & 1u), "OP5, PIT, POLY off");
    /* the cursor on a step that is on: bright wins; on a guide: bright */
    steps_leds(&S, &P, 0, 6, &b, &m, &d);
    T_CHECK(wmask(b) == 0x0040u && wmask(m) == 0x0001u, "cursor on 6: bright %x mid %x", wmask(b), wmask(m));
    steps_leds(&S, &P, 0, 4, &b, &m, &d);
    T_CHECK(wmask(b) == 0x0010u && wmask(d) == 0x1100u, "cursor on guide 4: bright %x dim %x", wmask(b), wmask(d));
    /* the KIT's focus instrument: the snare */
    S.inst = 1;
    steps_leds(&S, &P, 0, NPIQ_PLAYHEAD_NONE, &b, &m, &d);
    T_CHECK(wmask(m) == 0x0004u && wmask(d) == 0x1111u, "snare: mid %x dim %x", wmask(m), wmask(d));
    /* length 20, page 1: keys 4..15 off; the cursor off this page */
    S.inst = 0;
    P.trk[0].length = 20;
    S.page = 1;
    P.trk[0].step[17].on = 1;
    P.trk[0].step[17].kit = 1;
    steps_leds(&S, &P, 0, 6, &b, &m, &d);
    T_CHECK(wmask(b) == 0 && wmask(m) == 0x0002u && wmask(d) == 0x0001u, "page 1 of 20: bright %x mid %x dim %x",
            wmask(b), wmask(m), wmask(d));
    steps_leds(&S, &P, 0, 19, &b, &m, &d);
    T_CHECK(wmask(b) == 0x0008u, "cursor on 19: %x", wmask(b));
    /* RICOCHET entry type; focus FM */
    S.type = STEPS_TYPE_RICO;
    S.page = 0;
    steps_leds(&S, &P, 1, NPIQ_PLAYHEAD_NONE, &b, &m, &d);
    T_CHECK((b >> BK[STEPS_B_RICO] & 1u) && (d >> BK[STEPS_B_MONO] & 1u) && (b >> BK[STEPS_B_OP2] & 1u) &&
            (d >> BK[STEPS_B_OP1] & 1u), "RICO bright, MONO dim, OP2 bright");
    T_CHECK(wmask(m) == 0 && wmask(d) == 0x1111u, "FM empty: mid %x dim %x", wmask(m), wmask(d));
}

/* the preview is what steps_apply will write: random edit sequences, fixed seed */
static uint32_t rng = 0x5EEDu;
static uint32_t rnd(uint32_t n)
{
    rng = rng * 1664525u + 1013904223u;
    return (rng >> 8) % n;
}

static void test_preview_property(void)
{
    int seq, bad = 0;
    for (seq = 0; seq < 1000; seq++) {
        int k, ops = 1 + (int)rnd(40);
        bad += 0;
        (void)npiq_pattern_demo_beat(&P);
        steps_init(&S);
        focus = (uint8_t)rnd(4);
        keys = 0;
        rec = 0;
        lens_from(&P);
        for (k = 0; k < ops; k++) {
            uint32_t a = rnd(12);
            if (a < 4)
                wtap((int)rnd(16));
            else if (a < 6) {
                int i = (int)rnd(16);
                wdown(i);
                (void)steps_turn(&S, &P, rnd(2) ? STEPS_KNOB_LOCK : STEPS_KNOB_CHANCE, (int)rnd(81) - 40);
                wup(i);
            } else if (a < 7) {
                rec = 1;
                wtap((int)rnd(16));
                rec = 0;
            } else if (a < 8)
                btap(rnd(2) ? STEPS_B_MONO : STEPS_B_RICO);
            else if (a < 9)
                steps_inst(&S, (int)rnd(3) - 1);
            else if (a < 10)
                (void)steps_page(&S, rnd(2) ? 1 : -1, len[focus]);
            else {                      /* 03-05: a recorded note, sometimes for a TRACK that changed since */
                uint32_t t = rnd(4), h = npiq_seq_half_step(P.trk[t].div, BPM);
                (void)steps_record(&S, t, rnd(len[t] + 2u), rnd(8), 40u + rnd(40), rnd(8) ? len[t] : len[t] + 1u,
                                   P.trk[t].div, (int32_t)rnd(2u * h + 1u) - (int32_t)h, (int32_t)h);
            }
        }
        steps_preview(&S, &P, &Q, BPM);
        R = P;
        (void)steps_apply(&S, &R, BPM);
        if (memcmp(&Q, &R, sizeof Q))
            bad++;
    }
    T_CHECK(bad == 0, "%d of 1000 random sequences (with RECORD): preview != apply", bad);
}

/* ------------------------------------------------------------- audio proof --- */
typedef struct { uint32_t at; int32_t dev; uint8_t track, inst, step, bounce; } hit;
#define HITS_MAX 2048
static hit HA[HITS_MAX], HB[HITS_MAX];

static uint32_t hits_of(const npiq_pattern *p, uint32_t bpm, uint32_t seconds, hit *h)
{
    static npiq_seq sq;
    npiq_event ev[64];
    uint32_t n = 0, base = 0, blocks = seconds * 44118u / 256u, b, i;
    npiq_seq_init(&sq, p, bpm);
    for (b = 0; b < blocks; b++, base += 256u) {
        uint32_t k = npiq_seq_block(&sq, 256u, ev, 64u);
        for (i = 0; i < k && n < HITS_MAX; i++, n++) {
            h[n].at = base + ev[i].offset;
            h[n].dev = ev[i].dev;
            h[n].track = ev[i].track;
            h[n].inst = ev[i].inst;
            h[n].step = ev[i].step;
            h[n].bounce = ev[i].bounce;
        }
    }
    return n;
}

static npiq_engine E0, E1, E2;
static int32_t A0[2 * 256], A1[2 * 256], A2[2 * 256];

static void test_audio_proof(void)
{
    uint32_t bpm = npiq_pattern_demo_beat(&P), na, nb, i, j, moved = 0, same = 0, wrong = 0;
    int32_t lock_s, half = (int32_t)npiq_seq_half_step(NPIQ_DIV_16, bpm);
    npiq_pattern *w;
    P.trk[0].jitter = 0;                          /* DRAG + lock alone: no JITTER on top */
    /* the engine fed by the handover: hold the snare's step 4, SELECT +15, release */
    npiq_init_instrument(&E0, 0x6B697431u, bpm, &P);
    npiq_init_instrument(&E1, 0x6B697431u, bpm, &P);
    npiq_transport(&E0, 1u);
    npiq_transport(&E1, 1u);
    npiq_render(&E0, A0, 256u, 4096u);
    npiq_render(&E1, A1, 256u, 4096u);
    steps_init(&S);
    focus = 0;
    keys = 0;
    rec = 0;
    lens_from(&P);
    S.inst = 1;
    wdown(4);
    T_CHECK(steps_turn(&S, npiq_edit_view(&E1), STEPS_KNOB_LOCK, 15) == 1, "lock queued");
    wup(4);
    w = npiq_edit_begin(&E1);
    T_CHECK(w != NULL, "editable");
    if (!w)
        return;
    (void)steps_apply(&S, w, bpm);
    T_CHECK(npiq_edit_publish(&E1) == 0, "published");
    Q = *w;
    T_CHECK(steps_lock10(&Q, 0, 4) == 150, "snare step locked +15 ms: %d", (int)steps_lock10(&Q, 0, 4));
    /* E2: the locked pattern from the start; E1 must sound like it, E0 not */
    npiq_init_instrument(&E2, 0x6B697431u, bpm, &Q);
    npiq_transport(&E2, 1u);
    npiq_render(&E2, A2, 256u, 4096u);
    {
        uint32_t b, diff12 = 0, diff10 = 0;
        for (b = 1; b < 4u * 44118u / 256u; b++) {
            npiq_render(&E0, A0, 256u, 4096u);
            npiq_render(&E1, A1, 256u, 4096u);
            npiq_render(&E2, A2, 256u, 4096u);
            diff12 += memcmp(A1, A2, sizeof A1) != 0;
            diff10 += memcmp(A1, A0, sizeof A1) != 0;
        }
        T_CHECK(diff12 == 0, "through the handover = locked from the start: %u blocks differ", diff12);
        T_CHECK(diff10 > 0, "the lock is heard: no block differs from the unlocked render");
    }
    /* the events: only step 4's hits move, by the lock, to DRAG + lock */
    na = hits_of(&P, bpm, 4, HA);
    nb = hits_of(&Q, bpm, 4, HB);
    T_CHECK(na == nb && na > 100u, "hits %u vs %u", na, nb);
    lock_s = npiq_seq_ms10_to_samples(150);
    for (i = 0; i < na; i++) {
        int found = 0;
        uint32_t occ = 0, k;
        for (k = 0; k < i; k++)
            occ += HA[k].track == HA[i].track && HA[k].inst == HA[i].inst && HA[k].step == HA[i].step &&
                   HA[k].bounce == HA[i].bounce;
        for (j = 0; j < nb && !found; j++)
            if (HB[j].track == HA[i].track && HB[j].inst == HA[i].inst && HB[j].step == HA[i].step &&
                HB[j].bounce == HA[i].bounce && occ-- == 0u) {
                found = 1;
                if (HA[i].track == 0 && HA[i].step == 4) {
                    int32_t drag = npiq_seq_ms10_to_samples(P.kit_drag10[HA[i].inst] + P.trk[0].drag10);
                    int32_t want = drag + lock_s;
                    want = want > half ? half : want;
                    moved++;
                    if ((int32_t)(HB[j].at - HA[i].at) < lock_s - 1 || (int32_t)(HB[j].at - HA[i].at) > lock_s + 1 ||
                        HB[j].dev < want - 1 || HB[j].dev > want + 1)
                        wrong++;
                } else {
                    same++;
                    if (HB[j].at != HA[i].at || HB[j].dev != HA[i].dev)
                        wrong++;
                }
            }
        if (!found)
            wrong++;
    }
    T_CHECK(wrong == 0, "%u hits wrong (moved %u, unchanged %u)", wrong, moved, same);
    T_CHECK(moved >= 6u && same > 100u, "moved %u (step 4's kick, snare, hat, 2 passes), unchanged %u", moved, same);
    /* the snare on step 4 at DRAG + lock = 30 ms (1 323 samples) */
    for (i = 0; i < nb; i++)
        if (HB[i].track == 0 && HB[i].step == 4 && HB[i].inst == 1)
            T_CHECK(HB[i].dev >= 1322 && HB[i].dev <= 1324, "snare on 4: dev %d, expected 1323", (int)HB[i].dev);
}

/* FX's LAYER (plan 05-05): while FX is held no key presses a step, picks a focus or a type; a key held from before
 * FX still releases (its toggle queued) */
static void test_fx_layer(void)
{
    reset_empty();
    S.fx_down = 1;
    wtap(3);
    btap(STEPS_B_OP2);
    btap(STEPS_B_RICO);
    T_CHECK(S.count == 0 && S.held == -1 && focus == 0 && S.type == STEPS_TYPE_MONO,
            "FX held: count %u held %d focus %u type %u", S.count, S.held, focus, S.type);
    S.fx_down = 0;
    wdown(5);
    S.fx_down = 1;
    wup(5);
    T_CHECK(S.count == 1 && S.held == -1, "a key held from before FX releases: count %u held %d", S.count, S.held);
    S.fx_down = 0;
    wtap(4);
    T_CHECK(S.count == 2, "FX up: keys again (%u)", S.count);
}

/* plan 07-01 (audit M6): REC held + OP1-OP4 asks for a mute toggle and nothing else (no focus change, no step, no
 * hold); OP5 / OP6 pick SCENE A / B; REC + OP5 / OP6 nothing */
static void test_scene_keys(void)
{
    uint8_t page;
    reset_empty();
    btap(STEPS_B_OP5);
    T_CHECK(S.scene_req == 1u && focus == 0, "OP5: A (%u), focus kept", S.scene_req);
    btap(STEPS_B_OP6);
    T_CHECK(S.scene_req == 2u, "OP6: B, the last wins (%u)", S.scene_req);
    S.scene_req = 0;
    btap(STEPS_B_OP2);                   /* focus FM, page 0 */
    page = S.page;
    rec = 1;
    btap(STEPS_B_OP3);
    btap(STEPS_B_OP1);
    T_CHECK(S.mute_req == 0x5u, "REC + OP3, OP1: toggles 0x5 (%#x)", S.mute_req);
    T_CHECK(focus == 1u && S.page == page && S.count == 0 && S.held == -1, "nothing else: focus %u count %u held %d",
            focus, S.count, S.held);
    btap(STEPS_B_OP1);
    T_CHECK(S.mute_req == 0x4u, "pressed twice: toggled back (%#x)", S.mute_req);
    btap(STEPS_B_OP5);
    btap(STEPS_B_OP6);
    T_CHECK(S.scene_req == 0u, "REC + OP5 / OP6: nothing (%u)", S.scene_req);
    rec = 0;
    btap(STEPS_B_OP1);
    T_CHECK(focus == 0u && S.mute_req == 0x4u, "REC up: OP1 is the focus again (%u)", focus);
    S.mode = STEPS_MODE_KEYS;
    S.mute_req = 0;
    rec = 1;
    btap(STEPS_B_OP2);
    btap(STEPS_B_OP5);
    T_CHECK(S.mute_req == 0u && S.scene_req == 0u, "KEYS: steps.c takes nothing (keys.c does)");
}

int main(void)
{
    T_RUN(test_boot);
    T_RUN(test_toggle_kit);
    T_RUN(test_toggle_rico);
    T_RUN(test_length_and_tracks);
    T_RUN(test_queue);
    T_RUN(test_hold);
    T_RUN(test_lock_reach);
    T_RUN(test_effective);
    T_RUN(test_lock_full_clear_chance);
    T_RUN(test_leds);
    T_RUN(test_preview_property);
    T_RUN(test_audio_proof);
    T_RUN(test_fx_layer);
    T_RUN(test_scene_keys);
    return T_EXIT();
}
