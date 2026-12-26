/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the project format (plan 07-02 AC-1, AC-2, AC-2b): round trip exact and deterministic; bad heads,
 * truncations, unknown and missing sections; random pattern bytes made safe; the layout pinned (no hidden padding,
 * the layout word fixed, the frozen v1 file still decoding to the same state); equal fields encode to equal bytes;
 * the CRC is zlib's. Host only. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/seq/demo.h"
#include "../core/seq/sanitize.h"
#include "../core/clock/clock.h"
#include "../app/npiq/project.h"
#include "../app/npiq/project_layout.h"

/* the layout word of major 1 (project_layout.h hashed). It moves only with the major version (docs/PROJECT-FORMAT.md) */
#define LAYOUT_V1 0x1993CD7Bu

static npiq_pattern P, Q, R;
static npiq_scene A, B, A2, B2;
static uint8_t file[16384], buf2[16384];
static uint32_t rs = 0x9E0F11Eu;

static uint32_t rnd(void)
{
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return rs;
}

static int put_mem(void *ctx, uint32_t off, const void *src, uint32_t n)
{
    uint8_t *d = (uint8_t *)ctx;
    if (off + n > sizeof file)
        return -1;
    memcpy(d + off, src, n);
    return 0;
}

static int enc(npiq_pattern *p, npiq_scene *a, npiq_scene *b, uint32_t m, uint32_t bpm, uint8_t *to, uint32_t *crc)
{
    npiq_project in;
    in.pat = p, in.a = a, in.b = b, in.morph = m, in.bpm100 = bpm;
    return npiq_project_encode(&in, put_mem, to, crc);
}

static int dec(const uint8_t *f, uint32_t n, npiq_pattern *p, npiq_scene *a, npiq_scene *b, uint32_t *m, uint32_t *bpm)
{
    npiq_project out;
    int rc;
    out.pat = p, out.a = a, out.b = b, out.morph = 77u, out.bpm100 = *bpm;
    rc = npiq_project_decode(f, n, &out);
    if (rc >= 0)
        *m = out.morph, *bpm = out.bpm100;
    return rc;
}

/* one round trip: equal bytes, two encodings equal */
static void trip(const char *what, uint32_t m, uint32_t bpm)
{
    uint32_t c1, c2, m2 = 0, bpm2 = 0;
    int n1 = enc(&P, &A, &B, m, bpm, file, &c1), n2 = enc(&P, &A, &B, m, bpm, buf2, &c2), rc;
    T_CHECK(n1 == (int)NPIQ_PROJECT_BYTES && n2 == n1 && memcmp(file, buf2, (size_t)n1) == 0 && c1 == c2,
            "%s: encoded %d bytes, twice the same", what, n1);
    T_CHECK(c1 == npiq_project_crc(0, file, (uint32_t)n1), "%s: CRC of what was put", what);
    memset(&Q, 0xA5, sizeof Q);
    rc = dec(file, (uint32_t)n1, &Q, &A2, &B2, &m2, &bpm2);
    T_CHECK(rc == 0 && memcmp(&P, &Q, sizeof P) == 0 && memcmp(&A, &A2, sizeof A) == 0 &&
                memcmp(&B, &B2, sizeof B) == 0 && m2 == m && bpm2 == bpm,
            "%s: decoded identical (rc %d)", what, rc);
}

static void test_round_trip(void)
{
    uint32_t bpm = npiq_pattern_demo_beat(&P);
    npiq_scene_take(&A, &P);
    npiq_scene_take(&B, &P);
    trip("demo beat, A = B", 0u, bpm);
    (void)npiq_pattern_scene_demo(&P, &A, &B);
    trip("scene demo, morph 40", 40u, bpm);
    trip("morph 100, slowest tempo", 100u, NPIQ_BPM100_MIN);
    trip("fastest tempo", 0u, NPIQ_BPM100_MAX);
    (void)npiq_pattern_sound_demo(&P);
    npiq_pattern_sound_edit(&P);
    trip("sound edit", 0u, bpm);
    (void)npiq_pattern_pump_demo(&P);
    trip("pump demo", 0u, bpm);
    (void)npiq_pattern_tape_demo(&P);
    npiq_pattern_tape_slices(&P);
    trip("tape slices", 0u, bpm);
    {   /* random patterns made valid, random SCENES made valid: still exact */
        uint32_t k, i;
        for (k = 0; k < 200u; k++) {
            uint8_t *b = (uint8_t *)&P;
            for (i = 0; i < sizeof P; i++)
                b[i] = (uint8_t)rnd();
            (void)npiq_pattern_sanitize(&P);
            for (i = 0; i < sizeof A; i++)
                ((uint8_t *)&A)[i] = (uint8_t)rnd(), ((uint8_t *)&B)[i] = (uint8_t)rnd();
            (void)npiq_scene_sanitize(&A);
            (void)npiq_scene_sanitize(&B);
            trip("random valid", rnd() % 101u, NPIQ_BPM100_MIN + rnd() % (NPIQ_BPM100_MAX - NPIQ_BPM100_MIN + 1u));
        }
    }
}

/* AC-2: every truncation, every head byte flipped, refused with the state untouched */
static void test_refusals(void)
{
    uint32_t bpm = npiq_pattern_demo_beat(&P), n, i, bad = 0, m2, b2;
    int len;
    npiq_scene_take(&A, &P);
    npiq_scene_take(&B, &P);
    len = enc(&P, &A, &B, 30u, bpm, file, 0);
    memset(&Q, 0x5A, sizeof Q);
    memcpy(&R, &Q, sizeof Q);
    for (n = 0; n < (uint32_t)len; n++) {
        b2 = 1234u;
        memset(buf2, 0, (size_t)len);     /* the bytes past the cut are not there: a reader that looks sees zeros */
        memcpy(buf2, file, n);
        if (dec(buf2, n, &Q, &A2, &B2, &m2, &b2) != NPIQ_PE_SHORT) {
            /* short: in the head, or a section running past the end (the last, MORPH, too) */
            bad++;
        }
        bad += memcmp(&Q, &R, sizeof Q) != 0;
    }
    T_CHECK(bad == 0, "every truncation (0..%d bytes) refused as short, state untouched (%u bad)", len - 1, bad);

    memcpy(buf2, file, (size_t)len);
    buf2[0] ^= 1u;
    T_CHECK(dec(buf2, (uint32_t)len, &Q, &A2, &B2, &m2, &b2) == NPIQ_PE_MAGIC, "magic");
    memcpy(buf2, file, (size_t)len);
    buf2[4] = 2;                          /* major 2 */
    T_CHECK(dec(buf2, (uint32_t)len, &Q, &A2, &B2, &m2, &b2) == NPIQ_PE_NEWER && npiq_project_major(buf2, 16u) == 2u,
            "a newer major refused as newer (a locked slot)");
    buf2[4] = 0;
    T_CHECK(dec(buf2, (uint32_t)len, &Q, &A2, &B2, &m2, &b2) == NPIQ_PE_HEAD, "major 0");
    memcpy(buf2, file, (size_t)len);
    buf2[12] ^= 0x10u;
    T_CHECK(dec(buf2, (uint32_t)len, &Q, &A2, &B2, &m2, &b2) == NPIQ_PE_LAYOUT, "another layout word");
    memcpy(buf2, file, (size_t)len);
    buf2[10] = 4;                         /* head bytes 4 < 16 */
    T_CHECK(dec(buf2, (uint32_t)len, &Q, &A2, &B2, &m2, &b2) == NPIQ_PE_HEAD, "head bytes too few");
    memcpy(buf2, file, (size_t)len);
    buf2[NPIQ_PROJECT_HEAD + 4] ^= 1u;    /* the pattern section one byte off */
    i = (uint32_t)dec(buf2, (uint32_t)len, &Q, &A2, &B2, &m2, &b2);
    T_CHECK((int)i == NPIQ_PE_PATTERN || (int)i == NPIQ_PE_SHORT, "a pattern section of another size refused (%d)", (int)i);
    memcpy(buf2, file, (size_t)len);
    buf2[NPIQ_PROJECT_HEAD] = 9;          /* no pattern section left */
    T_CHECK(dec(buf2, (uint32_t)len, &Q, &A2, &B2, &m2, &b2) == NPIQ_PE_PATTERN, "no pattern");
    T_CHECK(memcmp(&Q, &R, sizeof Q) == 0, "after all of them the state is untouched");
    T_CHECK(dec(0, 100u, &Q, &A2, &B2, &m2, &b2) == NPIQ_PE_SHORT && npiq_project_major(0, 0u) == 0u, "no bytes");
    memcpy(buf2, file, (size_t)len);
    buf2[4] = 2;
    T_CHECK(npiq_project_check(file, (uint32_t)len) == NPIQ_PE_OK &&
                npiq_project_check(buf2, (uint32_t)len) == NPIQ_PE_NEWER &&
                npiq_project_check(file, (uint32_t)len - 1u) == NPIQ_PE_SHORT,
            "check: as decode, nothing written");
}

/* a file built by hand: head, then the sections given */
static uint32_t build(uint8_t *f, const uint32_t *tags, const uint32_t *lens, const void *const *src, uint32_t k)
{
    uint32_t at = NPIQ_PROJECT_HEAD, i, lay = npiq_project_layout();
    f[0] = 'N', f[1] = 'P', f[2] = 'Q', f[3] = 'P';
    f[4] = 1, f[5] = 0, f[6] = 0, f[7] = 0;
    f[8] = (uint8_t)k, f[9] = 0, f[10] = NPIQ_PROJECT_HEAD, f[11] = 0;
    memcpy(f + 12, &lay, 4);
    for (i = 0; i < k; i++) {
        f[at] = (uint8_t)tags[i], f[at + 1] = 0, f[at + 2] = f[at + 3] = 0;
        memcpy(f + at + 4, &lens[i], 4);
        at += 8;
        if (src[i])
            memcpy(f + at, src[i], lens[i]);
        else
            memset(f + at, 0xEE, lens[i]);
        at += lens[i];
    }
    return at;
}

static void test_sections(void)
{
    uint32_t bpm = npiq_pattern_demo_beat(&P), n, m2, b2;
    uint8_t mrph[8] = { 55, 0, 0, 0, 0, 0, 0, 0 };
    npiq_scene sa, sb;
    int rc;
    (void)npiq_pattern_scene_demo(&P, &A, &B);
    memcpy(mrph + 4, &bpm, 4);
    {   /* an unknown section first and between: skipped */
        uint32_t tags[] = { 99u, NPIQ_PT_PATTERN, 77u, NPIQ_PT_SCENE_A, NPIQ_PT_SCENE_B, NPIQ_PT_MORPH };
        uint32_t lens[] = { 13u, sizeof P, 0u, sizeof A, sizeof B, 8u };
        const void *src[] = { 0, &P, 0, &A, &B, mrph };
        n = build(file, tags, lens, src, 6u);
        b2 = 0;
        rc = dec(file, n, &Q, &A2, &B2, &m2, &b2);
        T_CHECK(rc == 0 && memcmp(&P, &Q, sizeof P) == 0 && memcmp(&A, &A2, sizeof A) == 0 && m2 == 55u && b2 == bpm,
                "unknown sections skipped (rc %d)", rc);
    }
    {   /* only the pattern: SCENES from it, morph 0, tempo kept */
        uint32_t tags[] = { NPIQ_PT_PATTERN };
        uint32_t lens[] = { sizeof P };
        const void *src[] = { &P };
        n = build(file, tags, lens, src, 1u);
        b2 = 4321u;
        rc = dec(file, n, &Q, &A2, &B2, &m2, &b2);
        npiq_scene_take(&sa, &P);
        T_CHECK(rc == 0 && memcmp(&A2, &sa, sizeof sa) == 0 && memcmp(&B2, &sa, sizeof sa) == 0 && m2 == 0u &&
                    b2 == 4321u,
                "SCENES, morph and tempo missing: as at boot (rc %d)", rc);
    }
    {   /* a SCENE of another size: taken from the pattern; a repeated pattern: the first counts */
        uint32_t tags[] = { NPIQ_PT_PATTERN, NPIQ_PT_PATTERN, NPIQ_PT_SCENE_A, NPIQ_PT_SCENE_B };
        uint32_t lens[] = { sizeof P, sizeof P, sizeof A - 4u, sizeof B };
        const void *src[] = { &P, 0, &B, &B };   /* (B's bytes in the short A: not the pattern's own) */
        n = build(file, tags, lens, src, 4u);
        rc = dec(file, n, &Q, &A2, &B2, &m2, &b2);
        npiq_scene_take(&sa, &P);
        T_CHECK(rc == 0 && memcmp(&P, &Q, sizeof P) == 0 && memcmp(&A2, &sa, sizeof sa) == 0 &&
                    memcmp(&B2, &B, sizeof B) == 0,
                "a short SCENE A taken from the pattern; the first pattern counts (rc %d)", rc);
    }
    {   /* a pattern section a little short, framed right: refused as the wrong size */
        uint32_t tags[] = { NPIQ_PT_PATTERN, NPIQ_PT_SCENE_A };
        uint32_t lens[] = { sizeof P - 8u, sizeof A };
        const void *src[] = { &P, &A };
        n = build(file, tags, lens, src, 2u);
        T_CHECK(dec(file, n, &Q, &A2, &B2, &m2, &b2) == NPIQ_PE_PATTERN, "a short pattern section refused");
    }
    {   /* encode holds the morph at 100; a tempo past 65 535 is written whole (decode holds it) */
        uint32_t lim = 70000u;
        int len = enc(&P, &A, &B, 250u, lim, file, 0);
        T_CHECK(len > 8 && file[len - 8] == 100u, "encode: morph 250 written as 100");
        b2 = 0;
        rc = dec(file, (uint32_t)len, &Q, &A2, &B2, &m2, &b2);
        T_CHECK(rc >= 0 && m2 == 100u && b2 == NPIQ_BPM100_MAX, "tempo 700.00 read back held at the most (%u)", b2);
    }
    {   /* random bytes in every section: made safe, counted */
        uint32_t k, bad = 0;
        static npiq_pattern junk;
        for (k = 0; k < 300u; k++) {
            uint32_t tags[] = { NPIQ_PT_PATTERN, NPIQ_PT_SCENE_A, NPIQ_PT_SCENE_B, NPIQ_PT_MORPH };
            uint32_t lens[] = { sizeof P, sizeof A, sizeof B, 8u };
            uint8_t mj[8];
            const void *src[] = { &junk, &sa, &sb, mj };
            uint32_t i;
            for (i = 0; i < sizeof junk; i++)
                ((uint8_t *)&junk)[i] = (uint8_t)rnd();
            for (i = 0; i < sizeof sa; i++)
                ((uint8_t *)&sa)[i] = (uint8_t)rnd(), ((uint8_t *)&sb)[i] = (uint8_t)rnd();
            for (i = 0; i < 8u; i++)
                mj[i] = (uint8_t)rnd();
            n = build(file, tags, lens, src, 4u);
            rc = dec(file, n, &Q, &A2, &B2, &m2, &b2);
            memcpy(&R, &Q, sizeof Q);
            bad += rc <= 0 || npiq_pattern_sanitize(&R) != 0 || memcmp(&R, &Q, sizeof Q) != 0 || m2 > 100u ||
                   b2 < NPIQ_BPM100_MIN || b2 > NPIQ_BPM100_MAX || npiq_scene_sanitize(&A2) != 0 ||
                   npiq_scene_sanitize(&B2) != 0;
        }
        T_CHECK(bad == 0, "random section bytes: made safe and counted (%u bad of 300)", bad);
    }
}

/* AC-2b: no hidden padding, the layout word pinned, the v1 file frozen, equal fields -> equal bytes */
static uint32_t pl_val[] = {
#define X(e, v) v,
    NPIQ_PROJECT_LAYOUT_LIST(X)
#undef X
};

static void test_layout(void)
{
    uint32_t w = npiq_project_layout();
    printf("  layout word 0x%08X (%u values)\n", (unsigned)w, (unsigned)(sizeof pl_val / sizeof pl_val[0]));
    T_CHECK(w == LAYOUT_V1, "the layout word is major 1's: 0x%08X (a change needs a new major)", (unsigned)w);
    {   /* each struct's listed members fill it: no padding a stale byte could hide in. The list runs
         * sizeof(T), then per member: offsetof, sizeof. Members in order and contiguous, the last reaching sizeof(T). */
        uint32_t i = 0, n = sizeof pl_val / sizeof pl_val[0], structs = 0, bad = 0;
        static const uint32_t members[] = { 8, 3, 7, 12, 5, 12, 9, 9, 10, 4, 5, 18, 4, 6, 7, 3, 8, 6, 12, 9 };
        uint32_t s;
        for (s = 0; s < sizeof members / sizeof members[0] && i < n; s++) {
            uint32_t size = pl_val[i++], at = 0, k;
            for (k = 0; k < members[s]; k++) {
                uint32_t off = pl_val[i++], sz = pl_val[i++];
                bad += off != at;
                at = off + sz;
            }
            bad += at != size;
            structs++;
        }
        T_CHECK(bad == 0 && i == n && structs == 20u, "20 structs, no hidden padding (%u gaps)", bad);
    }
}

static int read_file(const char *path, uint8_t *to, uint32_t max)
{
    FILE *f = fopen(path, "rb");
    int n;
    if (!f)
        return -1;
    n = (int)fread(to, 1, max, f);
    fclose(f);
    return n;
}

/* the v1 file: the demo beat, SCENE B from the scene demo, morph 25, its tempo. Written once
 * (GOLDEN_UPDATE=1 REASON=... make test); every later build must decode it to the same state, byte for byte */
static void test_frozen(void)
{
    const char *path = "tests/golden/project_v1.bin";
    uint32_t bpm = npiq_pattern_demo_beat(&P), m2 = 0, b2 = 0, crc;
    npiq_pattern sp;
    int n, rc;
    (void)npiq_pattern_scene_demo(&sp, &A, &B);
    npiq_scene_take(&A, &P);
    n = enc(&P, &A, &B, 25u, bpm, buf2, &crc);
    if (getenv("GOLDEN_UPDATE") && getenv("REASON")) {
        FILE *f = fopen(path, "wb");
        T_CHECK(f && fwrite(buf2, 1, (size_t)n, f) == (size_t)n, "written %s", path);
        if (f)
            fclose(f);
        printf("  wrote %s (%d bytes, CRC %08X): %s\n", path, n, (unsigned)crc, getenv("REASON"));
    }
    n = read_file(path, file, sizeof file);
    T_CHECK(n > 0, "%s present", path);
    if (n <= 0)
        return;
    rc = dec(file, (uint32_t)n, &Q, &A2, &B2, &m2, &b2);
    T_CHECK(rc == 0 && memcmp(&P, &Q, sizeof P) == 0 && memcmp(&A, &A2, sizeof A) == 0 &&
                memcmp(&B, &B2, sizeof B) == 0 && m2 == 25u && b2 == bpm,
            "the frozen v1 file decodes to the same state (rc %d)", rc);
    T_CHECK(npiq_project_crc(0, file, (uint32_t)n) == crc && memcmp(file, buf2, (size_t)n) == 0,
            "this build encodes the same state to the same bytes");
}

static void test_equal_bytes(void)
{
    uint32_t bpm = npiq_pattern_demo_beat(&P), i;
    int n1, n2;
    npiq_pattern_copy(&Q, &P);
    /* P: locks set and cleared in another order; then a step toggled on and off; Q: none of it */
    (void)npiq_pattern_lock_set(&P, 1u, 3u, NPIQ_LOCK_TIME, 55);
    (void)npiq_pattern_lock_set(&P, 1u, 4u, NPIQ_LOCK_VEL, 99);
    (void)npiq_pattern_lock_set(&P, 1u, 5u, NPIQ_LOCK_TIME, -7);
    npiq_pattern_lock_clear(&P, 1u, 3u, NPIQ_LOCK_TIME);
    npiq_pattern_lock_clear(&P, 1u, 5u, NPIQ_LOCK_TIME);
    npiq_pattern_lock_clear(&P, 1u, 4u, NPIQ_LOCK_VEL);
    for (i = 0; i < NPIQ_TRACKS; i++) {
        npiq_track_signal s = P.signal[i];
        s.mute = 1;
        (void)npiq_pattern_signal_set(&P, i, &s);
        s.mute = 0;
        (void)npiq_pattern_signal_set(&P, i, &s);
    }
    npiq_scene_take(&A, &P);
    npiq_scene_take(&B, &P);
    n1 = enc(&P, &A, &B, 0u, bpm, file, 0);
    npiq_scene_take(&A2, &Q);
    npiq_scene_take(&B2, &Q);
    n2 = enc(&Q, &A2, &B2, 0u, bpm, buf2, 0);
    T_CHECK(n1 == n2 && memcmp(file, buf2, (size_t)n1) == 0,
            "equal fields reached by different edits encode to the same bytes");
}

static void test_crc(void)
{
    static const uint8_t v[] = "123456789";
    T_CHECK(npiq_project_crc(0, v, 9u) == 0xCBF43926u, "zlib crc32 check value");
    T_CHECK(npiq_project_crc(npiq_project_crc(0, v, 4u), v + 4, 5u) == 0xCBF43926u, "chained");
    T_CHECK(npiq_project_crc(0, v, 0u) == 0u, "empty");
}

static int put_fail(void *ctx, uint32_t off, const void *src, uint32_t n)
{
    (void)ctx, (void)src, (void)n;
    return off > 100u ? -1 : 0;
}

static void test_put_fail(void)
{
    npiq_project in;
    uint32_t crc = 0xDEADu;
    (void)npiq_pattern_demo_beat(&P);
    in.pat = &P, in.a = &A, in.b = &B, in.morph = 0, in.bpm100 = 12000u;
    T_CHECK(npiq_project_encode(&in, put_fail, 0, &crc) == NPIQ_PE_WRITE && crc == 0xDEADu,
            "a failed put stops the encode, the CRC not given");
}

int main(void)
{
    T_RUN(test_crc);
    T_RUN(test_layout);
    T_RUN(test_round_trip);
    T_RUN(test_refusals);
    T_RUN(test_sections);
    T_RUN(test_equal_bytes);
    T_RUN(test_put_fail);
    T_RUN(test_frozen);
    printf("  project %u bytes (room 0x3000 - 32 = %u)\n", (unsigned)NPIQ_PROJECT_BYTES, 0x3000u - 32u);
    return T_EXIT();
}
