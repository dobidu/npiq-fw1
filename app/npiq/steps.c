/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - STEPS mode (steps.h). */
#include "steps.h"
#include "live.h"

static const uint8_t white_k[STEPS_PAGE] = STEPS_WHITE_KEYS;
static const uint8_t black_k[STEPS_BLACK] = STEPS_BLACK_KEYS;

static int32_t clamp32(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static uint32_t len_of(const npiq_pattern *p, uint32_t t)
{
    uint32_t l = p->trk[t].length;
    return l == 0u ? 1u : (l > NPIQ_STEPS_MAX ? NPIQ_STEPS_MAX : l);
}

static uint32_t pages_of(uint32_t len)
{
    if (len == 0u)
        len = 1u;
    if (len > NPIQ_STEPS_MAX)
        len = NPIQ_STEPS_MAX;
    return (len + STEPS_PAGE - 1u) / STEPS_PAGE;
}

void steps_init(steps_state *st)
{
    static const steps_state zero;
    *st = zero;
    st->mode = STEPS_MODE_STEPS;
    st->type = STEPS_TYPE_MONO;
    st->held = -1;
}

/* ------------------------------------------------------------------ queue --- */
static int push(steps_state *st, uint32_t kind, uint32_t t, uint32_t s, int32_t value)
{
    steps_op *o;
    if (st->count >= STEPS_QUEUE) {
        st->refused++;                   /* never overwrites a queued edit */
        return 0;
    }
    o = &st->q[(st->head + st->count) % STEPS_QUEUE];
    o->kind = (uint8_t)kind;
    o->track = (uint8_t)t;
    o->step = (uint8_t)s;
    o->inst = st->inst;
    o->type = st->type;
    o->note = 0;
    o->len = o->div = 0;
    o->pad = 0;
    o->dev = o->half = 0;
    o->value = (int16_t)clamp32(value, -32767, 32767);
    st->count++;
    return 1;
}

int steps_record(steps_state *st, uint32_t t, uint32_t pos, uint32_t inst, uint32_t note, uint32_t len, uint32_t div,
                 int32_t dev, int32_t half)
{
    steps_op *o;
    if (!push(st, STEPS_OP_RECORD, t, pos, 0))
        return 0;
    o = &st->q[(st->head + st->count - 1u) % STEPS_QUEUE];
    o->inst = (uint8_t)(inst & 7u);
    o->type = STEPS_TYPE_MONO;
    o->note = (uint8_t)(note > 127u ? 127u : note);
    o->len = (uint8_t)len;
    o->div = (uint8_t)div;
    o->dev = dev;
    o->half = half;
    return 1;
}

/* ------------------------------------------------------------------- keys --- */
void steps_cancel_hold(steps_state *st)
{
    st->held = -1;
    st->held_used = 0;
}

void steps_toggle_mode(steps_state *st)
{
    st->mode = st->mode == STEPS_MODE_STEPS ? STEPS_MODE_KEYS : STEPS_MODE_STEPS;
    steps_cancel_hold(st);
}

int steps_page(steps_state *st, int d, uint32_t len)
{
    int32_t last = (int32_t)pages_of(len) - 1, p = clamp32((int32_t)st->page + d, 0, last);
    if (p == st->page)
        return 0;
    st->page = (uint8_t)p;
    steps_cancel_hold(st);
    return 1;
}

void steps_fit(steps_state *st, uint32_t len)
{
    uint32_t last = pages_of(len) - 1u;
    if (st->page > last) {
        st->page = (uint8_t)last;
        steps_cancel_hold(st);
    }
}

void steps_inst(steps_state *st, int e)
{
    int32_t i = clamp32((int32_t)st->inst + e, 0, (int32_t)NPIQ_KIT_INSTR - 1);
    if (i != st->inst) {
        st->inst = (uint8_t)i;
        steps_cancel_hold(st);
    }
}

static int white_index(uint32_t k)
{
    int i;
    for (i = 0; i < (int)STEPS_PAGE; i++)
        if (white_k[i] == k)
            return i;
    return -1;
}

static int black_index(uint32_t k)
{
    int i;
    for (i = 0; i < STEPS_BLACK; i++)
        if (black_k[i] == k)
            return i;
    return -1;
}

int steps_keys(steps_state *st, uint32_t keys, int rec_held, uint8_t *focus, const uint8_t len[NPIQ_TRACKS])
{
    uint32_t up = st->keys & ~keys, down = keys & ~st->keys, k;
    int changed = 0;
    st->keys = keys;
    if (st->mode != STEPS_MODE_STEPS)
        return 0;
    /* releases first, in key order: only the held key's release toggles, and only if no encoder turned meanwhile */
    for (k = 0; k < 32u; k++) {
        int w;
        if (!(up >> k & 1u) || (w = white_index(k)) < 0 || w != st->held)
            continue;
        if (!st->held_used)
            changed |= push(st, STEPS_OP_TOGGLE, st->held_track, st->held_step, 0);
        steps_cancel_hold(st);
        changed = 1;
    }
    /* then presses, in key order (none under FX's LAYER: the app takes white key 1 as a PUMP hit) */
    for (k = 0; k < 32u && !st->fx_down; k++) {
        int w, b;
        if (!(down >> k & 1u))
            continue;
        if ((w = white_index(k)) >= 0) {
            uint32_t t = *focus < NPIQ_TRACKS ? *focus : 0u, s = st->page * STEPS_PAGE + (uint32_t)w;
            if (st->held >= 0 || s >= len[t])
                continue;                /* a second key while one is held, or past the length: ignored */
            if (rec_held) {
                changed |= push(st, STEPS_OP_LOCK_CLEAR, t, s, 0);
                continue;
            }
            st->held = (int8_t)w;
            st->held_used = 0;
            st->held_track = (uint8_t)t;
            st->held_step = (uint8_t)s;
            changed = 1;
        } else if ((b = black_index(k)) >= 0) {
            if (b <= STEPS_B_OP4 && rec_held) {   /* REC's LAYER (plan 07-01): the TRACK's mute, nothing else */
                st->mute_req ^= (uint8_t)(1u << b);
                changed = 1;
            } else if (b == STEPS_B_OP5 || b == STEPS_B_OP6) {
                if (!rec_held)                    /* REC + OP5 / OP6: nothing */
                    st->scene_req = (uint8_t)(b == STEPS_B_OP5 ? 1u : 2u);
            } else if (b <= STEPS_B_OP4) {
                if (*focus != b) {
                    *focus = (uint8_t)b;
                    steps_cancel_hold(st);
                    steps_fit(st, len[b]);
                    changed = 1;
                }
            } else if (b == STEPS_B_MONO || b == STEPS_B_RICO) {
                uint8_t ty = b == STEPS_B_MONO ? STEPS_TYPE_MONO : STEPS_TYPE_RICO;
                changed |= ty != st->type;
                st->type = ty;
            }
        }
    }
    return changed;
}

int steps_step_on(const npiq_pattern *p, uint32_t t, uint32_t s, uint32_t inst)
{
    const npiq_step *x;
    if (t >= NPIQ_TRACKS || s >= NPIQ_STEPS_MAX)
        return 0;
    x = &p->trk[t].step[s];
    if (!x->on)
        return 0;
    return t == NPIQ_TRACK_KIT ? (int)(x->kit >> (inst & 7u) & 1u) : 1;
}

int steps_held_on(const steps_state *st, const npiq_pattern *p)
{
    return st->mode == STEPS_MODE_STEPS && st->held >= 0 &&
           steps_step_on(p, st->held_track, st->held_step, st->inst);
}

int steps_turn(steps_state *st, const npiq_pattern *view, int knob, int e)
{
    if (st->held < 0 || st->mode != STEPS_MODE_STEPS || e == 0)
        return 0;
    st->held_used = 1;                   /* the hold was a lock gesture: no toggle at the release */
    if (!steps_held_on(st, view))
        return 0;
    if (knob == STEPS_KNOB_LOCK)
        (void)push(st, STEPS_OP_LOCK_ADD, st->held_track, st->held_step, e);
    else if (knob == STEPS_KNOB_CHANCE)
        (void)push(st, STEPS_OP_CHANCE_ADD, st->held_track, st->held_step, e);
    else
        return 0;
    return 1;
}

/* ------------------------------------------------------------------ locks --- */
int32_t steps_lock10(const npiq_pattern *p, uint32_t t, uint32_t s)
{
    const npiq_track_cfg *c = &p->trk[t];
    uint32_t i;
    for (i = 0; i < c->nlocks; i++)
        if (c->lock[i].step == s && c->lock[i].param == NPIQ_LOCK_TIME)
            return c->lock[i].value;
    return STEPS_LOCK_NONE;
}

/* the DRAG of a hit of TRACK t (instrument inst on the KIT), tenths of ms, before the sequencer's clamp */
static int32_t drag_sum10(const npiq_pattern *p, uint32_t t, uint32_t inst)
{
    return p->trk[t].drag10 + (t == NPIQ_TRACK_KIT ? p->kit_drag10[inst & 7u] : 0);
}

/* the smallest lock (tenths of ms, toward zero) the sequencer turns into at least `samples` (the same sign) */
static int32_t ms10_reaching(int32_t samples)
{
    int32_t c = live_ms10(samples), s = samples >= 0 ? 1 : -1;
    while (s * npiq_seq_ms10_to_samples(c) < s * samples)
        c += s;
    while (c != 0 && s * npiq_seq_ms10_to_samples(c - s) >= s * samples)
        c -= s;
    return c;
}

/* the lock's reach for half a step of `half` samples: DRAG (held within half a step, in samples as the sequencer holds
 * it) + lock reaches half a step exactly, and no further (core/seq dev_of clamps the sum: a lock past it would be dead
 * travel). The one reach for LOCK_ADD and RECORD. */
static int32_t reach_half(const npiq_pattern *p, uint32_t t, uint32_t inst, int32_t half, int32_t *lo, int32_t *hi)
{
    int32_t drag = clamp32(npiq_seq_ms10_to_samples(drag_sum10(p, t, inst)), -half, half);
    *lo = ms10_reaching(-half - drag);
    *hi = ms10_reaching(half - drag);
    return drag;
}

static void lock_reach(const npiq_pattern *p, uint32_t t, uint32_t inst, uint32_t bpm100, int32_t *lo, int32_t *hi)
{
    (void)reach_half(p, t, inst, (int32_t)npiq_seq_half_step(p->trk[t].div, bpm100), lo, hi);
}

/* the recorded lock: the reach's value whose sound (the sequencer's clamp of DRAG + lock) is nearest to dev */
int32_t steps_record_lock10(const npiq_pattern *p, uint32_t t, uint32_t inst, int32_t dev, int32_t half)
{
    int32_t lo, hi, drag = reach_half(p, t & 3u, inst, half, &lo, &hi), c, best = 0, best_err = -1, k;
    c = clamp32(live_ms10(dev - drag), lo, hi);
    for (k = -3; k <= 3; k++) {          /* 0.1 ms = 4.4 samples: the nearest is within a step or two of c */
        int32_t l = clamp32(c + k, lo, hi);
        int32_t err = clamp32(drag + npiq_seq_ms10_to_samples(l), -half, half) - dev;
        if (err < 0)
            err = -err;
        if (best_err < 0 || err < best_err || (err == best_err && (l < 0 ? -l : l) < (best < 0 ? -best : best))) {
            best = l;
            best_err = err;
        }
    }
    return best;
}

int32_t steps_effective_lock10(const npiq_pattern *p, uint32_t t, uint32_t inst, uint32_t s, uint32_t bpm100)
{
    int32_t half, drag;
    if (t >= NPIQ_TRACKS || s >= NPIQ_STEPS_MAX || steps_lock10(p, t, s) == STEPS_LOCK_NONE)
        return 0;
    half = (int32_t)npiq_seq_half_step(p->trk[t].div, bpm100);
    drag = clamp32(npiq_seq_ms10_to_samples(drag_sum10(p, t, inst)), -half, half);
    return live_ms10(npiq_seq_planned_dev(p, t, inst, s, bpm100) - drag);
}

/* ------------------------------------------------------------------ apply --- */
static void toggle(const steps_op *o, npiq_pattern *w)
{
    npiq_track_cfg *c = &w->trk[o->track];
    npiq_step *x = &c->step[o->step];
    int kit = o->track == NPIQ_TRACK_KIT, rico = o->type == STEPS_TYPE_RICO;
    uint8_t bit = (uint8_t)(1u << (o->inst & 7u));
    int was_on = x->on != 0, mine = was_on && (!kit || (x->kit & bit));
    if (o->step >= len_of(w, o->track))
        return;
    if (!mine) {
        if (!was_on) {                   /* a fresh step: no leftovers from an earlier life */
            x->kit = 0;
            x->vel = STEPS_VEL;
            x->prob = 100;
            x->cond_a = x->cond_b = 0;
            x->flags = 0;
            if (o->track == NPIQ_TRACK_TAPE)
                x->note = (uint8_t)(STEPS_TAPE_NOTE + (o->step & 7u));   /* its slice (plan 06-02) */
            else if (!kit)
                x->note = STEPS_NOTE;
        }
        x->on = 1;
        if (kit)
            x->kit = (uint8_t)(x->kit | bit);
        if (rico)
            x->flags = (uint8_t)(x->flags | NPIQ_STEP_RICOCHET);
        else if (!was_on)
            x->flags = (uint8_t)(x->flags & ~NPIQ_STEP_RICOCHET);
        return;
    }
    if (rico != ((x->flags & NPIQ_STEP_RICOCHET) != 0)) {   /* the other type: convert, stay on */
        x->flags = (uint8_t)(rico ? x->flags | NPIQ_STEP_RICOCHET : x->flags & ~NPIQ_STEP_RICOCHET);
        return;
    }
    if (kit)
        x->kit = (uint8_t)(x->kit & ~bit);
    if (!kit || x->kit == 0u) {
        x->on = 0;
        x->kit = 0;
        npiq_pattern_lock_clear(w, o->track, o->step, NPIQ_LOCK_TIME);   /* D-lockoff: off steps hold no lock */
    }
}

/* a recorded note (steps_record); 1 = its lock refused (full), 2 = the note refused (the TRACK changed) */
static int record(const steps_op *o, npiq_pattern *w)
{
    npiq_track_cfg *c = &w->trk[o->track];
    npiq_step *x = &c->step[o->step];
    int kit = o->track == NPIQ_TRACK_KIT;
    int32_t l;
    if (c->length != o->len || c->div != o->div || o->step >= len_of(w, o->track) || o->half <= 0)
        return 2;
    if (!x->on) {                        /* a fresh step, as a toggle's */
        x->kit = 0;
        x->vel = STEPS_VEL;
        x->prob = 100;
        x->cond_a = x->cond_b = 0;
        x->flags = 0;
    }
    x->on = 1;
    if (kit)
        x->kit = (uint8_t)(x->kit | (1u << (o->inst & 7u)));
    else
        x->note = o->note;               /* one note a step: an overdub replaces it */
    l = steps_record_lock10(w, o->track, o->inst, o->dev, o->half);
    if (l == 0)
        npiq_pattern_lock_clear(w, o->track, o->step, NPIQ_LOCK_TIME);
    else if (npiq_pattern_lock_set(w, o->track, o->step, NPIQ_LOCK_TIME, l) != 0)
        return 1;                        /* a 17th: the step stays on, without a lock */
    return 0;
}

/* one edit; returns 1 if a lock was refused (the TRACK's locks are full), 2 if a recorded note was refused */
static int apply_one(const steps_op *o, npiq_pattern *w, uint32_t bpm100)
{
    npiq_step *x;
    if (o->track >= NPIQ_TRACKS || o->step >= NPIQ_STEPS_MAX)
        return 0;
    x = &w->trk[o->track].step[o->step];
    switch (o->kind) {
    case STEPS_OP_TOGGLE:
        toggle(o, w);
        break;
    case STEPS_OP_LOCK_ADD: {
        int32_t lo, hi, cur = steps_lock10(w, o->track, o->step), v;
        if (!x->on)
            break;
        lock_reach(w, o->track, o->inst, bpm100, &lo, &hi);
        v = clamp32(clamp32(cur == STEPS_LOCK_NONE ? 0 : cur, lo, hi) + 10 * (int32_t)o->value, lo, hi);
        if (v == 0)
            npiq_pattern_lock_clear(w, o->track, o->step, NPIQ_LOCK_TIME);
        else if (npiq_pattern_lock_set(w, o->track, o->step, NPIQ_LOCK_TIME, v) != 0)
            return 1;                    /* a 17th: nothing overwritten */
        break;
    }
    case STEPS_OP_RECORD:
        return record(o, w);
    case STEPS_OP_LOCK_CLEAR:
        npiq_pattern_lock_clear(w, o->track, o->step, NPIQ_LOCK_TIME);
        break;
    case STEPS_OP_CHANCE_ADD:
        if (x->on)
            x->prob = (uint8_t)clamp32((int32_t)x->prob + o->value, 0, 100);
        break;
    default:
        break;
    }
    return 0;
}

uint32_t steps_apply(steps_state *st, npiq_pattern *w, uint32_t bpm100)
{
    uint32_t n = st->count;
    while (st->count) {
        const steps_op *o = &st->q[st->head];
        int r = apply_one(o, w, bpm100);
        st->full += r == 1;
        st->rec_refused += r == 2;
        st->recorded += o->kind == STEPS_OP_RECORD && r != 2;
        st->head = (uint8_t)((st->head + 1u) % STEPS_QUEUE);
        st->count--;
    }
    return n;
}

void steps_preview(const steps_state *st, const npiq_pattern *view, npiq_pattern *out, uint32_t bpm100)
{
    uint32_t i;
    npiq_pattern_copy(out, view);
    for (i = 0; i < st->count; i++)
        (void)apply_one(&st->q[(st->head + i) % STEPS_QUEUE], out, bpm100);
}

/* ------------------------------------------------------------------- LEDs --- */
void steps_leds(const steps_state *st, const npiq_pattern *p, uint32_t t, uint32_t ph, uint32_t *bright, uint32_t *mid,
                uint32_t *dim)
{
    uint32_t len, i, b = 0, m = 0, d = 0;
    *bright = *mid = *dim = 0;
    if (st->mode != STEPS_MODE_STEPS || t >= NPIQ_TRACKS)
        return;
    len = len_of(p, t);
    for (i = 0; i < STEPS_PAGE; i++) {
        uint32_t s = st->page * STEPS_PAGE + i, k = 1u << white_k[i];
        if (s >= len)
            continue;
        if (ph == s)
            b |= k;
        else if (steps_step_on(p, t, s, st->inst))
            m |= k;
        else if ((i & 3u) == 0u)
            d |= k;
    }
    for (i = STEPS_B_OP1; i <= STEPS_B_OP4; i++)
        if (i == t)
            b |= 1u << black_k[i];
        else
            d |= 1u << black_k[i];
    b |= 1u << black_k[st->type == STEPS_TYPE_RICO ? STEPS_B_RICO : STEPS_B_MONO];
    d |= 1u << black_k[st->type == STEPS_TYPE_RICO ? STEPS_B_MONO : STEPS_B_RICO];
    *bright = b;
    *mid = m;
    *dim = d;
}

uint32_t steps_white_mask(uint32_t keys)
{
    uint32_t i, m = 0;
    for (i = 0; i < STEPS_PAGE; i++)
        m |= (keys >> white_k[i] & 1u) << i;
    return m;
}
