/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the sequencer (seq.h, docs/SEQ.md). */
#include "seq.h"
#include "../util/hash.h"
#include "../pitch/pmod.h"
#include "../pitch/tuning.h"
#include "../voice/fm_patches.h"
#include "../voice/cloud_patches.h"

/* ticks per step for each divisor, 384 ticks per beat */
static const uint16_t npiq_div_ticks[NPIQ_DIVS] = { 48u, 64u, 96u, 128u, 192u, 384u };

/* a step beyond the clock's lookahead cannot start inside a chunk: its earliest time (grid less half the longest
 * step, 192 ticks) is still past a whole chunk at the fastest tempo, so schedule_track may stop there */
typedef char npiq_seq_lookahead_fits[(384u / 2u + (NPIQ_SEQ_CHUNK * NPIQ_BPM100_MAX * NPIQ_CLOCK_K) / NPIQ_CLOCK_DEN + 1u
                                      <= NPIQ_CLOCK_LOOKAHEAD_TICKS) ? 1 : -1];

typedef char npiq_seq_queue_pow2[(NPIQ_SEQ_QUEUE & (NPIQ_SEQ_QUEUE - 1u)) == 0u ? 1 : -1];

/* RICOCHET bounds (docs/SEQ.md): the first gap in Q7 samples is round(2 Fs x 128 / grav) = round(192 000 000 /
 * (17 grav)) <= 11 294 118 < 2^24; times r_q8 <= 243 it stays in 32 bits; 16 gaps sum below 2^32 too */
#define RICO_K        192000000u
#define RICO_R_MAX    ((256u * NPIQ_RICO_BOUNCE_MAX + 50u) / 100u)
#define RICO_GAP_MAX  ((2u * RICO_K + 17u * NPIQ_RICO_GRAV_MIN) / (34u * NPIQ_RICO_GRAV_MIN))
typedef char npiq_rico_gap_fits[RICO_GAP_MAX < (1u << 24) && RICO_GAP_MAX <= 0xFFFFFFFFu / RICO_R_MAX ? 1 : -1];
typedef char npiq_rico_sum_fits[RICO_GAP_MAX <= (0xFFFFFFFFu - 64u) / NPIQ_RICO_COUNT_MAX ? 1 : -1];
typedef char npiq_rico_voices_fit[NPIQ_VOICES <= 16u ? 1 : -1];

#define SALT_JITTER 0x4A495454u
#define SALT_PROB   0x50524F42u
#define SALT_DROP   0x44524F50u   /* the instrument's (TRACK's) own chance, plan 03-06 */

NPIQ_INLINE uint32_t ticks_per_step(uint32_t div)
{
    return npiq_div_ticks[div < NPIQ_DIVS ? div : NPIQ_DIV_16];
}

uint32_t npiq_seq_ticks_per_step(uint32_t div)
{
    return ticks_per_step(div);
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

NPIQ_INLINE uint32_t clamp_u32(uint32_t v, uint32_t lo, uint32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* inline for the render (ball_hit); the exported copies below are for tests and the UI */
NPIQ_INLINE uint32_t rico_first_gap_q7(uint32_t grav)
{
    grav = clamp_u32(grav, NPIQ_RICO_GRAV_MIN, NPIQ_RICO_GRAV_MAX);
    return (2u * RICO_K + 17u * grav) / (34u * grav);
}

NPIQ_INLINE uint32_t rico_r_q8(uint32_t bounce)
{
    bounce = clamp_u32(bounce, NPIQ_RICO_BOUNCE_MIN, NPIQ_RICO_BOUNCE_MAX);
    return (256u * bounce + 50u) / 100u;
}

uint32_t npiq_rico_first_gap_q7(uint32_t grav)
{
    return rico_first_gap_q7(grav);
}

uint32_t npiq_rico_r_q8(uint32_t bounce)
{
    return rico_r_q8(bounce);
}

/* a copy within the ranges: the render never trusts what the UI wrote */
NPIQ_INLINE npiq_rico rico_clamped(npiq_rico r)
{
    r.grav = (uint8_t)clamp_u32(r.grav, NPIQ_RICO_GRAV_MIN, NPIQ_RICO_GRAV_MAX);
    r.bounce = (uint8_t)clamp_u32(r.bounce, NPIQ_RICO_BOUNCE_MIN, NPIQ_RICO_BOUNCE_MAX);
    r.count = (uint8_t)clamp_u32(r.count, 1u, NPIQ_RICO_COUNT_MAX);
    r.decay = (uint8_t)clamp_u32(r.decay, 0u, NPIQ_RICO_DECAY_MAX);
    r.rise = (int16_t)clamp_i32(r.rise, -NPIQ_RICO_RISE_MAX, NPIQ_RICO_RISE_MAX);
    r.dir = r.dir == NPIQ_RICO_INVERTED ? (uint8_t)NPIQ_RICO_INVERTED : (uint8_t)NPIQ_RICO_NORMAL;
    r.pad = 0;
    return r;
}

/* The ball's gaps (docs/SEQ.md "RICOCHET"), Q7 samples, from settings already clamped: the first gap, then each one
 * r times the previous, at most count of them, ending early when a gap falls under 2 ms (the ball at rest), returning
 * n; then the playing order (inverted reverses them). The one copy of the rule: the render's ball_hit (inlined) and
 * the UI's figure (npiq_rico_gaps) both call these two, so the figure is what plays. Two pieces so ball_hit keeps its
 * early return between them (the optimiser's merge layout, which make cost's loop bounds follow, stays as it was). */
NPIQ_INLINE uint32_t rico_gaps_fill(uint32_t grav, uint32_t bounce, uint32_t count, uint32_t *gap)
{
    uint32_t g = rico_first_gap_q7(grav), rq = rico_r_q8(bounce), n;
    for (n = 0; n < count && g >= (NPIQ_RICO_MIN_GAP << 7); n++) {   /* the ball comes to rest early */
        gap[n] = g;
        g = (g * rq) >> 8;
    }
    return n;
}

NPIQ_INLINE void rico_gaps_order(uint32_t dir, uint32_t *gap, uint32_t n)
{
    uint32_t g, i;
    if (dir == NPIQ_RICO_INVERTED)
        for (i = 0; i < n / 2u; i++) {
            g = gap[i];
            gap[i] = gap[n - 1u - i];
            gap[n - 1u - i] = g;
        }
}

/* the share of the velocity a bounce keeps, Q16: round((100 - decay) % x 65536), decay already clamped. (Clamping
 * here again changes how the optimiser lays out the merge in npiq_seq_block: make cost's loop map, 03-07.) */
NPIQ_INLINE uint32_t rico_keep16(uint32_t decay)
{
    return ((100u - decay) * 65536u + 50u) / 100u;
}

uint32_t npiq_rico_gaps(const npiq_rico *r, uint32_t gap_q7[NPIQ_RICO_COUNT_MAX])
{
    npiq_rico c = rico_clamped(*r);
    uint32_t n = rico_gaps_fill(c.grav, c.bounce, c.count, gap_q7);
    rico_gaps_order(c.dir, gap_q7, n);
    return n;
}

uint32_t npiq_rico_keep16(uint32_t decay)
{
    return rico_keep16(clamp_u32(decay, 0u, NPIQ_RICO_DECAY_MAX));
}

static const npiq_rico rico_default = { 10u, 60u, 8u, 15u, 0, NPIQ_RICO_NORMAL, 0u };

int npiq_pattern_rico_set(npiq_pattern *p, uint32_t track, uint32_t inst, const npiq_rico *r)
{
    if (track >= NPIQ_TRACKS || (track == NPIQ_TRACK_KIT && inst >= NPIQ_KIT_INSTR))
        return -1;
    if (track == NPIQ_TRACK_KIT)
        p->kit_rico[inst] = rico_clamped(*r);
    else
        p->trk[track].rico = rico_clamped(*r);
    return 0;
}

static int32_t lim_i(int32_t v, int32_t lo, int32_t hi, int *n)
{
    if (v < lo) { (*n)++; return lo; }
    if (v > hi) { (*n)++; return hi; }
    return v;
}

static uint32_t lim_u(uint32_t v, uint32_t lo, uint32_t hi, int *n)
{
    if (v < lo) { (*n)++; return lo; }
    if (v > hi) { (*n)++; return hi; }
    return v;
}

int npiq_pattern_pitch_set(npiq_pattern *p, uint32_t track, const npiq_track_pitch *b)
{
    npiq_track_pitch *d;
    int n = 0;
    if (track >= NPIQ_TRACKS || track == NPIQ_TRACK_TAPE)   /* TRACK 4's slot is the TAPE's (plan 06-01) */
        return -1;
    d = &p->trk[track].slot.pitch;
    d->own = (uint8_t)lim_u(b->own, 0u, 1u, &n);
    d->table = (uint8_t)lim_u(b->table, 0u, NPIQ_TUNINGS - 1u, &n);
    d->ref = (uint8_t)lim_u(b->ref, 0u, NPIQ_TUNING_DEGREES - 1u, &n);
    d->drift_depth = (uint8_t)lim_u(b->drift_depth, 0u, NPIQ_PMOD_DRIFT_DEPTH_MAX, &n);
    d->vib_depth = (uint8_t)lim_u(b->vib_depth, 0u, NPIQ_PMOD_VIB_DEPTH_MAX, &n);
    d->spread = (uint8_t)lim_u(b->spread, 0u, NPIQ_PITCH_SPREAD_MAX, &n);
    d->cents = (int8_t)lim_i(b->cents, -NPIQ_PITCH_CENTS_MAX, NPIQ_PITCH_CENTS_MAX, &n);
    d->pad = 0;
    d->drift_rate = (uint16_t)lim_u(b->drift_rate, NPIQ_PMOD_DRIFT_RATE_MIN, NPIQ_PMOD_DRIFT_RATE_MAX, &n);
    d->glide_ms = (uint16_t)lim_u(b->glide_ms, 0u, NPIQ_PMOD_GLIDE_MAX, &n);
    d->vib_rate = (uint16_t)lim_u(b->vib_rate, NPIQ_PMOD_VIB_RATE_MIN, NPIQ_PMOD_VIB_RATE_MAX, &n);
    d->vib_delay_ms = (uint16_t)lim_u(b->vib_delay_ms, 0u, NPIQ_PMOD_VIB_DELAY_MAX, &n);
    return n;
}

int npiq_pattern_tape_set(npiq_pattern *p, uint32_t speed, uint32_t rev, uint32_t dub, uint32_t input)
{
    npiq_tape_cfg *d = &p->trk[NPIQ_TRACK_TAPE].slot.tape;
    volatile uint8_t *pad = d->pad;        /* volatile: not a memset call */
    int n = 0;
    uint32_t i;
    d->speed = (int8_t)((int32_t)lim_u(speed, NPIQ_TAPE_SPEED_MIN, NPIQ_TAPE_SPEED_MAX, &n) - 100);
    d->rev = (uint8_t)lim_u(rev, 0u, 1u, &n);
    d->dub = (uint8_t)lim_u(dub, 0u, 100u, &n);
    d->input_off = (uint8_t)(100u - lim_u(input, 0u, 100u, &n));
    for (i = 0; i < 12u; i++)
        pad[i] = 0;
    return n;
}

int npiq_pattern_signal_set(npiq_pattern *p, uint32_t track, const npiq_track_signal *b)
{
    npiq_track_signal *d;
    int n = 0;
    if (track >= NPIQ_TRACKS)
        return -1;
    d = &p->signal[track];
    /* -128 (off) is in range; -127..+12 are levels */
    d->gain2 = (int8_t)(b->gain2 == NPIQ_SIGNAL_GAIN2_OFF ? NPIQ_SIGNAL_GAIN2_OFF
                                                          : lim_i(b->gain2, NPIQ_SIGNAL_GAIN2_MIN, NPIQ_SIGNAL_GAIN2_MAX, &n));
    d->pan = (int8_t)lim_i(b->pan, NPIQ_SIGNAL_PAN_MIN, NPIQ_SIGNAL_PAN_MAX, &n);
    d->echo = (uint8_t)lim_u(b->echo, 0u, NPIQ_SIGNAL_SEND_MAX, &n);
    d->reverb = (uint8_t)lim_u(b->reverb, 0u, NPIQ_SIGNAL_SEND_MAX, &n);
    d->pump = (uint8_t)lim_u(b->pump, 0u, NPIQ_SIGNAL_PUMP_MAX, &n);
    d->mute = (uint8_t)lim_u(b->mute, 0u, 1u, &n);
    d->pad[0] = d->pad[1] = 0;
    return n;
}

int npiq_pattern_cents_set(npiq_pattern *p, uint32_t track, int32_t cents)
{
    int n = 0;
    if (track != 1u && track != 2u)   /* FM, CLOUD only; KIT and TAPE: PRESETS does nothing (plan 07-01) */
        return -1;
    p->trk[track].slot.pitch.cents = (int8_t)lim_i(cents, -NPIQ_PITCH_CENTS_MAX, NPIQ_PITCH_CENTS_MAX, &n);
    return n;
}

int npiq_pattern_master_set(npiq_pattern *p, const npiq_master_signal *b)
{
    npiq_master_signal *d = &p->master;
    uint32_t k;
    int n = 0;
    d->wear = (uint8_t)lim_u(b->wear, 0u, NPIQ_WEAR_MAX, &n);
    for (k = 0; k < NPIQ_WEAR_STAGES; k++)
        d->stage[k] = (uint8_t)(b->stage[k] == NPIQ_WEAR_FOLLOW ? NPIQ_WEAR_FOLLOW
                                                                : lim_u(b->stage[k], 0u, NPIQ_WEAR_MAX, &n));
    d->pad = 0;
    return n;
}

int npiq_pattern_fx_set(npiq_pattern *p, const npiq_fx_signal *b)
{
    npiq_fx_signal *d = &p->fx;
    int n = 0;
    d->echo_time = b->echo_time;
    d->echo_sync = (uint8_t)lim_u(b->echo_sync, 0u, NPIQ_FX_SYNC_MAX, &n);
    d->echo_fb = (uint8_t)lim_u(b->echo_fb, 0u, NPIQ_FX_FB_MAX, &n);
    d->echo_tone = (uint8_t)lim_u(b->echo_tone, 0u, NPIQ_FX_PCT_MAX, &n);
    d->echo_ret = (uint8_t)lim_u(b->echo_ret, 0u, NPIQ_FX_PCT_MAX, &n);
    d->rev_decay = (uint8_t)lim_u(b->rev_decay, 0u, NPIQ_FX_PCT_MAX, &n);
    d->rev_damp = (uint8_t)lim_u(b->rev_damp, 0u, NPIQ_FX_PCT_MAX, &n);
    d->rev_ret = (uint8_t)lim_u(b->rev_ret, 0u, NPIQ_FX_PCT_MAX, &n);
    return n;
}

int npiq_pattern_pump_set(npiq_pattern *p, const npiq_pump_signal *b)
{
    npiq_pump_signal *d = &p->pump;
    int n = 0;
    d->key = (uint8_t)lim_u(b->key, 0u, NPIQ_PUMP_KEY_MAX, &n);
    d->depth = (uint8_t)lim_u(b->depth, 0u, NPIQ_PUMP_PCT_MAX, &n);
    d->attack = (uint8_t)lim_u(b->attack, 0u, NPIQ_PUMP_PCT_MAX, &n);
    d->hold = (uint8_t)lim_u(b->hold, 0u, NPIQ_PUMP_PCT_MAX, &n);
    d->release = (uint8_t)lim_u(b->release, 0u, NPIQ_PUMP_PCT_MAX, &n);
    d->pad[0] = d->pad[1] = d->pad[2] = 0;
    return n;
}

/* the UI side's copy of a block into the pattern, byte by byte (core/ links no memcpy) */
static void copy_bytes(void *dst, const void *src, uint32_t n)
{
    volatile uint8_t *d = (volatile uint8_t *)dst;
    const uint8_t *q = (const uint8_t *)src;
    uint32_t i;
    for (i = 0; i < n; i++)
        d[i] = q[i];
}

int npiq_pattern_fm_sound_set(npiq_pattern *p, const npiq_fm_sound *b)
{
    npiq_fm_sound *d = &p->fm_sound;
    int n = 0;
    copy_bytes(d, b, (uint32_t)sizeof *d);
    d->own = (uint8_t)lim_u(b->own, 0u, 1u, &n);
    d->factory = (uint8_t)lim_u(b->factory, 0u, NPIQ_FM_FACTORY - 1u, &n);
    d->pad[0] = d->pad[1] = 0;
    d->patch.pad = 0;
    d->patch.pmod.pad = 0;
    return n + npiq_fm_patch_clamp(&d->patch);
}

int npiq_pattern_cloud_sound_set(npiq_pattern *p, const npiq_cloud_sound *b)
{
    npiq_cloud_sound *d = &p->cloud_sound;
    int n = 0;
    copy_bytes(d, b, (uint32_t)sizeof *d);
    d->own = (uint8_t)lim_u(b->own, 0u, 1u, &n);
    d->factory = (uint8_t)lim_u(b->factory, 0u, NPIQ_CLOUD_FACTORY - 1u, &n);
    d->pad[0] = d->pad[1] = 0;
    d->patch.pad = 0;
    d->patch.amp.pad = d->patch.flt.pad = 0;
    d->patch.pmod.pad = 0;
    return n + npiq_cloud_patch_clamp(&d->patch);
}

NPIQ_HOT int npiq_track_pitch_same(const npiq_track_pitch *a, const npiq_track_pitch *b)
{
    return a->own == b->own && a->table == b->table && a->ref == b->ref && a->drift_depth == b->drift_depth &&
           a->vib_depth == b->vib_depth && a->spread == b->spread && a->drift_rate == b->drift_rate &&
           a->glide_ms == b->glide_ms && a->vib_rate == b->vib_rate && a->vib_delay_ms == b->vib_delay_ms &&
           a->cents == b->cents;
}

void npiq_pattern_init(npiq_pattern *p)
{
    uint32_t t, i;
    volatile uint8_t *b = (volatile uint8_t *)p;   /* volatile: the compiler would make this loop a memset call,
                                                     * and core/ links no libc (not the audio path) */
    for (i = 0; i < (uint32_t)sizeof *p; i++)
        b[i] = 0;
    for (i = 0; i < NPIQ_WEAR_STAGES; i++)   /* WEAR: macro 0, every stage following it (plan 05-02) */
        p->master.stage[i] = NPIQ_WEAR_FOLLOW;
    /* PUMP (plan 05-04): the zeroed block is key 0 (the kick), depth 0 (off), every TRACK's amount 0 */
    for (t = 0; t < NPIQ_TRACKS; t++) {
        p->trk[t].length = 16;
        p->trk[t].div = NPIQ_DIV_16;
        p->trk[t].seed = 0x6E706971u + t;
        for (i = 0; i < NPIQ_STEPS_MAX; i++) {
            p->trk[t].step[i].vel = 100;
            p->trk[t].step[i].prob = 100;
            p->trk[t].step[i].note = 60;
        }
        p->trk[t].rico = rico_default;
    }
    for (i = 0; i < NPIQ_KIT_INSTR; i++)
        p->kit_rico[i] = rico_default;
    npiq_kit_defaults(p->kit);
}

void npiq_pattern_copy(npiq_pattern *dst, const npiq_pattern *src)
{
    volatile uint8_t *d = (volatile uint8_t *)dst;  /* volatile: not a memcpy call (no libc) */
    const uint8_t *q = (const uint8_t *)src;
    uint32_t i;
    for (i = 0; i < (uint32_t)sizeof *dst; i++)
        d[i] = q[i];
}

void npiq_seq_init(npiq_seq *s, const npiq_pattern *p, uint32_t bpm100)
{
    uint32_t i;
    volatile uint8_t *b = (volatile uint8_t *)s;   /* as npiq_pattern_init: no memset */
    for (i = 0; i < (uint32_t)sizeof *s; i++)
        b[i] = 0;
    s->pat = p;
    npiq_clock_init(&s->clock, bpm100, 0);
    s->bpm_pending = s->clock.inc / NPIQ_CLOCK_K;
    s->tape_loop = NPIQ_SEQ_NO_LOOP;
}

NPIQ_HOT void npiq_seq_restart(npiq_seq *s)
{
    uint32_t t, i;
    npiq_clock_set_bpm(&s->clock, s->bpm_pending);
    npiq_clock_restart(&s->clock);
    s->bpm_pending = s->clock.inc / NPIQ_CLOCK_K;
    for (t = 0; t < NPIQ_TRACKS; t++) {
        npiq_track_run *r = &s->run[t];
        r->next_grid = 0;
        r->steps_done = 0;
        r->pos = 0;
        r->loop = 0;
        r->head = 0;
        r->nq = 0;
        for (i = 0; i < NPIQ_KIT_INSTR; i++)
            r->last[i] = 0;
    }
    s->balls_on = 0;
    s->tape_flags = 0;
}

/* XIP (plan 07-04): only at a start at a tick, through NPIQ_FAR */
void npiq_seq_restart_at(npiq_seq *s, uint32_t tick)
{
    uint32_t t;
    NPIQ_FAR(npiq_seq_restart)(s);         /* (XIP here, the restart RAM code on the FM-1) */
    if (tick == 0u)
        return;
    if (tick > NPIQ_SEQ_TICK_MAX)
        tick = NPIQ_SEQ_TICK_MAX;
    s->clock.tick = tick;                  /* u = inc (the restart): tick T falls on this sample */
    for (t = 0; t < NPIQ_TRACKS; t++) {
        const npiq_track_cfg *c = &s->pat->trk[t];
        npiq_track_run *r = &s->run[t];
        uint32_t tps = ticks_per_step(c->div);
        uint32_t len = c->length == 0 ? 1u : (c->length > NPIQ_STEPS_MAX ? NPIQ_STEPS_MAX : c->length);
        uint32_t k = tick / tps + (tick % tps != 0u);   /* ceil(T / tps): < 2^28 steps, k x tps <= T + tps < 2^32 */
        r->next_grid = k * tps;
        r->steps_done = k;
        r->pos = (uint8_t)(k % len);
        r->loop = k / len;
    }
}

/* XIP (plan 06-01): called only at a transport change or a panic, through NPIQ_FAR; the RAM code it freed
 * holds the TAPE's wiring (bus_chunk, the loop word, the PUMP's fourth amount) */
void npiq_seq_stop(npiq_seq *s)
{
    uint32_t t;
    for (t = 0; t < NPIQ_TRACKS; t++)
        s->run[t].nq = 0;
    s->balls_on = 0;
    s->tape_flags = 0;
    s->tape_loop = NPIQ_SEQ_NO_LOOP;
}

void npiq_seq_set_bpm(npiq_seq *s, uint32_t bpm100)
{
    s->bpm_pending = bpm100;
}

int npiq_pattern_lock_set(npiq_pattern *p, uint32_t track, uint32_t step, uint32_t param, int32_t value)
{
    npiq_track_cfg *c;
    uint32_t i;
    if (track >= NPIQ_TRACKS || step >= NPIQ_STEPS_MAX || param >= NPIQ_LOCK_PARAMS)
        return -1;
    c = &p->trk[track];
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

void npiq_pattern_lock_clear(npiq_pattern *p, uint32_t track, uint32_t step, uint32_t param)
{
    npiq_track_cfg *c;
    uint32_t i;
    if (track >= NPIQ_TRACKS)
        return;
    c = &p->trk[track];
    for (i = 0; i < c->nlocks; i++)
        if (c->lock[i].step == step && c->lock[i].param == param) {
            c->lock[i] = c->lock[c->nlocks - 1u];
            c->nlocks--;
            c->lock[c->nlocks].step = c->lock[c->nlocks].param = 0;   /* the freed slot zeroed: equal locks, equal bytes
                                                                      * (a saved project, plan 07-02) */
            c->lock[c->nlocks].value = 0;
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

/* JITTER in samples: a hash of (seed, TRACK and KIT instrument, step, and the loop when live), spread over +-amp.
 * pct: the TRACK's JITTER plus the KIT instrument's (plan 03-06), held at 100; 0 draws nothing */
NPIQ_INLINE int32_t jitter_samples(const npiq_track_cfg *c, uint32_t pct, uint32_t t, uint32_t pos, uint32_t loop,
                                   int32_t half)
{
    int32_t amp, r;
    uint32_t h;
    if (pct == 0)
        return 0;
    amp = (int32_t)((pct > 100u ? 100u : pct) * (uint32_t)half / 100u);
    h = npiq_hash3(c->seed ^ SALT_JITTER, (t << 8) | pos, c->live ? loop + 1u : 0u);
    r = (int32_t)(h >> 20) - 2048;                 /* -2048..2047 */
    return (r * amp) / 2048;                       /* |r x amp| < 2^11 x 2^17 */
}

/* the instrument's (off the KIT: the TRACK's) own chance, after the step's chance and condition (plan 03-06):
 * drop % of its hits are skipped, by a hash with its own salt of (seed, TRACK and instrument, step, loop), so the
 * step's roll and the other instruments' are untouched. drop 0 draws nothing (the goldens), 100 never plays. */
NPIQ_INLINE int inst_plays(const npiq_track_cfg *c, uint32_t drop, uint32_t ti, uint32_t pos, uint32_t loop)
{
    uint32_t h;
    if (drop == 0u)
        return 1;
    if (drop >= 100u)
        return 0;
    h = npiq_hash3(c->seed ^ SALT_DROP, (ti << 8) | pos, loop);
    return (((h >> 8) * 100u) >> 24) >= drop;   /* 0..99 without a divide: 2^24 / 100 inputs a value, +-1 */
}

/* half a step in samples at the clock's increment (rounded) */
NPIQ_INLINE int32_t half_step(uint32_t tps, uint32_t inc)
{
    return (int32_t)(((tps >> 1) * NPIQ_CLOCK_DEN + (inc >> 1)) / inc);
}

/* a hit's offset from its grid, samples: DRAG (TRACK + instrument, tenths of ms) held within half a step, then
 * JITTER (samples) and the time lock (tenths of ms), the total held within half a step again. The scheduler and
 * npiq_seq_planned_dev share it, so what the UI draws is what plays. */
NPIQ_INLINE int32_t dev_of(int32_t drag10, int32_t jit, int32_t lock10, int32_t half)
{
    int32_t off = clamp_i32(ms10_to_samples(drag10), -half, half);
    off += jit;
    off += ms10_to_samples(lock10);
    return clamp_i32(off, -half, half);
}

int32_t npiq_seq_planned_dev(const npiq_pattern *p, uint32_t t, uint32_t inst, uint32_t pos, uint32_t bpm100)
{
    npiq_clock c;
    const npiq_track_cfg *tc;
    int32_t drag, lock_t = 0, vel = 0;
    if (t >= NPIQ_TRACKS || pos >= NPIQ_STEPS_MAX)
        return 0;
    tc = &p->trk[t];
    npiq_clock_init(&c, bpm100, 0);
    drag = tc->drag10 + (t == NPIQ_TRACK_KIT && inst < NPIQ_KIT_INSTR ? p->kit_drag10[inst] : 0);
    (void)locks_of(tc, pos, &lock_t, &vel);
    return dev_of(drag, 0, lock_t, half_step(npiq_seq_ticks_per_step(tc->div), c.inc));
}

uint32_t npiq_seq_half_step(uint32_t div, uint32_t bpm100)
{
    npiq_clock c;
    npiq_clock_init(&c, bpm100, 0);
    return (uint32_t)half_step(npiq_seq_ticks_per_step(div), c.inc);
}

typedef char npiq_seq_gate_fits[(384ull / 2u) * NPIQ_CLOCK_DEN + 30000ull * NPIQ_CLOCK_K < 4294967296ull ? 1 : -1];

NPIQ_HOT uint32_t npiq_seq_gate(const npiq_seq *s, uint32_t t)
{
    uint32_t tps = ticks_per_step(s->pat->trk[t & 3u].div), inc = s->clock.inc;
    return 2u * (((tps >> 1) * NPIQ_CLOCK_DEN + inc - 1u) / inc);   /* tps is even (npiq_div_ticks) */
}

/* TRACK 4's loop start (plan 06-01): its step 0's grid (no DRAG, JITTER or lock), as an absolute sample. One waits
 * (tape_due) until its sample comes; it is scheduled at most half a step and a sub-chunk early, so a second one can
 * only be marked once the first falls inside the sub-chunk being scheduled: that one is taken first. The block's
 * first is kept (tape_loop), its offset in the block given at the block's end (npiq_seq.tape_loop) */
NPIQ_INLINE void tape_take(npiq_seq *s, uint32_t at)
{
    if (!(s->tape_flags & NPIQ_SEQ_TAPE_HIT)) {
        s->tape_loop = at;
        s->tape_flags = (uint8_t)(s->tape_flags | NPIQ_SEQ_TAPE_HIT);
    }
}

NPIQ_INLINE void tape_mark(npiq_seq *s, uint32_t at)
{
    if (s->tape_flags & NPIQ_SEQ_TAPE_DUE)
        tape_take(s, s->tape_due);
    s->tape_due = at;
    s->tape_flags = (uint8_t)(s->tape_flags | NPIQ_SEQ_TAPE_DUE);
}

/* schedule TRACK t's steps whose earliest time falls inside the next m samples */
NPIQ_HOT static void schedule_track(npiq_seq *s, uint32_t t, uint32_t m)
{
    const npiq_track_cfg *c = &s->pat->trk[t];
    npiq_track_run *r = &s->run[t];
    uint32_t tps = ticks_per_step(c->div);
    uint32_t len = c->length == 0 ? 1u : (c->length > NPIQ_STEPS_MAX ? NPIQ_STEPS_MAX : c->length);
    int32_t half = half_step(tps, s->clock.inc);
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
        if (t == NPIQ_TRACK_TAPE && pos == 0u)       /* TRACK 4's loop start (plan 06-01), whatever its steps hold */
            tape_mark(s, now + (uint32_t)grid);

        if (step_plays(s, c, t, st, pos, loop)) {
            uint32_t mask = t == NPIQ_TRACK_KIT ? st->kit : 1u, i;
            int32_t vel = st->vel, lock_t = 0;
            (void)locks_of(c, pos, &lock_t, &vel);
            for (i = 0; mask; i++, mask >>= 1) {     /* up to the highest instrument played: 1 pass off the KIT */
                int32_t drag = c->drag10, at;
                uint32_t k, abs_at, jit = c->jitter, drop = c->drop;
                npiq_event *e;
                if (!(mask & 1u))
                    continue;
                if (t == NPIQ_TRACK_KIT) {
                    drag += s->pat->kit_drag10[i];
                    jit += s->pat->kit_jitter[i];
                    drop = s->pat->kit_drop[i];
                }
                if (!inst_plays(c, drop, (t << 4) | i, pos, loop))
                    continue;                       /* not this time: no hit, no ball thrown or cut */
                off = dev_of(drag, jitter_samples(c, jit, (t << 4) | i, pos, loop, half), lock_t, half);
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
                e->bounce = (uint8_t)((st->flags & NPIQ_STEP_RICOCHET) ? NPIQ_BOUNCE_THROW : 0u);
                e->cents = 0;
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

/* a hit on voice v ends its ball (bounces at or after the hit never sound: one ball per voice), and a RICOCHET
 * hit throws a new one. Called in time order, at emit, so the cut does not depend on the block size. */
NPIQ_HOT static void ball_hit(npiq_seq *s, const npiq_event *e)
{
    uint32_t v = e->track == NPIQ_TRACK_KIT ? e->inst : NPIQ_KIT_INSTR + e->track - 1u;
    npiq_ball *b = &s->ball[v];
    npiq_rico r;
    uint32_t n;

    s->balls_on &= (uint16_t)~(1u << v);
    if (e->bounce != NPIQ_BOUNCE_THROW)
        return;
    r = rico_clamped(e->track == NPIQ_TRACK_KIT ? s->pat->kit_rico[e->inst] : s->pat->trk[e->track].rico);
    n = rico_gaps_fill(r.grav, r.bounce, r.count, b->gap);   /* the rule shared with npiq_rico_gaps */
    if (n == 0)
        return;
    rico_gaps_order(r.dir, b->gap, n);
    b->t0 = e->offset;
    b->cum = b->gap[0];
    b->next = b->t0 + ((b->cum + 64u) >> 7);
    b->vel8 = (uint32_t)e->vel << 8;
    b->k = 1;
    b->n = (uint8_t)n;
    b->track = e->track;
    b->inst = e->inst;
    b->note = e->note;
    b->step = e->step;
    b->keep16 = rico_keep16(r.decay);
    b->rise = r.rise;
    b->dev = e->dev;
    s->balls_on |= (uint16_t)(1u << v);
}

/* ball v's next bounce as an event at block offset o; then the one after */
NPIQ_HOT static void ball_emit(npiq_seq *s, uint32_t v, npiq_event *e, uint32_t o)
{
    npiq_ball *b = &s->ball[v];
    uint32_t vel;
    b->vel8 = (b->vel8 * b->keep16) >> 16;               /* <= 127 x 2^8 x 2^16 < 2^31: no division per bounce */
    vel = (b->vel8 + 128u) >> 8;
    e->offset = o;
    e->track = b->track;
    e->inst = b->inst;
    e->note = b->note;
    e->vel = (uint8_t)(vel < 1u ? 1u : vel);
    e->step = b->step;
    e->bounce = b->k;
    e->cents = (int16_t)clamp_i32((int32_t)b->k * b->rise, -32768, 32767);
    e->dev = b->dev;
    if (++b->k > b->n) {
        s->balls_on &= (uint16_t)~(1u << v);
        return;
    }
    b->cum += b->gap[b->k - 1u];
    b->next = b->t0 + ((b->cum + 64u) >> 7);
}

NPIQ_HOT uint32_t npiq_seq_block(npiq_seq *s, uint32_t n, npiq_event *out, uint32_t max)
{
    uint32_t done = 0, count = 0, t, now, bpm = s->bpm_pending;   /* read once: the UI may write it */
    uint32_t start = s->clock.sample;

    if (bpm != s->clock.inc / NPIQ_CLOCK_K)
        npiq_clock_set_bpm(&s->clock, bpm);
    s->tape_flags = (uint8_t)(s->tape_flags & ~NPIQ_SEQ_TAPE_HIT);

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

        /* merge the TRACKS' queue heads and the balls that fall inside the chunk: earliest first; ties: steps before
         * bounces, then TRACK order, then instrument. Every event before the chunk's end is already queued (its
         * earliest time is its grid less half a step), so a hit is always emitted before a later bounce it cuts */
        for (;;) {
            uint32_t best = NPIQ_TRACKS, ball = NPIQ_VOICES, bo = m, on = s->balls_on, v;
            for (t = 0; t < NPIQ_TRACKS; t++) {
                const npiq_track_run *r = &s->run[t];
                if (r->nq && r->q[r->head].offset - now < bo) {
                    bo = r->q[r->head].offset - now;
                    best = t;
                }
            }
            for (v = 0; on; v++, on >>= 1)
                if ((on & 1u) && s->ball[v].next - now < bo) {
                    bo = s->ball[v].next - now;
                    ball = v;
                }
            if (ball != NPIQ_VOICES) {
                npiq_event e;
                ball_emit(s, ball, &e, bo + done);
                if (count < max)
                    out[count++] = e;
                else
                    s->dropped++;
                continue;
            }
            if (best == NPIQ_TRACKS)
                break;
            {
                npiq_track_run *r = &s->run[best];
                ball_hit(s, &r->q[r->head]);
                if (count < max) {
                    out[count] = r->q[r->head];
                    out[count].offset = bo + done;
                    out[count].bounce = 0;
                    count++;
                } else {
                    s->dropped++;
                }
                r->head = (uint8_t)((r->head + 1u) & (NPIQ_SEQ_QUEUE - 1u));
                r->nq--;
            }
        }

        if ((s->tape_flags & NPIQ_SEQ_TAPE_DUE) && s->tape_due - now < m) {   /* TRACK 4's loop start is here */
            tape_take(s, s->tape_due);
            s->tape_flags = (uint8_t)(s->tape_flags & ~NPIQ_SEQ_TAPE_DUE);
        }
        npiq_clock_advance(&s->clock, m);
        done += m;
    }
    s->tape_loop = (s->tape_flags & NPIQ_SEQ_TAPE_HIT) ? s->tape_loop - start : NPIQ_SEQ_NO_LOOP;
    return count;
}

/* Grids are next_grid - k x tps (k >= 0): next_grid is the next step to schedule, which the scheduler takes up to half
 * a step (plus a chunk) early, so it may be a few steps ahead of now. With A = the clock's next tick and D =
 * next_grid - A >= 0 ticks, the first grid at or after A is A + (D mod tps), kback = D / tps steps before next_grid;
 * the one before it is (tps - D mod tps) ticks before A, behind now. Both distances come from the clock exactly
 * (samples_ahead, samples_since), and the nearer wins; a tie goes to the later step. */
NPIQ_HOT void npiq_seq_where(const npiq_seq *s, uint32_t t, npiq_where *w)
{
    const npiq_track_cfg *c = &s->pat->trk[t & 3u];
    const npiq_track_run *r = &s->run[t & 3u];
    uint32_t tps = ticks_per_step(c->div);
    uint32_t len = c->length == 0 ? 1u : (c->length > NPIQ_STEPS_MAX ? NPIQ_STEPS_MAX : c->length);
    int32_t d = (int32_t)(r->next_grid - s->clock.tick);
    uint32_t D = d < 0 ? 0u : (uint32_t)d;      /* < 0 only before a step was ever due (stopped): no past grid then */
    uint32_t m = D % tps, kback = D / tps;
    uint32_t p0 = r->pos >= len ? 0u : r->pos;   /* as schedule_track takes a shortened length */
    uint32_t pos_next = (p0 + len - kback % len) % len;
    uint32_t dn = npiq_clock_samples_ahead(&s->clock, m);
    int has_past = r->steps_done > kback;
    w->len = (uint8_t)len;
    w->div = c->div;
    w->pad = 0;
    w->half = half_step(tps, s->clock.inc);
    if (has_past) {
        uint32_t sp = npiq_clock_samples_since(&s->clock, tps - m);
        if (sp < dn) {
            w->pos = (uint8_t)((pos_next + len - 1u) % len);
            w->dev = (int32_t)sp;
            return;
        }
    }
    w->pos = (uint8_t)pos_next;
    w->dev = -(int32_t)dn;
}

NPIQ_HOT void npiq_seq_cut_ball(npiq_seq *s, uint32_t v)
{
    if (v < NPIQ_VOICES)
        s->balls_on &= (uint16_t)~(1u << v);
}
