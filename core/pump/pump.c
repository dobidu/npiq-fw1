/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - PUMP (see pump.h, docs/PUMP.md): the tables, the block, the per-chunk walk.
 * The block's functions (set, targets, hit and the table reads) run once a call, from the engine's pump_take: XIP on
 * the FM-1, out of the RAM code (the 05-04 checkpoint). The per-chunk ones (begin, duck, end, panic, word) are RAM code. */
#include "pump.h"
#include "../util/dspmath.h"
#include "pump_tables.h"

/* Fs / 1000 x 20 ms: the shortest release, samples */
#define PUMP_REL_MIN  882.352941f
/* log2(100) / 100: 100^(v/100) = 2^(v x this) */
#define PUMP_L2_100   0.0664385619f
#define PUMP_PCT      0.01f
#define PUMP_RAMP_INV (1.0f / (float)NPIQ_MIX_RAMP)
#define PUMP_FALL_INV (1.0f / (float)NPIQ_PUMP_FALL_N)

typedef char npiq_pump_fall_pow2[(NPIQ_PUMP_FALL_N & (NPIQ_PUMP_FALL_N - 1u)) == 0u ? 1 : -1];

NPIQ_INLINE uint32_t pct(uint32_t v)
{
    return v > NPIQ_PUMP_PCT_MAX ? NPIQ_PUMP_PCT_MAX : v;
}

uint32_t npiq_pump_attack_n(uint32_t v)
{
    return npiq_pump_att_tab[pct(v)];
}

uint32_t npiq_pump_hold_n(uint32_t v)
{
    return (pct(v) * 48000u + 272u) / 544u;   /* v x 2 ms x 24 MHz / 544, rounded: integer, exact */
}

/* for docs and tests (not the audio path: the render reads the table) */
float npiq_pump_release_tau(uint32_t v)
{
    return PUMP_REL_MIN * npiq_exp2(PUMP_L2_100 * (float)pct(v));
}

float npiq_pump_release_r(uint32_t v)
{
    return npiq_pump_rel_tab[pct(v)];
}

void npiq_pump_init(npiq_pump *p)
{
    volatile uint32_t *w = (volatile uint32_t *)p;   /* volatile: not a memset call (core/ links no libc) */
    uint32_t i;
    npiq_pump_signal z;
    for (i = 0; i < (uint32_t)(sizeof *p / 4u); i++)
        w[i] = 0u;
    z.key = z.depth = z.attack = z.hold = z.release = 0;
    z.pad[0] = z.pad[1] = z.pad[2] = 0;
    npiq_pump_set(p, &z);
}

typedef char npiq_pump_words[sizeof(npiq_pump) % 4u == 0u ? 1 : -1];

void npiq_pump_set(npiq_pump *p, const npiq_pump_signal *b)
{
    p->att_n = (uint16_t)npiq_pump_attack_n(b->attack);
    p->hold_n = (uint16_t)npiq_pump_hold_n(b->hold);
    p->rel_r = npiq_pump_release_r(b->release);
    p->key = (uint8_t)(b->key > NPIQ_PUMP_KEY_MAX ? NPIQ_PUMP_KEY_MAX : b->key);
}

/* the envelope from the phase and x (exactly what the walk that stored them computed) */
NPIQ_INLINE float env_of(const npiq_pump *p)
{
    switch (p->ph) {
    case NPIQ_PUMP_ATTACK: return 1.0f - p->x * (float)p->left;
    case NPIQ_PUMP_HOLD: return 1.0f;
    case NPIQ_PUMP_RELEASE: return p->x;
    case NPIQ_PUMP_FALL: return p->x * (float)p->left;
    default: return 0.0f;
    }
}

float npiq_pump_env(const npiq_pump *p)   /* the UI's and the tests' (the render uses env_of) */
{
    return env_of(p);
}

/* value k now: the target minus the steps still to go (exactly the target once the ramp is done) */
NPIQ_INLINE float value_now(const npiq_pump *p, uint32_t k)
{
    return (float)p->tgt[k] * PUMP_PCT - p->step[k] * (float)p->rleft;
}

float npiq_pump_value(const npiq_pump *p, uint32_t k)   /* the tests' */
{
    return value_now(p, k < NPIQ_PUMP_VALS ? k : 0u);
}

/* the targets a block and the amounts ask for, 0..100 each; returns whether any differs from where p is heading */
NPIQ_INLINE uint32_t targets_of(const npiq_pump *p, uint32_t depth, const uint8_t amount[NPIQ_PUMP_TRACKS],
                                uint8_t t[NPIQ_PUMP_VALS])
{
    uint32_t k, moved;
    t[0] = (uint8_t)pct(depth);
    for (k = 0; k < NPIQ_PUMP_TRACKS; k++)
        t[1u + k] = (uint8_t)pct(amount[k]);
    moved = 0;
    for (k = 0; k < NPIQ_PUMP_VALS; k++)
        moved |= t[k] != p->tgt[k];
    return moved;
}

/* at init: there at once (not the audio path) */
void npiq_pump_targets_now(npiq_pump *p, uint32_t depth, const uint8_t amount[NPIQ_PUMP_TRACKS])
{
    uint8_t t[NPIQ_PUMP_VALS];
    uint32_t k;
    (void)targets_of(p, depth, amount, t);
    for (k = 0; k < NPIQ_PUMP_VALS; k++) {
        p->tgt[k] = t[k];
        p->step[k] = 0.0f;
    }
    p->rleft = 0;
}

uint32_t npiq_pump_targets(npiq_pump *p, uint32_t depth, const uint8_t amount[NPIQ_PUMP_TRACKS])
{
    uint8_t t[NPIQ_PUMP_VALS];
    uint32_t k;
    if (!targets_of(p, depth, amount, t))
        return 0;
    for (k = 0; k < NPIQ_PUMP_VALS; k++) {   /* from where each is, mid-ramp or not (100 x 0.01f is exactly 1.0f) */
        float now = value_now(p, k);
        p->tgt[k] = t[k];
        p->step[k] = ((float)t[k] * PUMP_PCT - now) * PUMP_RAMP_INV;
    }
    p->rleft = (uint8_t)NPIQ_MIX_RAMP;
    return 1;
}

NPIQ_HOT uint32_t npiq_pump_skipped(const npiq_pump *p)
{
    return p->tgt[0] == 0u && value_now(p, 0u) == 0.0f;
}

void npiq_pump_hit(npiq_pump *p)
{
    p->flags = (uint8_t)(p->flags | NPIQ_PUMP_F_HIT);
}

/* XIP (plan 06-01): called only at a transport change or a panic, through NPIQ_FAR; the RAM code it freed
 * holds the TAPE's wiring (bus_chunk, the loop word, the PUMP's fourth amount) */
void npiq_pump_panic(npiq_pump *p)
{
    p->flags = (uint8_t)(p->flags & ~NPIQ_PUMP_F_HIT);   /* a manual hit taken with the panic never fires */
    float env = env_of(p);
    if (env > 0.0f) {
        p->x = env * PUMP_FALL_INV;
        p->left = (uint16_t)NPIQ_PUMP_FALL_N;
        p->ph = NPIQ_PUMP_FALL;
    } else {
        p->x = 0.0f;
        p->ph = NPIQ_PUMP_IDLE;
    }
}

/* the mask to zero (eight stores, no loop: a loop of zero stores may become a memset call) */
typedef char npiq_pump_mask_8[NPIQ_PUMP_MASK_WORDS == 8u ? 1 : -1];

NPIQ_HOT NPIQ_NOINLINE uint32_t npiq_pump_begin(npiq_pump *p, npiq_pump_mask mask, const npiq_event *ev, uint32_t ne,
                                                uint32_t live0, uint32_t m)
{
    uint32_t key = p->key, own, k, any, todo = 0;
    mask[0] = mask[1] = mask[2] = mask[3] = mask[4] = mask[5] = mask[6] = mask[7] = 0u;
    p->flags = (uint8_t)(p->flags & ~NPIQ_PUMP_F_WALK);
    p->todo = 0;
    if (npiq_pump_skipped(p)) {            /* off: key events ignored, the envelope at rest (audit M4) */
        p->x = 0.0f;
        p->ph = NPIQ_PUMP_IDLE;
        p->flags = (uint8_t)(p->flags & ~NPIQ_PUMP_F_HIT);
        return 0;
    }
    any = (live0 | (p->flags & NPIQ_PUMP_F_HIT)) != 0u;
    p->flags = (uint8_t)(p->flags & ~NPIQ_PUMP_F_HIT);
    mask[0] = any;
    for (k = 0; k < ne; k++) {             /* the key's events (audit M1): vel > 0, bounces and live hits included */
        const npiq_event *e = &ev[k];
        uint32_t hit = key < NPIQ_KIT_INSTR ? (e->track == NPIQ_TRACK_KIT && (e->inst & 7u) == key)
                                            : (e->track == key - (NPIQ_PUMP_KEY_FM - 1u));
        uint32_t o = e->offset;
        if (hit && e->vel != 0u && o < m) {
            mask[(o >> 5) & (NPIQ_PUMP_MASK_WORDS - 1u)] |= 1u << (o & 31u);
            any = 1;
        }
    }
    if (!any && p->ph == NPIQ_PUMP_IDLE && p->rleft == 0u)
        return 0;                          /* nothing moves this chunk: env stays 0, every gain 1 */
    own = key < NPIQ_KIT_INSTR ? NPIQ_TRACK_KIT : key - (NPIQ_PUMP_KEY_FM - 1u);
    for (k = 0; k < NPIQ_PUMP_TRACKS; k++)
        if (k != own && (p->tgt[1u + k] != 0u || value_now(p, 1u + k) != 0.0f))
            todo |= 1u << k;
    p->todo = (uint8_t)todo;
    p->flags = (uint8_t)(p->flags | NPIQ_PUMP_F_WALK);
    return todo;
}

/* The walk over a chunk, from the chunk's start state: buf (m samples, or m stereo frames) x 1 - depth x amount x env
 * with amount = value ai; buf NULL: the envelope only. commit: the state at the chunk's end stored. Every walk of a
 * chunk does the same envelope arithmetic in the same order, so all of them see the same env. */
static NPIQ_HOT NPIQ_NOINLINE void walk(npiq_pump *p, const npiq_pump_mask mask, float *buf, uint32_t m,
                                        uint32_t stereo, uint32_t ai, uint32_t commit)
{
    float env = env_of(p), astep = p->x, d = value_now(p, 0u), a = value_now(p, ai);
    const float td = (float)p->tgt[0] * PUMP_PCT, sd = p->step[0], ta = (float)p->tgt[ai] * PUMP_PCT,
                sa = p->step[ai], r = p->rel_r, an = (float)p->att_n;
    uint32_t ph = p->ph, left = p->left, rl = p->rleft, armed = 1, i;
    for (i = 0; i < m; i++) {
        if (armed && ((mask[i >> 5] >> (i & 31u)) & 1u)) {   /* a key event: the attack from where env is */
            astep = (1.0f - env) / an;     /* a division a key event, never a sample */
            left = p->att_n;
            ph = NPIQ_PUMP_ATTACK;
        }
        if (rl != 0u) {                    /* the ramp: the target minus the steps still to go (lands exactly) */
            rl--;
            d = td - sd * (float)rl;
            a = ta - sa * (float)rl;
            if (rl == 0u && td == 0.0f) {  /* depth reached 0: skipped from here (audit M4) */
                armed = 0;
                env = 0.0f;
                ph = NPIQ_PUMP_IDLE;
            }
        }
        switch (ph) {
        case NPIQ_PUMP_ATTACK:             /* the sample of the key event carries the first step */
            left--;
            env = 1.0f - astep * (float)left;
            if (left == 0u) {
                left = p->hold_n;
                ph = left != 0u ? NPIQ_PUMP_HOLD : NPIQ_PUMP_RELEASE;
            }
            break;
        case NPIQ_PUMP_HOLD:
            if (--left == 0u)
                ph = NPIQ_PUMP_RELEASE;
            break;
        case NPIQ_PUMP_RELEASE:
            env *= r;
            if (env < NPIQ_PUMP_FLOOR) {
                env = 0.0f;
                ph = NPIQ_PUMP_IDLE;
            }
            break;
        case NPIQ_PUMP_FALL:
            left--;
            env = astep * (float)left;
            if (left == 0u)
                ph = NPIQ_PUMP_IDLE;
            break;
        default:
            break;
        }
        if (buf) {
            float g = 1.0f - d * a * env;
            if (stereo) {
                buf[2u * i] *= g;
                buf[2u * i + 1u] *= g;
            } else {
                buf[i] *= g;
            }
        }
    }
    if (!commit)
        return;
    p->x = ph == NPIQ_PUMP_ATTACK || ph == NPIQ_PUMP_FALL ? astep : env;
    p->left = (uint16_t)left;
    p->ph = (uint8_t)ph;
    p->rleft = (uint8_t)rl;                /* every value follows from its target, step and this counter */
    p->flags = (uint8_t)(p->flags & ~NPIQ_PUMP_F_WALK);
}

NPIQ_HOT NPIQ_NOINLINE void npiq_pump_duck(npiq_pump *p, const npiq_pump_mask mask, float *buf, uint32_t m,
                                           uint32_t stereo, uint32_t t)
{
    uint32_t todo = p->todo & ~(1u << t);
    p->todo = (uint8_t)todo;
    walk(p, mask, buf, m, stereo, 1u + (t < NPIQ_PUMP_TRACKS ? t : 0u), todo == 0u);
}

NPIQ_HOT NPIQ_NOINLINE void npiq_pump_end(npiq_pump *p, const npiq_pump_mask mask, uint32_t m)
{
    if (p->flags & NPIQ_PUMP_F_WALK)
        walk(p, mask, 0, m, 0u, 0u, 1u);
}

NPIQ_HOT uint32_t npiq_pump_word(const npiq_pump *p)
{
    /* depth and env are in [0, 1]: the product rounds to 0..255 (255.5 at most truncates to 255) */
    return (uint32_t)(value_now(p, 0u) * env_of(p) * 255.0f + 0.5f);
}
