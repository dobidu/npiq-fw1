/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - MTS SysEx into the user TUNING tables and the engine's tuning bank (plan 04-09).
 * AC-2:
 *   - the conversions, against literal cases and a double oracle;
 *   - every form (scale/octave 1- and 2-byte, bulk dump, single note plain and banked);
 *   - C's subtraction, the clamp, the checksum, the ignored programs and banks, "no change";
 *   - the frames that are not MTS;
 *   - truncation at every length (each prefix in a buffer of exactly its size: an over-read fails under make
 *     sanitize);
 *   - 10 000 random frames (no write unless the frame is valid).
 * AC-3:
 *   - the handover (publish refused while pending, taken whole at a call's start, once);
 *   - interleavings with the render;
 *   - a bank never read while the UI may write it;
 *   - the bank kept across panic / stop / patch change;
 *   - an MTS-written table heard in every octave within 1 cent on FM and CLOUD, at reference 0 (as sent) and 4
 *     (rotated).
 * Host only. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/pitch/mts.h"

#define SEED 0x6D747331u
#define FS ((double)NPIQ_FS_NUM / (double)NPIQ_FS_DEN)

static npiq_tuning_bank B, S;
static npiq_mts_result R;
static npiq_engine E;
static npiq_pattern P;
static int32_t buf[2u * 4096u];

static int same_bank(const npiq_tuning_bank *a, const npiq_tuning_bank *b)
{
    return memcmp(a, b, sizeof *a) == 0;
}

static int32_t off_of(const npiq_tuning_bank *b, uint32_t table, uint32_t c)
{
    return b->user[table - NPIQ_TUNING_FACTORY].off[c];
}

/* double oracle: hundredths, rounded half away from zero */
static int32_t oracle(double x)
{
    return (int32_t)(x >= 0.0 ? floor(x + 0.5) : -floor(-x + 0.5));
}

static void test_conversions(void)
{
    uint32_t xx, f, bad = 0;
    int32_t note;
    /* literal cases (AC-2, audit-added) */
    T_CHECK(npiq_mts_scale2_hundredths(0x00, 0x00) == -10000, "2-byte 0x0000: %d", npiq_mts_scale2_hundredths(0, 0));
    T_CHECK(npiq_mts_scale2_hundredths(0x40, 0x00) == 0, "2-byte 0x2000");
    T_CHECK(npiq_mts_scale2_hundredths(0x7F, 0x7F) == 9999, "2-byte 0x3FFF: %d", npiq_mts_scale2_hundredths(0x7F, 0x7F));
    T_CHECK(npiq_mts_freq_hundredths(127, 0x7F, 0x7F, 0x7E) == 9999, "7F 7F 7E on note 127: %d",
            npiq_mts_freq_hundredths(127, 0x7F, 0x7F, 0x7E));
    T_CHECK(npiq_mts_freq_hundredths(60, 60, 0, 0) == 0, "on the note");
    T_CHECK(npiq_mts_freq_hundredths(60, 59, 0x40, 0) == -5000, "a quarter tone... half a semitone under: %d",
            npiq_mts_freq_hundredths(60, 59, 0x40, 0));
    T_CHECK(npiq_mts_freq_hundredths(0, 127, 0x7F, 0x7F) == 1279999, "the widest (+127 semitones): %d",
            npiq_mts_freq_hundredths(0, 127, 0x7F, 0x7F));
    T_CHECK(npiq_mts_freq_hundredths(127, 0, 0, 0) == -1270000, "the lowest (-127 semitones)");
    /* every fraction, every note offset: exact rounding against the double oracle (0.01 cent) */
    for (note = 0; note < 128; note += 9)
        for (xx = 0; xx < 128u; xx += 5u)
            for (f = 0; f < 16384u; f++) {
                double x = (((double)xx - (double)note) * 16384.0 + (double)f) * 10000.0 / 16384.0;
                if (npiq_mts_freq_hundredths((uint32_t)note, xx, f >> 7, f & 0x7Fu) != oracle(x))
                    bad++;
            }
    for (f = 0; f < 16384u; f++)
        if (npiq_mts_scale2_hundredths(f >> 7, f & 0x7Fu) != oracle(((double)f - 8192.0) * 10000.0 / 8192.0))
            bad++;
    T_CHECK(bad == 0, "conversions against the oracle: %u differ", bad);
}

/* frame builders (p = between F0 and F7) */
static uint32_t scale1(uint8_t *p, uint8_t rt, const int8_t cents[12])
{
    uint32_t c;
    p[0] = rt; p[1] = 0x7F; p[2] = 0x08; p[3] = 0x08; p[4] = 0x03; p[5] = 0x7F; p[6] = 0x7F;
    for (c = 0; c < 12u; c++)
        p[7 + c] = (uint8_t)(64 + cents[c]);
    return 19;
}

static uint32_t scale2(uint8_t *p, const uint16_t v[12])
{
    uint32_t c;
    p[0] = 0x7E; p[1] = 0x00; p[2] = 0x08; p[3] = 0x09; p[4] = 0x03; p[5] = 0x7F; p[6] = 0x7F;
    for (c = 0; c < 12u; c++) {
        p[7 + 2 * c] = (uint8_t)(v[c] >> 7);
        p[8 + 2 * c] = (uint8_t)(v[c] & 0x7Fu);
    }
    return 31;
}

/* a frequency word for `note` + cents (hundredths), from the double oracle's inverse */
static void word(uint8_t *w, uint32_t note, int32_t hundredths)
{
    double semis = (double)note + hundredths / 10000.0;
    int32_t xx = (int32_t)floor(semis);
    int32_t f = (int32_t)floor((semis - xx) * 16384.0 + 0.5);
    if (f == 16384) { xx++; f = 0; }
    w[0] = (uint8_t)xx; w[1] = (uint8_t)(f >> 7); w[2] = (uint8_t)(f & 0x7F);
}

/* bulk: every note at its class's hundredths (h[12]); returns 406 */
static uint32_t bulk(uint8_t *p, uint32_t tt, const int32_t h[12])
{
    uint32_t i, x = 0;
    p[0] = 0x7E; p[1] = 0x10; p[2] = 0x08; p[3] = 0x01; p[4] = (uint8_t)tt;
    for (i = 0; i < 16u; i++)
        p[5 + i] = (uint8_t)"npiq just scale "[i];
    for (i = 0; i < 128u; i++)
        word(p + 21 + 3 * i, i, h[i % 12u]);
    for (i = 0; i < 405u; i++)
        x ^= p[i];
    p[405] = (uint8_t)(x & 0x7Fu);
    return 406;
}

static const int8_t JUST1[12] = { 0, 12, 4, 16, -14, -2, -10, 2, 14, -16, 18, -12 };   /* 5-limit just, cents */

static void test_scale_octave(void)
{
    uint8_t p[64];
    int8_t c5[12];
    uint16_t v[12];
    uint32_t c, ok = 1, n;
    npiq_tuning_bank_init(&B);
    S = B;
    n = scale1(p, 0x7F, JUST1);
    T_CHECK(npiq_mts_parse(&B, p, n, &R) == 1 && R.kind == NPIQ_MTS_SCALE1 && R.refused == NPIQ_MTS_OK, "1-byte taken");
    T_CHECK(R.table == 8u, "scale/octave -> user1 (table 8)");
    for (c = 0; c < 12u; c++)
        ok &= off_of(&B, 8, c) == JUST1[c] * 100;
    T_CHECK(ok, "1-byte values (ss - 64) x 100");
    for (c = 1; c < NPIQ_TUNING_USER; c++)
        ok &= memcmp(&B.user[c], &S.user[c], sizeof B.user[c]) == 0;
    T_CHECK(ok, "the other tables untouched");
    /* C's subtraction: C at +5 cents moves everything down 5 */
    memcpy(c5, JUST1, 12);
    c5[0] = 5;
    n = scale1(p, 0x7E, c5);
    (void)npiq_mts_parse(&B, p, n, &R);
    for (c = 0; c < 12u; c++)
        ok &= off_of(&B, 8, c) == (c ? (JUST1[c] - 5) * 100 : 0);
    T_CHECK(ok && R.refused == NPIQ_MTS_OK, "C's offset subtracted from all (non-real-time form too)");
    /* literal ss: 0x00 = -64, 0x7F = +63 (against C at 0) */
    for (c = 0; c < 12u; c++)
        c5[c] = 0;
    c5[1] = -64;
    c5[2] = 63;
    n = scale1(p, 0x7F, c5);
    (void)npiq_mts_parse(&B, p, n, &R);
    T_CHECK(off_of(&B, 8, 1) == -6400 && off_of(&B, 8, 2) == 6300, "ss 0x00 / 0x7F: %d %d", off_of(&B, 8, 1),
            off_of(&B, 8, 2));
    /* 2-byte, and the clamp: C at -100 cents, D at +100: D is +200 after the subtraction (in range); then C at
     * -100 and D# at +100 with E at -100: E's -100 + 100 = 0; and the extremes clamp nothing (+-200 at most) */
    for (c = 0; c < 12u; c++)
        v[c] = 0x2000;
    v[0] = 0x0000;                                 /* -100 cents */
    v[2] = 0x3FFF;                                 /* +99.99 */
    n = scale2(p, v);
    T_CHECK(npiq_mts_parse(&B, p, n, &R) == 1 && R.kind == NPIQ_MTS_SCALE2 && R.refused == NPIQ_MTS_OK, "2-byte taken");
    T_CHECK(off_of(&B, 8, 2) == 19999 && off_of(&B, 8, 5) == 10000 && off_of(&B, 8, 0) == 0 && R.clamped == 0,
            "2-byte with C subtracted: D %d, F %d", off_of(&B, 8, 2), off_of(&B, 8, 5));
}

static void test_bulk(void)
{
    static uint8_t p[512];
    int32_t h[12];
    uint32_t c, n, ok = 1;
    for (c = 0; c < 12u; c++)
        h[c] = JUST1[c] * 100 + 37;                /* hundredths, C at +0.37 cents */
    npiq_tuning_bank_init(&B);
    n = bulk(p, 3, h);
    T_CHECK(npiq_mts_parse(&B, p, n, &R) == 1 && R.kind == NPIQ_MTS_BULK && R.refused == NPIQ_MTS_OK, "bulk taken");
    T_CHECK(R.table == 11u && R.octave_mismatch == 0 && R.changes == 12u, "tt 3 -> table 11, octaves agree (%u %u)",
            R.table, R.octave_mismatch);
    for (c = 0; c < 12u; c++)
        ok &= abs(off_of(&B, 11, c) - (h[c] - h[0])) <= 1;   /* the word's 14-bit fraction: within 0.01 cent */
    T_CHECK(ok, "bulk values, C subtracted");
    /* one octave of E 2 cents off: counted, still written */
    word(p + 21 + 3 * 28, 28, h[4] + 200);
    for (c = 0, n = 0; c < 405u; c++)
        n ^= p[c];
    p[405] = (uint8_t)(n & 0x7F);
    (void)npiq_mts_parse(&B, p, 406, &R);
    T_CHECK(R.refused == NPIQ_MTS_OK && R.octave_mismatch == 1u, "an octave 2 cents off: counted (%u)",
            R.octave_mismatch);
    /* bad checksum: nothing */
    S = B;
    p[405] ^= 1u;
    T_CHECK(npiq_mts_parse(&B, p, 406, &R) == 1 && R.refused == NPIQ_MTS_CHECKSUM && same_bank(&B, &S),
            "bad checksum: refused, nothing written");
    p[405] ^= 1u;
    /* program 8: ignored */
    n = bulk(p, 8, h);
    T_CHECK(npiq_mts_parse(&B, p, n, &R) == 1 && R.refused == NPIQ_MTS_PROGRAM && same_bank(&B, &S),
            "program 8: refused, nothing written");
    /* no change on C4's E: the table keeps E */
    n = bulk(p, 3, h);
    p[21 + 3 * 64] = p[22 + 3 * 64] = p[23 + 3 * 64] = 0x7F;
    for (c = 0, n = 0; c < 405u; c++)
        n ^= p[c];
    p[405] = (uint8_t)(n & 0x7F);
    B.user[3].off[4] = 1234;
    (void)npiq_mts_parse(&B, p, 406, &R);
    T_CHECK(R.refused == NPIQ_MTS_OK && off_of(&B, 11, 4) == 1234 - h[0] && R.changes == 11u && R.nochange == 1u,
            "7F 7F 7F keeps the table's E, against the new C (%d)", off_of(&B, 11, 4));
}

static uint32_t notes_frame(uint8_t *p, uint32_t banked, uint32_t bb, uint32_t tt, uint32_t ll, const uint8_t *kk,
                            const int32_t *h)
{
    uint32_t i, at = banked ? 5u : 4u;
    p[0] = banked ? 0x7E : 0x7F; p[1] = 0x22; p[2] = 0x08; p[3] = banked ? 0x07 : 0x02;
    if (banked)
        p[4] = (uint8_t)bb;
    p[at] = (uint8_t)tt;
    p[at + 1] = (uint8_t)ll;
    for (i = 0; i < ll; i++) {
        p[at + 2 + 4 * i] = kk[i];
        if (h[i] == INT32_MIN)
            p[at + 3 + 4 * i] = p[at + 4 + 4 * i] = p[at + 5 + 4 * i] = 0x7F;
        else
            word(p + at + 3 + 4 * i, kk[i], h[i]);
    }
    return at + 2 + 4 * ll;
}

static void test_single_note(void)
{
    uint8_t p[640];
    uint8_t kk[4] = { 64, 76, 62, INT8_MAX };
    int32_t h[4] = { -1400, 300, INT32_MIN, 0 };
    uint32_t n;
    npiq_tuning_bank_init(&B);
    n = notes_frame(p, 0, 0, 0, 3, kk, h);
    T_CHECK(npiq_mts_parse(&B, p, n, &R) == 1 && R.kind == NPIQ_MTS_NOTE && R.refused == NPIQ_MTS_OK, "single note");
    T_CHECK(R.table == 8u && off_of(&B, 8, 4) == 300 && off_of(&B, 8, 2) == 0 && R.changes == 2u && R.nochange == 1u,
            "in order (the later E wins), no change skipped: E %d", off_of(&B, 8, 4));
    /* a C change: the others move against it */
    kk[0] = 48;
    h[0] = 1000;
    n = notes_frame(p, 0, 0, 0, 1, kk, h);
    (void)npiq_mts_parse(&B, p, n, &R);
    T_CHECK(off_of(&B, 8, 0) == 0 && off_of(&B, 8, 4) == -700, "C up 10 cents: E now %d", off_of(&B, 8, 4));
    /* banked, bank 0, tt 7 -> table 15; bank 1 refused; tt 9 refused */
    kk[0] = 67;
    h[0] = -250;
    n = notes_frame(p, 1, 0, 7, 1, kk, h);
    T_CHECK(npiq_mts_parse(&B, p, n, &R) == 1 && R.kind == NPIQ_MTS_NOTE_BANKED && R.table == 15u &&
            off_of(&B, 15, 7) == -250, "banked to table 15");
    S = B;
    n = notes_frame(p, 1, 1, 7, 1, kk, h);
    T_CHECK(npiq_mts_parse(&B, p, n, &R) == 1 && R.refused == NPIQ_MTS_PROGRAM && same_bank(&B, &S), "bank 1 refused");
    n = notes_frame(p, 0, 0, 9, 1, kk, h);
    T_CHECK(npiq_mts_parse(&B, p, n, &R) == 1 && R.refused == NPIQ_MTS_PROGRAM && same_bank(&B, &S), "tt 9 refused");
    /* the clamp: E at +300 cents against C -> 200 */
    kk[0] = 64;
    h[0] = 30000;
    n = notes_frame(p, 0, 0, 1, 1, kk, h);
    (void)npiq_mts_parse(&B, p, n, &R);
    T_CHECK(off_of(&B, 9, 4) == NPIQ_TUNING_OFF_MAX && R.clamped == 1u, "clamped to +200 cents (%d, %u)",
            off_of(&B, 9, 4), R.clamped);
    /* 128 entries in one frame */
    {
        uint8_t k2[127];
        int32_t h2[127];
        uint32_t i;
        for (i = 0; i < 127u; i++) {
            k2[i] = (uint8_t)i;
            h2[i] = (int32_t)(i % 12u) * 100;
        }
        n = notes_frame(p, 0, 0, 2, 127, k2, h2);
        T_CHECK(npiq_mts_parse(&B, p, n, &R) == 1 && R.refused == NPIQ_MTS_OK && R.changes == 127u, "127 entries");
        T_CHECK(off_of(&B, 10, 11) == 1100, "the last of each class wins: B %d", off_of(&B, 10, 11));
    }
}

static void test_not_mine(void)
{
    static const uint8_t softkey[] = { 0x22, 0x24, 0x35, 0x7D };
    static const uint8_t other[] = { 0x7E, 0x7F, 0x06, 0x01 };            /* identity request */
    static const uint8_t rt_bulk[] = { 0x7F, 0x00, 0x08, 0x01, 0x00 };    /* bulk dump is non-real-time only */
    static const uint8_t nrt_note[] = { 0x7E, 0x00, 0x08, 0x02, 0x00, 0x00 };   /* single note is real-time only */
    static const uint8_t dump_req[] = { 0x7E, 0x00, 0x08, 0x00, 0x00 };   /* dump request: phase 7 */
    uint8_t p[64];
    npiq_tuning_bank_init(&B);
    S = B;
    T_CHECK(npiq_mts_parse(&B, softkey, sizeof softkey, &R) == 0 && R.kind == NPIQ_MTS_NONE, "the soft key frame");
    T_CHECK(npiq_mts_parse(&B, other, sizeof other, &R) == 0, "another sub-ID");
    T_CHECK(npiq_mts_parse(&B, rt_bulk, sizeof rt_bulk, &R) == 0, "real-time 08 01");
    T_CHECK(npiq_mts_parse(&B, nrt_note, sizeof nrt_note, &R) == 0, "non-real-time 08 02");
    T_CHECK(npiq_mts_parse(&B, dump_req, sizeof dump_req, &R) == 0, "08 00 dump request");
    T_CHECK(npiq_mts_parse(&B, softkey, 0, &R) == 0 && npiq_mts_parse(&B, NULL, 4, &R) == 0, "empty, NULL");
    /* a byte >= 0x80: refused, nothing written */
    (void)scale1(p, 0x7F, JUST1);
    p[9] = 0x80;
    T_CHECK(npiq_mts_parse(&B, p, 19, &R) == 1 && R.refused == NPIQ_MTS_BYTE, "a byte >= 0x80");
    /* longer than the form */
    (void)scale1(p, 0x7F, JUST1);
    T_CHECK(npiq_mts_parse(&B, p, 20, &R) == 1 && R.refused == NPIQ_MTS_LENGTH, "one byte too many");
    {
        uint8_t kk[1] = { 64 };
        int32_t h[1] = { -1400 };
        uint32_t n = notes_frame(p, 0, 0, 0, 1, kk, h);
        p[n] = 0x00;
        T_CHECK(npiq_mts_parse(&B, p, n + 1u, &R) == 1 && R.refused == NPIQ_MTS_LENGTH, "single note, a byte too many");
        n = notes_frame(p, 1, 0, 0, 1, kk, h);
        p[n] = 0x00;
        T_CHECK(npiq_mts_parse(&B, p, n + 1u, &R) == 1 && R.refused == NPIQ_MTS_LENGTH, "banked, a byte too many");
    }
    T_CHECK(same_bank(&B, &S), "nothing written by any of them");
    /* any device ID */
    (void)scale1(p, 0x7F, JUST1);
    p[1] = 0x00;
    T_CHECK(npiq_mts_parse(&B, p, 19, &R) == 1 && R.refused == NPIQ_MTS_OK, "device 0 accepted");
}

/* every prefix of a valid frame, in a buffer of exactly its length: refused (or not MTS), nothing written */
static uint32_t trunc_all(const uint8_t *p, uint32_t n)
{
    uint32_t k, bad = 0;
    for (k = 0; k < n; k++) {
        uint8_t *q = (uint8_t *)malloc(k ? k : 1u);
        int rv;
        memcpy(q, p, k);
        S = B;
        rv = npiq_mts_parse(&B, q, k, &R);
        if (!same_bank(&B, &S) || (rv == 1 && R.refused == NPIQ_MTS_OK))
            bad++;
        free(q);
    }
    return bad;
}

static void test_truncation(void)
{
    static uint8_t p[640];
    int32_t h[12];
    uint8_t kk[3] = { 60, 64, 67 };
    int32_t hn[3] = { 0, -1400, 200 };
    uint16_t v[12];
    uint32_t c, bad = 0;
    for (c = 0; c < 12u; c++) {
        h[c] = JUST1[c] * 100;
        v[c] = (uint16_t)(0x2000 + c * 100u);
    }
    npiq_tuning_bank_init(&B);
    bad += trunc_all(p, scale1(p, 0x7F, JUST1));
    bad += trunc_all(p, scale2(p, v));
    bad += trunc_all(p, bulk(p, 2, h));
    bad += trunc_all(p, notes_frame(p, 0, 0, 1, 3, kk, hn));
    bad += trunc_all(p, notes_frame(p, 1, 0, 1, 3, kk, hn));
    T_CHECK(bad == 0, "truncated frames: %u wrote something or were taken", bad);
}

static uint32_t rng_s = 0x12345678u;
static uint32_t rnd(void)
{
    rng_s ^= rng_s << 13;
    rng_s ^= rng_s >> 17;
    rng_s ^= rng_s << 5;
    return rng_s;
}

/* 10 000 random frames: half with an MTS header; a frame that writes must have been taken as valid; every table
 * stays within +-200 cents with degree 0 at 0 */
static void test_random(void)
{
    static uint8_t p[640];
    static const uint8_t forms[5] = { 0x08, 0x09, 0x01, 0x02, 0x07 };
    uint32_t i, k, bad = 0, wrote = 0, range = 0;
    npiq_tuning_bank_init(&B);
    for (i = 0; i < 10000u; i++) {
        uint32_t n = rnd() % 641u, f = rnd() % 5u;
        for (k = 0; k < n; k++)
            p[k] = (uint8_t)(rnd() & ((rnd() & 15u) ? 0x7Fu : 0xFFu));
        if ((i & 1u) && n >= 4u) {
            p[0] = (forms[f] == 0x01) ? 0x7E : (forms[f] == 0x02 ? 0x7F : (uint8_t)(0x7E + (rnd() & 1u)));
            p[2] = 0x08;
            p[3] = forms[f];
            if (i % 4u == 1u) {                    /* the right length, often */
                uint32_t ll = rnd() % 20u;
                n = forms[f] == 0x08 ? 19u : forms[f] == 0x09 ? 31u : forms[f] == 0x01 ? 406u
                    : forms[f] == 0x02 ? 6u + 4u * ll : 7u + 4u * ll;
                if (forms[f] == 0x02) { p[4] = (uint8_t)(rnd() % 10u); p[5] = (uint8_t)ll; }
                if (forms[f] == 0x07) { p[4] = 0; p[5] = (uint8_t)(rnd() % 10u); p[6] = (uint8_t)ll; }
            }
        }
        S = B;
        {
            int rv = npiq_mts_parse(&B, p, n, &R);
            int changed = !same_bank(&B, &S);
            if (changed && !(rv == 1 && R.refused == NPIQ_MTS_OK))
                bad++;
            if (rv == 0 && R.kind != NPIQ_MTS_NONE)
                bad++;
            wrote += rv == 1 && R.refused == NPIQ_MTS_OK;
        }
        for (k = 0; k < NPIQ_TUNING_USER; k++) {
            uint32_t c;
            range += B.user[k].off[0] != 0;
            for (c = 0; c < 12u; c++)
                range += B.user[k].off[c] > NPIQ_TUNING_OFF_MAX || B.user[k].off[c] < -NPIQ_TUNING_OFF_MAX;
        }
    }
    T_CHECK(bad == 0, "random frames: %u wrote without being taken", bad);
    T_CHECK(range == 0, "tables out of range: %u", range);
    T_CHECK(wrote > 100u, "some random frames were valid and written (%u)", wrote);
}

/* ---- the engine's bank (AC-3) ---- */

static void solo(npiq_pattern *p, uint32_t fm, uint32_t cl)
{
    uint32_t t, k;
    npiq_pattern_init(p);
    for (t = 0; t < NPIQ_TRACKS; t++)
        for (k = 0; k < NPIQ_STEPS_MAX; k++)
            p->trk[t].step[k].on = 0;
    p->trk[1].step[0].on = fm != 0u;
    p->trk[1].step[0].note = (uint8_t)fm;
    p->trk[2].step[0].on = cl != 0u;
    p->trk[2].step[0].note = (uint8_t)cl;
}

static void bank_with(npiq_tuning_bank *b, uint32_t table, int32_t base)
{
    uint32_t c;
    npiq_tuning_bank_init(b);
    for (c = 1; c < 12u; c++)
        b->user[table - 8u].off[c] = (int16_t)(base + (int32_t)c * 7);
}

static void test_handover(void)
{
    npiq_tuning_bank a, b2;
    uint32_t c, ok = 1;
    npiq_init_instrument(&E, SEED, 12000u, NULL);
    bank_with(&a, 11, 300);
    bank_with(&b2, 9, -900);
    T_CHECK(npiq_tuning_publish(&E, &a) == 0 && npiq_tuning_pending(&E), "published, pending");
    T_CHECK(npiq_tuning_publish(&E, &b2) == -1 && same_bank(&E.bank_in, &a), "a second publish waits: bank_in kept");
    T_CHECK(!same_bank(&E.bank, &a), "not taken before a render");
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(same_bank(&E.bank, &a) && !npiq_tuning_pending(&E) && E.bank_takes == 1u, "taken whole at the call's start");
    for (c = 0; c < 100u; c++)
        npiq_render(&E, buf, 33u, NPIQ_MASTER_UNITY);
    T_CHECK(E.bank_takes == 1u, "taken once, not every call (%u)", E.bank_takes);
    /* the render never reads bank_in without a request: what the UI writes there mid-publish is never seen */
    for (c = 0; c < 48u; c++)
        ((volatile uint32_t *)&E.bank_in)[c] = 0xDEADBEEFu;
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(same_bank(&E.bank, &a), "a half-written bank_in (no request) is never read");
    /* interleavings: random publishes and renders; after each render the bank is the last accepted publish, whole */
    {
        npiq_tuning_bank last = a, cand;
        uint32_t i;
        npiq_tuning_bank_init(&cand);
        (void)npiq_tuning_publish(&E, &a);         /* bank_in back to a valid bank */
        npiq_render(&E, buf, 8u, NPIQ_MASTER_UNITY);
        for (i = 0; i < 2000u; i++) {
            if (rnd() & 1u) {
                bank_with(&cand, 8u + rnd() % 8u, (int32_t)(rnd() % 4000u) - 2000);
                if (npiq_tuning_publish(&E, &cand) == 0)
                    last = cand;
            } else {
                npiq_render(&E, buf, 1u + rnd() % 300u, NPIQ_MASTER_UNITY);
                ok &= same_bank(&E.bank, &last);
            }
        }
    }
    T_CHECK(ok, "interleaved: the render's bank is always the last accepted publish, whole");
    /* kept across panic, stop, patch change */
    bank_with(&a, 12, 500);
    (void)npiq_tuning_publish(&E, &a);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    c = E.bank_takes;
    npiq_transport(&E, 1u);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    npiq_panic(&E);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    npiq_transport(&E, 0u);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    npiq_fm_patch_select(&E, 2u);
    npiq_cloud_patch_select(&E, 3u);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(same_bank(&E.bank, &a) && E.bank_takes == c, "panic, stop and patch changes keep the bank");
    /* the pools read the engine's bank */
    T_CHECK(E.fm.bank == &E.bank && E.cloud.bank == &E.bank, "both pools point at the engine's bank");
    npiq_init_instrument(&E, SEED, 12000u, NULL);
    npiq_tuning_bank_init(&b2);
    T_CHECK(same_bank(&E.bank, &b2) && E.bank_takes == 0u, "init: 12-TET");
}

static double inc_cents(double inc)
{
    return 1200.0 * log2(inc * FS / 440.0);
}

/* an MTS-written table on a TRACK (PITCH block own 1, table 8 + tt, reference ref, no DRIFT, no vibrato): every
 * octave's note of class `cls` sounds at 12-TET + the table's offset for its degree, within 1 cent, FM and CLOUD */
static void heard(uint32_t table, uint32_t ref, uint32_t cls, const npiq_tuning_bank *b, double *worst)
{
    npiq_track_pitch blk = { 1u, 0u, 0u, 0u, 0u, 0u, { 0u, 0u }, 5u, 0u, 10u, 0u };
    uint32_t note;
    blk.table = (uint8_t)table;
    blk.ref = (uint8_t)ref;
    for (note = cls; note < 128u; note += 12u) {
        npiq_fm_voice *fv = NULL;
        npiq_cloud_voice *cv = NULL;
        uint32_t c, i;
        double want = 100.0 * ((double)note - 69.0)
                      + b->user[table - 8u].off[(note + 12u - ref) % 12u] / 100.0, fm, cl;
        if (want > 5800.0)
            continue;                              /* beyond MIDI 127: held (vpitch), not this test's */
        solo(&P, note, note);
        (void)npiq_pattern_pitch_set(&P, 1, &blk);
        (void)npiq_pattern_pitch_set(&P, 2, &blk);
        npiq_init_instrument(&E, SEED, 12000u, &P);
        npiq_fm_patch_select(&E, 4u);              /* KEYS: operator 1 at ratio 1 */
        npiq_cloud_patch_select(&E, 1u);           /* WARM: two oscillators +-9 cents, tune 0 */
        (void)npiq_tuning_publish(&E, b);
        npiq_transport(&E, 1u);
        for (c = 0; c < 4000u && (!fv || !cv); c++) {
            npiq_render(&E, buf, 16u, NPIQ_MASTER_UNITY);
            for (i = 0; i < NPIQ_ENGINE_FM_VOICES; i++)
                if (E.fm.v[i].on && E.fm.v[i].note == note)
                    fv = &E.fm.v[i];
            for (i = 0; i < NPIQ_ENGINE_CLOUD_VOICES; i++)
                if (E.cloud.v[i].on && E.cloud.v[i].note == note)
                    cv = &E.cloud.v[i];
        }
        T_CHECK(fv && cv, "note %u sounds", note);
        if (!fv || !cv)
            return;
        fm = inc_cents(fv->op[0].c / (double)NPIQ_FM_SINE_N);
        cl = 0.5 * (inc_cents(cv->o[0].c) + inc_cents(cv->o[1].c));
        if (fabs(fm - want) > *worst) *worst = fabs(fm - want);
        if (fabs(cl - want) > *worst) *worst = fabs(cl - want);
    }
}

/* mean frequency in turns per sample from rising zero crossings (linear interpolation), as tests/test_fm.c */
static double zc_inc(const float *y, uint32_t n, uint32_t skip)
{
    double first = -1.0, last = 0.0;
    uint32_t i, count = 0;
    for (i = skip + 1u; i < n; i++)
        if (y[i - 1] < 0.0f && y[i] >= 0.0f) {
            double t = (double)(i - 1) + (double)y[i - 1] / ((double)y[i - 1] - (double)y[i]);
            if (first < 0.0)
                first = t;
            else
                count++;
            last = t;
        }
    return count ? (double)count / (last - first) : 0.0;
}

/* AC-08 as 04-02 measured it, from the sound: the FM TRACK alone with a pure sine (own 1: one carrier, the others
 * at level 0, no DRIFT or vibrato), on a user table written by MTS; the fundamental from the engine's output must sit
 * at 12-TET + the table's offset within 1 cent, in every octave */
static double heard_audio(uint32_t table, uint32_t ref, uint32_t cls, const npiq_tuning_bank *b)
{
    static float y[16384];
    npiq_track_pitch blk = { 1u, 0u, 0u, 0u, 0u, 0u, { 0u, 0u }, 5u, 0u, 10u, 0u };
    npiq_fm_sound snd;
    uint32_t note, k, pos;
    double worst = 0.0;
    memset(&snd, 0, sizeof snd);
    snd.own = 1u;
    for (k = 0; k < NPIQ_FM_OPS; k++) {
        snd.patch.op[k].coarse = 1;
        snd.patch.op[k].level = k ? 0 : 99;
        snd.patch.op[k].sustain = 99;
    }
    snd.patch.alg = 7;
    snd.patch.level = 99;
    snd.patch.pmod.drift_rate = 30;
    snd.patch.pmod.vib_rate = 550;
    blk.table = (uint8_t)table;
    blk.ref = (uint8_t)ref;
    for (note = cls + 12u; note <= 108u; note += 12u) {
        double want = 100.0 * ((double)note - 69.0) + b->user[table - 8u].off[(note + 12u - ref) % 12u] / 100.0;
        double got;
        solo(&P, note, 0u);
        (void)npiq_pattern_pitch_set(&P, 1, &blk);
        T_CHECK(npiq_pattern_fm_sound_set(&P, &snd) == 0, "the sine patch");
        npiq_init_instrument(&E, SEED, 6000u, &P);
        (void)npiq_tuning_publish(&E, b);
        npiq_transport(&E, 1u);
        for (pos = 0; pos < 16384u; pos += 256u) {
            npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
            for (k = 0; k < 256u; k++)
                y[pos + k] = (float)buf[2u * k];
        }
        got = inc_cents(zc_inc(y, 8192u, 256u));
        if (fabs(got - want) > worst)
            worst = fabs(got - want);
    }
    return worst;
}

static void test_heard(void)
{
    uint8_t p[64];
    double w0 = 0.0, w4 = 0.0, w7 = 0.0;
    npiq_tuning_bank_init(&B);
    (void)npiq_mts_parse(&B, p, scale1(p, 0x7F, JUST1), &R);   /* just, into table 8 */
    T_CHECK(R.refused == NPIQ_MTS_OK && off_of(&B, 8, 4) == -1400, "the just table written by MTS");
    heard(8, 0, 4, &B, &w0);                      /* E at -14 cents, as sent (ref C) */
    heard(8, 0, 9, &B, &w0);                      /* A at -16 */
    heard(8, 4, 8, &B, &w4);                      /* ref E: G# takes degree 4 = the table's "E" (-14): rotated */
    heard(8, 4, 4, &B, &w7);                      /* ref E: E is degree 0, 12-TET */
    T_CHECK(w0 < 1.0, "ref 0: every octave within 1 cent of the table (worst %.4f cents)", w0);
    T_CHECK(w4 < 1.0 && w7 < 1.0, "ref 4: the table rotated by 4 (worst %.4f, %.4f cents)", w4, w7);
    printf("     heard: worst %.4f cents (ref 0), %.4f / %.4f (ref 4)\n", w0, w4, w7);
    w0 = heard_audio(8, 0, 4, &B);
    w4 = heard_audio(8, 4, 8, &B);
    T_CHECK(w0 < 1.0 && w4 < 1.0, "AC-08 from the FM sound: worst %.4f (ref 0), %.4f (ref 4) cents", w0, w4);
    printf("     AC-08 from the sound (FM, every octave): worst %.4f cents (ref 0), %.4f (ref 4)\n", w0, w4);
}

int main(void)
{
    T_RUN(test_conversions);
    T_RUN(test_scale_octave);
    T_RUN(test_bulk);
    T_RUN(test_single_note);
    T_RUN(test_not_mine);
    T_RUN(test_truncation);
    T_RUN(test_random);
    T_RUN(test_handover);
    T_RUN(test_heard);
    return T_EXIT();
}
