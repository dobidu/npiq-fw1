/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - KEYS mode and real-time recording (keys.h). */
#include "keys.h"

static const uint8_t kwhite[STEPS_PAGE] = STEPS_WHITE_KEYS;
static const uint8_t kblack[STEPS_BLACK] = STEPS_BLACK_KEYS;

void keys_init(keys_state *k)
{
    static const keys_state zero;
    *k = zero;
}

int keys_rec(keys_state *k, int rec_down, uint32_t now_ms, uint32_t keys)
{
    int toggled = 0;
    if (rec_down && !k->rec_down) {
        k->rec_t0 = now_ms;
        k->rec_used = keys != 0u;        /* a key already down: REC joins a chord, not a tap */
    } else if (rec_down && (keys & ~k->keys)) {
        k->rec_used = 1;                 /* a key pressed while REC is down: the LAYER */
    } else if (!rec_down && k->rec_down) {
        if (!k->rec_used && now_ms - k->rec_t0 < KEYS_REC_TAP_MS) {
            k->armed ^= 1u;
            toggled = 1;
        }
    }
    k->rec_down = (uint8_t)(rec_down != 0);
    return toggled;
}

static int white_of(uint32_t key)
{
    uint32_t i;
    for (i = 0; i < STEPS_PAGE; i++)
        if (kwhite[i] == key)
            return (int)i;
    return -1;
}

static int black_of(uint32_t key)
{
    uint32_t i;
    for (i = 0; i < STEPS_BLACK; i++)
        if (kblack[i] == key)
            return (int)i;
    return -1;
}

/* key-ups for the sounding keys in mask, into out from n (at most max in all); returns the new n */
static uint32_t key_ups(keys_state *k, uint32_t mask, npiq_note *out, uint32_t n, uint32_t max)
{
    uint32_t key;
    for (key = 0; key < 32u && n < max; key++) {
        npiq_note *o;
        if (!(mask >> key & 1u))
            continue;
        o = &out[n++];
        o->track = k->trk_of[key];
        o->inst = 0;
        o->note = k->note_of[key];
        o->vel = 0;
        o->id = keys_id(k);
        k->sounding &= ~(1u << key);
        k->released++;
    }
    return n;
}

uint32_t keys_id(keys_state *k)
{
    uint32_t id = k->next_id;
    k->next_id = (id + 1u) & 0x7FFFFFFFu;   /* 31 bits: bit 31 marks a note that came in by MIDI (plan 07-03) */
    return id;
}

uint32_t keys_release(keys_state *k, npiq_note *out, uint32_t max)
{
    return key_ups(k, k->sounding, out, 0, max);
}

uint32_t keys_press(keys_state *k, uint32_t keys, int sel_held, uint8_t *focus, npiq_note *out, uint32_t max)
{
    uint32_t pressed = keys & ~k->keys, n, key;
    n = key_ups(k, k->sounding & ~keys, out, 0, max);
    k->keys = keys;
    if (k->rec_down && !k->fx_down)  /* REC's LAYER (plan 07-01): OP1-OP4 toggle their TRACK's mute */
        for (key = 0; key < 32u; key++) {
            int b = (pressed >> key & 1u) ? black_of(key) : -1;
            if (b >= STEPS_B_OP1 && b <= STEPS_B_OP4)
                k->mute_req ^= (uint8_t)(1u << b);
        }
    if (k->rec_down || k->fx_down)   /* REC's or FX's LAYER: no note (key-ups still go out) */
        return n;
    for (key = 0; key < 32u && pressed; key++, pressed >>= 1) {
        int w, b;
        npiq_note *o;
        if (!(pressed & 1u))
            continue;
        b = black_of(key);
        if (sel_held) {
            if (b >= STEPS_B_OP1 && b <= STEPS_B_OP4)
                *focus = (uint8_t)b;
            continue;                    /* SEL's LAYER: no note */
        }
        if (n >= max)
            break;
        if (k->sounding >> key & 1u)
            continue;                    /* its key-up has not gone out yet (a full frame): no new note on it */
        o = &out[n];
        o->track = *focus;
        o->vel = KEYS_VEL;
        if (*focus == NPIQ_TRACK_KIT) {
            w = white_of(key);
            if (w < 0 || w >= (int)KEYS_KIT_KEYS)
                continue;                /* nothing on the KIT */
            o->inst = (uint8_t)w;
            o->note = 60;
        } else if (*focus == NPIQ_TRACK_TAPE) {   /* plan 06-02: white key k plays slice (k - 1) mod 8, as STEPS'
                                                   * step k; black keys nothing; no OCT, no key-up (none needed) */
            w = white_of(key);
            if (w < 0)
                continue;
            o->inst = 0;
            o->note = (uint8_t)(KEYS_TAPE_BASE + ((uint32_t)w & 7u));
        } else {
            int32_t note = (int32_t)KEYS_NOTE_BASE + (int32_t)key + 12 * k->octave;
            o->inst = 0;
            o->note = (uint8_t)(note < 0 ? 0 : (note > 127 ? 127 : note));
            k->sounding |= 1u << key;    /* its key-up goes to this note and TRACK */
            k->note_of[key] = o->note;
            k->trk_of[key] = o->track;
        }
        o->id = keys_id(k);
        k->pushed++;
        n++;
    }
    return n;
}

void keys_sync(keys_state *k, uint32_t keys)
{
    k->keys = keys;
}

int keys_octave(keys_state *k, int d)
{
    int o = k->octave + d;
    if (o < KEYS_OCT_MIN)
        o = KEYS_OCT_MIN;
    if (o > KEYS_OCT_MAX)
        o = KEYS_OCT_MAX;
    if (o == k->octave)
        return 0;
    k->octave = (int8_t)o;
    return 1;
}

int keys_stamp(keys_state *k, steps_state *st, const npiq_note_stamp *s)
{
    k->stamps++;
    if (!k->armed || !s->playing) {
        k->not_recorded++;
        return 0;
    }
    if (!steps_record(st, s->track, s->pos, s->inst, s->note, s->len, s->div, s->dev, s->half))
        return 0;
    k->recorded_ops++;
    return 1;
}

void keys_leds(const keys_state *k, uint32_t held, uint32_t focus, uint32_t ph, uint32_t *bright, uint32_t *mid,
               uint32_t *dim)
{
    uint32_t i, b = held, m = 0, d = 0;
    (void)k;
    if (ph != NPIQ_PLAYHEAD_NONE)
        m = (1u << kwhite[ph % STEPS_PAGE]) & ~b;
    if (focus == NPIQ_TRACK_KIT)
        for (i = 0; i < KEYS_KIT_KEYS; i++)
            d |= 1u << kwhite[i];
    *bright = b;
    *mid = m;
    *dim = d & ~b & ~m;
}
