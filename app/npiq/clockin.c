/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the MIDI clock in (plan 07-04): see clockin.h, docs/MIDI.md "Clock in". The main loop and, for
 * clockin_pulse, the audio context; no plat.h, no libc, no 64-bit division. */
#include "clockin.h"
#include "../../core/util/hot.h"          /* NPIQ_BARRIER */

#define CI_FIT   6u                       /* F8s in the window before its own slope is used (the prior one before) */
#define CI_JUMP  48000u                   /* a pulse 0 or a relock 2 ms off the line: the sender's grid moved */

void clockin_init(clockin *c)
{
    static const clockin zero;            /* main loop only: the copy may be a library call (not the audio context) */
    uint32_t i;
    *c = zero;
    c->spp = CI_NONE;
    c->k_seen = CI_NONE;
    c->k_last = CI_NONE;
    for (i = 0; i < CI_RING; i++)
        c->fk[i] = CI_NONE;
}

static void clear_refs(clockin *c)
{
    uint32_t i;
    for (i = 0; i < CI_RING; i++)
        c->fk[i] = CI_NONE;
}

static void keep_ref(clockin *c, uint32_t k, uint32_t t)
{
    c->ft[k & (CI_RING - 1u)] = t;
    c->fk[k & (CI_RING - 1u)] = k;
}

static int32_t round_f(float x)
{
    return (int32_t)(x < 0.0f ? x - 0.5f : x + 0.5f);
}

/* the line's time of F8 number n: its centre + period x (n - its centre's number) */
static uint32_t line_at(const clockin *c, uint32_t n)
{
    return c->ct + (uint32_t)round_f(c->ctf + c->p * ((float)(int32_t)(n - c->cn) - c->cnf));
}

/* the window over again from F8 number n at t, the period kept (the sender's grid moved, or a new port) */
static void window_restart(clockin *c, uint32_t n, uint32_t t)
{
    c->wn = 0;
    c->wh = 0;
    c->ct = t;
    c->ctf = 0.0f;
    c->cn = n;
    c->cnf = 0.0f;
    c->seen = c->p > 0.0f ? 2u : 1u;
}

/* F8 number n at t into the window, then the fit: least squares over the last CI_WIN F8 (their numbers, so a missing
 * one leaves a gap, not a slip). With fewer than CI_FIT in it, and a period known, only the centre moves */
static void window_put(clockin *c, uint32_t n, uint32_t t)
{
    uint32_t i, j, m, r, n0;
    float mx = 0.0f, my = 0.0f, sxy = 0.0f, sxx = 0.0f;
    c->wt[c->wh] = t;
    c->wnum[c->wh] = n;
    c->wh = (c->wh + 1u) % CI_WIN;
    if (c->wn < CI_WIN)
        c->wn++;
    m = c->wn;
    j = (c->wh + CI_WIN - m) % CI_WIN;   /* the oldest */
    r = c->wt[j];
    n0 = c->wnum[j];
    for (i = 0; i < m; i++) {
        uint32_t x = (j + i) % CI_WIN;
        mx += (float)(c->wnum[x] - n0);
        my += (float)(int32_t)(c->wt[x] - r);
    }
    mx /= (float)m;
    my /= (float)m;
    if (m >= CI_FIT || (m >= 2u && c->p <= 0.0f)) {
        for (i = 0; i < m; i++) {
            uint32_t x = (j + i) % CI_WIN;
            float dx = (float)(c->wnum[x] - n0) - mx;
            sxy += dx * ((float)(int32_t)(c->wt[x] - r) - my);
            sxx += dx * dx;
        }
        if (sxx > 0.0f)
            c->p = sxy / sxx;             /* (out of 20-300 BPM: clamped where the tempo is made, bpm_of) */
    }
    c->ct = r + (uint32_t)(int32_t)my;
    c->ctf = my - (float)(int32_t)my;
    c->cn = n0 + (uint32_t)mx;
    c->cnf = mx - (float)(uint32_t)mx;
    c->seen = c->p > 0.0f ? 2u : 1u;
    c->last = t;
}

/* an F8 at t: numbered (a missing one counted past, a doubled one dropped), into the window; returns its filtered
 * time (the line's), or CI_NONE when dropped */
static uint32_t take_f8(clockin *c, uint32_t t, int restart)
{
    uint32_t n = c->n8 + 1u;
    if (c->seen == 0u) {
        c->n8 = 0;
        window_restart(c, 0, t);
        window_put(c, 0, t);
        return t;
    }
    if (c->seen >= 2u) {
        float d = (float)(int32_t)(t - line_at(c, n)), p = c->p, gap = (float)(int32_t)(t - c->last);
        if (restart && (d > (float)CI_JUMP || d < -(float)CI_JUMP)) {
            window_restart(c, n, t);     /* the sender's grid moved: the line from here, the period kept */
            c->restarts++;
        } else if (gap > 1.5f * p) {      /* F8s missing: numbered past them (from the last one: a tempo step is */
            uint32_t m = (uint32_t)round_f(gap / p) - 1u;   /* no gap) */
            c->gaps_dropped += m;
            c->ext_n += m;
            n += m;
        } else if (gap < 0.5f * p) {      /* one too many (a doubled F8): dropped */
            c->gaps_dropped++;
            return CI_NONE;
        }
    }
    c->n8 = n;
    window_put(c, n, t);
    return c->seen >= 2u ? line_at(c, n) : t;
}

static void f8(clockin *c, uint32_t t)
{
    uint32_t ft;
    if (c->state == CI_ST_LOST && c->running && !c->start_wait) {   /* relock: numbered as the nearest pulse */
        uint32_t k = 0;
        if (c->k_last != CI_NONE && c->p > 0.0f) {   /* the last internal pulse read, and its time */
            int32_t d = (int32_t)(t + CI_D - c->t_last);
            k = c->k_last + (uint32_t)round_f((float)d / c->p);
        }
        (void)take_f8(c, t, 1);
        clear_refs(c);
        c->ext_n = k;
        keep_ref(c, k, t);
        c->ext_n++;
        c->state = CI_ST_ACQ;
        c->acq_left = CI_ACQ;
        c->relocks++;
        return;
    }
    ft = take_f8(c, t, c->start_wait != 0u);
    if (ft == CI_NONE)
        return;
    if (c->start_wait) {                  /* pulse 0: the sequencer starts at its stamp + D */
        c->start_wait = 0;
        c->running = 1;
        clear_refs(c);
        c->ext_n = 0;
        c->start_target = ft + CI_D;      /* the fitted time: the stamp itself when the window restarted */
        c->start_tick_req = c->start_tick;
        NPIQ_BARRIER();                   /* the target and tick before the request that publishes them */
        c->start_req = c->start_req + 1u;
        c->todo |= 1u << CI_DO_START;
        c->starts++;
        c->state = CI_ST_ACQ;
        c->acq_left = CI_ACQ;
        c->k_seen = CI_NONE;
        c->err = 0;
    }
    if (c->running) {
        keep_ref(c, c->ext_n, ft);
        c->ext_n++;
    }
}

void clockin_rt(clockin *c, uint32_t st, uint32_t t24, uint32_t port)
{
    if (st == 0xF8u) {
        c->f8++;
        if (c->port && c->port != port && c->state != CI_ST_LOST) {
            c->other_port++;
            return;
        }
        if (c->port != port) {            /* a new ruling port: its tempo is measured afresh */
            c->port = port;
            c->seen = 0;
            c->p = 0.0f;
        }
        f8(c, t24);                       /* set aside by the panel's STOP: still measured, never written */
        return;
    }
    if (st == 0xFAu || st == 0xFBu) {
        if (st == 0xFBu && c->running && !c->ignored) {
            c->fb_ignored++;
            return;
        }
        if (c->running || c->ignored)
            c->todo |= 1u << CI_DO_STOP;  /* FA while playing restarts from 0 (MIDI 1.0) */
        c->start_cancel = c->start_req;   /* an earlier start not yet taken is replaced */
        c->ignored = 0;
        c->running = 0;
        c->start_wait = 1u;
        c->start_tick = (st == 0xFBu && c->spp != CI_NONE) ? c->spp * 96u : 0u;
        c->spp = CI_NONE;                 /* used by this FB, or cleared by FA */
        if (port && !c->port)
            c->port = port;
        return;
    }
    if (st == 0xFCu) {
        if (!c->running && !c->start_wait) {
            c->fc_ignored++;
            return;
        }
        c->running = 0;
        c->start_wait = 0;
        c->start_cancel = c->start_req;   /* a start not yet taken is taken back */
        if (c->state != CI_ST_IGNORED)
            c->state = CI_ST_IDLE;
        c->todo |= 1u << CI_DO_STOP;
    }
}

void clockin_spp(clockin *c, uint32_t sixteenths, uint32_t port)
{
    (void)port;
    if (c->running) {
        c->spp_ignored++;
        return;
    }
    c->spp = sixteenths & 0x3FFFu;
}

#define CI_RELOCK (2u * 24000u)          /* a call this far off the line moves it (as 07-03's MIDI_RELOCK) */

uint32_t clockin_call(clockin *c, uint32_t t24)
{
    uint32_t at;
    int32_t off;
    if (!c->anchored) {
        c->a_t = t24;
        c->a_f = c->frames;
        c->anchored = 1u;
        return t24;
    }
    at = c->a_t + (c->frames - c->a_f) * CI_TPF;
    off = (int32_t)(t24 - at);
    if (off > (int32_t)CI_RELOCK || off < -(int32_t)CI_RELOCK) {
        c->a_t = t24;
        c->a_f = c->frames;
        c->line_relocks++;
        return t24;
    }
    c->a_t += (uint32_t)(off / 16);       /* the calls' mean: 1/16 of each offset (truncated toward 0) */
    return c->a_t + (c->frames - c->a_f) * CI_TPF;
}

int clockin_start_at(clockin *c, uint32_t t0, uint32_t n, uint32_t *f, uint32_t *tick)
{
    uint32_t req = c->start_req, fr;
    int32_t d;
    if (req == c->start_seen)
        return 0;
    NPIQ_BARRIER();                       /* the request before its target and tick */
    if (c->start_cancel == req) {         /* taken back by a stop */
        c->start_seen = req;
        return 0;
    }
    d = (int32_t)(c->start_target - t0);
    if (d < 0) {
        fr = 0;
        c->start_late++;                  /* its frame has passed: at once */
    } else {
        fr = ((uint32_t)d + CI_TPF / 2u) / CI_TPF;
        if (fr >= n)
            return 0;                     /* a later call */
    }
    c->start_seen = req;
    *f = fr;
    *tick = c->start_tick_req;
    return 1;
}

void clockin_call_end(clockin *c, uint32_t n)
{
    c->frames += n;
}

void clockin_pulse(clockin *c, uint32_t t, int start)
{
    uint32_t w = c->pw;
    if (start)
        c->pn = 0;
    c->pk[w & (CI_PRING - 1u)] = c->pn;
    c->pt[w & (CI_PRING - 1u)] = t;
    NPIQ_BARRIER();                       /* the entry before the index that publishes it */
    c->pw = w + 1u;
    c->pn++;
}

static uint32_t bpm_of(clockin *c, float p)
{
    uint32_t q = (uint32_t)(p + 0.5f) >> 2, bpm;
    if (q == 0u)
        q = 1u;
    bpm = 1500000000u / q;                /* 60 x 24e6 x 100 / 24 / 4: one 32 / 32 division */
    if (bpm < 2000u || bpm > 30000u) {
        c->clamped++;
        bpm = bpm < 2000u ? 2000u : 30000u;
    }
    return bpm;
}

uint32_t clockin_frame(clockin *c, uint32_t now, int playing)
{
    uint32_t w = c->pw, out;
    float f = 1.0f;
    NPIQ_BARRIER();                       /* the index before the entries */
    if (w - c->pr > CI_PRING)
        c->pr = w - CI_PRING;
    while (c->pr != w) {                  /* the internal pulses since the last pass */
        uint32_t k = c->pk[c->pr & (CI_PRING - 1u)], t = c->pt[c->pr & (CI_PRING - 1u)], ref;
        c->pr++;
        c->k_last = k;
        c->t_last = t;
        if (!c->running || c->state == CI_ST_LOST || c->state == CI_ST_IGNORED)
            continue;
        if (c->fk[k & (CI_RING - 1u)] == k) {
            ref = c->ft[k & (CI_RING - 1u)];
        } else if (c->seen >= 2u && c->ext_n != 0u) {   /* its F8 not in yet (the sender slowed down past D): */
            ref = line_at(c, c->n8 + (k - (c->ext_n - 1u)));   /* where the line puts it */
            c->no_ref++;
        } else {
            c->no_ref++;
            continue;
        }
        c->err = (int32_t)(t - (ref + CI_D));
        c->k_seen = k;
        if (c->state == CI_ST_LOCK && (c->err > (int32_t)CI_REACQ || c->err < -(int32_t)CI_REACQ)) {
            c->state = CI_ST_ACQ;        /* a step of the tempo: +-0.5 % would take seconds to catch up */
            c->acq_left = CI_ACQ;
            c->reacq++;
        }
        if (k == 0u && t != c->ft[0] + CI_D) {
            if ((int32_t)(t - (c->ft[0] + CI_D)) > (int32_t)CI_TPF)
                c->late++;                /* the start's frame had passed: started at once */
        }
        if (c->acq_left && --c->acq_left == 0u)
            c->state = CI_ST_LOCK;
    }
    if (c->port && c->seen >= 2u && c->state != CI_ST_LOST &&
        (int32_t)(now - c->last) > (int32_t)((float)CI_LOST * c->p)) {
        if (c->state == CI_ST_IDLE || c->state == CI_ST_IGNORED) {   /* stopped and gone: back to the internal clock */
            c->port = 0;
            c->seen = 0;
            c->ignored = 0;
            c->state = CI_ST_IDLE;
            c->gone++;
            return 0;
        }
        c->state = CI_ST_LOST;
        c->losts++;
    }
    if (c->seen < 2u || c->ignored || c->state == CI_ST_LOST)
        return 0;
    c->bpm_meas = bpm_of(c, c->p);
    if (c->running && playing && c->k_seen != CI_NONE) {
        int32_t e = c->err;
        float lim = c->state == CI_ST_LOCK ? CI_LOCK_MAX : CI_ACQ_MAX;
        if (c->state != CI_ST_LOCK || e > (int32_t)CI_DEADBAND || e < -(int32_t)CI_DEADBAND) {
            f = (float)e / (CI_KP * c->p);
            f = f > lim ? lim : (f < -lim ? -lim : f);
            f = 1.0f + f;
        }
    }
    out = (uint32_t)((float)c->bpm_meas * f + 0.5f);
    out = out < 2000u ? 2000u : (out > 30000u ? 30000u : out);
    if (out == c->bpm_written)
        return 0;
    if (!(c->running && c->state == CI_ST_ACQ) && out + CI_HYST(out) > c->bpm_written &&
        out < c->bpm_written + CI_HYST(out))
        return 0;                         /* but acquiring: a change under 0.05 % waits (locked: the phase lock's) */
    c->bpm_written = out;
    c->writes++;
    return out;
}

uint32_t clockin_take(clockin *c)
{
    uint32_t x = c->todo;
    c->todo = 0;
    return x;
}

void clockin_panel_stop(clockin *c)
{
    c->start_cancel = c->start_req;
    c->ignored = 1u;
    c->running = 0;
    c->start_wait = 0;
    c->state = c->port ? CI_ST_IGNORED : CI_ST_IDLE;
}

int clockin_panel_play(clockin *c, uint32_t now)
{
    if (c->port && c->seen >= 2u && (int32_t)(now - c->last) <= (int32_t)((float)CI_LOST * c->p)) {
        c->play_ignored++;                /* an external clock runs: PLAY does nothing (decision 4) */
        return 0;
    }
    return 1;
}

uint32_t clockin_source(const clockin *c)
{
    if (!c->port || (c->seen < 2u && !c->running && !c->start_wait))
        return CI_SRC_INT;
    return c->port;
}

uint32_t clockin_state(const clockin *c)
{
    return c->state;
}
