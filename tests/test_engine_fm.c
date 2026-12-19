/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the FM TRACK in the engine (plan 04-03): AC-1 events at their sample (against a reference built from
 * the sequencer's own event list), the gate, same-sample order; AC-2 live notes and ownership; AC-4 stop, panic,
 * patch handover, the event bound and its counters. The FM golden and block independence are in the Makefile
 * (fm_beat). Host only. */
#include <stdint.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/clock/clock.h"

#define SEED 0x6B697431u
#define CHUNK NPIQ_ENGINE_CHUNK

static npiq_engine E;
static npiq_pattern P;
static int32_t buf[2u * 4096u];

/* one event as the pool got it: absolute sample, type, note, velocity */
typedef struct ev_abs { uint32_t t, type, note, vel; } ev_abs;
#define EV_LOG 60000u
static ev_abs got[EV_LOG], want[EV_LOG];
static uint32_t ngot, nwant;

static uint32_t rs = 12345u;
static uint32_t rnd(uint32_t n)
{
    rs = rs * 1664525u + 1013904223u;
    return (rs >> 8) % n;
}

/* render `chunks` calls of one chunk each, logging the FM events the pool got */
static void run_log(npiq_engine *e, uint32_t chunks, uint32_t *t)
{
    uint32_t c, k;
    for (c = 0; c < chunks; c++) {
        npiq_render(e, buf, CHUNK, NPIQ_MASTER_UNITY);
        for (k = 0; k < e->fm_r.nev && ngot < EV_LOG; k++) {
            got[ngot].t = *t + e->fm_r.ev[k].offset;
            got[ngot].type = e->fm_r.ev[k].type;
            got[ngot].note = e->fm_r.ev[k].note;
            got[ngot].vel = e->fm_r.ev[k].vel;
            ngot++;
        }
        *t += CHUNK;
    }
}

/* the gate as the plan defines it, in 64 bits: 2 x ceil(half a step) */
static uint32_t gate_of(uint32_t div, uint32_t bpm100)
{
    static const uint32_t tps[NPIQ_DIVS] = { 48u, 64u, 96u, 128u, 192u, 384u };
    uint64_t inc = (uint64_t)bpm100 * NPIQ_CLOCK_K;
    return (uint32_t)(2u * (((uint64_t)(tps[div] / 2u) * NPIQ_CLOCK_DEN + inc - 1u) / inc));
}

/* The reference: a separate sequencer on the same pattern, cut in the same chunks; its FM events become note-ons,
 * each with an off one gate later unless the same note starts again first (at or before the off); sorted by time,
 * note-ons before offs at one sample, offs in the order their notes started. */
typedef struct ref_on { uint32_t t, note, vel, idx, off, live; } ref_on;
static ref_on ons[EV_LOG];
static npiq_seq S;
static npiq_event sev[NPIQ_ENGINE_EV_MAX];

static int cmp_ev(const void *a, const void *b)
{
    const ev_abs *x = a, *y = b;
    if (x->t != y->t) return x->t < y->t ? -1 : 1;
    if (x->type != y->type) return x->type == NPIQ_FM_EV_ON ? -1 : 1;
    return x->vel < y->vel ? -1 : (x->vel > y->vel);   /* (vel holds the start order for offs while sorting) */
}

static void reference(const npiq_pattern *p, uint32_t bpm100, uint32_t chunks)
{
    uint32_t c, k, n = 0, t = 0, i, j, gate = gate_of(p->trk[1].div < NPIQ_DIVS ? p->trk[1].div : NPIQ_DIV_16, bpm100);
    npiq_seq_init(&S, p, bpm100);
    for (c = 0; c < chunks; c++) {
        uint32_t ne = npiq_seq_block(&S, CHUNK, sev, NPIQ_ENGINE_EV_MAX);
        for (k = 0; k < ne; k++) {
            if (sev[k].track != NPIQ_TRACK_FM || n >= EV_LOG)
                continue;
            ons[n].t = t + sev[k].offset;
            ons[n].note = sev[k].note & 127u;
            ons[n].vel = sev[k].vel;
            ons[n].idx = n;
            ons[n].off = ons[n].t + gate;
            ons[n].live = 1;
            n++;
        }
        t += CHUNK;
    }
    nwant = 0;
    for (i = 0; i < n; i++) {
        want[nwant].t = ons[i].t; want[nwant].type = NPIQ_FM_EV_ON; want[nwant].note = ons[i].note;
        want[nwant].vel = ons[i].vel; nwant++;
        for (j = i + 1; j < n; j++)            /* the same note again at or before the off: no off */
            if (ons[j].note == ons[i].note && ons[j].t <= ons[i].off) { ons[i].live = 0; break; }
        if (ons[i].live && ons[i].off < t) {
            want[nwant].t = ons[i].off; want[nwant].type = NPIQ_FM_EV_OFF; want[nwant].note = ons[i].note;
            want[nwant].vel = 1000000u + i;     /* sort key; set to 0 after */
            nwant++;
        }
    }
    /* stable order for ons at one sample: they keep the sequencer's order (insertion), so sort only offs into place */
    {
        uint32_t a, b;
        for (a = 1; a < nwant; a++) {          /* insertion sort: stable, ons keep their order */
            ev_abs x = want[a];
            b = a;
            while (b > 0 && (want[b - 1].t > x.t || (want[b - 1].t == x.t && want[b - 1].type == NPIQ_FM_EV_OFF &&
                                                     x.type == NPIQ_FM_EV_ON) ||
                             (want[b - 1].t == x.t && want[b - 1].type == NPIQ_FM_EV_OFF &&
                              x.type == NPIQ_FM_EV_OFF && want[b - 1].vel > x.vel))) {
                want[b] = want[b - 1];
                b--;
            }
            want[b] = x;
        }
        for (a = 0; a < nwant; a++)
            if (want[a].type == NPIQ_FM_EV_OFF)
                want[a].vel = 0;
    }
    (void)cmp_ev;
}

static void random_fm_pattern(npiq_pattern *p, int rico)
{
    uint32_t k;
    static const uint8_t notes[] = { 48, 55, 60, 60, 62, 64, 67, 72 };
    npiq_pattern_init(p);
    p->trk[1].length = (uint8_t)(1u + rnd(32));
    p->trk[1].div = (uint8_t)rnd(NPIQ_DIVS);
    p->trk[1].jitter = (uint8_t)rnd(101);
    p->trk[1].drag10 = (int16_t)((int)rnd(801) - 400);
    p->trk[1].live = (uint8_t)rnd(2);
    p->trk[1].seed = rnd(1000000u);
    for (k = 0; k < p->trk[1].length; k++) {
        npiq_step *st = &p->trk[1].step[k];
        st->on = (uint8_t)(rnd(4) != 0u);
        st->note = notes[rnd(sizeof notes)];
        st->vel = (uint8_t)(1u + rnd(127));
        if (rico && rnd(3) == 0u)
            st->flags = NPIQ_STEP_RICOCHET;
    }
    for (k = 0; k < 16u; k++) {            /* the other TRACKS play too: their events must never reach the pool */
        p->trk[0].step[k].on = (uint8_t)(rnd(3) == 0u);
        p->trk[0].step[k].kit = (uint8_t)(1u + rnd(255u));
        p->trk[0].step[k].vel = 100;
        p->trk[2].step[k].on = p->trk[3].step[k].on = (uint8_t)(rnd(2) == 0u);
        p->trk[2].step[k].note = p->trk[3].step[k].note = notes[rnd(sizeof notes)];
        p->trk[2].step[k].vel = p->trk[3].step[k].vel = 90;
    }
    if (rico) {
        p->trk[1].rico.grav = (uint8_t)(10u + rnd(91));
        p->trk[1].rico.bounce = (uint8_t)(30u + rnd(66));
        p->trk[1].rico.count = (uint8_t)(1u + rnd(NPIQ_RICO_COUNT_MAX));
    }
}

/* AC-1: every FM event at its sample, the gate one step from the note's own sample, ties ordered */
static void test_events_match_sequencer(void)
{
    uint32_t r, k, worst = 0, total = 0, bad = 0;
    for (r = 0; r < 40u; r++) {
        uint32_t bpm = 6000u + rnd(24001u), t = 0, chunks = 700u;
        random_fm_pattern(&P, (int)(r & 1u));
        npiq_init_instrument(&E, SEED, bpm, &P);
        npiq_fm_patch_select(&E, NPIQ_FM_P_KEYS);
        npiq_transport(&E, 1u);
        ngot = 0;
        run_log(&E, chunks, &t);
        reference(&P, bpm, chunks);
        if (ngot != nwant) {
            bad++;
            T_CHECK(0, "run %u: %u events, reference %u", r, ngot, nwant);
            continue;
        }
        for (k = 0; k < ngot; k++)
            if (got[k].t != want[k].t || got[k].type != want[k].type || got[k].note != want[k].note ||
                got[k].vel != want[k].vel) {
                T_CHECK(0, "run %u event %u: got t %u type %u note %u vel %u, want t %u type %u note %u vel %u", r, k,
                        got[k].t, got[k].type, got[k].note, got[k].vel, want[k].t, want[k].type, want[k].note,
                        want[k].vel);
                bad++;
                break;
            }
        total += ngot;
        if (E.fm_r.nev > worst) worst = E.fm_r.nev;
        T_CHECK(E.fm_r.offs_forced == 0u && E.fm_r.dropped == 0u && E.fm.refused == 0u,
                "run %u: forced %u dropped %u refused %u", r, E.fm_r.offs_forced, E.fm_r.dropped, E.fm.refused);
    }
    printf("     40 random FM patterns (DRAG, JITTER, RICOCHET, every divisor, 60..300 BPM, the other TRACKS playing): "
           "%u events equal to the sequencer's reference\n", total);
    T_CHECK(bad == 0u && total > 2000u, "%u runs differ, %u events", bad, total);
}

/* AC-1: a mono patch glides across back-to-back steps. At 120 BPM 1/16 a step is 5514.75 samples and the gate
 * 2 x ceil(2757.375) = 5516, so each gate-off lands a sample or two after the next note-on: the notes overlap, the
 * voice stays held, legato (a gate never ends before the next step) */
static void test_mono_glides(void)
{
    uint32_t k, t = 0, ties = 0, retrig = 0, c, last_on = 0, last_note = 0;
    static const uint8_t notes[4] = { 60, 62, 64, 65 };
    npiq_pattern_init(&P);
    P.trk[1].length = 4;
    for (k = 0; k < 4; k++) {
        P.trk[1].step[k].on = 1;
        P.trk[1].step[k].note = notes[k];
        P.trk[1].step[k].vel = 100;
    }
    npiq_init_instrument(&E, SEED, 12000u, &P);
    npiq_fm_patch_select(&E, NPIQ_FM_P_LEAD);
    npiq_transport(&E, 1u);
    ngot = 0;
    for (c = 0; c < 400u; c++) {
        uint32_t first = ngot;
        run_log(&E, 1u, &t);
        for (k = first; k < ngot; k++) {
            if (got[k].type == NPIQ_FM_EV_ON) {
                last_on = got[k].t;
                last_note = got[k].note;
            } else if (got[k].note != last_note && got[k].t - last_on <= 2u) {
                ties++;                        /* the previous note's off, just after the next note-on */
            }
        }
        for (k = first; k < ngot; k++)        /* after the first note, a note-on must not restart the attack */
            if (got[k].type == NPIQ_FM_EV_ON && got[k].t > 0u && E.fm.v[0].op[0].st == NPIQ_FM_ENV_ATT)
                retrig++;
    }
    printf("     mono LEAD, 4 steps back to back: %u gate-offs 1-2 samples after the next note-on; %u restarts\n", ties,
           retrig);
    T_CHECK(ties >= 17u, "only %u overlaps (400 chunks hold 18 step boundaries): the test does not test legato", ties);
    T_CHECK(retrig == 0u, "%u note-ons restarted the envelope (no glide)", retrig);
    T_CHECK(E.fm.v[0].gate, "the voice is not held across the run");
}

static void push(npiq_engine *e, uint32_t note, uint32_t vel)
{
    npiq_note n;
    n.track = NPIQ_TRACK_FM;
    n.inst = 0;
    n.note = (uint8_t)note;
    n.vel = (uint8_t)vel;
    n.id = note | (vel << 8);
    T_CHECK(npiq_note_push(e, &n) == 0, "push refused");
}

static int voice_of(const npiq_engine *e, uint32_t note)   /* the held voice playing note, or -1 */
{
    uint32_t v;
    for (v = 0; v < e->fm.nv; v++)
        if (e->fm.v[v].on && e->fm.v[v].gate && e->fm.v[v].note == note)
            return (int)v;
    return -1;
}

/* AC-2: live notes play and release; ownership between the sequencer and the keys */
static void test_live_and_ownership(void)
{
    npiq_note_stamp st;
    uint32_t t = 0, k, stamps = 0;
    npiq_pattern_init(&P);
    npiq_init_instrument(&E, SEED, 12000u, &P);
    npiq_fm_patch_select(&E, NPIQ_FM_P_KEYS);
    /* stopped: a key down sounds, a key up releases, the up gets no stamp */
    push(&E, 64, 100);
    run_log(&E, 1u, &t);
    T_CHECK(voice_of(&E, 64) >= 0, "the live note does not sound");
    push(&E, 64, 0);
    run_log(&E, 1u, &t);
    T_CHECK(voice_of(&E, 64) < 0, "the key-up did not release");
    while (npiq_note_taken(&E, &st))
        stamps++;
    T_CHECK(stamps == 1u, "%u stamps for one note-on and one key-up", stamps);
    /* a key-up for a note no key started releases nothing (and gives the pool nothing) */
    ngot = 0;
    push(&E, 70, 0);
    run_log(&E, 1u, &t);
    T_CHECK(ngot == 0u, "a stray key-up reached the pool");

    /* a held key, then the sequencer plays the same note: its gate ends (one step, the next 3 steps are off) and does
     * not release it; the key-up does */
    P.trk[1].length = 4;
    P.trk[1].step[0].on = 1;
    P.trk[1].step[0].note = 60;
    P.trk[1].step[0].vel = 90;
    npiq_init_instrument(&E, SEED, 12000u, &P);
    npiq_fm_patch_select(&E, NPIQ_FM_P_KEYS);
    push(&E, 60, 100);
    npiq_transport(&E, 1u);
    run_log(&E, 1u, &t);
    run_log(&E, 40u, &t);                  /* several steps and gates */
    T_CHECK(voice_of(&E, 60) >= 0, "the sequencer's gate released a held live note");
    push(&E, 60, 0);
    run_log(&E, 1u, &t);
    T_CHECK(voice_of(&E, 60) < 0 || (E.fm_r.n_off == 1u && E.fm_r.off_note[0] == 60u),
            "the key-up did not release the live note");

    /* a sequenced note, then a key-up for it: ignored (the sequencer owns it); then a key-down takes it over */
    npiq_init_instrument(&E, SEED, 6000u, &P);   /* slow: a long gate */
    npiq_fm_patch_select(&E, NPIQ_FM_P_KEYS);
    npiq_transport(&E, 1u);
    run_log(&E, 2u, &t);
    T_CHECK(voice_of(&E, 60) >= 0, "the step does not sound");
    push(&E, 60, 0);
    run_log(&E, 1u, &t);
    T_CHECK(voice_of(&E, 60) >= 0, "a key-up released the sequencer's note");
    push(&E, 60, 100);
    run_log(&E, 1u, &t);
    T_CHECK(E.fm_r.n_off == 0u && ((E.fm_r.live_own[1] >> 28) & 1u), "a key-down did not take the note over (n_off %u)", E.fm_r.n_off);

    /* the live cap: more FM notes than NPIQ_ENGINE_FM_LIVE_MAX in one call wait for the next */
    npiq_init_instrument(&E, SEED, 12000u, &P);
    npiq_fm_patch_select(&E, NPIQ_FM_P_KEYS);
    for (k = 0; k < NPIQ_ENGINE_FM_LIVE_MAX + 2u; k++)
        push(&E, 50u + k, 100);
    npiq_render(&E, buf, CHUNK, NPIQ_MASTER_UNITY);
    T_CHECK(E.note_head - E.note_tail == 2u && E.fm_r.nev == NPIQ_ENGINE_FM_LIVE_MAX, "%u left, %u taken",
            E.note_head - E.note_tail, E.fm_r.nev);
    npiq_render(&E, buf, CHUNK, NPIQ_MASTER_UNITY);
    T_CHECK(E.note_head == E.note_tail && E.fm_r.nev == 2u, "the waiting notes were not taken next");
}

/* AC-4: stop releases the sequencer's notes (not the keys'), panic silences all, a patch change never cuts */
static void test_stop_panic_handover(void)
{
    uint32_t t = 0, k, idle;
    npiq_pattern_init(&P);
    P.trk[1].length = 2;
    P.trk[1].step[0].on = P.trk[1].step[1].on = 1;
    P.trk[1].step[0].note = 60;
    P.trk[1].step[1].note = 67;
    P.trk[1].step[0].vel = P.trk[1].step[1].vel = 100;
    npiq_init_instrument(&E, SEED, 4000u, &P);   /* 40 BPM: gates far longer than a chunk */
    npiq_fm_patch_select(&E, NPIQ_FM_P_KEYS);
    push(&E, 72, 100);
    npiq_transport(&E, 1u);
    run_log(&E, 2u, &t);
    T_CHECK(voice_of(&E, 60) >= 0 && voice_of(&E, 72) >= 0, "not sounding before the stop");
    npiq_transport(&E, 0u);
    ngot = 0;
    run_log(&E, 1u, &t);
    T_CHECK(voice_of(&E, 60) < 0 && E.fm_r.n_off == 0u, "stop left the sequenced note held");
    T_CHECK(ngot == 1u && got[0].type == NPIQ_FM_EV_OFF && got[0].t == t - CHUNK, "stop: %u events", ngot);
    T_CHECK(voice_of(&E, 72) >= 0, "stop released the held key");

    /* a patch change (poly to poly) while notes sound: they go on */
    npiq_fm_patch_select(&E, NPIQ_FM_P_BELL);
    run_log(&E, 1u, &t);
    T_CHECK(E.fm_patch == NPIQ_FM_P_BELL && voice_of(&E, 72) >= 0, "a patch change cut a sounding note");
    /* an unknown patch is ignored */
    npiq_fm_patch_select(&E, 99u);
    run_log(&E, 1u, &t);
    T_CHECK(E.fm_patch == NPIQ_FM_P_BELL, "an unknown patch was taken");
    /* poly to mono: every voice stops, owners and gates forgotten */
    npiq_fm_patch_select(&E, NPIQ_FM_P_LEAD);
    run_log(&E, 2u, &t);
    T_CHECK(voice_of(&E, 72) < 0 && E.fm_r.live_own[2] == 0u, "a mode change left a voice or an owner");

    /* panic: everything fades within the 32 samples, owners and gates cleared, queued notes dropped */
    npiq_fm_patch_select(&E, NPIQ_FM_P_KEYS);
    npiq_transport(&E, 1u);
    push(&E, 48, 100);
    run_log(&E, 3u, &t);
    push(&E, 50, 100);
    npiq_panic(&E);
    run_log(&E, 1u, &t);
    for (k = 0, idle = 1; k < E.fm.nv; k++)
        if (E.fm.v[k].on || E.fm.v[k].xn)
            idle = 0;
    T_CHECK(idle && E.fm_r.n_off == 0u && E.fm_r.live_own[1] == 0u, "panic left FM sound or state");
    for (k = CHUNK - 200u; k < CHUNK; k++)
        T_CHECK(buf[2u * k] == 0, "sound after the panic's fade at %u", k);
}

/* the default patch is npiq_fm_patch_init's, byte for byte */
static void test_factory_default(void)
{
    npiq_fm_patch a, b;
    uint32_t k;
    memset(&a, 0xA5, sizeof a);
    npiq_fm_patch_init(&a);
    memcpy(&b, &npiq_fm_factory[NPIQ_FM_P_OFF], sizeof b);
    T_CHECK(memcmp(&a, &b, sizeof a) == 0, "factory patch 0 is not npiq_fm_patch_init's");
    for (k = 0; k < NPIQ_FM_FACTORY; k++) {
        npiq_fm_patch c = npiq_fm_factory[k];
        T_CHECK(npiq_fm_patch_clamp(&c) == 0, "factory patch %u out of range", k);
    }
}

/* AC-4: the worst case: 1/32 at 300 BPM, JITTER 100 %, RICOCHET on every step, a live note every call */
static void test_worst_bound(void)
{
    uint32_t k, c, worst = 0, t = 0;
    npiq_pattern_init(&P);
    P.trk[1].length = 64;
    P.trk[1].div = NPIQ_DIV_32;
    P.trk[1].jitter = 100;
    P.trk[1].live = 1;
    P.trk[1].rico.grav = 100;
    P.trk[1].rico.bounce = 35;             /* steep balls: bounces bunch up in a chunk */
    P.trk[1].rico.count = NPIQ_RICO_COUNT_MAX;
    for (k = 0; k < 64u; k++) {
        P.trk[1].step[k].on = 1;
        P.trk[1].step[k].note = (uint8_t)(40u + (k * 7u) % 40u);
        P.trk[1].step[k].vel = 100;
        P.trk[1].step[k].flags = NPIQ_STEP_RICOCHET;
    }
    npiq_init_instrument(&E, SEED, 30000u, &P);
    npiq_fm_patch_select(&E, NPIQ_FM_P_KEYS);
    npiq_transport(&E, 1u);
    for (c = 0; c < 20000u; c++) {
        for (k = 0; k < NPIQ_ENGINE_FM_LIVE_MAX; k++)   /* 3 keys a call: down on even calls, up on odd */
            push(&E, 80u + k, (c & 1u) ? 0u : 100u);
        ngot = 0;
        run_log(&E, 1u, &t);
        if (E.fm_r.nev > worst) worst = E.fm_r.nev;
        while (npiq_note_taken(&E, &(npiq_note_stamp){ 0 }))
            ;
    }
    printf("     worst case (1/32 at 300 BPM, JITTER 100 %%, RICOCHET 16 on every step, 3 keys a call): at most %u FM "
           "events a chunk (bound %u), pending gates at most %u, forced %u, dropped %u\n", worst, NPIQ_FM_EV_MAX,
           NPIQ_ENGINE_FM_PENDING, E.fm_r.offs_forced, E.fm_r.dropped);
    T_CHECK(worst >= 7u, "at most %u FM events a chunk: the test does not test the bound", worst);
    T_CHECK(worst <= NPIQ_FM_EV_MAX && E.fm_r.offs_forced == 0u && E.fm_r.dropped == 0u && E.fm.refused == 0u,
            "bound broken: worst %u forced %u dropped %u refused %u", worst, E.fm_r.offs_forced, E.fm_r.dropped,
            E.fm.refused);
}

int main(void)
{
    T_RUN(test_factory_default);
    T_RUN(test_events_match_sequencer);
    T_RUN(test_mono_glides);
    T_RUN(test_live_and_ownership);
    T_RUN(test_stop_panic_handover);
    T_RUN(test_worst_bound);
    return T_EXIT();
}
