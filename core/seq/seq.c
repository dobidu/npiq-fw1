/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the sequencer (seq.h, docs/SEQ.md). */
#include "seq.h"
#include "../util/hash.h"

/* ticks per step for each divisor, 384 ticks per beat */
static const uint16_t npiq_div_ticks[NPIQ_DIVS] = { 48u, 64u, 96u, 128u, 192u, 384u };

/* a step beyond the clock's lookahead cannot start inside a chunk: its earliest time (grid less half the longest
 * step, 192 ticks) is still past a whole chunk at the fastest tempo, so schedule_track may stop there */
typedef char npiq_seq_lookahead_fits[(384u / 2u + (NPIQ_SEQ_CHUNK * NPIQ_BPM100_MAX * NPIQ_CLOCK_K) / NPIQ_CLOCK_DEN + 1u
                                      <= NPIQ_CLOCK_LOOKAHEAD_TICKS) ? 1 : -1];

typedef char npiq_seq_queue_pow2[(NPIQ_SEQ_QUEUE & (NPIQ_SEQ_QUEUE - 1u)) == 0u ? 1 : -1];

#define SALT_JITTER 0x4A495454u
#define SALT_PROB   0x50524F42u

uint32_t npiq_seq_ticks_per_step(uint32_t div)
{
    return npiq_div_ticks[div < NPIQ_DIVS ? div : NPIQ_DIV_16];
}

/* tenths of a millisecond to samples, rounded half away from zero: Fs / 10 000 = 2 400 000 / 544 = 75 / 17 */
NPIQ_INLINE int32_t ms10_to_samples(int32_t ms10)
{
    if (ms10 > 40000) ms10 = 40000;
    if (ms10 < -40000) ms10 = -40000;
    return ms10 >= 0 ? (ms10 * 75 + 8) / 17 : -((-ms10 * 75 + 8) / 17);
}

int32_t npiq_seq_ms10_to_samples(int32_t ms10)
{
    return ms10_to_samples(ms10);
}

NPIQ_INLINE int32_t clamp_i32(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void npiq_seq_init(npiq_seq *s, uint32_t bpm100)
{
    uint32_t t, i;
    volatile uint8_t *p = (volatile uint8_t *)s;   /* volatile: the compiler would make this loop a memset call,
                                                     * and core/ links no libc (init only, not the audio path) */
    for (i = 0; i < (uint32_t)sizeof *s; i++)
        p[i] = 0;
    npiq_clock_init(&s->clock, bpm100, 0);
    for (t = 0; t < NPIQ_TRACKS; t++) {
        s->trk[t].length = 16;
        s->trk[t].div = NPIQ_DIV_16;
        s->trk[t].seed = 0x6E706971u + t;
        for (i = 0; i < NPIQ_STEPS_MAX; i++) {
            s->trk[t].step[i].vel = 100;
            s->trk[t].step[i].prob = 100;
            s->trk[t].step[i].note = 60;
        }
    }
    s->bpm_pending = s->clock.inc / NPIQ_CLOCK_K;
}

void npiq_seq_set_bpm(npiq_seq *s, uint32_t bpm100)
{
    s->bpm_pending = bpm100;
}

int npiq_seq_lock_set(npiq_seq *s, uint32_t track, uint32_t step, uint32_t param, int32_t value)
{
    npiq_track_cfg *c;
    uint32_t i;
    if (track >= NPIQ_TRACKS || step >= NPIQ_STEPS_MAX || param >= NPIQ_LOCK_PARAMS)
        return -1;
    c = &s->trk[track];
    value = clamp_i32(value, -32768, 32767);
    for (i = 0; i < c->nlocks; i++)
        if (c->lock[i].step == step && c->lock[i].param == param) {
            c->lock[i].value = (int16_t)value;
            return 0;
        }
    if (c->nlocks >= NPIQ_LOCKS_MAX)
        return -1;
    c->lock[c->nlocks].step = (uint8_t)step;
    c->lock[c->nlocks].param = (uint8_t)param;
    c->lock[c->nlocks].value = (int16_t)value;
    c->nlocks++;
    return 0;
}

void npiq_seq_lock_clear(npiq_seq *s, uint32_t track, uint32_t step, uint32_t param)
{
    npiq_track_cfg *c;
    uint32_t i;
    if (track >= NPIQ_TRACKS)
        return;
    c = &s->trk[track];
    for (i = 0; i < c->nlocks; i++)
        if (c->lock[i].step == step && c->lock[i].param == param) {
            c->lock[i] = c->lock[c->nlocks - 1u];
            c->nlocks--;
            return;
        }
}

/* the step's locks, in one pass: bit 0 = a time lock (tenths of ms in *time), bit 1 = a velocity lock (*vel) */
NPIQ_INLINE uint32_t locks_of(const npiq_track_cfg *c, uint32_t step, int32_t *time, int32_t *vel)
{
    uint32_t i, found = 0;
    for (i = 0; i < c->nlocks; i++)
        if (c->lock[i].step == step) {
            if (c->lock[i].param == NPIQ_LOCK_TIME) {
                *time = c->lock[i].value;
                found |= 1u;
            } else if (c->lock[i].param == NPIQ_LOCK_VEL) {
                *vel = c->lock[i].value;
                found |= 2u;
            }
        }
    return found;
}

/* does this step play on this loop? (probability, condition, fill) */
NPIQ_INLINE int step_plays(const npiq_seq *s, const npiq_track_cfg *c, uint32_t t, const npiq_step *st,
                           uint32_t pos, uint32_t loop)
{
    if (!st->on)
        return 0;
    if ((st->flags & NPIQ_STEP_FILL) && !s->fill)
        return 0;
    if (st->cond_b && (loop % st->cond_b) != (uint32_t)(st->cond_a ? st->cond_a - 1u : 0u))
        return 0;
    if (st->prob < 100u) {
        uint32_t h = npiq_hash3(c->seed ^ SALT_PROB, (t << 8) | pos, loop);
        if (((h >> 8) % 100u) >= st->prob)
            return 0;
    }
    return 1;
}

/* JITTER in samples: a hash of (seed, TRACK and KIT instrument, step, and the loop when live), spread over +-amp */
NPIQ_INLINE int32_t jitter_samples(const npiq_track_cfg *c, uint32_t t, uint32_t pos, uint32_t loop, int32_t half)
{
    int32_t amp, r;
    uint32_t h;
    if (c->jitter == 0)
        return 0;
    amp = (int32_t)((uint32_t)(c->jitter > 100u ? 100u : c->jitter) * (uint32_t)half / 100u);
    h = npiq_hash3(c->seed ^ SALT_JITTER, (t << 8) | pos, c->live ? loop + 1u : 0u);
    r = (int32_t)(h >> 20) - 2048;                 /* -2048..2047 */
    return (r * amp) / 2048;                       /* |r x amp| < 2^11 x 2^17 */
}

/* schedule TRACK t's steps whose earliest time falls inside the next m samples */
NPIQ_HOT static void schedule_track(npiq_seq *s, uint32_t t, uint32_t m)
{
    npiq_track_cfg *c = &s->trk[t];
    npiq_track_run *r = &s->run[t];
    uint32_t tps = npiq_seq_ticks_per_step(c->div);
    uint32_t len = c->length == 0 ? 1u : (c->length > NPIQ_STEPS_MAX ? NPIQ_STEPS_MAX : c->length);
    int32_t half = (int32_t)(((tps >> 1) * NPIQ_CLOCK_DEN + (s->clock.inc >> 1)) / s->clock.inc);
    uint32_t now = s->clock.sample;

    for (;;) {
        int32_t d = (int32_t)(r->next_grid - s->clock.tick);
        uint32_t j = d < 0 ? 0u : (uint32_t)d, pos, loop;
        int32_t grid, off;
        const npiq_step *st;

        if (j > NPIQ_CLOCK_LOOKAHEAD_TICKS)
            break;
        grid = (int32_t)npiq_clock_samples_to(&s->clock, j);
        if (grid - half >= (int32_t)m)
            break;

        if (r->pos >= len) {                        /* the length was shortened */
            r->pos = 0;
            r->loop++;
        }
        pos = r->pos;
        loop = r->loop;
        st = &c->step[pos];

        if (step_plays(s, c, t, st, pos, loop)) {
            uint32_t mask = t == NPIQ_TRACK_KIT ? st->kit : 1u, i;
            int32_t vel = st->vel, lock_t = 0;
            (void)locks_of(c, pos, &lock_t, &vel);
            for (i = 0; mask; i++, mask >>= 1) {     /* up to the highest instrument played: 1 pass off the KIT */
                int32_t drag = c->drag10, at;
                uint32_t k, abs_at;
                npiq_event *e;
                if (!(mask & 1u))
                    continue;
                if (t == NPIQ_TRACK_KIT)
                    drag += s->kit_drag10[i];
                off = clamp_i32(ms10_to_samples(drag), -half, half);
                off += jitter_samples(c, (t << 4) | i, pos, loop, half);
                off += ms10_to_samples(lock_t);
                off = clamp_i32(off, -half, half);
                at = grid + off;
                if (at < 0) {
                    at = 0;
                    s->late++;
                }
                abs_at = now + (uint32_t)at;
                if ((int32_t)(abs_at - r->last[i]) < 0)   /* keep each instrument in time order across a tempo jump */
                    abs_at = r->last[i];
                if (r->nq >= NPIQ_SEQ_QUEUE) {
                    s->dropped++;
                    continue;
                }
                r->last[i] = abs_at;
                /* insertion into the ring: with the total offset within half a step, an event never precedes one of
                 * an earlier step at a steady tempo, so it moves past at most the other instruments of its step */
                for (k = r->nq; k > 0; k--) {
                    npiq_event *p = &r->q[(r->head + k - 1u) & (NPIQ_SEQ_QUEUE - 1u)];
                    if ((int32_t)(p->offset - abs_at) <= 0)
                        break;
                    r->q[(r->head + k) & (NPIQ_SEQ_QUEUE - 1u)] = *p;
                }
                e = &r->q[(r->head + k) & (NPIQ_SEQ_QUEUE - 1u)];
                e->offset = abs_at;
                e->track = (uint8_t)t;
                e->inst = (uint8_t)(t == NPIQ_TRACK_KIT ? i : 0u);
                e->note = st->note;
                e->vel = (uint8_t)clamp_i32(vel, 1, 127);
                e->step = (uint8_t)pos;
                e->dev = (int32_t)(abs_at - now) - grid;
                r->nq++;
            }
        }

        r->next_grid += tps;
        r->steps_done++;
        if (++r->pos >= len) {
            r->pos = 0;
            r->loop++;
        }
    }
}

NPIQ_HOT uint32_t npiq_seq_block(npiq_seq *s, uint32_t n, npiq_event *out, uint32_t max)
{
    uint32_t done = 0, count = 0, t, now;

    if (s->bpm_pending != s->clock.inc / NPIQ_CLOCK_K)
        npiq_clock_set_bpm(&s->clock, s->bpm_pending);

    while (done < n) {
        uint32_t m = n - done;
        if (m > NPIQ_SEQ_CHUNK)
            m = NPIQ_SEQ_CHUNK;
        now = s->clock.sample;

        for (t = 0; t < NPIQ_TRACKS; t++) {
            npiq_track_run *r = &s->run[t];
            uint32_t i;
            for (i = 0; i < NPIQ_KIT_INSTR; i++)          /* an old "last" never looks like the future after a wrap */
                if ((int32_t)(r->last[i] - now) < 0)
                    r->last[i] = now;
            schedule_track(s, t, m);
        }

        /* merge the TRACKS' queue heads that fall inside the chunk: earliest first, ties in TRACK order */
        for (;;) {
            uint32_t best = NPIQ_TRACKS, bo = m;
            for (t = 0; t < NPIQ_TRACKS; t++) {
                const npiq_track_run *r = &s->run[t];
                if (r->nq && r->q[r->head].offset - now < bo) {
                    bo = r->q[r->head].offset - now;
                    best = t;
                }
            }
            if (best == NPIQ_TRACKS)
                break;
            {
                npiq_track_run *r = &s->run[best];
                if (count < max) {
                    out[count] = r->q[r->head];
                    out[count].offset = bo + done;
                    count++;
                } else {
                    s->dropped++;
                }
                r->head = (uint8_t)((r->head + 1u) & (NPIQ_SEQ_QUEUE - 1u));
                r->nq--;
            }
        }

        npiq_clock_advance(&s->clock, m);
        done += m;
    }
    return count;
}
