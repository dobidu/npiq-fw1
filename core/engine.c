/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the engine. Probe mode: probe -> output stage (plan 02-01). Instrument mode: sequencer -> KIT ->
 * output stage, the pattern handed over at a block start (docs/CORE.md). npiq_render runs in the audio interrupt
 * on the target; the npiq_edit_* and transport calls run in the main loop. */
#include "npiq.h"
#include "mix/out.h"

typedef char npiq_engine_ev_fits[NPIQ_ENGINE_EV_MAX <= 64u ? 1 : -1];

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
        e->panic_ack = p;
    }
}

/* one chunk (m <= NPIQ_ENGINE_CHUNK) of the instrument: the events, the KIT cut at each one, the output stage */
NPIQ_INLINE void instrument_chunk(npiq_engine *e, int32_t *lr, uint32_t m, float gain)
{
    float *mix = e->mix;
    uint32_t ne = 0, k, at = 0;

    if (e->playing)
        ne = npiq_seq_block(&e->seq, m, e->ev, NPIQ_ENGINE_EV_MAX);
    for (k = 0; k < ne; k++) {
        const npiq_event *ev = &e->ev[k];
        if (ev->bounce == 0u)
            e->playhead[ev->track] = ev->step;
        if (ev->track != NPIQ_TRACK_KIT)
            continue;                      /* no sound of its own yet: no cut in the KIT's render */
        if (ev->offset > at) {             /* the KIT renders up to the hit, which then starts on its sample */
            npiq_kit_render_add(&e->kit, &mix[2u * at], ev->offset - at);
            at = ev->offset;
        }
        npiq_kit_trigger(&e->kit, ev->inst, ev->vel, ev->cents);
        e->kit_dev = ev->dev;
        e->inst_dev[ev->inst & (NPIQ_KIT_INSTR - 1u)] = ev->dev;
        e->kit_hits = e->kit_hits + 1u;
    }
    if (m > at)
        npiq_kit_render_add(&e->kit, &mix[2u * at], m - at);
    e->events += ne;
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
