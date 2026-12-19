/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the CLOUD TRACK in the engine (plan 04-06): AC-1 events at their sample (against a reference built
 * from the sequencer's own event list), the gate, same-sample order, the pending table's bound; AC-2 live notes,
 * ownership, FM and CLOUD owners independent, the live split; AC-4 stop, panic, patch handover, the event bound and
 * its counters; the seed and transport rule. The CLOUD golden (cloud_beat) and block independence are in the
 * Makefile. Host only. */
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

/* render `chunks` calls of one chunk each, logging the CLOUD events the pool got */
static void run_log(npiq_engine *e, uint32_t chunks, uint32_t *t)
{
    uint32_t c, k;
    for (c = 0; c < chunks; c++) {
        npiq_render(e, buf, CHUNK, NPIQ_MASTER_UNITY);
        for (k = 0; k < e->cloud_r.nev && ngot < EV_LOG; k++) {
            got[ngot].t = *t + e->cloud_r.ev[k].offset;
            got[ngot].type = e->cloud_r.ev[k].type;
            got[ngot].note = e->cloud_r.ev[k].note;
            got[ngot].vel = e->cloud_r.ev[k].vel;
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

/* The reference: a separate sequencer on the same pattern, cut in the same chunks; its CLOUD events become note-ons,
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
    if (x->type != y->type) return x->type == NPIQ_CLOUD_EV_ON ? -1 : 1;
    return x->vel < y->vel ? -1 : (x->vel > y->vel);   /* (vel holds the start order for offs while sorting) */
}

static void reference(const npiq_pattern *p, uint32_t bpm100, uint32_t chunks)
{
    uint32_t c, k, n = 0, t = 0, i, j, gate = gate_of(p->trk[2].div < NPIQ_DIVS ? p->trk[2].div : NPIQ_DIV_16, bpm100);
    npiq_seq_init(&S, p, bpm100);
    for (c = 0; c < chunks; c++) {
        uint32_t ne = npiq_seq_block(&S, CHUNK, sev, NPIQ_ENGINE_EV_MAX);
        for (k = 0; k < ne; k++) {
            if (sev[k].track != NPIQ_TRACK_CLOUD || n >= EV_LOG)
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
        want[nwant].t = ons[i].t; want[nwant].type = NPIQ_CLOUD_EV_ON; want[nwant].note = ons[i].note;
        want[nwant].vel = ons[i].vel; nwant++;
        for (j = i + 1; j < n; j++)            /* the same note again at or before the off: no off */
            if (ons[j].note == ons[i].note && ons[j].t <= ons[i].off) { ons[i].live = 0; break; }
        if (ons[i].live && ons[i].off < t) {
            want[nwant].t = ons[i].off; want[nwant].type = NPIQ_CLOUD_EV_OFF; want[nwant].note = ons[i].note;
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
            while (b > 0 && (want[b - 1].t > x.t || (want[b - 1].t == x.t && want[b - 1].type == NPIQ_CLOUD_EV_OFF &&
                                                     x.type == NPIQ_CLOUD_EV_ON) ||
                             (want[b - 1].t == x.t && want[b - 1].type == NPIQ_CLOUD_EV_OFF &&
                              x.type == NPIQ_CLOUD_EV_OFF && want[b - 1].vel > x.vel))) {
                want[b] = want[b - 1];
                b--;
            }
            want[b] = x;
        }
        for (a = 0; a < nwant; a++)
            if (want[a].type == NPIQ_CLOUD_EV_OFF)
                want[a].vel = 0;
    }
    (void)cmp_ev;
}

static void random_cloud_pattern(npiq_pattern *p, int rico)
{
    uint32_t k;
    static const uint8_t notes[] = { 48, 55, 60, 60, 62, 64, 67, 72 };
    npiq_pattern_init(p);
    p->trk[2].length = (uint8_t)(1u + rnd(32));
    p->trk[2].div = (uint8_t)rnd(NPIQ_DIVS);
    p->trk[2].jitter = (uint8_t)rnd(101);
    p->trk[2].drag10 = (int16_t)((int)rnd(801) - 400);
    p->trk[2].live = (uint8_t)rnd(2);
    p->trk[2].seed = rnd(1000000u);
    for (k = 0; k < p->trk[2].length; k++) {
        npiq_step *st = &p->trk[2].step[k];
        st->on = (uint8_t)(rnd(4) != 0u);
        st->note = notes[rnd(sizeof notes)];
        st->vel = (uint8_t)(1u + rnd(127));
        if (rico && rnd(3) == 0u)
            st->flags = NPIQ_STEP_RICOCHET;
    }
    for (k = 0; k < 16u; k++) {            /* the other TRACKS play too (the FM on TRACK 1): their events must never reach the CLOUD pool */
        p->trk[0].step[k].on = (uint8_t)(rnd(3) == 0u);
        p->trk[0].step[k].kit = (uint8_t)(1u + rnd(255u));
        p->trk[0].step[k].vel = 100;
        p->trk[1].step[k].on = p->trk[3].step[k].on = (uint8_t)(rnd(2) == 0u);
        p->trk[1].step[k].note = p->trk[3].step[k].note = notes[rnd(sizeof notes)];
        p->trk[1].step[k].vel = p->trk[3].step[k].vel = 90;
    }
    if (rico) {
        p->trk[2].rico.grav = (uint8_t)(10u + rnd(91));
        p->trk[2].rico.bounce = (uint8_t)(30u + rnd(66));
        p->trk[2].rico.count = (uint8_t)(1u + rnd(NPIQ_RICO_COUNT_MAX));
    }
}



/* AC-1: every CLOUD event at its sample, the gate one step from the note's own sample, ties ordered, bounces as
 * retriggers at their sample with their velocity */
static void test_events_match_sequencer(void)
{
    uint32_t r, k, worst = 0, total = 0, bad = 0, ons = 0;
    for (r = 0; r < 40u; r++) {
        uint32_t bpm = 6000u + rnd(24001u), t = 0, chunks = 700u;
        random_cloud_pattern(&P, (int)(r & 1u));
        npiq_init_instrument(&E, SEED, bpm, &P);
        npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_GLASS);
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
        for (k = 0; k < nwant; k++)
            ons += want[k].type == NPIQ_CLOUD_EV_ON;
        total += ngot;
        if (E.cloud_r.nev > worst) worst = E.cloud_r.nev;
        T_CHECK(E.cloud_r.offs_forced == 0u && E.cloud_r.dropped == 0u && E.cloud.refused == 0u,
                "run %u: forced %u dropped %u refused %u", r, E.cloud_r.offs_forced, E.cloud_r.dropped,
                E.cloud.refused);
        T_CHECK(E.fm_r.notes > 0u, "run %u: the FM TRACK did not play beside the CLOUD", r);
    }
    printf("     40 random CLOUD patterns (DRAG, JITTER, RICOCHET, every divisor, 60..300 BPM, the FM and KIT "
           "playing): %u events equal to the sequencer's reference\n", total);
    T_CHECK(bad == 0u && total > 2000u, "%u runs differ, %u events", bad, total);
    (void)ons;
}

/* AC-1: back-to-back steps hand over without a gap: at one sample the next note-on comes before the previous
 * note's gate off (at 120 BPM 1/16 each gate-off lands a sample or two after the next note-on); the counter
 * cloud_notes counts every note-on given to the pool */
static void test_handover_and_counter(void)
{
    uint32_t k, t = 0, ties = 0, c, last_on = 0, last_note = 0, ons = 0;
    static const uint8_t notes[4] = { 60, 62, 64, 65 };
    npiq_pattern_init(&P);
    P.trk[2].length = 4;
    for (k = 0; k < 4; k++) {
        P.trk[2].step[k].on = 1;
        P.trk[2].step[k].note = notes[k];
        P.trk[2].step[k].vel = 100;
    }
    npiq_init_instrument(&E, SEED, 12000u, &P);
    npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_WARM);
    npiq_transport(&E, 1u);
    ngot = 0;
    for (c = 0; c < 400u; c++) {
        uint32_t first = ngot;
        run_log(&E, 1u, &t);
        for (k = first; k < ngot; k++) {
            if (got[k].type == NPIQ_CLOUD_EV_ON) {
                last_on = got[k].t;
                last_note = got[k].note;
                ons++;
            } else if (got[k].note != last_note && got[k].t - last_on <= 2u) {
                ties++;                        /* the previous note's off, just after the next note-on */
            }
        }
    }
    printf("     CLOUD WARM, 4 steps back to back: %u gate-offs 1-2 samples after the next note-on; cloud_notes %u\n",
           ties, E.cloud_r.notes);
    T_CHECK(ties >= 17u, "only %u overlaps (400 chunks hold 18 step boundaries)", ties);
    T_CHECK(E.cloud_r.notes == ons && ons >= 18u, "cloud_notes %u, note-ons given %u", E.cloud_r.notes, ons);
}

/* AC-1: a full pending table (which the proof says cannot fill) releases the newest note at once and counts it,
 * never an older one */
static void test_pending_full(void)
{
    uint32_t t = 0, k, newest_off = 0, older_off = 0;
    npiq_pattern_init(&P);
    P.trk[2].length = 1;
    P.trk[2].step[0].on = 1;
    P.trk[2].step[0].note = 70;
    P.trk[2].step[0].vel = 100;
    npiq_init_instrument(&E, SEED, 12000u, &P);
    npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_GLASS);
    for (k = 0; k < NPIQ_ENGINE_CLOUD_PENDING; k++) {   /* four older notes, gates far away */
        E.cloud_r.off_note[k] = (uint8_t)(40u + k);
        E.cloud_r.off_left[k] = 1000000u;
    }
    E.cloud_r.n_off = NPIQ_ENGINE_CLOUD_PENDING;
    npiq_transport(&E, 1u);
    ngot = 0;
    run_log(&E, 1u, &t);
    for (k = 0; k < ngot; k++) {
        if (got[k].type != NPIQ_CLOUD_EV_OFF)
            continue;
        if (got[k].note == 70u)
            newest_off++;
        else
            older_off++;
    }
    T_CHECK(E.cloud_r.offs_forced == 1u && newest_off == 1u && older_off == 0u && E.cloud_r.n_off == 4u,
            "full table: forced %u, newest offs %u, older offs %u, pending %u", E.cloud_r.offs_forced, newest_off,
            older_off, E.cloud_r.n_off);
}

static void push_t(npiq_engine *e, uint32_t track, uint32_t note, uint32_t vel, uint32_t id)
{
    npiq_note n;
    n.track = (uint8_t)track;
    n.inst = 0;
    n.note = (uint8_t)note;
    n.vel = (uint8_t)vel;
    n.id = id;
    T_CHECK(npiq_note_push(e, &n) == 0, "push refused");
}

static void push(npiq_engine *e, uint32_t note, uint32_t vel)
{
    push_t(e, NPIQ_TRACK_CLOUD, note, vel, note | (vel << 8));
}

static int voice_of(const npiq_engine *e, uint32_t note)   /* the held CLOUD voice playing note, or -1 */
{
    uint32_t v;
    for (v = 0; v < e->cloud.nv; v++)
        if (e->cloud.v[v].on && e->cloud.v[v].gate && e->cloud.v[v].note == note)
            return (int)v;
    return -1;
}

static int fm_voice_of(const npiq_engine *e, uint32_t note)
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
    npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_GLASS);
    /* stopped: a key down sounds from the render call that takes it, a key up releases, the up gets no stamp */
    push(&E, 64, 100);
    run_log(&E, 1u, &t);
    T_CHECK(voice_of(&E, 64) >= 0, "the live note does not sound");
    {
        uint32_t i, loud = 0;
        for (i = 0; i < CHUNK; i++)
            loud |= buf[2u * i] != 0;
        T_CHECK(loud, "the live note is silent in the call that took it");
    }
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

    /* a held key, then the sequencer plays the same note: it retriggers, its gate does not release it (ownership
     * stays live); the key-up does */
    P.trk[2].length = 4;
    P.trk[2].step[0].on = 1;
    P.trk[2].step[0].note = 60;
    P.trk[2].step[0].vel = 90;
    npiq_init_instrument(&E, SEED, 12000u, &P);
    npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_GLASS);
    push(&E, 60, 100);
    npiq_transport(&E, 1u);
    run_log(&E, 1u, &t);
    T_CHECK(E.cloud_r.n_off == 0u, "a step on a held live note set a gate (%u)", E.cloud_r.n_off);
    run_log(&E, 40u, &t);
    T_CHECK(voice_of(&E, 60) >= 0, "the sequencer's gate released a held live note");
    push(&E, 60, 0);
    run_log(&E, 1u, &t);
    T_CHECK(voice_of(&E, 60) < 0 || (E.cloud_r.n_off == 1u && E.cloud_r.off_note[0] == 60u),
            "the key-up did not release the live note");

    /* a sequenced note, then a key-up for it: ignored (the sequencer owns it); then a key-down takes it over */
    npiq_init_instrument(&E, SEED, 6000u, &P);   /* slow: a long gate */
    npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_GLASS);
    npiq_transport(&E, 1u);
    run_log(&E, 2u, &t);
    T_CHECK(voice_of(&E, 60) >= 0, "the step does not sound");
    push(&E, 60, 0);
    run_log(&E, 1u, &t);
    T_CHECK(voice_of(&E, 60) >= 0, "a key-up released the sequencer's note");
    push(&E, 60, 100);
    run_log(&E, 1u, &t);
    T_CHECK(E.cloud_r.n_off == 0u && ((E.cloud_r.live_own[1] >> 28) & 1u),
            "a key-down did not take the note over (n_off %u)", E.cloud_r.n_off);

    /* the live cap: more CLOUD notes than NPIQ_ENGINE_CLOUD_LIVE_MAX in one call wait for the next */
    npiq_init_instrument(&E, SEED, 12000u, &P);
    npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_GLASS);
    for (k = 0; k < NPIQ_ENGINE_CLOUD_LIVE_MAX + 2u; k++)
        push(&E, 50u + k, 100);
    npiq_render(&E, buf, CHUNK, NPIQ_MASTER_UNITY);
    T_CHECK(E.note_head - E.note_tail == 2u && E.cloud_r.nev == NPIQ_ENGINE_CLOUD_LIVE_MAX, "%u left, %u taken",
            E.note_head - E.note_tail, E.cloud_r.nev);
    npiq_render(&E, buf, CHUNK, NPIQ_MASTER_UNITY);
    T_CHECK(E.note_head == E.note_tail && E.cloud_r.nev == 2u, "the waiting notes were not taken next");
}

/* AC-2: FM and CLOUD ownership are independent: note 60 held live on the FM is not touched by the CLOUD's gate on
 * 60, and a CLOUD key-up does not release the FM's note (nor the reverse) */
static void test_fm_cloud_independent(void)
{
    uint32_t t = 0;
    npiq_pattern_init(&P);
    P.trk[2].length = 4;
    P.trk[2].step[0].on = 1;
    P.trk[2].step[0].note = 60;
    P.trk[2].step[0].vel = 90;
    npiq_init_instrument(&E, SEED, 12000u, &P);
    npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_GLASS);
    npiq_fm_patch_select(&E, NPIQ_FM_P_KEYS);
    push_t(&E, NPIQ_TRACK_FM, 60, 100, 1u);
    npiq_transport(&E, 1u);
    run_log(&E, 1u, &t);
    T_CHECK(fm_voice_of(&E, 60) >= 0 && voice_of(&E, 60) >= 0, "FM key and CLOUD step on 60 do not both sound");
    T_CHECK(E.cloud_r.n_off == 1u && E.cloud_r.live_own[1] == 0u && ((E.fm_r.live_own[1] >> 28) & 1u),
            "owners mixed: CLOUD pending %u, CLOUD live %08x, FM live %08x", E.cloud_r.n_off, E.cloud_r.live_own[1],
            E.fm_r.live_own[1]);
    run_log(&E, 40u, &t);                  /* the CLOUD gate ends */
    T_CHECK(voice_of(&E, 60) < 0 && fm_voice_of(&E, 60) >= 0, "the CLOUD gate touched the FM's held note");
    push(&E, 60, 0);                       /* a CLOUD key-up: the CLOUD holds nothing live, the FM keeps its note */
    run_log(&E, 1u, &t);
    T_CHECK(fm_voice_of(&E, 60) >= 0, "a CLOUD key-up released the FM's note");
    push(&E, 60, 100);                     /* a CLOUD key held, then the FM key-up */
    run_log(&E, 1u, &t);
    push_t(&E, NPIQ_TRACK_FM, 60, 0, 2u);
    run_log(&E, 1u, &t);
    T_CHECK(fm_voice_of(&E, 60) < 0 && voice_of(&E, 60) >= 0, "the FM key-up released the CLOUD's live note");
}

/* AC-2 (audit, 04-06): a burst of 8 live notes on each of TRACKS 1 and 2 (the queue's 16) all sound, none lost,
 * each TRACK's in push order. Take order is push order (docs/CORE.md "Live notes"): a note that must wait holds the
 * notes pushed after it, so the delay is bounded by the calls the burst needs at NPIQ_ENGINE_FM_LIVE_MAX a TRACK
 * and NPIQ_NOTE_PER_CALL in all (deviation from the audit's "never blocks", recorded in 04-06-EVIDENCE.md) */
static void test_live_burst(void)
{
    uint32_t order, c, k;
    for (order = 0; order < 2u; order++) {
        uint32_t fm_seen[8], cl_seen[8], nf = 0, nc = 0, calls = 0, fm_before, cl_before;
        npiq_pattern_init(&P);
        npiq_init_instrument(&E, SEED, 12000u, &P);
        npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_GLASS);
        npiq_fm_patch_select(&E, NPIQ_FM_P_KEYS);
        for (k = 0; k < 8u; k++) {
            if (order == 0u) {                 /* interleaved */
                push_t(&E, NPIQ_TRACK_FM, 40u + k, 100, k);
                push_t(&E, NPIQ_TRACK_CLOUD, 70u + k, 100, 100u + k);
            }
        }
        if (order == 1u) {                     /* all FM, then all CLOUD */
            for (k = 0; k < 8u; k++)
                push_t(&E, NPIQ_TRACK_FM, 40u + k, 100, k);
            for (k = 0; k < 8u; k++)
                push_t(&E, NPIQ_TRACK_CLOUD, 70u + k, 100, 100u + k);
        }
        fm_before = E.fm_r.notes;
        cl_before = E.cloud_r.notes;
        for (c = 0; c < 12u && E.note_head != E.note_tail; c++) {
            npiq_render(&E, buf, CHUNK, NPIQ_MASTER_UNITY);
            for (k = 0; k < E.fm_r.nev && nf < 8u; k++)
                if (E.fm_r.ev[k].type == NPIQ_FM_EV_ON)
                    fm_seen[nf++] = E.fm_r.ev[k].note;
            for (k = 0; k < E.cloud_r.nev && nc < 8u; k++)
                if (E.cloud_r.ev[k].type == NPIQ_CLOUD_EV_ON)
                    cl_seen[nc++] = E.cloud_r.ev[k].note;
            calls++;
        }
        T_CHECK(nf == 8u && nc == 8u && E.fm_r.notes - fm_before == 8u && E.cloud_r.notes - cl_before == 8u,
                "burst %u: FM %u CLOUD %u taken", order, nf, nc);
        for (k = 0; k < nf; k++)
            T_CHECK(fm_seen[k] == 40u + k, "burst %u: FM out of order at %u", order, k);
        for (k = 0; k < nc; k++)
            T_CHECK(cl_seen[k] == 70u + k, "burst %u: CLOUD out of order at %u", order, k);
        T_CHECK(calls <= 2u * ((8u + NPIQ_ENGINE_FM_LIVE_MAX - 1u) / NPIQ_ENGINE_FM_LIVE_MAX),
                "burst %u took %u calls", order, calls);
        T_CHECK(npiq_note_lost(&E) == 0u, "burst %u: stamps lost", order);
        printf("     burst of 8 + 8 live notes (%s): all taken in %u calls, in order, none lost\n",
               order ? "grouped" : "interleaved", calls);
        while (npiq_note_taken(&E, &(npiq_note_stamp){ 0 }))
            ;
    }
}

/* AC-4: stop releases the sequencer's notes (not the keys'), panic silences all, a patch change never cuts */
static void test_stop_panic_handover(void)
{
    uint32_t t = 0, k, idle;
    npiq_pattern_init(&P);
    P.trk[2].length = 2;
    P.trk[2].step[0].on = P.trk[2].step[1].on = 1;
    P.trk[2].step[0].note = 60;
    P.trk[2].step[1].note = 67;
    P.trk[2].step[0].vel = P.trk[2].step[1].vel = 100;
    npiq_init_instrument(&E, SEED, 4000u, &P);   /* 40 BPM: gates far longer than a chunk */
    npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_GLASS);
    push(&E, 72, 100);
    npiq_transport(&E, 1u);
    run_log(&E, 2u, &t);
    T_CHECK(voice_of(&E, 60) >= 0 && voice_of(&E, 72) >= 0, "not sounding before the stop");
    npiq_transport(&E, 0u);
    ngot = 0;
    run_log(&E, 1u, &t);
    T_CHECK(voice_of(&E, 60) < 0 && E.cloud_r.n_off == 0u, "stop left the sequenced note held");
    T_CHECK(ngot == 1u && got[0].type == NPIQ_CLOUD_EV_OFF && got[0].t == t - CHUNK, "stop: %u events", ngot);
    T_CHECK(voice_of(&E, 72) >= 0, "stop released the held key");

    /* a patch change while a note sounds: it goes on (voices take the patch at their next note) */
    npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_DARK);
    run_log(&E, 1u, &t);
    T_CHECK(E.cloud_patch == NPIQ_CLOUD_P_DARK && voice_of(&E, 72) >= 0, "a patch change cut a sounding note");
    /* the same patch again: not taken again (set_patch at most once, only on a change) */
    {
        const npiq_cloud_patch *was = E.cloud.patch;
        npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_DARK);
        run_log(&E, 1u, &t);
        T_CHECK(E.cloud.patch == was, "the same patch was set again");
    }
    /* an unknown patch is ignored */
    npiq_cloud_patch_select(&E, 99u);
    run_log(&E, 1u, &t);
    T_CHECK(E.cloud_patch == NPIQ_CLOUD_P_DARK, "an unknown patch was taken");

    /* panic: everything fades within the 32 samples, owners and gates cleared, queued notes dropped */
    npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_GLASS);
    npiq_transport(&E, 1u);
    push(&E, 48, 100);
    run_log(&E, 3u, &t);
    push(&E, 50, 100);
    npiq_panic(&E);
    run_log(&E, 1u, &t);
    for (k = 0, idle = 1; k < E.cloud.nv; k++)
        if (E.cloud.v[k].on || E.cloud.v[k].xn)
            idle = 0;
    T_CHECK(idle && E.cloud_r.n_off == 0u && E.cloud_r.live_own[1] == 0u, "panic left CLOUD sound or state");
    for (k = NPIQ_CLOUD_XFADE; k < CHUNK; k++)
        T_CHECK(buf[2u * k] == 0, "sound after the panic's fade at %u", k);
}

/* AC-3: the default patch is OFF (silent): an engine with CLOUD steps and no patch chosen puts out exactly what one
 * with no CLOUD steps does */
static void test_default_silent(void)
{
    static npiq_engine E2;
    static npiq_pattern P2;
    static int32_t b2[2u * CHUNK];
    uint32_t c, i, diff = 0;
    random_cloud_pattern(&P, 0);
    P2 = P;
    for (i = 0; i < NPIQ_STEPS_MAX; i++)
        P2.trk[2].step[i].on = 0;
    npiq_init_instrument(&E, SEED, 12000u, &P);
    npiq_init_instrument(&E2, SEED, 12000u, &P2);
    T_CHECK(E.cloud_patch == NPIQ_CLOUD_P_OFF, "the default CLOUD patch is %u", E.cloud_patch);
    npiq_transport(&E, 1u);
    npiq_transport(&E2, 1u);
    for (c = 0; c < 400u; c++) {
        npiq_render(&E, buf, CHUNK, NPIQ_MASTER_UNITY);
        npiq_render(&E2, b2, CHUNK, NPIQ_MASTER_UNITY);
        for (i = 0; i < 2u * CHUNK; i++)
            diff += buf[i] != b2[i];
    }
    T_CHECK(diff == 0u && E.cloud_r.notes > 0u, "OFF is not silent: %u samples differ (%u notes)", diff,
            E.cloud_r.notes);
}

/* The seed and transport rule (plan 04-06, docs/CORE.md "CLOUD TRACK"): the pool is seeded once at init from the
 * engine's seed; its phases and DRIFT walks run on across a stop and a start (as the FM's). Two engines from the
 * same init, pattern and play / stop / play script give the same output bit for bit; a different seed does not */
static void test_seed_and_transport(void)
{
    static npiq_engine E2, E3;
    static int32_t b2[2u * CHUNK], b3[2u * CHUNK];
    uint32_t c, i, diff2 = 0, diff3 = 0;
    random_cloud_pattern(&P, 1);
    npiq_init_instrument(&E, SEED, 12000u, &P);
    npiq_init_instrument(&E2, SEED, 12000u, &P);
    npiq_init_instrument(&E3, SEED + 1u, 12000u, &P);
    npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_DARK);
    npiq_cloud_patch_select(&E2, NPIQ_CLOUD_P_DARK);
    npiq_cloud_patch_select(&E3, NPIQ_CLOUD_P_DARK);
    for (c = 0; c < 900u; c++) {
        uint32_t play = !(c >= 300u && c < 400u);   /* play, stop for 100 calls, play again */
        npiq_transport(&E, play);
        npiq_transport(&E2, play);
        npiq_transport(&E3, play);
        npiq_render(&E, buf, CHUNK, NPIQ_MASTER_UNITY);
        npiq_render(&E2, b2, CHUNK, NPIQ_MASTER_UNITY);
        npiq_render(&E3, b3, CHUNK, NPIQ_MASTER_UNITY);
        for (i = 0; i < 2u * CHUNK; i++) {
            diff2 += buf[i] != b2[i];
            diff3 += buf[i] != b3[i];
        }
    }
    T_CHECK(diff2 == 0u, "same seed, same script: %u samples differ", diff2);
    T_CHECK(diff3 > 0u, "another seed gave the same CLOUD sound");
}

/* the factory patches are in range */
static void test_factory(void)
{
    uint32_t k;
    for (k = 0; k < NPIQ_CLOUD_FACTORY; k++) {
        npiq_cloud_patch c = npiq_cloud_factory[k];
        T_CHECK(npiq_cloud_patch_clamp(&c) == 0, "factory patch %u out of range", k);
    }
}

/* AC-4: the worst case: 1/32 at 300 BPM, JITTER 100 %, RICOCHET on every step, a live note every call */
static void test_worst_bound(void)
{
    uint32_t k, c, worst = 0, t = 0;
    npiq_pattern_init(&P);
    P.trk[2].length = 64;
    P.trk[2].div = NPIQ_DIV_32;
    P.trk[2].jitter = 100;
    P.trk[2].live = 1;
    P.trk[2].rico.grav = 100;
    P.trk[2].rico.bounce = 35;             /* steep balls: bounces bunch up in a chunk */
    P.trk[2].rico.count = NPIQ_RICO_COUNT_MAX;
    for (k = 0; k < 64u; k++) {
        P.trk[2].step[k].on = 1;
        P.trk[2].step[k].note = (uint8_t)(40u + (k * 7u) % 40u);
        P.trk[2].step[k].vel = 100;
        P.trk[2].step[k].flags = NPIQ_STEP_RICOCHET;
    }
    npiq_init_instrument(&E, SEED, 30000u, &P);
    npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_GLASS);
    npiq_transport(&E, 1u);
    for (c = 0; c < 20000u; c++) {
        for (k = 0; k < NPIQ_ENGINE_CLOUD_LIVE_MAX; k++)   /* 3 keys a call: down on even calls, up on odd */
            push(&E, 80u + k, (c & 1u) ? 0u : 100u);
        ngot = 0;
        run_log(&E, 1u, &t);
        if (E.cloud_r.nev > worst) worst = E.cloud_r.nev;
        while (npiq_note_taken(&E, &(npiq_note_stamp){ 0 }))
            ;
    }
    printf("     worst case (1/32 at 300 BPM, JITTER 100 %%, RICOCHET 16 on every step, 3 keys a call): at most %u "
           "CLOUD events a chunk (bound %u), forced %u, dropped %u\n", worst, NPIQ_CLOUD_EV_MAX,
           E.cloud_r.offs_forced, E.cloud_r.dropped);
    T_CHECK(worst >= 7u, "at most %u CLOUD events a chunk: the test does not test the bound", worst);
    T_CHECK(worst <= NPIQ_CLOUD_EV_MAX && E.cloud_r.offs_forced == 0u && E.cloud_r.dropped == 0u &&
            E.cloud.refused == 0u, "bound broken: worst %u forced %u dropped %u refused %u", worst,
            E.cloud_r.offs_forced, E.cloud_r.dropped, E.cloud.refused);
}

int main(void)
{
    T_RUN(test_factory);
    T_RUN(test_default_silent);
    T_RUN(test_events_match_sequencer);
    T_RUN(test_handover_and_counter);
    T_RUN(test_pending_full);
    T_RUN(test_live_and_ownership);
    T_RUN(test_fm_cloud_independent);
    T_RUN(test_live_burst);
    T_RUN(test_stop_panic_handover);
    T_RUN(test_seed_and_transport);
    T_RUN(test_worst_bound);
    return T_EXIT();
}
