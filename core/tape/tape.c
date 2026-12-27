/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the TAPE (see tape.h, docs/TAPE.md). XIP on the FM-1 (not NPIQ_HOT): the render reaches it through
 * NPIQ_FAR, once a call (npiq_tape_begin) and twice a chunk (npiq_tape_play, npiq_tape_rec), from RAM code that
 * app/npiq/fm1.toml's ram_code_allow lists (npiq_render, bus_chunk). */
#include "tape.h"
#include "../seq/seq.h"

/* zeros in a row at the interpolator's input before its state is set to zeros (then the output is exactly 0) */
#define TAPE_ZQ 16u
/* the decimator's states are flushed to 0 below this once a call (as the FX's half-bands, docs/FX.md): a silent bus
 * while armed would otherwise take the all-pass states through subnormals (docs/CORE.md rule 5) */
#define TAPE_FLOOR 1e-15f

static void tape_zero(void *p, uint32_t n)
{
    volatile uint8_t *b = (volatile uint8_t *)p;   /* no memset: core/ links no libc (attach only) */
    uint32_t i;
    for (i = 0; i < n; i++)
        b[i] = 0;
}

uint32_t npiq_tape_attach(npiq_tape *t, int16_t *line, uint32_t n)
{
    uint32_t i;
    if (!t)
        return 0;
    tape_zero(t, (uint32_t)sizeof *t);
    if (!line || n < NPIQ_TAPE_LEN)
        return 0;                          /* off: line NULL, the render never calls in */
    {
        volatile int16_t *l = line;        /* the line zeroed here, once (never in the audio path) */
        for (i = 0; i < NPIQ_TAPE_LEN; i++)
            l[i] = 0;
    }
    t->line = line;
    t->wprev = NPIQ_TAPE_NOW;
    t->seam = 1.0f;
    t->quiet = 1;
    t->s = t->s_tgt = 1.0f;
    t->inp = t->inp_tgt = 1.0f;
    t->sg = t->sg_tgt = 1.0f;
    t->held = NPIQ_TAPE_NO_EV;
    t->gpend = t->gcur = NPIQ_TAPE_NO_EV;
    t->gk = t->ok = 1.0f;
    t->sg_flow = 1.0f;
    t->pw_tgt = 1.0f;
    return 1;
}

/* ---- the settings and the requests, at a call's start ---- */

NPIQ_INLINE uint32_t tape_min(uint32_t a, uint32_t b) { return a < b ? a : b; }

/* the punch weight with `left` samples to go (plan 06-06): exactly pw_tgt at 0 */
NPIQ_INLINE float tape_pw(const npiq_tape *t, uint32_t left)
{
    return left ? t->pw_tgt - t->pw_step * (float)left : t->pw_tgt;
}

/* the punch weight steady at 1, no tail: the write as before 06-06 */
NPIQ_INLINE void tape_pw_reset(npiq_tape *t)
{
    t->pw_tgt = 1.0f;
    t->pw_left = 0;
    t->tail = 0;
}

/* the punch weight from where it is to tgt over NPIQ_TAPE_RAMP half-rate samples (p0: where it starts) */
NPIQ_INLINE void tape_pw_to(npiq_tape *t, float p0, float tgt)
{
    t->pw_tgt = tgt;
    t->pw_step = (tgt - p0) * NPIQ_TAPE_RAMP_INV;
    t->pw_left = NPIQ_TAPE_RAMP;
}

/* tape_first_end, tape_erase_now and tape_loop_start: out of line (NPIQ_NOINLINE), events of a block at most; the
 * play loop's per-sample path stays short and make cost counts them once a block (docs/TAPE.md "Cost") */
/* the slice gain at once (the playback silent: attach, an erase, a first pass's end) */
NPIQ_INLINE void tape_sg_reset(npiq_tape *t)
{
    t->sg = t->sg_tgt = 1.0f;
    t->sg_left = 0;
}

/* the slice gain toward tgt, landing on it in NPIQ_TAPE_XF samples (plan 06-02) */
NPIQ_INLINE void tape_sg_to(npiq_tape *t, float tgt)
{
    if (tgt == t->sg_tgt)                  /* there, or on its way (sg lands on sg_tgt exactly) */
        return;
    t->sg_tgt = tgt;
    t->sg_step = (tgt - t->sg) * NPIQ_TAPE_XF_INV;
    t->sg_left = NPIQ_TAPE_XF;
}

/* the first pass ends with w samples written: len, or empty under NPIQ_TAPE_MIN_LEN */
static NPIQ_NOINLINE void tape_first_end(npiq_tape *t)
{
    t->len = t->w >= NPIQ_TAPE_MIN_LEN ? t->w : 0u;
    if (t->len)
        t->firsts = t->firsts + 1u;
    tape_sg_reset(t);
}

static NPIQ_NOINLINE void tape_erase_now(npiq_tape *t)
{
    t->len = 0;
    t->w = 0;
    t->over = 0;
    t->rec = t->armed ? NPIQ_TAPE_WAIT : NPIQ_TAPE_IDLE;
    t->erase = 0;
    t->seam = 1.0f;
    t->z[0].n = t->z[1].n = 0;
    t->wprev = NPIQ_TAPE_NOW;
    t->xf = 0;
    t->lpend = 0;
    t->held = NPIQ_TAPE_NO_EV;
    tape_sg_reset(t);
    tape_pw_reset(t);                      /* a tail's pw 0 never reaches the next first pass's overdub */
}

/* the gesture ends (plan 06-03): the output crossfades back to the flow head, which kept time; the gain back to the
 * flow's slice gain (G1). No crossfade with the playback silent */
static NPIQ_NOINLINE void tape_glitch_end(npiq_tape *t)
{
    if (!t->gon)
        return;
    if (t->g > 0.0f && (t->fl.i != t->rd.i || t->fl.f != t->rd.f)) {
        t->old = t->rd;
        t->ok = t->gk;
        t->xf = NPIQ_TAPE_XF;
    }
    t->rd = t->fl;
    t->gon = 0;
    t->gn = 0;
    t->gk = 1.0f;
    t->glitch_mode = 0;
    tape_sg_to(t, t->sg_flow);
}

void npiq_tape_begin(npiq_tape *t, uint32_t playing, uint32_t panicked, const npiq_tape_cfg *c)
{
    uint32_t armed, v, d, in, was, wasp;
    float tgt;
    npiq_tape_src_take(t);                 /* the source sounds through the monitor even with no line */
    if (!t->line)
        return;
    was = t->rec;                          /* the write as the last call left it (plan 06-06) */
    wasp = t->playing;
    /* speed: 25..200 %, signed by the direction; a change glides from where the speed is */
    v = (uint32_t)(100 + (int32_t)c->speed);
    v = v < NPIQ_TAPE_SPEED_MIN ? NPIQ_TAPE_SPEED_MIN : (v > NPIQ_TAPE_SPEED_MAX ? NPIQ_TAPE_SPEED_MAX : v);
    tgt = (float)v * 0.01f;
    if (c->rev)
        tgt = -tgt;
    if (tgt != t->s_tgt) {
        t->s_tgt = tgt;
        t->s_step = (tgt - t->s) * NPIQ_TAPE_GLIDE_INV;   /* one multiply a change, never a sample */
        t->s_left = NPIQ_TAPE_GLIDE;
    }
    /* dub and input: ramped from where they are */
    d = tape_min(c->dub, 100u);
    in = 100u - tape_min(c->input_off, 100u);
    {
        float dt = (float)d * 0.01f, it = (float)in * 0.01f;
        if (dt != t->dub_tgt || it != t->inp_tgt) {
            t->dub_tgt = dt;
            t->inp_tgt = it;
            t->dub_step = (dt - t->dub) * NPIQ_TAPE_RAMP_INV;
            t->inp_step = (it - t->inp) * NPIQ_TAPE_RAMP_INV;
            t->r_left = NPIQ_TAPE_RAMP;
        }
    }
    armed = t->rec_req != 0u && !panicked;
    playing = playing != 0u;
    if (!playing)
        t->lpend = 0;
    if (t->rec == NPIQ_TAPE_FIRST && (!armed || !playing)) {   /* cut short: keep what was written */
        tape_first_end(t);
        t->w = t->len;
        t->over = NPIQ_TAPE_XF;             /* silent until the next loop start */
        t->rec = t->len ? NPIQ_TAPE_DUB : NPIQ_TAPE_WAIT;
    }
    t->armed = armed;
    t->playing = playing;
    if (!armed)
        t->rec = NPIQ_TAPE_IDLE;
    else if (t->rec == NPIQ_TAPE_IDLE)
        t->rec = t->len ? NPIQ_TAPE_DUB : NPIQ_TAPE_WAIT;
    /* the punch (plan 06-06, R4): a write that starts or stops mid-loop fades over NPIQ_TAPE_RAMP. A stop or a panic
     * cuts it (no tail); a first pass is never faded (its ends are the loop's seam) */
    if (!playing || panicked) {
        tape_pw_reset(t);
    } else if (was == NPIQ_TAPE_DUB && wasp && t->rec == NPIQ_TAPE_IDLE && t->len) {   /* punch out: the tail */
        tape_pw_to(t, tape_pw(t, t->pw_left), 0.0f);
        t->tail = NPIQ_TAPE_RAMP;
    } else if (was == NPIQ_TAPE_IDLE && t->rec == NPIQ_TAPE_DUB) {          /* punch in: from 0, or the tail's pw */
        tape_pw_to(t, t->tail ? tape_pw(t, t->pw_left) : 0.0f, 1.0f);
        t->tail = 0;
    }
    if (t->erase_req != t->erase_ack) {    /* erases since the last call: one */
        t->erase_ack = t->erase_req;
        t->erase = 1;
    }
    if (t->erase && t->g == 0.0f && t->xf == 0u)
        tape_erase_now(t);
    {   /* a live key (plan 06-02): an event at this call's start, held to its first sample (A2); a panic drops it */
        uint32_t k = t->key_req;
        if ((k >> 16) != t->key_ack) {
            t->key_ack = k >> 16;
            if (!panicked) {
                if (t->xf != 0u && !t->gon && t->playing && t->len != 0u && !t->erase)   /* held: it can play */
                    t->slice_late = t->slice_late + 1u;
                t->held = k & 0xFFFFu;
            }
        }
    }
    /* the glitch (plan 06-03): a stop, an erase or a panic ends a gesture, and the press is spent (G4) */
    if (!t->playing || panicked || t->erase) {
        if (t->gon) {
            tape_glitch_end(t);
            t->gdead = 1;
        }
        t->gpend = NPIQ_TAPE_NO_EV;
    }
    {   /* the gesture word: taken at this call's first half-rate sample, or when a running crossfade ends */
        uint32_t w = t->glitch_req, fresh;
        if (w != t->gack) {
            fresh = NPIQ_GLITCH_COUNT(w) != NPIQ_GLITCH_COUNT(t->gack);
            t->gack = w;
            if (fresh)
                t->gdead = 0;
            if (!t->gdead) {
                uint32_t none = NPIQ_GLITCH_MODE(w) == 0u && !(w & (NPIQ_GLITCH_REV | NPIQ_GLITCH_HALF));
                if (!none && (!t->playing || panicked || t->len == 0u || t->erase)) {
                    if (fresh)
                        t->glitch_skips = t->glitch_skips + 1u;
                } else if (t->gon || !none) {
                    if (t->xf != 0u)
                        t->glitch_late = t->glitch_late + 1u;
                    t->gpend = w;
                }
            }
        }
    }
}

/* ---- the play pass ---- */

/* the read at a head: the four taps (wrapped inside [0, len)); a tap in the zone gives exactly 0 */
NPIQ_INLINE uint32_t tape_dist(uint32_t a, uint32_t b, uint32_t len)   /* how far b is behind a, 0..len-1 */
{
    return a >= b ? a - b : a + len - b;
}

NPIQ_INLINE float tape_read(const npiq_tape *t, const npiq_tape_head *h, uint32_t *hb)
{
    const int16_t *L = t->line;
    uint32_t len = t->len, i = h->i;
    uint32_t a = i == 0u ? len - 1u : i - 1u, b = i + 1u == len ? 0u : i + 1u, c = b + 1u == len ? 0u : b + 1u;
    *hb = c;                               /* the highest tap */
    return npiq_tape_hermite((float)L[a], (float)L[i], (float)L[b], (float)L[c], h->f) * NPIQ_TAPE_INV;
}

/* a run's positions written within the last G samples */
NPIQ_INLINE uint32_t tape_live(const npiq_tape_seg *z)
{
    uint32_t r;
    if (z->n == 0u || z->age >= NPIQ_TAPE_G)
        return 0;
    r = NPIQ_TAPE_G - z->age;
    return z->n < r ? z->n : r;
}

/* 1 if a tap of a head whose highest tap is hb falls on a run's live positions (b: how far hb is behind its newest) */
NPIQ_INLINE uint32_t tape_inrun(const npiq_tape *t, const npiq_tape_seg *z, uint32_t hb)
{
    uint32_t live = tape_live(z), b;
    if (!live)
        return 0;
    b = tape_dist(z->last, hb, t->len);
    return b < live || b + 3u >= t->len;   /* the four taps hb - 3 .. hb: one within the run */
}

NPIQ_INLINE uint32_t tape_inzone(const npiq_tape *t, uint32_t hb)
{
    return tape_inrun(t, &t->z[0], hb) | tape_inrun(t, &t->z[1], hb);
}

/* the window behind a run: 0 on it, rising over NPIQ_TAPE_GAP_W positions behind its oldest live position */
NPIQ_INLINE float tape_behind(const npiq_tape *t, const npiq_tape_seg *z, uint32_t hb)
{
    uint32_t live = tape_live(z), b, back;
    if (!live)
        return 1.0f;
    b = tape_dist(z->last, hb, t->len);
    if (b < live || b + 3u >= t->len)
        return 0.0f;
    back = b - live;
    return back < NPIQ_TAPE_GAP_W ? (float)back * (1.0f / (float)NPIQ_TAPE_GAP_W) : 1.0f;
}

/* the runs one half-rate sample on: a write at pos (or NPIQ_TAPE_NOW) */
NPIQ_INLINE void tape_runs(npiq_tape *t, uint32_t pos)
{
    npiq_tape_seg *a = &t->z[0], *o = &t->z[1];
    if (o->age < NPIQ_TAPE_G)
        o->age++;
    if (pos == NPIQ_TAPE_NOW) {
        if (a->age < NPIQ_TAPE_G)
            a->age++;
        return;
    }
    if (a->n != 0u && a->age == 0u && pos == (a->last + 1u == t->len ? 0u : a->last + 1u)) {
        a->last = pos;
        if (a->n < NPIQ_TAPE_G)
            a->n++;
        return;
    }
    *o = *a;                               /* a new run; the one before it ages on */
    if (o->age < NPIQ_TAPE_G)
        o->age++;
    a->last = pos;
    a->n = 1;
    a->age = 0;
}

/* the head moves by s (|s| <= 2), wrapping inside [0, len) */
NPIQ_INLINE void tape_move(npiq_tape_head *h, float s, uint32_t len)
{
    float f = h->f + s;
    int32_t k = (int32_t)(f + 2.0f) - 2;   /* floor(f): f + 2 in [0, 5) */
    int32_t i = (int32_t)h->i + k;
    h->f = f - (float)k;
    if (h->f >= 1.0f) {                    /* rounding at the top: keep f in [0, 1) */
        h->f -= 1.0f;
        i++;
    }
    if (i < 0)
        i += (int32_t)len;
    else if (i >= (int32_t)len)
        i -= (int32_t)len;
    h->i = (uint32_t)i;
}

/* where the read head starts at a loop start: NPIQ_TAPE_HEAD ahead of the write head (forward), the loop's last
 * sample (reverse) */
NPIQ_INLINE void tape_start(const npiq_tape *t, npiq_tape_head *h)
{
    if (t->s_tgt < 0.0f) {
        h->i = t->len - 1u;
        h->f = 0.0f;
    } else {
        h->i = NPIQ_TAPE_HEAD;
        h->f = 0.0f;
    }
}

/* a gesture word at a half-rate sample with no crossfade running (plan 06-03). none: the release. A fresh press, or
 * another mode: the glitch head re-taken at the flow head's position, a window of n positions from there in the
 * direction it plays, crossfaded. Only reverse, half or the intensity changed: the factor and the level, no jump */
static NPIQ_NOINLINE void tape_glitch(npiq_tape *t, uint32_t w, uint32_t prev)
{
    uint32_t mode = NPIQ_GLITCH_MODE(w), p = NPIQ_GLITCH_P(w), len = t->len;   /* mode 3 (unused): repeat */
    mode = mode > NPIQ_GLITCH_REPEAT ? NPIQ_GLITCH_REPEAT : mode;
    float k = 1.0f, okp = t->gon ? t->gk : 1.0f;
    if (mode == 0u && !(w & (NPIQ_GLITCH_REV | NPIQ_GLITCH_HALF))) {
        tape_glitch_end(t);
        return;
    }
    if (!t->playing || len == 0u || t->erase)
        return;
    if (w & NPIQ_GLITCH_HALF)
        k = 1.0f - (float)p * (1.0f / 254.0f);
    if (w & NPIQ_GLITCH_REV)
        k = -k;
    if (!t->gon) {
        t->fl = t->rd;
        t->sg_flow = t->sg_tgt;
        t->gon = 1;
        prev = NPIQ_TAPE_NO_EV;            /* entering: always a take */
    }
    t->gk = k;
    tape_sg_to(t, mode ? (float)p * (1.0f / 127.0f) : 1.0f);
    t->glitch_mode = (1u + mode) | ((w & NPIQ_GLITCH_REV) ? 4u : 0u) | ((w & NPIQ_GLITCH_HALF) ? 8u : 0u);
    if (prev != NPIQ_TAPE_NO_EV && NPIQ_GLITCH_COUNT(w) == NPIQ_GLITCH_COUNT(prev) &&
        mode == (NPIQ_GLITCH_MODE(prev) > NPIQ_GLITCH_REPEAT ? NPIQ_GLITCH_REPEAT : NPIQ_GLITCH_MODE(prev)))
        return;                            /* the same take: no jump */
    {
        npiq_tape_head h;
        uint32_t n = 0;
        h.i = t->fl.i;
        h.f = 0.0f;
        if (mode) {
            n = mode == NPIQ_GLITCH_FREEZE ? NPIQ_TAPE_FREEZE : NPIQ_GLITCH_WIN(w);
            n = n < NPIQ_GLITCH_MIN ? NPIQ_GLITCH_MIN : n;
            n = n > len ? len : n;         /* the whole loop: it never wraps (tape_dist < len) */
            if (t->s * k < 0.0f)           /* backward: the window below the start */
                t->gws = h.i >= n - 1u ? h.i - (n - 1u) : h.i + len - (n - 1u);
            else
                t->gws = h.i;
        }
        t->gn = n;
        if (t->g > 0.0f && (h.i != t->rd.i || h.f != t->rd.f)) {
            t->old = t->rd;
            t->ok = okp;
            t->xf = NPIQ_TAPE_XF;
        }
        t->rd = h;
    }
    t->glitches = t->glitches + 1u;
}

/* TRACK 4's loop start, at a half-rate sample */
static NPIQ_NOINLINE void tape_loop_start(npiq_tape *t)
{
    npiq_tape_head h;
    if (t->rec == NPIQ_TAPE_WAIT) {        /* the first pass begins */
        t->rec = NPIQ_TAPE_FIRST;
        t->w = 0;
        t->over = 0;
        return;
    }
    if (t->rec == NPIQ_TAPE_FIRST) {       /* the first pass ends: its length is the loop's */
        tape_first_end(t);
        t->w = 0;
        t->over = 0;
        if (!t->len)                       /* too short to be a loop: a new first pass */
            return;
        t->rec = NPIQ_TAPE_DUB;
        t->passes = t->passes + 1u;
        tape_start(t, &t->rd);
        return;
    }
    if (!t->len)
        return;
    t->w = 0;
    t->over = 0;
    t->passes = t->passes + 1u;
    tape_start(t, &h);
    if (t->gon) {                          /* a gesture sounds: the flow head moves, silently (plan 06-03 G2) */
        t->fl = h;
        t->sg_flow = 1.0f;
        return;
    }
    if (h.i != t->rd.i || h.f != t->rd.f) {
        if (t->g > 0.0f) {                 /* a jump: the old head fades out as the new fades in */
            t->old = t->rd;
            t->ok = 1.0f;
            t->xf = NPIQ_TAPE_XF;
        }
        t->rd = h;
    }
    tape_sg_to(t, 1.0f);                   /* a slice's velocity lasts to the loop start (plan 06-02) */
}

/* 1 if a TRACK 4 event cannot play now: the TAPE empty (a first pass included: it runs only with len 0), stopped or
 * erasing (plan 06-02) */
NPIQ_INLINE uint32_t tape_noslice(const npiq_tape *t)
{
    return !t->playing || t->len == 0u || t->erase;
}

/* a slice (plan 06-02): ev = slice | vel << 8. The head to the slice's start, (k x len) >> 3 forward (fraction 0), the
 * slice's last sample reversed; forward under the write head while it writes: NPIQ_TAPE_HEAD ahead of it (as the loop
 * start). A crossfade from where the head is, unless one started on this very sample (the loop start's: the slice wins,
 * one jump from the old head) or the gain is 0. Called only with no crossfade running or one just started */
static NPIQ_NOINLINE void tape_slice(npiq_tape *t, uint32_t ev)
{
    npiq_tape_head h;
    uint32_t len = t->len, k = ev & (NPIQ_TAPE_SLICES - 1u), vel = (ev >> 8) & 0x7Fu;
    if (t->s_tgt < 0.0f) {
        h.i = (((k + 1u) * len) >> 3) - 1u;
    } else {
        h.i = (k * len) >> 3;
        if (t->playing && (t->rec == NPIQ_TAPE_DUB || t->tail) && t->w < len) {
            uint32_t b = tape_dist(t->w, h.i, len);    /* how far the start is behind the write head */
            if (b < NPIQ_TAPE_UNDER || b + NPIQ_TAPE_HEAD > len) {
                h.i = t->w + NPIQ_TAPE_HEAD;
                if (h.i >= len)
                    h.i -= len;
                t->slice_near = t->slice_near + 1u;
            }
        }
    }
    h.f = 0.0f;
    if (t->gon) {                          /* a gesture sounds: the flow head moves, silently (plan 06-03 G1, G2) */
        t->fl = h;
        t->sg_flow = (float)vel * (1.0f / 127.0f);
    } else {
        if (t->xf == 0u && t->g > 0.0f && (h.i != t->rd.i || h.f != t->rd.f)) {
            t->old = t->rd;
            t->ok = 1.0f;
            t->xf = NPIQ_TAPE_XF;
        }
        t->rd = h;
        tape_sg_to(t, (float)vel * (1.0f / 127.0f));
    }
    t->slice_last = k;
    t->slices = t->slices + 1u;
}

/* the TRACK 4 events among ev[0..ne): the last of those with offset <= upto (ev[*e..) on), packed, or NPIQ_TAPE_NO_EV */
NPIQ_INLINE uint32_t tape_due(const npiq_event *ev, uint32_t ne, uint32_t *e, uint32_t upto)
{
    uint32_t got = NPIQ_TAPE_NO_EV, k = *e;
    for (; k < ne && ev[k].offset <= upto; k++)
        if (ev[k].track == NPIQ_TRACK_TAPE)
            got = (uint32_t)(ev[k].note & (NPIQ_TAPE_SLICES - 1u)) | (uint32_t)(ev[k].vel & 0x7Fu) << 8;
    *e = k;
    return got;
}

/* the window (0..1) of the read head: the seam's (its depth the seam's weight) and the head gap's */
NPIQ_INLINE float tape_window(const npiq_tape *t, uint32_t hb, uint32_t writing)
{
    float win = 1.0f, p = (float)t->rd.i + t->rd.f;
    uint32_t len = t->len;
    if (t->seam > 0.0f) {
        float ds = p < (float)len - p ? p : (float)len - p;
        if (ds < (float)NPIQ_TAPE_SEAM_W)
            win = 1.0f - t->seam * (1.0f - ds * (1.0f / (float)NPIQ_TAPE_SEAM_W));
    }
    if (t->z[0].n != 0u || t->z[1].n != 0u || writing) {
        float wb = tape_behind(t, &t->z[0], hb), w1 = tape_behind(t, &t->z[1], hb);
        wb = wb < w1 ? wb : w1;
        if (writing && t->s != 1.0f && wb > 0.0f) {  /* the write head may close in on the taps ahead of it */
            uint32_t ze = t->w == 0u ? len - 1u : t->w - 1u;   /* the position written last (or about to be) */
            uint32_t b = tape_dist(ze, hb, len);
            if (b + 3u < len) {
                uint32_t la = len - 3u - b;          /* the lowest tap's distance ahead of it */
                if (la < NPIQ_TAPE_GAP_W) {
                    float wa = (float)la * (1.0f / (float)NPIQ_TAPE_GAP_W);
                    wb = wb < wa ? wb : wa;
                }
            }
        }
        win = win < wb ? win : wb;
    }
    return win;
}

/* a half-rate sample while a gesture sounds (plan 06-03): the flow head moves on at the TAPE's speed (no read), and
 * the glitch head, past its window's end in the direction it plays, jumps back by the window's length, crossfaded
 * (deferred while a crossfade runs: it never cuts one). Out of line: make cost counts it at every half-rate sample */
static NPIQ_NOINLINE void tape_glitch_step(npiq_tape *t)
{
    tape_move(&t->fl, t->s, t->len);
    if (t->gn && tape_dist(t->rd.i, t->gws, t->len) >= t->gn && t->xf == 0u) {
        npiq_tape_head h = t->rd;
        if (t->s * t->gk > 0.0f)
            h.i = h.i >= t->gn ? h.i - t->gn : h.i + t->len - t->gn;
        else
            h.i = h.i + t->gn >= t->len ? h.i + t->gn - t->len : h.i + t->gn;
        if (t->g > 0.0f) {
            t->old = t->rd;
            t->ok = t->gk;
            t->xf = NPIQ_TAPE_XF;
        }
        t->rd = h;
        t->glitch_wraps = t->glitch_wraps + 1u;
    }
}

uint32_t npiq_tape_play(npiq_tape *t, uint32_t m, uint32_t loop, const npiq_event *ev, uint32_t ne)
{
    uint32_t fr = t->frame, nh = (m + 1u - (fr & 1u)) >> 1, i, k = 0, e = 0;
    if (!t->line) {
        t->nh = 0;
        return 0;
    }
    if (t->erase && t->g == 0.0f && t->xf == 0u)
        tape_erase_now(t);
    t->pw_l0 = t->pw_left;                 /* npiq_tape_rec's start for this chunk's punch weight */
    /* nothing moves and nothing sounds this chunk: skipped, its counters moved on as the samples would */
    if (t->quiet && t->g == 0.0f && t->xf == 0u && !t->lpend &&
        (!t->playing || (t->len == 0u && (t->rec == NPIQ_TAPE_IDLE || (t->rec == NPIQ_TAPE_WAIT && loop >= m))))) {
        if (t->s_left) {
            t->s_left = t->s_left > nh ? t->s_left - nh : 0u;
            t->s = t->s_tgt - t->s_step * (float)t->s_left;
        }
        if (t->wprev != NPIQ_TAPE_NOW && nh) {
            if (t->len && t->wprev == t->len - 1u)
                t->seam = 1.0f;
            t->wprev = NPIQ_TAPE_NOW;
        }
        if (t->playing) {                  /* the punch counters move on as the samples would */
            t->pw_left = t->pw_left > nh ? t->pw_left - nh : 0u;
            t->tail = t->tail > nh ? t->tail - nh : 0u;
        }
        t->z[0].age = t->z[0].age + nh < NPIQ_TAPE_G ? t->z[0].age + nh : NPIQ_TAPE_G;
        t->z[1].age = t->z[1].age + nh < NPIQ_TAPE_G ? t->z[1].age + nh : NPIQ_TAPE_G;
        /* TRACK 4's events (and one held) cannot play here (empty or stopped): skipped, counted (plan 06-02 A4) */
        if (t->held != NPIQ_TAPE_NO_EV) {
            t->held = NPIQ_TAPE_NO_EV;
            t->slice_skips = t->slice_skips + 1u;
        }
        for (; e < ne; e++)
            if (ev[e].track == NPIQ_TRACK_TAPE)
                t->slice_skips = t->slice_skips + 1u;
        t->nh = 0;
        return 0;
    }
    for (i = 0; i < m; i++) {
        uint32_t wp = NPIQ_TAPE_NOW, writing, hb, tl = 0;
        float u = 0.0f, tgt = 0.0f, v;
        if ((fr + i) & 1u) {
            t->out[i] = t->up.s[NPIQ_HB_ODD];
            continue;
        }
        if (t->gpend != NPIQ_TAPE_NO_EV && t->xf == 0u) {   /* a gesture word (plan 06-03) */
            uint32_t w = t->gpend;
            t->gpend = NPIQ_TAPE_NO_EV;
            tape_glitch(t, w, t->gcur);
            t->gcur = w;
        }
        if (t->lpend || (loop < m && i >= loop)) {   /* the loop start, at its first half-rate sample */
            t->lpend = 0;
            loop = m;
            tape_loop_start(t);
        }
        /* TRACK 4's events landing here (plan 06-02): the newest wins; skipped if it cannot play; held while a
         * crossfade runs (xf == XF: the loop start's, started on this sample: the slice wins it) */
        {
            uint32_t d = tape_due(ev, ne, &e, i);
            if (d != NPIQ_TAPE_NO_EV) {
                if (tape_noslice(t)) {
                    t->slice_skips = t->slice_skips + 1u;
                } else {
                    if (t->xf != 0u && t->xf != NPIQ_TAPE_XF && !t->gon)
                        t->slice_late = t->slice_late + 1u;
                    t->held = d;
                }
            }
            if (t->held != NPIQ_TAPE_NO_EV && (t->xf == 0u || t->xf == NPIQ_TAPE_XF || t->gon)) {
                d = t->held;
                t->held = NPIQ_TAPE_NO_EV;
                if (tape_noslice(t))
                    t->slice_skips = t->slice_skips + 1u;
                else
                    tape_slice(t, d);
            }
        }
        if (t->s_left) {                   /* the speed's glide */
            t->s_left--;
            t->s = t->s_tgt - t->s_step * (float)t->s_left;
        }
        /* the write head's plan for this sample */
        if (t->playing) {
            if (t->pw_left)                /* the punch weight's ramp (plan 06-06) */
                t->pw_left--;
            if (t->tail) {                 /* a disarm's tail: still written, pw falling */
                t->tail--;
                tl = 1;
            }
            if (t->rec == NPIQ_TAPE_FIRST) {
                if (t->w < NPIQ_TAPE_LEN) {
                    wp = t->w | NPIQ_TAPE_W1;
                    t->w++;
                } else {                   /* the line is full: the first pass ends here */
                    tape_first_end(t);
                    t->rec = NPIQ_TAPE_DUB;
                    t->w = t->len;
                    tape_start(t, &t->rd);
                }
            } else if (t->len) {
                if (t->w < t->len) {
                    if (t->rec == NPIQ_TAPE_DUB || tl)
                        wp = t->w;
                    t->w++;
                } else if (t->over < NPIQ_TAPE_XF) {
                    t->over++;
                }
            }
        }
        /* the zone and the seam's continuity */
        if (wp != NPIQ_TAPE_NOW) {
            uint32_t pos = wp & ~NPIQ_TAPE_W1;
            tape_runs(t, pos);
            if (pos == 0u) {               /* through the loop start: the old step under dub; else a new step */
                float pw = tape_pw(t, t->pw_left), keep = pw == 1.0f ? t->dub_tgt : 1.0f + pw * (t->dub_tgt - 1.0f);
                t->seam = t->len != 0u && t->wprev == t->len - 1u && !(wp & NPIQ_TAPE_W1) ? t->seam * keep : 1.0f;
            }
            t->wprev = pos;
        } else {
            tape_runs(t, NPIQ_TAPE_NOW);
            if (t->wprev != NPIQ_TAPE_NOW && t->len && t->wprev == t->len - 1u)
                t->seam = 1.0f;
            t->wprev = NPIQ_TAPE_NOW;
        }
        t->wplan[k++] = wp;
        /* the read */
        writing = t->playing && (t->rec == NPIQ_TAPE_DUB || tl);
        if (t->len) {
            uint32_t gate = t->playing && t->over < NPIQ_TAPE_XF && !t->erase;
            v = tape_read(t, &t->rd, &hb);
            if (tape_inzone(t, hb))
                v = 0.0f;
            if (gate)
                tgt = tape_window(t, hb, writing);
            if (t->xf) {                   /* the crossfade: the old head out, the new in */
                float a = (float)t->xf * NPIQ_TAPE_XF_INV, vo = tape_read(t, &t->old, &hb);
                if (tape_inzone(t, hb))
                    vo = 0.0f;
                v = v * (1.0f - a) + vo * a;
                t->xf--;
                tape_move(&t->old, t->s * t->ok, t->len);
            }
            if (t->playing || t->g > 0.0f)
                tape_move(&t->rd, t->s * t->gk, t->len);
            if (t->gon)                    /* the flow head keeps time; the glitch head wraps in its window */
                tape_glitch_step(t);
        } else {
            v = 0.0f;
            t->xf = 0;
        }
        /* the gain slews toward the target, 1/XF a sample */
        if (t->g < tgt) {
            t->g += NPIQ_TAPE_XF_INV;
            if (t->g > tgt)
                t->g = tgt;
        } else if (t->g > tgt) {
            t->g -= NPIQ_TAPE_XF_INV;
            if (t->g < tgt)
                t->g = tgt;
        }
        if (t->sg_left) {                  /* the slice gain lands on its target in NPIQ_TAPE_XF samples */
            t->sg_left--;
            t->sg = t->sg_left ? t->sg + t->sg_step : t->sg_tgt;
        }
        u = t->g * t->sg * v;
        if (t->erase && t->g == 0.0f && t->xf == 0u)
            tape_erase_now(t);
        if (u != 0.0f) {
            t->quiet = 0;
            t->zq = 0;
        } else if (!t->quiet && ++t->zq >= TAPE_ZQ) {   /* settled: the interpolator's state to zeros */
            uint32_t j;
            for (j = 0; j < 6u; j++)
                t->up.s[j] = 0.0f;
            t->quiet = 1;
        }
        t->out[i] = t->quiet ? 0.0f : npiq_hb_up(&t->up, u);
    }
    if (loop < m)                          /* on the chunk's last frame, odd: at the next chunk's first sample */
        t->lpend = 1;
    {                                      /* likewise TRACK 4's events there (plan 06-02 A1) */
        uint32_t d = tape_due(ev, ne, &e, m);
        if (d != NPIQ_TAPE_NO_EV) {
            if (t->xf != 0u && !t->gon)
                t->slice_late = t->slice_late + 1u;
            t->held = d;
        }
    }
    t->nh = k;
    return 1;
}

/* ---- the record pass ---- */

/* the tap's input held finite (a NaN as 0): the decimator's state never takes a non-finite value */
NPIQ_INLINE float tape_san(float x)
{
    if (!(x == x))
        return 0.0f;
    return x > NPIQ_TAPE_BIG ? NPIQ_TAPE_BIG : (x < -NPIQ_TAPE_BIG ? -NPIQ_TAPE_BIG : x);
}

NPIQ_INLINE void tape_ramp(npiq_tape *t, uint32_t n)
{
    if (!t->r_left)
        return;
    t->r_left = t->r_left > n ? t->r_left - n : 0u;
    t->dub = t->dub_tgt - t->dub_step * (float)t->r_left;
    t->inp = t->inp_tgt - t->inp_step * (float)t->r_left;
}

/* st 2: mix is the stereo bus, (L + R) / 2 taken; st 1: mono (npiq_tape_rec_src's mix in t->out). Inlined with a
 * constant st: the bus path's code and arithmetic are those of 06-06 */
NPIQ_INLINE void tape_rec_body(npiq_tape *t, const float *mix, uint32_t m, uint32_t st)
{
    uint32_t fr = t->frame, nh = (m + 1u - (fr & 1u)) >> 1, i, k = 0, nplan = t->nh, pl;
    int16_t *L = t->line;
    if (!L)
        return;
    t->frame = fr + m;
    t->nh = 0;
    if (!t->playing) {                     /* no write can come: the ramps move on, the decimator rests */
        tape_ramp(t, nh);
        return;
    }
    /* playing, armed or not: the decimator runs, so an arm mid-loop starts from a primed state (plan 06-06, R4) */
    pl = t->pw_l0;   /* an erase mid-chunk resets the counters after this snapshot: harmless, len 0 then and no DUB or
                      * tail write follows in the chunk (a first pass's writes, W1, are never weighted) */
    for (i = 0; i < m; i++) {
        float x = tape_san(st == 2u ? (mix[2u * i] + mix[2u * i + 1u]) * 0.5f : mix[i]), h;
        uint32_t wp;
        if ((fr + i) & 1u) {
            t->dec.s[NPIQ_HB_ODD] = x;
            continue;
        }
        h = npiq_hb_down(&t->dec, x);
        tape_ramp(t, 1u);
        if (pl)                            /* the punch weight, counted as npiq_tape_play counted it */
            pl--;
        wp = k < nplan ? t->wplan[k] : NPIQ_TAPE_NOW;
        k++;
        if (wp != NPIQ_TAPE_NOW) {
            uint32_t pos = wp & ~NPIQ_TAPE_W1;
            float dub = (wp & NPIQ_TAPE_W1) ? 0.0f : t->dub;
            float pw = (wp & NPIQ_TAPE_W1) ? 1.0f : tape_pw(t, pl), o = (float)L[pos], s;
            if (pw == 1.0f)                /* steady: the write exactly as before 06-06 */
                s = h * NPIQ_TAPE_SCALE * t->inp + o * dub;
            else                           /* the punch: old + pw x (the steady write - old) */
                s = o + pw * (h * NPIQ_TAPE_SCALE * t->inp + o * (dub - 1.0f));
            if (s > 32767.0f) {
                s = 32767.0f;
                t->clamps = t->clamps + 1u;
            } else if (s < -32767.0f) {
                s = -32767.0f;
                t->clamps = t->clamps + 1u;
            }
            L[pos] = (int16_t)(int32_t)s;  /* truncated toward zero (as the echo's line) */
        }
    }
    for (i = 0; i < 6u; i++)
        if (t->dec.s[i] < TAPE_FLOOR && t->dec.s[i] > -TAPE_FLOOR)
            t->dec.s[i] = 0.0f;
}

void npiq_tape_rec(npiq_tape *t, const float *mix, uint32_t m)
{
    tape_rec_body(t, mix, m, 2u);
}

/* the crossfade's weight at each frame: a moves on after each frame while frames are left, landing on its target */
NPIQ_INLINE float src_next(float *a, float tgt, float step, uint32_t *left)
{
    float w = *a;
    if (*left) {
        if (--*left == 0u)
            *a = tgt;
        else
            *a = w + step;
    }
    return w;
}

void npiq_tape_src_take(npiq_tape *t)
{
    float tgt = t->src_req == NPIQ_TAPE_SRC_USB ? 1.0f : 0.0f;
    if (tgt != t->src_tgt) {
        t->src_tgt = tgt;
        t->src_step = (tgt - t->src_a) * NPIQ_TAPE_SRC_XF_INV;
        t->src_left = NPIQ_TAPE_SRC_XF;
        t->src_switches = t->src_switches + 1u;
    }
    if ((t->src_a != 0.0f || t->src_left) && !t->ext)
        t->ext_missing = t->ext_missing + 1u;
}

/* the monitor at full whenever a block is given, whatever the source: the platform gives one only to a render whose
 * computer's audio it no longer plays after the app (plat.h, plat_usb_audio_in), so the two hand over in the same
 * block, with no ramp and no race (an earlier ramp on the record's crossfade left a 64-frame dip, and a gap of two
 * blocks going back; 07-04 AC-8). The record's input keeps its crossfade (npiq_tape_rec_src) */
uint32_t npiq_tape_monitor(npiq_tape *t, uint32_t m, uint32_t play_on)
{
    const int32_t *x = t->ext;
    float *o = t->out;
    uint32_t i;
    for (i = 0; i < m; i++) {
        float v = (float)(x[2u * i] + x[2u * i + 1u]) * NPIQ_TAPE_EXT_SCALE;
        o[i] = (play_on ? o[i] : 0.0f) + v;
    }
    return 1u;
}

/* the record's body on a mono input (the source usb or crossfading), out of line: its cost is the bus record's
 * (tools/cost/render_cost.py tape_part models both the same way) */
static NPIQ_NOINLINE void tape_rec_mono(npiq_tape *t, const float *o, uint32_t m)
{
    tape_rec_body(t, o, m, 1u);
}

void npiq_tape_rec_src(npiq_tape *t, const float *mix, uint32_t m)
{
    const int32_t *x = t->ext;
    float *o = t->out;                     /* free here: the play pass's output is already in the mix */
    uint32_t i;
    for (i = 0; i < m; i++) {
        float w = src_next(&t->src_a, t->src_tgt, t->src_step, &t->src_left);
        float v = x ? (float)(x[2u * i] + x[2u * i + 1u]) * NPIQ_TAPE_EXT_SCALE : 0.0f;
        o[i] = (1.0f - w) * ((mix[2u * i] + mix[2u * i + 1u]) * 0.5f) + w * v;
    }
    tape_rec_mono(t, o, m);
}
