/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - MIDI (plan 07-03): see midi.h and docs/MIDI.md. */
#include "midi.h"

#include "../../core/util/hot.h"

/* the helpers stay functions of their own (NPIQ_NOINLINE): tools/cost/midi_cost.py bounds each one's loops */

/* kick, snare, closed hat, open hat, clap, low tom, high tom, click (decision 1) */
const uint8_t midi_kit_note[NPIQ_KIT_INSTR] = { 36u, 38u, 42u, 46u, 39u, 45u, 50u, 37u };

typedef char midi_ring_pow2[(MIDI_RING & (MIDI_RING - 1u)) == 0u ? 1 : -1];
typedef char midi_sfifo_pow2[(MIDI_SFIFO & (MIDI_SFIFO - 1u)) == 0u && MIDI_SFIFO >= 16u ? 1 : -1];
typedef char midi_kit_eight[NPIQ_KIT_INSTR == 8u ? 1 : -1];
/* every note owed fits in the ring with a message to spare: the offs always have their room */
typedef char midi_room[2u * MIDI_ASSOC + 2u * 8u + 3u < MIDI_RING ? 1 : -1];

#define CIN_OFF 0x8u
#define CIN_ON  0x9u
#define CIN_CC  0xBu
#define CIN_PC  0xCu
#define CIN_1B  0xFu
#define CIN_SC3 0x3u                     /* a three-byte system common message: SPP (plan 07-04) */

void midi_out_init(midi_out *o)
{
    uint32_t i, k;
    for (i = 0; i < MIDI_RING; i++) {
        o->ring[i].due = 0;
        o->ring[i].pkt = 0;
    }
    o->w = 0;
    o->r = 0;
    o->anchor_t = 0;
    o->anchor_f = 0;
    o->frames = 0;
    o->anchored = 0;
    o->playing = 0;
    for (k = 0; k < 2u; k++) {
        for (i = 0; i < MIDI_ASSOC; i++) {
            o->held_raw[k][i] = 0;
            o->held_sent[k][i] = 0;
        }
        o->nheld[k] = 0;
        for (i = 0; i < 8u; i++)
            o->short_gen[k][i] = 0;
        o->short_on[k] = 0;
    }
    for (i = 0; i < MIDI_SFIFO; i++) {
        o->sfifo[i].until = 0;
        o->sfifo[i].tk = 0;
        o->sfifo[i].gen = 0;
    }
    o->sh = 0;
    o->st = 0;
    o->nshort = 0;
    o->all_off_req = 0;
    o->all_off_seen = 0;
    o->forget_req = 0;
    o->forget_seen = 0;
    o->relocks = 0;
    o->lost_on = 0;
    o->lost_off = 0;
    o->orphans = 0;
    o->retrigs = 0;
    o->sent_pkts = 0;
    o->overheld = 0;
}

uint32_t midi_owed(const midi_out *o)
{
    return (uint32_t)o->nheld[0] + o->nheld[1] + o->nshort;
}

/* one packet at due; extra: the messages that must still fit behind it. A note on or a clock message keeps room for
 * every off owed once it is in, and for the Stop (FC) after them */
static NPIQ_NOINLINE int put(midi_out *o, uint32_t due, uint32_t pkt, uint32_t extra)
{
    uint32_t w = o->w, used = w - o->r;
    if (used + 1u + extra > MIDI_RING)
        return 0;
    o->ring[w & (MIDI_RING - 1u)].due = due;
    o->ring[w & (MIDI_RING - 1u)].pkt = pkt;
    NPIQ_BARRIER();                      /* the entry before the index (audit M2) */
    o->w = w + 1u;
    return 1;
}

/* a note off owed: it has its room (reserved), else it is lost, counted */
static NPIQ_NOINLINE void put_off(midi_out *o, uint32_t due, uint32_t ch, uint32_t note)
{
    if (!put(o, due, MIDI_PKT(CIN_OFF, 0x80u | ch, note, 0u), 0u))
        o->lost_off++;
}

static uint32_t short_note(uint32_t tr, uint32_t k)
{
    return tr == 0u ? midi_kit_note[k] : MIDI_TAPE_NOTE0 + k;
}

/* the KIT's or the TAPE's note k no longer owed */
static int short_clear(midi_out *o, uint32_t tr, uint32_t k)
{
    if (!((o->short_on[tr] >> k) & 1u))
        return 0;
    o->short_on[tr] = (uint8_t)(o->short_on[tr] & ~(1u << k));
    o->nshort--;
    return 1;
}

/* the FIFO's head out: its off at due (or at its own time: due 0 and own), if still live */
static NPIQ_NOINLINE void short_pop(midi_out *o, uint32_t due, int own)
{
    uint32_t h = o->sh & (MIDI_SFIFO - 1u), tr = o->sfifo[h].tk >> 3, k = o->sfifo[h].tk & 7u;
    o->sh++;
    if (o->sfifo[h].gen == o->short_gen[tr][k] && short_clear(o, tr, k))
        put_off(o, own ? o->sfifo[h].until : due, tr == 0u ? 0u : 3u, short_note(tr, k));
}

/* the KIT's and the TAPE's note offs due by `by`, in due order; all: every one, at by */
static NPIQ_NOINLINE void shorts_until(midi_out *o, uint32_t by, int all)
{
    while (o->sh != o->st) {
        if (!all && (int32_t)(o->sfifo[o->sh & (MIDI_SFIFO - 1u)].until - by) > 0)
            return;
        short_pop(o, by, !all);
    }
}

/* every note owed off at due (the pools' first, then the shorts') */
static NPIQ_NOINLINE void offs_all(midi_out *o, uint32_t due)
{
    uint32_t k, i;
    for (k = 0; k < 2u; k++) {
        for (i = 0; i < o->nheld[k]; i++)
            put_off(o, due, k + 1u, o->held_sent[k][i]);
        o->nheld[k] = 0;
    }
    shorts_until(o, due, 1);
}

static void held_drop(midi_out *o, uint32_t k, uint32_t i)
{
    uint32_t n = --o->nheld[k];
    o->held_raw[k][i] = o->held_raw[k][n];
    o->held_sent[k][i] = o->held_sent[k][n];
}

static NPIQ_NOINLINE void pool_on(midi_out *o, uint32_t due, uint32_t k, const npiq_midi_ent *x)
{
    int32_t s = (int32_t)x->note + x->semis;
    uint32_t sent = (uint32_t)(s < 0 ? 0 : (s > 127 ? 127 : s)), i, ch = k + 1u;
    for (i = 0; i < o->nheld[k];)        /* the same raw note or the same sent note: off first (audit M4) */
        if (o->held_raw[k][i] == x->note || o->held_sent[k][i] == sent) {
            put_off(o, due, ch, o->held_sent[k][i]);
            held_drop(o, k, i);
            o->retrigs++;
        } else
            i++;
    if (o->nheld[k] >= MIDI_ASSOC) {
        o->overheld++;
        o->lost_on++;
        return;
    }
    if (!put(o, due, MIDI_PKT(CIN_ON, 0x90u | ch, sent, x->vel ? x->vel : 1u), midi_owed(o) + 2u)) {
        o->lost_on++;
        return;
    }
    i = o->nheld[k]++;
    o->held_raw[k][i] = x->note;
    o->held_sent[k][i] = (uint8_t)sent;
}

static NPIQ_NOINLINE void pool_off(midi_out *o, uint32_t due, uint32_t k, const npiq_midi_ent *x)
{
    uint32_t i;
    for (i = 0; i < o->nheld[k]; i++)
        if (o->held_raw[k][i] == x->note) {
            put_off(o, due, k + 1u, o->held_sent[k][i]);
            held_drop(o, k, i);
            return;
        }
    o->orphans++;                        /* not owed: dropped (audit M4) */
}

static NPIQ_NOINLINE void short_on(midi_out *o, uint32_t due, uint32_t tr, uint32_t k, uint32_t vel)
{
    uint32_t ch = tr == 0u ? 0u : 3u, note = short_note(tr, k);
    if (short_clear(o, tr, k)) {         /* still owed: its off now, first */
        put_off(o, due, ch, note);
        o->retrigs++;
    }
    o->short_gen[tr][k]++;               /* its FIFO entry, if any, is dead */
    if (o->st - o->sh >= MIDI_SFIFO)
        short_pop(o, due, 0);            /* full (dead entries): the oldest off now */
    if (!put(o, due, MIDI_PKT(CIN_ON, 0x90u | ch, note, vel ? vel : 1u), midi_owed(o) + 2u)) {
        o->lost_on++;
        return;
    }
    o->short_on[tr] = (uint8_t)(o->short_on[tr] | (1u << k));
    o->nshort++;
    {
        uint32_t t = o->st++ & (MIDI_SFIFO - 1u);
        o->sfifo[t].until = due + MIDI_SHORT;
        o->sfifo[t].tk = (uint8_t)(tr << 3 | k);
        o->sfifo[t].gen = o->short_gen[tr][k];
    }
}

void midi_take(midi_out *o, const npiq_midi_tap *tap, uint32_t t24, uint32_t n, int playing)
{
    uint32_t i, base, req = o->all_off_req, fg = o->forget_req;
    int start = playing && !o->playing;
    if (!o->anchored || start) {         /* the line: anchored at the first call and at each start */
        o->anchor_t = t24;
        o->anchor_f = o->frames;
        o->anchored = 1;
    } else {
        uint32_t at = o->anchor_t + (o->frames - o->anchor_f) * MIDI_TICKS_PER_FRAME;
        int32_t off = (int32_t)(t24 - at);
        if (off > (int32_t)MIDI_RELOCK || off < -(int32_t)MIDI_RELOCK) {
            o->anchor_t = t24;
            o->anchor_f = o->frames;
            o->relocks++;
        }
    }
    base = o->anchor_t + (o->frames - o->anchor_f) * MIDI_TICKS_PER_FRAME + MIDI_L;   /* frame 0's due */
    if (fg != o->forget_seen) {
        o->forget_seen = fg;
        o->nheld[0] = o->nheld[1] = 0;
        o->short_on[0] = o->short_on[1] = 0;   /* their FIFO entries: no longer live */
        o->nshort = 0;
    }
    if (req != o->all_off_seen) {
        o->all_off_seen = req;
        offs_all(o, base);
    }
    for (i = 0; i < tap->n; i++) {
        const npiq_midi_ent *x = &tap->e[i];
        uint32_t due = base + x->frame * MIDI_TICKS_PER_FRAME, tr = x->kind & NPIQ_MIDI_TRACK;
        shorts_until(o, due, 0);
        if (x->kind & NPIQ_MIDI_PULSE) {
            if (x->kind & NPIQ_MIDI_START)
                (void)put(o, due, MIDI_RT(0xFAu), midi_owed(o) + 1u);
            if (!put(o, due, MIDI_RT(0xF8u), midi_owed(o) + 1u))
                o->lost_on++;
            continue;
        }
        if (x->kind & NPIQ_MIDI_EXT)
            continue;                    /* came in by MIDI: never echoed (decision 3) */
        if (tr == NPIQ_TRACK_FM || tr == NPIQ_TRACK_CLOUD) {
            if (x->kind & NPIQ_MIDI_ON)
                pool_on(o, due, tr - 1u, x);
            else
                pool_off(o, due, tr - 1u, x);
        } else if (x->kind & NPIQ_MIDI_ON) {
            if (tr == NPIQ_TRACK_KIT)
                short_on(o, due, 0u, x->note & 7u, x->vel);
            else
                short_on(o, due, 1u, (uint32_t)(x->note - 48u) & 7u, x->vel);
        }
    }
    o->frames += n;
    shorts_until(o, base + n * MIDI_TICKS_PER_FRAME, 0);
    if (!playing && o->playing) {        /* stopped: every note off, then Stop (S1) */
        uint32_t end = base + n * MIDI_TICKS_PER_FRAME;
        offs_all(o, end);
        (void)put(o, end, MIDI_RT(0xFCu), 0u);
    }
    o->playing = (uint8_t)(playing != 0);
}

int midi_peek(midi_out *o, uint32_t now, uint32_t *pkt)
{
    const midi_slot *s;
    uint32_t r = o->r;
    if (r == o->w)
        return 0;
    NPIQ_BARRIER();                      /* the index before the entry */
    s = &o->ring[r & (MIDI_RING - 1u)];
    if ((int32_t)(s->due - now) > 0)
        return 0;
    *pkt = s->pkt;
    return 1;
}

void midi_pop(midi_out *o)
{
    NPIQ_BARRIER();
    o->r = o->r + 1u;
    o->sent_pkts++;
}

void midi_all_off(midi_out *o)
{
    o->all_off_req = o->all_off_req + 1u;
}

void midi_forget(midi_out *o)
{
    o->forget_req = o->forget_req + 1u;
}

/* ---- in ---- */
midi_in_msg midi_parse(uint32_t pkt)
{
    midi_in_msg m;
    uint32_t cin = pkt & 0xFu, st = (pkt >> 8) & 0xFFu, a = (pkt >> 16) & 0xFFu, b = (pkt >> 24) & 0xFFu;
    m.kind = MIDI_IN_OTHER;
    m.ch = (uint8_t)(st & 0xFu);
    m.a = (uint8_t)(a & 0x7Fu);
    m.b = (uint8_t)(b & 0x7Fu);
    if (cin == CIN_1B && st >= 0xF8u) {
        m.kind = MIDI_IN_RT;
        m.ch = 0;
        m.a = (uint8_t)st;
        m.b = 0;
        return m;
    }
    if (cin == CIN_SC3 && st == 0xF2u) {   /* Song Position Pointer: sixteenths = a | b << 7 */
        if (a <= 0x7Fu && b <= 0x7Fu) {
            m.kind = MIDI_IN_SPP;
            m.ch = 0;
        }
        return m;
    }
    if ((st >> 4) != cin || a > 0x7Fu || (cin != CIN_PC && b > 0x7Fu))
        return m;
    if (cin == CIN_ON)
        m.kind = b ? MIDI_IN_ON : MIDI_IN_OFF;
    else if (cin == CIN_OFF)
        m.kind = MIDI_IN_OFF;
    else if (cin == CIN_CC)
        m.kind = MIDI_IN_CC;
    else if (cin == CIN_PC) {
        m.kind = MIDI_IN_PC;
        m.b = 0;
    }
    return m;
}

int midi_kit_inst(uint32_t note)
{
    uint32_t i;
    for (i = 0; i < NPIQ_KIT_INSTR; i++)
        if (midi_kit_note[i] == note)
            return (int)i;
    return -1;
}

/* ---- the CC map ---- */
midi_cc_target midi_cc_of(uint32_t ch, uint32_t cc)
{
    midi_cc_target t;
    t.kind = MIDI_CC_NONE;
    t.track = (uint8_t)(ch < NPIQ_TRACKS ? ch : 0u);
    t.inst = 0;
    if (cc == 14u)
        t.kind = MIDI_CC_WEAR;
    else if (cc == 15u)
        t.kind = MIDI_CC_MORPH;
    if (t.kind != MIDI_CC_NONE) {
        t.track = 0;
        return t;
    }
    if (ch >= NPIQ_TRACKS)
        return t;
    if (cc == 20u)
        t.kind = MIDI_CC_DRAG;
    else if (cc == 21u)
        t.kind = MIDI_CC_JITTER;
    else if (cc == 22u && (ch == NPIQ_TRACK_FM || ch == NPIQ_TRACK_CLOUD))
        t.kind = MIDI_CC_CENTS;
    else if (cc == 23u)
        t.kind = MIDI_CC_MUTE;
    else if (cc == 123u)
        t.kind = MIDI_CC_ALLOFF;
    else if (ch == NPIQ_TRACK_KIT && cc >= 102u && cc <= 117u) {
        t.kind = cc < 110u ? MIDI_CC_IDRAG : MIDI_CC_IJITTER;
        t.inst = (uint8_t)((cc - 102u) & 7u);
    }
    return t;
}

void midi_cc_number(const midi_cc_target *t, uint32_t *ch, uint32_t *cc)
{
    static const uint8_t num[] = { 0u, 20u, 21u, 22u, 23u, 102u, 110u, 14u, 15u, 123u };
    *ch = t->kind == MIDI_CC_WEAR || t->kind == MIDI_CC_MORPH ? 0u : t->track;
    *cc = t->kind < sizeof num ? num[t->kind] + (t->kind == MIDI_CC_IDRAG || t->kind == MIDI_CC_IJITTER ? t->inst : 0u)
                               : 0u;
}

int32_t midi_centre_in(uint32_t v, int32_t reach)
{
    if (v > 127u)
        v = 127u;
    if (reach <= 0)
        return 0;
    if (v >= 64u)
        return (int32_t)(((v - 64u) * (uint32_t)reach + 31u) / 63u);
    return -(int32_t)(((64u - v) * (uint32_t)reach + 32u) / 64u);
}

uint32_t midi_centre_out(int32_t x, int32_t reach)
{
    uint32_t r, d;
    if (reach <= 0)
        return 64u;
    r = (uint32_t)reach;
    if (x >= 0) {
        d = ((uint32_t)x * 63u + r / 2u) / r;
        return d > 63u ? 127u : 64u + d;
    }
    d = ((uint32_t)(-x) * 64u + r / 2u) / r;
    return d > 64u ? 0u : 64u - d;
}

uint32_t midi_span_in(uint32_t v, uint32_t max)
{
    if (v > 127u)
        v = 127u;
    return (v * max + 63u) / 127u;
}

uint32_t midi_span_out(uint32_t x, uint32_t max)
{
    if (max == 0u)
        return 0u;
    if (x > max)
        x = max;
    return (x * 127u + max / 2u) / max;
}
