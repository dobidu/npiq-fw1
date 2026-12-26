/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - a loaded pattern or SCENE made safe (see sanitize.h; plan 07-02). The ranges are the setters' own:
 * each block goes through its setter with itself as the source (each setter reads a field before writing it, so the
 * block may be its own source); the steps, locks and TRACK settings, which have no setter, are clamped here to the
 * ranges docs/SEQ.md gives and the app keeps. */
#include "sanitize.h"
#include "../pitch/tuning.h"
#include "../pitch/pmod.h"
#include "../voice/fm_patches.h"
#include "../voice/cloud_patches.h"

static uint32_t san_u(uint32_t v, uint32_t lo, uint32_t hi, int *n)
{
    if (v < lo) { (*n)++; return lo; }
    if (v > hi) { (*n)++; return hi; }
    return v;
}

static int32_t san_i(int32_t v, int32_t lo, int32_t hi, int *n)
{
    if (v < lo) { (*n)++; return lo; }
    if (v > hi) { (*n)++; return hi; }
    return v;
}

/* setters with no change count of their own (rico) or that count pads silently: changed fields counted by compare */
static int san_rico(npiq_pattern *p, uint32_t track, uint32_t inst, npiq_rico *r)
{
    uint8_t g = r->grav, b = r->bounce, c = r->count, d = r->decay, dir = r->dir;
    int16_t rise = r->rise;
    (void)npiq_pattern_rico_set(p, track, inst, r);   /* r may be the slot it writes: read whole first (by value) */
    return (g != r->grav) + (b != r->bounce) + (c != r->count) + (d != r->decay) + (rise != r->rise) + (dir != r->dir);
}

static int san_steps(npiq_track_cfg *c)
{
    uint32_t i;
    int n = 0;
    for (i = 0; i < NPIQ_STEPS_MAX; i++) {
        npiq_step *s = &c->step[i];
        s->on = (uint8_t)san_u(s->on, 0u, 1u, &n);
        s->note = (uint8_t)san_u(s->note, 0u, 127u, &n);
        s->vel = (uint8_t)san_u(s->vel, 1u, 127u, &n);
        s->prob = (uint8_t)san_u(s->prob, 0u, 100u, &n);
        s->cond_a = (uint8_t)san_u(s->cond_a, 0u, s->cond_b, &n);   /* loop A of every B: A <= B (B = 0: always) */
        if (s->flags & (uint8_t)~(NPIQ_STEP_FILL | NPIQ_STEP_RICOCHET)) {
            s->flags = (uint8_t)(s->flags & (NPIQ_STEP_FILL | NPIQ_STEP_RICOCHET));
            n++;
        }
    }
    return n;
}

static int san_locks(npiq_track_cfg *c)
{
    uint32_t i, j, k = 0, have = c->nlocks > NPIQ_LOCKS_MAX ? NPIQ_LOCKS_MAX : c->nlocks;
    int n = c->nlocks > NPIQ_LOCKS_MAX;
    for (i = 0; i < have; i++) {
        npiq_lock *l = &c->lock[i];
        uint32_t dup = 0;
        for (j = 0; j < k; j++)
            dup |= c->lock[j].step == l->step && c->lock[j].param == l->param;
        if (l->step >= NPIQ_STEPS_MAX || l->param >= NPIQ_LOCK_PARAMS || dup) {
            n++;                                      /* dropped */
            continue;
        }
        if (l->param == NPIQ_LOCK_VEL)
            l->value = (int16_t)san_i(l->value, 1, 127, &n);
        if (k != i) {                                 /* kept in order, field by field */
            c->lock[k].step = l->step;
            c->lock[k].param = l->param;
            c->lock[k].value = l->value;
        }
        k++;
    }
    c->nlocks = (uint8_t)k;
    for (i = k; i < NPIQ_LOCKS_MAX; i++) {            /* unused: zeroed, not counted */
        volatile npiq_lock *u = &c->lock[i];          /* volatile: as seq.c's, not a memset call (core/ links none) */
        u->step = u->param = 0;
        u->value = 0;
    }
    return n;
}

/* The PITCH block. own 1: the setter's ranges. own 0 (the patch's pitch; the block's own fields unused until the PITCH
 * screen writes the whole block with the setter, own 1): each field held within 0..its maximum, the table and the
 * reference inside their arrays, so a zeroed block (rates 0) stays as it is. The cents act whatever own is (FM, CLOUD);
 * the KIT's are 0, as npiq_pattern_cents_set and the SCENES keep them. */
static int san_pitch(npiq_pattern *p, uint32_t t)
{
    npiq_track_pitch *b = &p->trk[t].slot.pitch;
    int n = 0, k;
    if (t == NPIQ_TRACK_KIT && b->cents != 0) {
        b->cents = 0;
        n++;
    }
    if (b->own) {                         /* (own > 1 too: the setter holds it at 1 and counts it) */
        k = npiq_pattern_pitch_set(p, t, b);
        return n + (k > 0 ? k : 0);
    }
    b->table = (uint8_t)san_u(b->table, 0u, NPIQ_TUNINGS - 1u, &n);
    b->ref = (uint8_t)san_u(b->ref, 0u, NPIQ_TUNING_DEGREES - 1u, &n);
    b->drift_depth = (uint8_t)san_u(b->drift_depth, 0u, NPIQ_PMOD_DRIFT_DEPTH_MAX, &n);
    b->vib_depth = (uint8_t)san_u(b->vib_depth, 0u, NPIQ_PMOD_VIB_DEPTH_MAX, &n);
    b->spread = (uint8_t)san_u(b->spread, 0u, NPIQ_PITCH_SPREAD_MAX, &n);
    b->cents = (int8_t)san_i(b->cents, -NPIQ_PITCH_CENTS_MAX, NPIQ_PITCH_CENTS_MAX, &n);
    b->pad = 0;
    b->drift_rate = (uint16_t)san_u(b->drift_rate, 0u, NPIQ_PMOD_DRIFT_RATE_MAX, &n);
    b->glide_ms = (uint16_t)san_u(b->glide_ms, 0u, NPIQ_PMOD_GLIDE_MAX, &n);
    b->vib_rate = (uint16_t)san_u(b->vib_rate, 0u, NPIQ_PMOD_VIB_RATE_MAX, &n);
    b->vib_delay_ms = (uint16_t)san_u(b->vib_delay_ms, 0u, NPIQ_PMOD_VIB_DELAY_MAX, &n);
    return n;
}

static int san_track(npiq_pattern *p, uint32_t t)
{
    npiq_track_cfg *c = &p->trk[t];
    int n = san_steps(c) + san_locks(c);   /* (a step's kit mask: any byte; off the KIT it is unused) */
    c->length = (uint8_t)san_u(c->length, 1u, NPIQ_STEPS_MAX, &n);
    c->div = (uint8_t)san_u(c->div, 0u, NPIQ_DIVS - 1u, &n);
    c->jitter = (uint8_t)san_u(c->jitter, 0u, 100u, &n);
    c->live = (uint8_t)san_u(c->live, 0u, 1u, &n);
    c->drop = (uint8_t)san_u(c->drop, 0u, 100u, &n);
    if (t != NPIQ_TRACK_KIT)                          /* the KIT's balls are per instrument (kit_rico) */
        n += san_rico(p, t, 0u, &c->rico);
    if (t == NPIQ_TRACK_TAPE) {
        npiq_tape_cfg *g = &c->slot.tape;
        int32_t sp = g->speed + 100;
        uint32_t in = g->input_off > 100u ? 0u : 100u - g->input_off;
        int8_t s0 = g->speed;
        uint8_t r0 = g->rev, d0 = g->dub, i0 = g->input_off;
        (void)npiq_pattern_tape_set(p, sp < 0 ? 0u : (uint32_t)sp, g->rev, g->dub, in);
        n += (s0 != g->speed) + (r0 != g->rev) + (d0 != g->dub) + (i0 != g->input_off);
    } else
        n += san_pitch(p, t);
    return n;
}

/* A sound block's own (0/1) and factory index (inside the factory table). own 1: then the setter clamps the patch. own 0:
 * the patch is not read (the factory patch plays) until the SOUND screen writes the block whole through the setter, so
 * it is left as it is: a zeroed patch (the boot's) is not a valid patch, and must stay byte for byte. */
static int san_sound(uint8_t *own, uint8_t *factory, uint8_t *pad, uint32_t nfactory)
{
    int n = 0;
    *own = (uint8_t)san_u(*own, 0u, 1u, &n);
    *factory = (uint8_t)san_u(*factory, 0u, nfactory - 1u, &n);
    pad[0] = pad[1] = 0;
    return n;
}

int npiq_pattern_sanitize(npiq_pattern *p)
{
    uint32_t t, i;
    int n = 0, k;
    for (t = 0; t < NPIQ_TRACKS; t++) {
        n += san_track(p, t);
        k = npiq_pattern_signal_set(p, t, &p->signal[t]);
        n += k > 0 ? k : 0;
    }
    for (i = 0; i < NPIQ_KIT_INSTR; i++) {
        p->kit_jitter[i] = (uint8_t)san_u(p->kit_jitter[i], 0u, 100u, &n);
        p->kit_drop[i] = (uint8_t)san_u(p->kit_drop[i], 0u, 100u, &n);
        n += san_rico(p, NPIQ_TRACK_KIT, i, &p->kit_rico[i]);
        k = npiq_kit_set_clamp(i, &p->kit[i]);
        n += k > 0 ? k : 0;
    }
    n += san_sound(&p->fm_sound.own, &p->fm_sound.factory, p->fm_sound.pad, NPIQ_FM_FACTORY);
    if (p->fm_sound.own)
        n += npiq_pattern_fm_sound_set(p, &p->fm_sound);
    n += san_sound(&p->cloud_sound.own, &p->cloud_sound.factory, p->cloud_sound.pad, NPIQ_CLOUD_FACTORY);
    if (p->cloud_sound.own)
        n += npiq_pattern_cloud_sound_set(p, &p->cloud_sound);
    n += npiq_pattern_master_set(p, &p->master);
    n += npiq_pattern_fx_set(p, &p->fx);
    n += npiq_pattern_pump_set(p, &p->pump);
    return n;
}

int npiq_scene_sanitize(npiq_scene *s)
{
    uint32_t t, i;
    int n = 0;
    for (t = 0; t < NPIQ_TRACKS; t++) {
        int32_t cmax = (t == 1u || t == 2u) ? NPIQ_PITCH_CENTS_MAX : 0;   /* FM, CLOUD only (npiq_scene_take) */
        s->jitter[t] = (uint8_t)san_u(s->jitter[t], 0u, 100u, &n);
        s->cents[t] = (int8_t)san_i(s->cents[t], -cmax, cmax, &n);
    }
    for (i = 0; i < NPIQ_KIT_INSTR; i++)
        s->kit_jitter[i] = (uint8_t)san_u(s->kit_jitter[i], 0u, 100u, &n);
    s->wear = (uint8_t)san_u(s->wear, 0u, NPIQ_WEAR_MAX, &n);
    if (s->mutes & (uint8_t)~((1u << NPIQ_TRACKS) - 1u)) {
        s->mutes = (uint8_t)(s->mutes & ((1u << NPIQ_TRACKS) - 1u));
        n++;
    }
    s->version = (uint8_t)NPIQ_SCENE_VERSION;
    s->pad = 0;
    return n;
}
