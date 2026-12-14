/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the engine. Probe mode: probe -> output stage (plan 02-01). Instrument mode: sequencer -> KIT ->
 * output stage, the pattern handed over at a block start (docs/CORE.md). npiq_render runs in the audio interrupt
 * on the target; the npiq_edit_* and transport calls run in the main loop. */
#include "npiq.h"
#include "mix/out.h"

typedef char npiq_engine_ev_fits[NPIQ_ENGINE_EV_MAX <= 64u ? 1 : -1];   /* an event index fits in 7 bits */
typedef char npiq_engine_idx_fits[2u * NPIQ_ENGINE_EV_MAX <= 255u ? 1 : -1];   /* the runs' starts fit uint8 */

static void zero(void *p, uint32_t n)
{
    volatile uint8_t *b = (volatile uint8_t *)p;   /* no memset: core/ links no libc (init only) */
    uint32_t i;
    for (i = 0; i < n; i++)
        b[i] = 0;
}

void npiq_init(npiq_engine *e, uint32_t seed)
{
    e->mode = NPIQ_MODE_PROBE;
    npiq_probe_init(&e->probe, seed);
}

void npiq_init_instrument(npiq_engine *e, uint32_t seed, uint32_t bpm100, const npiq_pattern *p)
{
    uint32_t t;
    zero(e, (uint32_t)sizeof *e);
    e->mode = NPIQ_MODE_INSTRUMENT;
    e->seed = seed;
    npiq_probe_init(&e->probe, seed);
    if (p) {
        npiq_pattern_copy(&e->pat[0], p);
        npiq_pattern_copy(&e->pat[1], p);
    } else {
        npiq_pattern_init(&e->pat[0]);
        npiq_pattern_init(&e->pat[1]);
    }
    npiq_seq_init(&e->seq, &e->pat[0], bpm100);
    npiq_kit_init(&e->kit, seed);
    npiq_kit_use(&e->kit, e->pat[0].kit);
    for (t = 0; t < NPIQ_TRACKS; t++)
        e->playhead[t] = NPIQ_PLAYHEAD_NONE;
    for (t = 0; t < NPIQ_VOICES; t++)
        e->rico_k[t] = NPIQ_RICO_K_NONE;
}

/* ---- the render's side ---- */

/* a published pattern becomes the live one: a pointer swap, then the acknowledgement (one word) */
NPIQ_INLINE void take_pattern(npiq_engine *e)
{
    uint32_t pub = e->published;
    if (pub != e->ack) {
        uint32_t l = e->live ^ 1u;
        NPIQ_BARRIER();
        e->seq.pat = &e->pat[l];
        npiq_kit_use(&e->kit, e->pat[l].kit);
        e->live = l;
        NPIQ_BARRIER();
        e->ack = pub;
    }
}

NPIQ_INLINE void take_transport(npiq_engine *e)
{
    uint32_t want = e->play_req != 0u, t;
    if (want == e->playing)
        return;
    if (want) {
        npiq_seq_restart(&e->seq);
        npiq_kit_reseed(&e->kit, e->seed);
        for (t = 0; t < NPIQ_VOICES; t++)
            e->rico_k[t] = NPIQ_RICO_K_NONE;
    } else {
        npiq_seq_stop(&e->seq);
        for (t = 0; t < NPIQ_TRACKS; t++)
            e->playhead[t] = NPIQ_PLAYHEAD_NONE;
    }
    e->playing = want;
}

/* a panic (after take_transport, which has stopped the sequencer: npiq_panic lowers play_req first): every KIT
 * sound fades out over 32 samples */
NPIQ_INLINE void take_panic(npiq_engine *e)
{
    uint32_t p = e->panic_req;
    if (p != e->panic_ack) {
        npiq_kit_silence(&e->kit);
        e->note_tail = e->note_head;       /* notes pushed before the panic never sound */
        e->panic_ack = p;
    }
}

/* the live notes, at a call start (after the pattern, the transport and a panic): in push order, at most
 * NPIQ_NOTE_PER_CALL notes (any TRACK) and one per KIT voice; the first that must wait stops the take (later ones wait too). A KIT note
 * becomes a hit at offset 0 of the first chunk and ends its voice's ball, as a step's hit does. Each taken note's stamp
 * goes back; with the stamp ring full it is counted lost. Bounded by the queue's size, whatever the UI wrote. */
NPIQ_INLINE void take_notes(npiq_engine *e)
{
    uint32_t head = e->note_head, tail = e->note_tail, used = 0, k, taken = 0;
    e->nlive = 0;
    if (head == tail)
        return;
    NPIQ_BARRIER();                        /* the entries before the index that published them */
    for (k = 0; k < NPIQ_NOTE_QUEUE && tail != head && taken < NPIQ_NOTE_PER_CALL; k++) {
        const npiq_note *q = &e->note_q[tail & (NPIQ_NOTE_QUEUE - 1u)];
        uint32_t t = q->track & 3u, inst = q->inst & (NPIQ_KIT_INSTR - 1u), sh = e->stamp_head;
        if (t == NPIQ_TRACK_KIT) {
            npiq_event *ev = &e->ev[e->nlive];   /* ev is free until the first chunk */
            if (used & (1u << inst))
                break;
            used |= 1u << inst;
            ev->offset = 0;
            ev->track = (uint8_t)t;
            ev->inst = (uint8_t)inst;
            ev->note = q->note;
            ev->vel = (uint8_t)(q->vel < 1u ? 1u : (q->vel > 127u ? 127u : q->vel));
            ev->step = 0xFFu;
            ev->bounce = 0;
            ev->cents = 0;
            ev->dev = 0;
            e->nlive++;
            npiq_seq_cut_ball(&e->seq, inst);
            e->rico_k[inst] = 0;           /* the voice's last sound is this hit (its ball is cut) */
        }
        if (sh - e->stamp_tail >= NPIQ_NOTE_QUEUE) {
            e->stamp_lost = e->stamp_lost + 1u;
        } else {
            npiq_note_stamp *st = &e->stamp_q[sh & (NPIQ_NOTE_QUEUE - 1u)];
            st->id = q->id;
            st->track = (uint8_t)t;
            st->inst = (uint8_t)inst;
            st->note = q->note;
            st->playing = (uint8_t)(e->playing != 0u);
            if (e->playing) {
                npiq_where w;
                npiq_seq_where(&e->seq, t, &w);
                st->pos = w.pos;
                st->len = w.len;
                st->div = w.div;
                st->dev = w.dev;
                st->half = w.half;
            } else {
                st->pos = 0;
                st->len = 0;
                st->div = 0;
                st->dev = 0;
                st->half = 0;
            }
            st->pad = 0;
            NPIQ_BARRIER();                /* the stamp before the index that publishes it */
            e->stamp_head = sh + 1u;
        }
        tail++;
        taken++;
    }
    NPIQ_BARRIER();                        /* done reading the entries before handing them back */
    e->note_tail = tail;
}

/* one chunk (m <= NPIQ_ENGINE_CHUNK) of the instrument: the events, the KIT cut at each one, the output stage */
NPIQ_INLINE void instrument_chunk(npiq_engine *e, int32_t *lr, uint32_t m, float gain)
{
    float *mix = e->mix;
    uint32_t ne = e->nlive, nl = e->nlive, k, v;   /* this call's live hits are ev[0..nl) (first chunk only) */

    e->nlive = 0;
    e->live_hits += nl;
    if (e->playing)
        ne += npiq_seq_block(&e->seq, m, &e->ev[nl], NPIQ_ENGINE_EV_MAX - nl);
    for (k = nl; k < ne; k++) {                /* the words the UI reads (the sequencer's events) */
        const npiq_event *ev = &e->ev[k];
        if (ev->bounce == 0u)
            e->playhead[ev->track] = ev->step;
        e->rico_k[ev->track == NPIQ_TRACK_KIT ? (ev->inst & (NPIQ_KIT_INSTR - 1u)) : NPIQ_KIT_INSTR + ((ev->track - 1u) & 3u)]
            = ev->bounce;
        if (ev->track == NPIQ_TRACK_KIT) {
            e->kit_dev = ev->dev;
            e->inst_dev[ev->inst & (NPIQ_KIT_INSTR - 1u)] = ev->dev;
            e->kit_hits = e->kit_hits + 1u;
            e->inst_hits[ev->inst & (NPIQ_KIT_INSTR - 1u)] = e->inst_hits[ev->inst & (NPIQ_KIT_INSTR - 1u)] + 1u;
        }
    }
    e->events += ne - nl;
    /* the KIT one voice at a time, in instrument order (each frame gets its voices added in the same order as one
     * frame at a time: the same result, bit for bit), each cut only at its own hits, and the open hat also where a
     * closed hat chokes it. The KIT's events are first sorted by voice (a stable counting sort, so same-sample ties
     * keep the sequencer's order): each voice then reads only its own */
    {
        uint8_t idx[2u * NPIQ_ENGINE_EV_MAX], first[NPIQ_KIT_INSTR + 1u];   /* each event at most twice: no overflow
                                                                             * whatever the events (a tempo jump) */
        uint32_t i;
        for (v = 0; v <= NPIQ_KIT_INSTR; v++)
            first[v] = 0;
        for (k = 0; k < ne; k++) {            /* how many each voice gets: first[v + 1] */
            const npiq_event *ev = &e->ev[k];
            if (ev->track != NPIQ_TRACK_KIT)
                continue;
            first[(ev->inst & 7u) + 1u]++;
            if (ev->inst == NPIQ_KIT_CHAT)
                first[NPIQ_KIT_OHAT + 1u]++;
        }
        for (v = 0; v < NPIQ_KIT_INSTR; v++)  /* where each voice's run starts */
            first[v + 1u] = (uint8_t)(first[v + 1u] + first[v]);
        {
            uint8_t at[NPIQ_KIT_INSTR];
            for (v = 0; v < NPIQ_KIT_INSTR; v++)
                at[v] = first[v];
            for (k = 0; k < ne; k++) {        /* each event into its voice's run; a closed hat's also as a choke */
                const npiq_event *ev = &e->ev[k];
                uint32_t w = ev->inst & 7u;
                if (ev->track != NPIQ_TRACK_KIT)
                    continue;
                if (w == NPIQ_KIT_CHAT || w == NPIQ_KIT_OHAT) {   /* the open hat's run keeps hits and chokes in order */
                    if (w == NPIQ_KIT_CHAT)
                        idx[at[NPIQ_KIT_CHAT]++] = (uint8_t)k;
                    idx[at[NPIQ_KIT_OHAT]++] = (uint8_t)(k | (w == NPIQ_KIT_CHAT ? 0x80u : 0u));
                    continue;
                }
                idx[at[w]++] = (uint8_t)k;
            }
        }
        /* one run a voice, in instrument order, each calling its voice's own function (no dispatch: a chain of 8
         * compiles to a jump table make cost cannot follow) */
#define VOICE_RUN(inst, render)                                                    \
        {                                                                          \
            uint32_t pos = 0;                                                      \
            for (i = first[inst]; i < first[(inst) + 1u]; i++) {                   \
                const npiq_event *ev = &e->ev[idx[i] & 0x7Fu];                     \
                if (ev->offset > pos) {                                            \
                    render(&e->kit, &mix[2u * pos], ev->offset - pos);             \
                    pos = ev->offset;                                              \
                }                                                                  \
                if (idx[i] & 0x80u)                                                \
                    npiq_kit_choke(&e->kit);                                       \
                else                                                               \
                    npiq_kit_hit(&e->kit, inst, ev->vel, ev->cents);               \
            }                                                                      \
            if (m > pos)                                                           \
                render(&e->kit, &mix[2u * pos], m - pos);                          \
        }
        VOICE_RUN(NPIQ_KIT_KICK, npiq_kit_kick)
        VOICE_RUN(NPIQ_KIT_SNARE, npiq_kit_snare)
        VOICE_RUN(NPIQ_KIT_CHAT, npiq_kit_chat)
        VOICE_RUN(NPIQ_KIT_OHAT, npiq_kit_ohat)
        VOICE_RUN(NPIQ_KIT_CLAP, npiq_kit_clap)
        VOICE_RUN(NPIQ_KIT_LTOM, npiq_kit_ltom)
        VOICE_RUN(NPIQ_KIT_HTOM, npiq_kit_htom)
        VOICE_RUN(NPIQ_KIT_CLICK, npiq_kit_click)
#undef VOICE_RUN
    }
    npiq_out_block(mix, lr, 2u * m, gain);
}

NPIQ_HOT void npiq_render(npiq_engine *e, int32_t *lr, uint32_t n, uint32_t master_q12)
{
    float gain = npiq_out_gain(master_q12);   /* once per call, like fm1-base's template */
    uint32_t i;

    if (e->mode == NPIQ_MODE_INSTRUMENT) {
        if (n == 0u)
            return;
        take_pattern(e);
        take_transport(e);
        take_panic(e);
        take_notes(e);
        while (n > 0u) {
            uint32_t m = n < NPIQ_ENGINE_CHUNK ? n : NPIQ_ENGINE_CHUNK;
            instrument_chunk(e, lr, m, gain);
            lr += 2u * m;
            n -= m;
        }
        return;
    }
    for (i = 0u; i < n; i++) {
        float l, r;
        npiq_probe_tick(&e->probe, &l, &r);
        lr[2u * i]      = npiq_out_sample(l, gain);
        lr[2u * i + 1u] = npiq_out_sample(r, gain);
    }
}

/* ---- the UI's side ---- */

int npiq_note_push(npiq_engine *e, const npiq_note *n)
{
    uint32_t h = e->note_head;
    npiq_note *q;
    if (h - e->note_tail >= NPIQ_NOTE_QUEUE) {
        e->note_full++;
        return -1;
    }
    q = &e->note_q[h & (NPIQ_NOTE_QUEUE - 1u)];
    q->track = n->track;
    q->inst = n->inst;
    q->note = n->note;
    q->vel = n->vel;
    q->id = n->id;
    NPIQ_BARRIER();                        /* the note before the index that publishes it */
    e->note_head = h + 1u;
    return 0;
}

int npiq_note_taken(npiq_engine *e, npiq_note_stamp *out)
{
    uint32_t t = e->stamp_tail;
    const npiq_note_stamp *s;
    if (t == e->stamp_head)
        return 0;
    NPIQ_BARRIER();
    s = &e->stamp_q[t & (NPIQ_NOTE_QUEUE - 1u)];
    out->id = s->id;
    out->track = s->track;
    out->inst = s->inst;
    out->note = s->note;
    out->playing = s->playing;
    out->pos = s->pos;
    out->len = s->len;
    out->div = s->div;
    out->pad = 0;
    out->dev = s->dev;
    out->half = s->half;
    NPIQ_BARRIER();                        /* read before the slot is handed back */
    e->stamp_tail = t + 1u;
    return 1;
}

uint32_t npiq_note_lost(const npiq_engine *e)
{
    return e->stamp_lost;
}

uint32_t npiq_edit_state(const npiq_engine *e)
{
    if (!e->edit_pending)
        return NPIQ_EDIT_EDITABLE;
    return e->ack == e->published ? (uint32_t)NPIQ_EDIT_STALE : (uint32_t)NPIQ_EDIT_PENDING;
}

npiq_pattern *npiq_edit_begin(npiq_engine *e)
{
    if (e->edit_pending)
        return 0;
    return &e->pat[e->live ^ 1u];
}

int npiq_edit_publish(npiq_engine *e)
{
    if (e->edit_pending)
        return -1;
    e->edit_pending = 1u;
    NPIQ_BARRIER();                        /* every store into the pattern before the word that publishes it */
    e->published = e->published + 1u;
    return 0;
}

int npiq_edit_sync(npiq_engine *e)
{
    uint32_t l;
    if (!e->edit_pending)
        return 0;
    if (e->ack != e->published)
        return -1;
    NPIQ_BARRIER();
    l = e->live;
    npiq_pattern_copy(&e->pat[l ^ 1u], &e->pat[l]);
    e->edit_pending = 0u;
    return 0;
}

const npiq_pattern *npiq_edit_view(const npiq_engine *e)
{
    uint32_t a, l;
    if (!e->edit_pending)
        return &e->pat[e->live ^ 1u];      /* no publish in flight: live does not move */
    do {                                   /* the render may swap between the reads: read until ack is steady */
        a = e->ack;
        l = e->live;
    } while (a != e->ack);
    /* taken (ack = published): the published buffer is now live; otherwise it is still the other one */
    return a == e->published ? &e->pat[l] : &e->pat[l ^ 1u];
}

const npiq_pattern *npiq_live_pattern(const npiq_engine *e)
{
    return &e->pat[e->live];
}

void npiq_transport(npiq_engine *e, uint32_t play)
{
    e->play_req = play != 0u;
}

void npiq_panic(npiq_engine *e)
{
    e->play_req = 0u;
    NPIQ_BARRIER();                        /* stopped before the panic is seen: no new hit after the fade */
    e->panic_req = e->panic_req + 1u;
}

void npiq_set_bpm(npiq_engine *e, uint32_t bpm100)
{
    npiq_seq_set_bpm(&e->seq, bpm100);
}
