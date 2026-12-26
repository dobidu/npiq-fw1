/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - KEYS mode and real-time recording (plan 03-05): AC-3 the key map, octave, SEL + OP focus, LEDs; AC-4 REC
 * tap and hold; AC-5 the RECORD edit and "what you hear is what is recorded" on the engine. Host only. */
#include <stdint.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../app/npiq/keys.h"
#include "../app/npiq/steps.h"

#define KIT_SEED 0x6B697431u

static const uint8_t WK[STEPS_PAGE] = STEPS_WHITE_KEYS;
static const uint8_t BK[STEPS_BLACK] = STEPS_BLACK_KEYS;

static uint32_t rng = 1u;
static uint32_t rnd(void)
{
    rng = rng * 1664525u + 1013904223u;
    return rng >> 8;
}

/* ---- AC-3: the key map ---- */

static void test_map(void)
{
    keys_state k;
    npiq_note out[32];
    uint8_t focus = NPIQ_TRACK_KIT;
    uint32_t n, i, all = 0;
    keys_init(&k);
    for (i = 0; i < STEPS_PAGE; i++)
        all |= 1u << WK[i];
    for (i = 0; i < STEPS_BLACK; i++)
        all |= 1u << BK[i];
    n = keys_press(&k, all, 0, &focus, out, 32);   /* every key at once on the KIT: white 1-8, in key order */
    T_CHECK(n == KEYS_KIT_KEYS, "KIT: %u notes from every key (want 8)", n);
    for (i = 0; i < n && i < 8u; i++)
        T_CHECK(out[i].track == NPIQ_TRACK_KIT && out[i].inst == i && out[i].vel == KEYS_VEL && out[i].id == i,
                "KIT note %u: track %u inst %u vel %u id %u", i, out[i].track, out[i].inst, out[i].vel, out[i].id);
    n = keys_press(&k, all, 0, &focus, out, 32);   /* held: nothing new */
    T_CHECK(n == 0u, "held keys played again (%u)", n);
    keys_press(&k, 0, 0, &focus, out, 32);
    focus = 2;                                      /* CLOUD: every key a note, F3 = 53 + key index */
    n = keys_press(&k, (1u << 0) | (1u << 1) | (1u << 26), 0, &focus, out, 32);
    T_CHECK(n == 3u && out[0].note == 53u && out[1].note == 54u && out[2].note == 79u && out[0].track == 2u,
            "CLOUD notes %u: %u %u %u", n, out[0].note, out[1].note, out[2].note);
    keys_press(&k, 0, 0, &focus, out, 32);
    T_CHECK(keys_octave(&k, -1) && keys_octave(&k, -1) && !keys_octave(&k, -1) && k.octave == -2, "octave floor");
    n = keys_press(&k, 1u, 0, &focus, out, 32);
    T_CHECK(n == 1u && out[0].note == 29u, "octave -2: F1 = 29, got %u", out[0].note);
    keys_press(&k, 0, 0, &focus, out, 32);
    T_CHECK(keys_octave(&k, 9) && k.octave == KEYS_OCT_MAX && !keys_octave(&k, 1), "octave ceiling");
    /* SEL + OP1-OP4: the focus, no note; other black keys with SEL: nothing */
    n = keys_press(&k, 1u << BK[STEPS_B_OP2], 1, &focus, out, 32);
    T_CHECK(n == 0u && focus == 1u, "SEL + OP2: focus %u, %u notes", focus, n);
    keys_press(&k, 0, 1, &focus, out, 32);
    n = keys_press(&k, 1u << BK[STEPS_B_MONO], 1, &focus, out, 32);
    T_CHECK(n == 0u && focus == 1u, "SEL + MONO changed something");
    keys_press(&k, 0, 0, &focus, out, 32);
    n = keys_press(&k, 1u << BK[STEPS_B_OP1], 0, &focus, out, 32);   /* OP1 without SEL on FM: a note */
    T_CHECK(n == 1u && focus == 1u && out[0].note == (uint8_t)(53 + BK[STEPS_B_OP1] + 24), "OP1 on FM: %u notes", n);
    /* switching modes: keys_release puts out the held note's key-up, keys_sync forgets what is held */
    n = keys_release(&k, out, 32);
    T_CHECK(n == 1u && out[0].vel == 0u && out[0].track == 1u && out[0].note == (uint8_t)(53 + BK[STEPS_B_OP1] + 24),
            "leaving KEYS: %u key-ups", n);
    keys_sync(&k, 1u);
    T_CHECK(keys_press(&k, 1u, 0, &focus, out, 32) == 0u, "a key held across a mode change played");
    keys_press(&k, 0, 0, &focus, out, 32);
}

/* ---- plan 04-03: key-ups on TRACKS 1-3 ---- */
static void test_key_ups(void)
{
    keys_state k;
    npiq_note out[32];
    uint8_t focus = NPIQ_TRACK_FM;
    uint32_t n;
    keys_init(&k);
    n = keys_press(&k, 1u << WK[0], 0, &focus, out, 32);
    T_CHECK(n == 1u && out[0].vel == KEYS_VEL && out[0].note == 53u + WK[0], "FM key-down: %u", n);
    T_CHECK(keys_press(&k, 1u << WK[0], 0, &focus, out, 32) == 0u, "held: no key-up");
    /* the octave and the focus change while it is held: the key-up still names the note and TRACK it started */
    (void)keys_octave(&k, 1);
    focus = 2;
    n = keys_press(&k, 0, 0, &focus, out, 32);
    T_CHECK(n == 1u && out[0].vel == 0u && out[0].note == 53u + WK[0] && out[0].track == 1u && k.released == 1u,
            "key-up: %u notes, note %u track %u vel %u", n, out[0].note, out[0].track, out[0].vel);
    T_CHECK(keys_press(&k, 0, 0, &focus, out, 32) == 0u, "a second key-up");
    /* a key-up goes out with REC and SEL down (no new note there) */
    (void)keys_press(&k, 1u << WK[1], 0, &focus, out, 32);
    (void)keys_rec(&k, 1, 0, 1u << WK[1]);
    n = keys_press(&k, 1u << WK[2], 1, &focus, out, 32);
    T_CHECK(n == 1u && out[0].vel == 0u && out[0].track == 2u, "REC + SEL down: %u notes", n);
    (void)keys_rec(&k, 0, 1000, 1u << WK[2]);
    n = keys_press(&k, 0, 0, &focus, out, 32);
    T_CHECK(n == 0u, "the key pressed under REC got a key-up (%u)", n);
    /* FX held (plan 05-05): no note; a key-up still goes out */
    focus = NPIQ_TRACK_FM;
    (void)keys_press(&k, 1u << WK[3], 0, &focus, out, 32);
    k.fx_down = 1;
    n = keys_press(&k, 1u << WK[4], 0, &focus, out, 32);
    T_CHECK(n == 1u && out[0].vel == 0u && out[0].note == 53u + 12u + WK[3], "FX held: %u notes (a key-up)", n);
    k.fx_down = 0;
    n = keys_press(&k, 0, 0, &focus, out, 32);
    T_CHECK(n == 0u, "the key pressed under FX got a key-up (%u)", n);
    focus = 2;
    /* the KIT has no key-up */
    focus = NPIQ_TRACK_KIT;
    (void)keys_press(&k, 1u << WK[0], 0, &focus, out, 32);
    T_CHECK(keys_press(&k, 0, 0, &focus, out, 32) == 0u, "a KIT key-up");
    /* more key-ups than fit: the rest at the next call, before any new note */
    focus = NPIQ_TRACK_FM;
    (void)keys_press(&k, (1u << WK[0]) | (1u << WK[1]) | (1u << WK[2]), 0, &focus, out, 32);
    n = keys_press(&k, 1u << WK[3], 0, &focus, out, 2);
    T_CHECK(n == 2u && out[0].vel == 0u && out[1].vel == 0u, "a full frame: %u", n);
    n = keys_press(&k, 1u << WK[3], 0, &focus, out, 2);
    T_CHECK(n == 1u && out[0].vel == 0u && k.sounding == 0u, "the last key-up waited: %u, sounding %x", n,
            (unsigned)k.sounding);
}

/* ---- AC-4: REC tap vs hold ---- */

static void test_rec(void)
{
    keys_state k;
    npiq_note out[8];
    uint8_t focus = 0;
    keys_init(&k);
    keys_rec(&k, 1, 1000u, 0);
    T_CHECK(keys_rec(&k, 0, 1299u, 0) == 1 && k.armed, "a 299 ms tap did not arm");
    keys_rec(&k, 1, 2000u, 0);
    T_CHECK(keys_rec(&k, 0, 2300u, 0) == 0 && k.armed, "a 300 ms hold toggled");
    keys_rec(&k, 1, 3000u, 0);
    keys_rec(&k, 1, 3050u, 1u << WK[3]);            /* a key during REC: the LAYER */
    T_CHECK(keys_press(&k, 1u << WK[3], 0, &focus, out, 8) == 0u, "a key played while REC was down");
    keys_rec(&k, 1, 3060u, 0);
    keys_press(&k, 0, 0, &focus, out, 8);
    T_CHECK(keys_rec(&k, 0, 3100u, 0) == 0 && k.armed, "REC + key toggled");
    keys_rec(&k, 1, 4000u, 1u << WK[0]);            /* REC while a key is already down */
    T_CHECK(keys_rec(&k, 0, 4010u, 1u << WK[0]) == 0 && k.armed, "REC joined to a held key toggled");
    keys_rec(&k, 1, 5000u, 0);
    T_CHECK(keys_rec(&k, 0, 5001u, 0) == 1 && !k.armed, "a second tap did not disarm");
    keys_rec(&k, 1, 0xFFFFFF00u, 0);                /* the ms counter wraps */
    T_CHECK(keys_rec(&k, 0, 0x20u, 0) == 1 && k.armed, "a 288 ms tap across the ms wrap");
    /* plan 07-01 (audit M6): REC held + OP1-OP4 toggles mutes, plays nothing, never arms */
    {
        uint32_t armed = k.armed, n;
        k.mute_req = 0;
        keys_rec(&k, 1, 6000u, 0);
        keys_press(&k, 0, 0, &focus, out, 8);
        keys_rec(&k, 1, 6010u, 1u << BK[STEPS_B_OP2]);
        n = keys_press(&k, 1u << BK[STEPS_B_OP2], 0, &focus, out, 8);
        keys_rec(&k, 1, 6020u, 1u << BK[STEPS_B_OP2] | 1u << BK[STEPS_B_OP4]);
        n += keys_press(&k, 1u << BK[STEPS_B_OP2] | 1u << BK[STEPS_B_OP4], 0, &focus, out, 8);
        keys_rec(&k, 1, 6030u, 0);
        n += keys_press(&k, 0, 0, &focus, out, 8);
        T_CHECK(n == 0u && k.mute_req == 0xAu && focus == 0, "REC + OP2, OP4: mutes 0xA (%#x), %u notes, focus %u",
                k.mute_req, n, focus);
        T_CHECK(keys_rec(&k, 0, 6040u, 0) == 0 && k.armed == armed, "REC + OP: never arms");
        keys_rec(&k, 1, 7000u, 0);
        keys_rec(&k, 1, 7010u, 1u << BK[STEPS_B_OP5]);
        keys_press(&k, 1u << BK[STEPS_B_OP5], 0, &focus, out, 8);
        keys_press(&k, 0, 0, &focus, out, 8);
        keys_rec(&k, 0, 7020u, 0);
        T_CHECK(k.mute_req == 0xAu, "REC + OP5: no mute (%#x)", k.mute_req);
    }
}

/* ---- AC-3: the LEDs in KEYS ---- */

static void test_leds(void)
{
    keys_state k;
    uint32_t b, m, d, i, kit = 0;
    keys_init(&k);
    for (i = 0; i < KEYS_KIT_KEYS; i++)
        kit |= 1u << WK[i];
    keys_leds(&k, 0, NPIQ_TRACK_KIT, NPIQ_PLAYHEAD_NONE, &b, &m, &d);
    T_CHECK(b == 0 && m == 0 && d == kit, "KIT stopped: b %x m %x d %x", b, m, d);
    keys_leds(&k, 1u << WK[2], NPIQ_TRACK_KIT, 21u, &b, &m, &d);   /* playhead 21: white key 5 */
    T_CHECK(b == 1u << WK[2] && m == 1u << WK[5] && d == (kit & ~(1u << WK[2]) & ~(1u << WK[5])),
            "KIT playing: b %x m %x d %x", b, m, d);
    keys_leds(&k, 1u << WK[5], NPIQ_TRACK_KIT, 5u, &b, &m, &d);    /* held on the playhead: bright wins */
    T_CHECK(b == 1u << WK[5] && m == 0 && !(d & (1u << WK[5])), "held on the playhead");
    keys_leds(&k, 1u << BK[0], 2, 3u, &b, &m, &d);
    T_CHECK(b == 1u << BK[0] && m == 1u << WK[3] && d == 0, "CLOUD: b %x m %x d %x", b, m, d);
}

/* ---- AC-5: stamps to edits ---- */

static void test_stamp(void)
{
    keys_state k;
    steps_state st;
    npiq_note_stamp s;
    keys_init(&k);
    steps_init(&st);
    memset(&s, 0, sizeof s);
    s.track = 0;
    s.inst = 3;
    s.pos = 5;
    s.len = 16;
    s.div = NPIQ_DIV_16;
    s.dev = 100;
    s.half = 2000;
    s.playing = 1;
    T_CHECK(keys_stamp(&k, &st, &s) == 0 && st.count == 0, "not armed: recorded");
    k.armed = 1;
    s.playing = 0;
    T_CHECK(keys_stamp(&k, &st, &s) == 0 && st.count == 0, "stopped: recorded");
    s.playing = 1;
    T_CHECK(keys_stamp(&k, &st, &s) == 1 && st.count == 1 && st.q[st.head].kind == STEPS_OP_RECORD &&
            st.q[st.head].step == 5 && st.q[st.head].inst == 3 && st.q[st.head].dev == 100 &&
            st.q[st.head].half == 2000, "armed and playing: no RECORD queued");
    T_CHECK(k.stamps == 3 && k.not_recorded == 2 && k.recorded_ops == 1, "counters %u %u %u", k.stamps,
            k.not_recorded, k.recorded_ops);
}

/* ---- AC-5 on the engine: what you hear is what is recorded ---- */

static npiq_engine E;
static npiq_pattern P, before;
static int32_t buf[2u * 4096u];

/* the app's handover: a STALE pattern brought up to date, then the queued edits */
static int handover(steps_state *st, uint32_t bpm)
{
    npiq_pattern *w;
    if (npiq_edit_state(&E) == NPIQ_EDIT_STALE)
        npiq_edit_sync(&E);
    w = npiq_edit_begin(&E);
    if (!w)
        return 0;
    steps_apply(st, w, bpm);
    npiq_edit_publish(&E);
    return 1;
}

/* one trial: an empty pattern with random DRAG, tempo, divisor and length; a live KIT note pushed at a random call
 * start, recorded; then the first time its step plays after the edit is live, the hit's DEVIATION is compared with
 * the stamp's. Returns the error in samples (-1: the trial could not run) */
static int32_t trial(uint32_t cs, int32_t *lock_out, uint32_t *pos_out)
{
    steps_state st;
    keys_state k;
    npiq_note n;
    npiq_note_stamp s;
    uint32_t bpm, inst, len, div, frames, hits, guard, calls;
    int32_t got;
    rng = 77u + cs;
    if (cs % 10u == 0u) {                           /* 1-step loops at 300 BPM, 1/32 */
        bpm = 30000u;
        div = NPIQ_DIV_32;
        len = 1u;
    } else {
        bpm = 2000u + rnd() % 28001u;
        div = rnd() % NPIQ_DIVS;
        len = 1u + rnd() % NPIQ_STEPS_MAX;
    }
    inst = rnd() % NPIQ_KIT_INSTR;
    npiq_pattern_init(&P);
    P.trk[0].length = (uint8_t)len;
    P.trk[0].div = (uint8_t)div;
    P.trk[0].drag10 = (int16_t)((int32_t)(rnd() % 1201u) - 600);   /* -60..+60 ms */
    P.kit_drag10[inst] = (int16_t)((int32_t)(rnd() % 801u) - 400);
    npiq_init_instrument(&E, KIT_SEED, bpm, &P);
    steps_init(&st);
    keys_init(&k);
    k.armed = 1;
    npiq_transport(&E, 1u);
    frames = 1u + rnd() % 60000u;                   /* to a random call start */
    while (frames) {
        uint32_t m = frames < 4096u ? frames : 1u + rnd() % 4096u;
        npiq_render(&E, buf, m, NPIQ_MASTER_UNITY);
        frames -= m;
    }
    n.track = 0;
    n.inst = (uint8_t)inst;
    n.note = 60;
    n.vel = 100;
    n.id = cs;
    npiq_note_push(&E, &n);
    npiq_render(&E, buf, 1u + rnd() % 256u, NPIQ_MASTER_UNITY);
    if (!npiq_note_taken(&E, &s) || !s.playing)
        return -1;
    keys_stamp(&k, &st, &s);
    npiq_pattern_copy(&before, npiq_edit_view(&E));
    for (guard = 0; !handover(&st, bpm) && guard < 100u; guard++)
        npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    *pos_out = s.pos;
    *lock_out = steps_lock10(npiq_edit_view(&E), 0, s.pos);
    {   /* the edit touched step pos only: every other step, and every other lock, as before */
        const npiq_pattern *v = npiq_edit_view(&E);
        uint32_t i, other = 0;
        for (i = 0; i < NPIQ_STEPS_MAX; i++)
            if (i != s.pos && memcmp(&v->trk[0].step[i], &before.trk[0].step[i], sizeof v->trk[0].step[i]) != 0)
                other++;
        T_CHECK(other == 0 && v->trk[0].step[s.pos].on && (v->trk[0].step[s.pos].kit & (1u << inst)),
                "trial %u: %u other steps changed, or step %u not on", cs, other, s.pos);
    }
    /* render in small calls until the step plays after the edit is live (the only step on: any KIT hit is it). The
     * call that takes the edit may already play it: the count is read before each call while the edit is pending */
    hits = E.kit_hits;
    /* a loop and a bit, in calls of 256: len x ticks a step x DEN / inc samples */
    calls = (uint32_t)(((uint64_t)len * npiq_seq_ticks_per_step(div) * NPIQ_CLOCK_DEN) / ((uint64_t)bpm * NPIQ_CLOCK_K)
                       / 256u) + 400u;
    for (guard = 0; guard < calls; guard++) {
        int live_before = E.ack == E.published;
        if (!live_before)
            hits = E.kit_hits;
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        if (E.ack == E.published && E.kit_hits != hits)
            break;
    }
    if (E.kit_hits == hits)
        return -1;
    got = E.inst_dev[inst] - s.dev;
    return got < 0 ? -got : got;
}

static void test_record_replay(void)
{
    uint32_t cs, ran = 0, skipped = 0, snapped = 0, worst = 0, pos;
    int32_t lock;
    for (cs = 0; cs < 200u; cs++) {
        int32_t err = trial(cs, &lock, &pos);
        if (err < 0) {
            skipped++;
            continue;
        }
        ran++;
        snapped += lock == STEPS_LOCK_NONE;
        if ((uint32_t)err > worst)
            worst = (uint32_t)err;
        T_CHECK(err <= 3, "trial %u: the replay is %d samples from the live note", cs, err);
    }
    T_CHECK(ran >= 190u, "only %u of 200 trials ran (%u skipped)", ran, skipped);
    printf("  record/replay: %u trials, worst %u samples, %u without a lock (snapped), %u skipped\n", ran, worst,
           snapped, skipped);
}

/* exact cases: on the grid (no DRAG) -> no lock; overdub on the KIT (bits kept, lock replaced); TRACK 1-3 note set and
 * replaced; a 17th lock refused, the step still on; a TRACK changed since the take -> refused */
static void test_record_rules(void)
{
    steps_state st;
    npiq_pattern w;
    int32_t half = (int32_t)npiq_seq_half_step(NPIQ_DIV_16, 12000u);
    uint32_t i;
    npiq_pattern_init(&w);
    steps_init(&st);
    steps_record(&st, 0, 3, NPIQ_KIT_SNARE, 60, 16, NPIQ_DIV_16, 0, half);
    steps_apply(&st, &w, 12000u);
    T_CHECK(w.trk[0].step[3].on && w.trk[0].step[3].kit == 1u << NPIQ_KIT_SNARE &&
            steps_lock10(&w, 0, 3) == STEPS_LOCK_NONE && w.trk[0].step[3].vel == STEPS_VEL &&
            w.trk[0].step[3].prob == 100, "on the grid: on %u kit %x lock %d", w.trk[0].step[3].on,
            w.trk[0].step[3].kit, steps_lock10(&w, 0, 3));
    /* a DRAG of +10 ms on the snare: a note heard on the grid needs a lock of -10 ms to land there */
    w.kit_drag10[NPIQ_KIT_SNARE] = 100;
    T_CHECK(steps_record_lock10(&w, 0, NPIQ_KIT_SNARE, 0, half) == -100, "grid with DRAG +10 ms: lock %d (want -100)",
            steps_record_lock10(&w, 0, NPIQ_KIT_SNARE, 0, half));
    w.kit_drag10[NPIQ_KIT_SNARE] = 0;
    /* overdub: a kick on step 3, 441 samples late (10 ms): the snare stays, the lock becomes the kick's */
    w.trk[0].step[3].flags = NPIQ_STEP_RICOCHET;
    steps_record(&st, 0, 3, NPIQ_KIT_KICK, 60, 16, NPIQ_DIV_16, 441, half);
    steps_apply(&st, &w, 12000u);
    T_CHECK(w.trk[0].step[3].kit == ((1u << NPIQ_KIT_SNARE) | (1u << NPIQ_KIT_KICK)) &&
            w.trk[0].step[3].flags == NPIQ_STEP_RICOCHET && steps_lock10(&w, 0, 3) == 100,
            "overdub: kit %x flags %x lock %d", w.trk[0].step[3].kit, w.trk[0].step[3].flags, steps_lock10(&w, 0, 3));
    /* TRACK 1: the note set on a fresh step, replaced by an overdub */
    w.trk[1].step[2].note = 33;
    steps_record(&st, 1, 2, 0, 65, 16, NPIQ_DIV_16, -50, half);
    steps_record(&st, 1, 2, 0, 67, 16, NPIQ_DIV_16, -50, half);
    steps_apply(&st, &w, 12000u);
    T_CHECK(w.trk[1].step[2].on && w.trk[1].step[2].note == 67 && st.recorded == 4u, "TRACK 1: note %u recorded %u",
            w.trk[1].step[2].note, st.recorded);
    /* 16 locks used on TRACK 0 (step 3 has one): a 17th on a new step is refused, the step stays on */
    w.trk[0].length = 32;
    for (i = 10; i < 25u; i++)
        T_CHECK(npiq_pattern_lock_set(&w, 0, i, NPIQ_LOCK_TIME, 5) == 0, "lock %u", i);
    steps_record(&st, 0, 28, NPIQ_KIT_CLAP, 60, 32, NPIQ_DIV_16, 300, half);
    steps_apply(&st, &w, 12000u);
    T_CHECK(st.full == 1u && w.trk[0].step[28].on && steps_lock10(&w, 0, 28) == STEPS_LOCK_NONE,
            "17th lock: full %u on %u", st.full, w.trk[0].step[28].on);
    /* the TRACK changed since the take: length, divisor, a step past the length */
    steps_record(&st, 0, 5, 0, 60, 16, NPIQ_DIV_16, 0, half);         /* length is 32 now */
    steps_record(&st, 0, 5, 0, 60, 32, NPIQ_DIV_8, 0, half);          /* divisor is 1/16 */
    steps_record(&st, 0, 40, 0, 60, 32, NPIQ_DIV_16, 0, half);        /* past 32 */
    steps_apply(&st, &w, 12000u);
    T_CHECK(st.rec_refused == 3u && !w.trk[0].step[5].on && !w.trk[0].step[40].on, "refused %u", st.rec_refused);
    /* the queue: a 33rd edit is refused and counted */
    for (i = 0; i < STEPS_QUEUE; i++)
        steps_record(&st, 0, 0, 0, 60, 32, NPIQ_DIV_16, 0, half);
    T_CHECK(steps_record(&st, 0, 0, 0, 60, 32, NPIQ_DIV_16, 0, half) == 0 && st.refused == 1u, "33rd queued");
}

/* the recorded lock is the nearest the sequencer can play: for every dev in reach, a brute-force search over the whole
 * reach finds no lock closer, and ties go to the smaller |lock| */
static void test_record_lock_nearest(void)
{
    npiq_pattern w;
    uint32_t cs, bad = 0;
    npiq_pattern_init(&w);
    for (cs = 0; cs < 300u; cs++) {
        int32_t half, dev, got, l, best = 0, best_err = -1, drag;
        uint32_t div = cs % NPIQ_DIVS, bpm = 2000u + (cs * 977u) % 28001u;
        rng = 900u + cs;
        w.trk[0].div = (uint8_t)div;
        w.trk[0].drag10 = (int16_t)((int32_t)(rnd() % 2001u) - 1000);
        w.kit_drag10[2] = (int16_t)((int32_t)(rnd() % 801u) - 400);
        half = (int32_t)npiq_seq_half_step(div, bpm);
        dev = (int32_t)(rnd() % (uint32_t)(2 * half + 1)) - half;
        got = steps_record_lock10(&w, 0, 2, dev, half);
        drag = npiq_seq_ms10_to_samples(w.trk[0].drag10 + w.kit_drag10[2]);
        drag = drag < -half ? -half : (drag > half ? half : drag);
        for (l = -40000; l <= 40000; l++) {
            int32_t s = drag + npiq_seq_ms10_to_samples(l), err;
            s = s < -half ? -half : (s > half ? half : s);
            err = s > dev ? s - dev : dev - s;
            if (best_err < 0 || err < best_err || (err == best_err && (l < 0 ? -l : l) < (best < 0 ? -best : best))) {
                best = l;
                best_err = err;
            }
        }
        {
            int32_t s = drag + npiq_seq_ms10_to_samples(got), err;
            s = s < -half ? -half : (s > half ? half : s);
            err = s > dev ? s - dev : dev - s;
            if (err != best_err)
                bad++;
        }
    }
    T_CHECK(bad == 0, "%u of 300 recorded locks not the nearest", bad);
}

int main(void)
{
    T_RUN(test_map);
    T_RUN(test_key_ups);
    T_RUN(test_rec);
    T_RUN(test_leds);
    T_RUN(test_stamp);
    T_RUN(test_record_rules);
    T_RUN(test_record_lock_nearest);
    T_RUN(test_record_replay);
    return T_EXIT();
}
