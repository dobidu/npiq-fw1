/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - MIDI Tuning Standard SysEx into the user TUNING tables (mts.h, docs/MIDI.md "MTS"). UI side only. */
#include "mts.h"

/* a / 2^k rounded half away from zero (k >= 1; a power of two: shifts, no divide helper on the target) */
static int32_t rshift_round(int32_t a, uint32_t k)
{
    int32_t h = (int32_t)1 << (k - 1u);
    return a >= 0 ? (a + h) >> k : -((-a + h) >> k);
}

/* ((xx - note) x 16384 + yyzz) x 10000 / 16384 = num x 625 / 1024: |num| <= 127 x 16384 + 16383, so num x 625 fits
 * an int32 (1.31e9 < 2^31) */
int32_t npiq_mts_freq_hundredths(uint32_t note, uint32_t xx, uint32_t yy, uint32_t zz)
{
    int32_t num = ((int32_t)(xx & 0x7Fu) - (int32_t)(note & 0x7Fu)) * 16384 + (int32_t)(((yy & 0x7Fu) << 7) | (zz & 0x7Fu));
    return rshift_round(num * 625, 10u);
}

/* (v - 8192) x 10000 / 8192 = (v - 8192) x 625 / 512 */
int32_t npiq_mts_scale2_hundredths(uint32_t msb, uint32_t lsb)
{
    int32_t v = (int32_t)(((msb & 0x7Fu) << 7) | (lsb & 0x7Fu));
    return rshift_round((v - 8192) * 625, 9u);
}

static uint32_t is_nochange(const uint8_t *w)
{
    return w[0] == 0x7Fu && w[1] == 0x7Fu && w[2] == 0x7Fu;
}

static void result_clear(npiq_mts_result *r)
{
    r->kind = NPIQ_MTS_NONE;
    r->refused = NPIQ_MTS_OK;
    r->table = 0;
    r->changes = 0;
    r->nochange = 0;
    r->clamped = 0;
    r->octave_mismatch = 0;
}

/* the table's current values as absolute offsets (its C is the reference of the rest: C at 0) */
static void load_abs(const npiq_tuning_bank *b, uint32_t table, int32_t a[NPIQ_TUNING_DEGREES])
{
    uint32_t c;
    for (c = 0; c < NPIQ_TUNING_DEGREES; c++)
        a[c] = b->user[table - NPIQ_TUNING_FACTORY].off[c];
}

/* C's offset subtracted from all, held to int16 (npiq_tuning_set_user then clamps to +-200 cents and counts) */
static void store_abs(npiq_tuning_bank *b, uint32_t table, const int32_t a[NPIQ_TUNING_DEGREES], npiq_mts_result *r)
{
    int16_t off[NPIQ_TUNING_DEGREES];
    uint32_t c;
    int k;
    for (c = 0; c < NPIQ_TUNING_DEGREES; c++) {
        int32_t v = a[c] - a[0];
        off[c] = (int16_t)(v > 32767 ? 32767 : (v < -32767 ? -32767 : v));
    }
    k = npiq_tuning_set_user(b, table, off);
    r->clamped = k > 0 ? (uint32_t)k : 0u;
}

static void scale_octave(npiq_tuning_bank *b, const uint8_t *p, uint32_t two, npiq_mts_result *r)
{
    int32_t a[NPIQ_TUNING_DEGREES];
    uint32_t c;
    for (c = 0; c < NPIQ_TUNING_DEGREES; c++)
        a[c] = two ? npiq_mts_scale2_hundredths(p[7u + 2u * c], p[8u + 2u * c]) : ((int32_t)p[7u + c] - 64) * 100;
    r->changes = NPIQ_TUNING_DEGREES;
    store_abs(b, r->table, a, r);
}

static void bulk(npiq_tuning_bank *b, const uint8_t *p, npiq_mts_result *r)
{
    const uint8_t *d = p + 21;                     /* 7E dev 08 01 tt name[16]: the 128 words from byte 21 */
    int32_t a[NPIQ_TUNING_DEGREES];
    uint32_t c, note;
    load_abs(b, r->table, a);
    for (note = 0; note < 128u; note++)
        r->nochange += is_nochange(d + 3u * note);
    for (c = 0; c < NPIQ_TUNING_DEGREES; c++) {
        const uint8_t *w = d + 3u * (60u + c);     /* each class takes its note in octave C4 (60-71) */
        if (!is_nochange(w)) {
            a[c] = npiq_mts_freq_hundredths(60u + c, w[0], w[1], w[2]);
            r->changes++;
        }
        for (note = c; note < 128u; note += 12u) {  /* the other octaves, compared (more than 1 cent: counted) */
            int32_t v, dv;
            if (note == 60u + c || is_nochange(d + 3u * note))
                continue;
            v = npiq_mts_freq_hundredths(note, d[3u * note], d[3u * note + 1u], d[3u * note + 2u]);
            dv = v - a[c];
            if (dv > 100 || dv < -100) {
                r->octave_mismatch++;
                break;
            }
        }
    }
    store_abs(b, r->table, a, r);
}

static void single_notes(npiq_tuning_bank *b, const uint8_t *e, uint32_t ll, npiq_mts_result *r)
{
    int32_t a[NPIQ_TUNING_DEGREES];
    uint32_t i;
    load_abs(b, r->table, a);
    for (i = 0; i < ll; i++, e += 4) {
        uint32_t kk = e[0];
        if (is_nochange(e + 1)) {
            r->nochange++;
            continue;
        }
        a[kk % 12u] = npiq_mts_freq_hundredths(kk, e[1], e[2], e[3]);
        r->changes++;
    }
    store_abs(b, r->table, a, r);
}

int npiq_mts_parse(npiq_tuning_bank *b, const uint8_t *p, uint32_t n, npiq_mts_result *r)
{
    uint32_t i, x, prog;
    result_clear(r);
    if (!b || !p || n < 4u || p[2] != 0x08u || (p[0] != 0x7Eu && p[0] != 0x7Fu))
        return 0;
    /* which form: 08 08, 08 09 and 08 07 in both, the bulk dump non-real-time, the single note real-time */
    switch (p[3]) {
    case 0x08: r->kind = NPIQ_MTS_SCALE1; break;
    case 0x09: r->kind = NPIQ_MTS_SCALE2; break;
    case 0x07: r->kind = NPIQ_MTS_NOTE_BANKED; break;
    case 0x01: r->kind = p[0] == 0x7Eu ? NPIQ_MTS_BULK : NPIQ_MTS_NONE; break;
    case 0x02: r->kind = p[0] == 0x7Fu ? NPIQ_MTS_NOTE : NPIQ_MTS_NONE; break;
    default: r->kind = NPIQ_MTS_NONE; break;
    }
    if (r->kind == NPIQ_MTS_NONE)
        return 0;
    for (i = 0; i < n; i++)                        /* data bytes only (F0 and F7 are not in p) */
        if (p[i] & 0x80u) {
            r->refused = NPIQ_MTS_BYTE;
            return 1;
        }
    switch (r->kind) {
    case NPIQ_MTS_SCALE1:
    case NPIQ_MTS_SCALE2:
        r->table = NPIQ_TUNING_FACTORY;            /* user1: D-target (Carlos, 2026-12-20) */
        if (n != (r->kind == NPIQ_MTS_SCALE1 ? NPIQ_MTS_SCALE1_LEN : NPIQ_MTS_SCALE2_LEN)) {
            r->refused = NPIQ_MTS_LENGTH;
            return 1;
        }
        scale_octave(b, p, r->kind == NPIQ_MTS_SCALE2, r);
        return 1;
    case NPIQ_MTS_BULK:
        if (n != NPIQ_MTS_BULK_LEN) {
            r->refused = NPIQ_MTS_LENGTH;
            return 1;
        }
        prog = p[4];
        r->table = prog < NPIQ_TUNING_USER ? NPIQ_TUNING_FACTORY + prog : 0u;
        x = 0;
        for (i = 0; i < n - 1u; i++)               /* XOR from 7E through the last data byte, 7 bits */
            x ^= p[i];
        if ((x & 0x7Fu) != p[n - 1u]) {
            r->refused = NPIQ_MTS_CHECKSUM;
            return 1;
        }
        if (prog >= NPIQ_TUNING_USER) {
            r->refused = NPIQ_MTS_PROGRAM;
            return 1;
        }
        bulk(b, p, r);
        return 1;
    default: {                                     /* single note, plain (tt at 4) or banked (bb at 4, tt at 5) */
        uint32_t at = r->kind == NPIQ_MTS_NOTE ? 4u : 5u, ll;
        if (n < at + 2u) {
            r->refused = NPIQ_MTS_LENGTH;
            return 1;
        }
        ll = p[at + 1u];
        if (n != at + 2u + 4u * ll) {
            r->refused = NPIQ_MTS_LENGTH;
            return 1;
        }
        prog = p[at];
        r->table = prog < NPIQ_TUNING_USER ? NPIQ_TUNING_FACTORY + prog : 0u;
        if (prog >= NPIQ_TUNING_USER || (r->kind == NPIQ_MTS_NOTE_BANKED && p[4] != 0u)) {
            r->refused = NPIQ_MTS_PROGRAM;
            return 1;
        }
        single_notes(b, p + at + 2u, ll, r);
        return 1;
    }
    }
}
