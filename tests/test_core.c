/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host tests for core/ (plan 02-01: AC-2, AC-3, AC-5).
 *
 *   test_core GOLDEN_SHA256_FILE     run everything, the golden hash included
 *   test_core --print-hash           print the sha256 of the 10 s fixture WAV and exit */
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/budget.h"
#include "../core/mix/out.h"
#include "../core/util/fixed.h"
#include "../host/wav.h"

#define FIXTURE_SEED    NPIQ_RNG_DEFAULT_SEED
#define FIXTURE_SECONDS 10u
#define FIXTURE_FRAMES  (FIXTURE_SECONDS * NPIQ_FS_NOMINAL)

/* ---- sha256 (FIPS 180-4), written for this test ---- */

typedef struct {
    uint32_t h[8];
    uint64_t len;
    uint8_t buf[64];
    size_t fill;
} sha256_ctx;

static const uint32_t K256[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha256_block(sha256_ctx *c, const uint8_t *p)
{
    uint32_t w[64], a, b, cc, d, e, f, g, h;
    int i;
    for (i = 0; i < 16; i++)
        w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3];
    e = c->h[4]; f = c->h[5]; g = c->h[6]; h = c->h[7];
    for (i = 0; i < 64; i++) {
        uint32_t t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K256[i] + w[i];
        uint32_t t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & cc) ^ (b & cc));
        h = g; g = f; f = e; e = d + t1;
        d = cc; cc = b; b = a; a = t1 + t2;
    }
    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d;
    c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}

static void sha256_init(sha256_ctx *c)
{
    static const uint32_t iv[8] = { 0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                                    0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u };
    memcpy(c->h, iv, sizeof iv);
    c->len = 0;
    c->fill = 0;
}

static void sha256_update(sha256_ctx *c, const uint8_t *p, size_t n)
{
    c->len += n;
    while (n > 0) {
        size_t k = 64 - c->fill;
        if (k > n)
            k = n;
        memcpy(c->buf + c->fill, p, k);
        c->fill += k;
        p += k;
        n -= k;
        if (c->fill == 64) {
            sha256_block(c, c->buf);
            c->fill = 0;
        }
    }
}

static void sha256_hex(sha256_ctx *c, char out[65])
{
    uint64_t bits = c->len * 8u;
    uint8_t pad = 0x80, z = 0, l[8];
    int i;
    sha256_update(c, &pad, 1);
    while (c->fill != 56)
        sha256_update(c, &z, 1);
    for (i = 0; i < 8; i++)
        l[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha256_update(c, l, 8);
    for (i = 0; i < 8; i++)
        sprintf(out + 8 * i, "%08x", c->h[i]);
    out[64] = '\0';
}

static void sha256_str(const char *s, char out[65])
{
    sha256_ctx c;
    sha256_init(&c);
    sha256_update(&c, (const uint8_t *)s, strlen(s));
    sha256_hex(&c, out);
}

/* ---- helpers ---- */

static npiq_engine eng;

/* Render `frames` frames into `out` (2 * frames int32) with call sizes from `sizes` (cycled), or from a
 * generator if sizes == NULL. Records the frame index of every call boundary in `bounds` (if not NULL). */
static void render_split(int32_t *out, uint32_t frames, uint32_t seed, uint32_t master,
                         const uint32_t *sizes, size_t nsizes, uint8_t *bounds)
{
    uint32_t done = 0u;
    size_t k = 0;
    npiq_rng g;
    npiq_rng_seed(&g, seed ^ 0x9E3779B9u);   /* same as host/render.c --random-blocks */
    npiq_init(&eng, seed);
    while (done < frames) {
        uint32_t n = sizes ? sizes[k++ % nsizes] : 1u + npiq_rng_next(&g) % 512u;
        if (n > frames - done)
            n = frames - done;
        if (bounds)
            bounds[done] = 1;
        npiq_render(&eng, out + 2u * done, n, master);
        done += n;
    }
}

static void wav_hash(const int32_t *lr, uint32_t frames, char out[65])
{
    static uint8_t bytes[2u * 1024u * 3u];
    uint8_t h[WAV_HEADER_BYTES];
    sha256_ctx c;
    uint32_t i;
    sha256_init(&c);
    wav_header(h, frames, NPIQ_FS_NOMINAL);
    sha256_update(&c, h, sizeof h);
    for (i = 0; i < frames; i += 1024u) {
        uint32_t n = frames - i < 1024u ? frames - i : 1024u;
        wav_pack24(bytes, lr + 2u * i, 2u * n);
        sha256_update(&c, bytes, 6u * n);
    }
    sha256_hex(&c, out);
}

static int32_t *ref256;   /* the fixture rendered in blocks of 256: the reference for AC-3 */

/* Frame indices where a click starts in the fixture (found by ticking a probe directly). */
static uint8_t *event_at;

static void find_events(void)
{
    npiq_probe p;
    uint32_t i;
    float l, r;
    npiq_probe_init(&p, FIXTURE_SEED);
    for (i = 0; i < FIXTURE_FRAMES; i++) {
        event_at[i] = (uint8_t)(p.samples_to_next == 1u);
        npiq_probe_tick(&p, &l, &r);
    }
}

/* compile-time budget checks (C99: a negative array size fails the build) */
typedef char budget_cpu_fits[(NPIQ_CYC_ALLOCATED <= NPIQ_CYC_CEILING) ? 1 : -1];
typedef char budget_ram_fits[(NPIQ_RAM_USED <= NPIQ_RAM_PACKED_TOTAL) ? 1 : -1];
typedef char budget_engine_fits[(sizeof(npiq_engine) <= NPIQ_RAM_ENGINE_MAX + T_ENGINE_HOST_SLACK) ? 1 : -1];

/* ---- tests ---- */

static void test_environment(void)
{
    char h[65];
    T_CHECK(FLT_EVAL_METHOD == 0, "FLT_EVAL_METHOD is %d: float maths would be done wider than float", (int)FLT_EVAL_METHOD);
    sha256_str("", h);
    T_CHECK(strcmp(h, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0, "sha256(\"\") = %s", h);
    sha256_str("abc", h);
    T_CHECK(strcmp(h, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0, "sha256(\"abc\") = %s", h);
    sha256_str("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", h);
    T_CHECK(strcmp(h, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") == 0, "sha256(448 bits) = %s", h);
}

static void test_budget(void)
{
    T_CHECK(NPIQ_CYCLES_PER_FRAME == 8160u, "cycles per frame %u", NPIQ_CYCLES_PER_FRAME);
    T_CHECK(NPIQ_CYC_CEILING == 4896u, "ceiling %u", NPIQ_CYC_CEILING);
    T_CHECK(NPIQ_CYC_ALLOCATED <= NPIQ_CYC_CEILING, "allocated %u > ceiling", NPIQ_CYC_ALLOCATED);
    /* >= 8.2 %: 10 % until 03-05, when Carlos moved 63 cycles of it to the KIT for live notes, and 20 more to the
     * sequencer in 03-06 (both 2026-12-13); 8.3 % until 07-04, 2 more to the sequencer (Carlos, 2026-12-27) */
    T_CHECK(NPIQ_CYC_RESERVE * 1000u >= NPIQ_CYC_CEILING * 82u, "reserve %u under 8.2 %%", NPIQ_CYC_RESERVE);
    T_CHECK(NPIQ_RAM_USED <= NPIQ_RAM_PACKED_TOTAL, "RAM used %u", NPIQ_RAM_USED);
    T_CHECK(NPIQ_RAM_CANVAS <= 24576u, "canvas over 24 KiB");
    T_CHECK(NPIQ_RAM_TAPE <= 262144u, "TAPE over 256 KiB");
    T_CHECK(sizeof(npiq_engine) <= NPIQ_RAM_ENGINE_MAX + T_ENGINE_HOST_SLACK, "engine %u B over budget", (unsigned)sizeof(npiq_engine));
}

static void test_rng(void)
{
    npiq_rng r;
    uint32_t a, b, c;
    npiq_rng_seed(&r, 1u);
    a = npiq_rng_next(&r); b = npiq_rng_next(&r); c = npiq_rng_next(&r);
    T_CHECK(a == 0x00042021u && b == 0x04080601u && c == 0x9dcca8c5u, "xorshift32(1): %08x %08x %08x", a, b, c);
    npiq_rng_seed(&r, 0u);
    T_CHECK(r.s == NPIQ_RNG_DEFAULT_SEED, "seed 0 -> %08x", r.s);
    T_CHECK(npiq_rng_next(&r) == 0x0891631eu, "first value for seed 0");
}

static void test_mul64(void)
{
    T_CHECK(npiq_mul_u32_u32(0xFFFFFFFFu, 0xFFFFFFFFu) == 0xFFFFFFFE00000001ull, "max x max");
    T_CHECK(npiq_mul_u32_u32(220u, 0u) == 0u, "x 0");
    T_CHECK(NPIQ_PHASE_INC_CONST(220u) == 21417570u, "phase inc 220 Hz = %u", NPIQ_PHASE_INC_CONST(220u));
}

static void test_output_stage(void)
{
    volatile float zero = 0.0f;
    float inf = 1.0f / zero, nan = zero / zero;
    float g1 = npiq_out_gain(4096u);

    T_CHECK(npiq_out_gain(0u) == 0.0f, "master 0");
    T_CHECK(g1 == 1.0f, "master 4096 is unity");
    T_CHECK(npiq_out_gain(4097u) == 1.0f && npiq_out_gain(0xFFFFFFFFu) == 1.0f, "master > 4096 counts as 4096");
    T_CHECK(npiq_out_gain(2048u) == 0.5f, "master 2048 is half");

    T_CHECK(npiq_out_sample(0.0f, g1) == 0, "0");
    T_CHECK(npiq_out_sample(1.0f, g1) == NPIQ_OUT_MAX, "+1.0 -> full scale");
    T_CHECK(npiq_out_sample(-1.0f, g1) == -NPIQ_OUT_MAX, "-1.0 -> -full scale");
    T_CHECK(npiq_out_sample(0.5f, g1) == 4194304, "0.5 -> %d (half away from zero)", (int)npiq_out_sample(0.5f, g1));
    T_CHECK(npiq_out_sample(-0.5f, g1) == -4194304, "-0.5");
    T_CHECK(npiq_out_sample(2.0f, g1) == NPIQ_OUT_MAX, "+2.0 clamps");
    T_CHECK(npiq_out_sample(-2.0f, g1) == -NPIQ_OUT_MAX, "-2.0 clamps");
    T_CHECK(npiq_out_sample(1.0e30f, g1) == NPIQ_OUT_MAX, "+1e30 clamps");
    T_CHECK(npiq_out_sample(-1.0e30f, g1) == -NPIQ_OUT_MAX, "-1e30 clamps");
    T_CHECK(npiq_out_sample(FLT_MAX, g1) == NPIQ_OUT_MAX, "FLT_MAX clamps");
    T_CHECK(npiq_out_sample(inf, g1) == NPIQ_OUT_MAX, "+Inf -> full scale");
    T_CHECK(npiq_out_sample(-inf, g1) == -NPIQ_OUT_MAX, "-Inf -> -full scale");
    T_CHECK(npiq_out_sample(nan, g1) == 0, "NaN -> 0");
    T_CHECK(npiq_out_sample(inf, 0.0f) == 0, "Inf x master 0 -> 0");
    T_CHECK(npiq_out_sample(1.0f, 0.0f) == 0, "master 0 silences");
}

static void test_render_range_and_master(void)
{
    uint32_t frames = 4u * NPIQ_FS_NOMINAL, i;
    int32_t *a = malloc(2u * frames * sizeof *a), *b = malloc(2u * frames * sizeof *b);
    static const uint32_t s256[] = { 256u };
    int32_t peak = 0;

    T_CHECK(a && b, "malloc");
    if (!a || !b) { free(a); free(b); return; }

    render_split(a, frames, FIXTURE_SEED, 0u, s256, 1, NULL);
    for (i = 0; i < 2u * frames && a[i] == 0; i++) {}
    T_CHECK(i == 2u * frames, "master 0 renders silence (first non-zero at %u)", i);

    render_split(a, frames, FIXTURE_SEED, 4096u, s256, 1, NULL);
    render_split(b, frames, FIXTURE_SEED, 50000u, s256, 1, NULL);
    T_CHECK(memcmp(a, b, 2u * frames * sizeof *a) == 0, "master 50000 renders like 4096");
    for (i = 0; i < 2u * frames; i++) {
        int32_t v = a[i] < 0 ? -a[i] : a[i];
        if (v > peak) peak = v;
    }
    T_CHECK(peak <= NPIQ_OUT_MAX, "peak %d within 24 bits", (int)peak);
    T_CHECK(peak > NPIQ_OUT_MAX / 8, "peak %d: the fixture is audible", (int)peak);
    free(a);
    free(b);
}

static void test_n_zero(void)
{
    int32_t a[64], b[64];
    int i;
    npiq_engine e1, e2;
    for (i = 0; i < 64; i++) a[i] = b[i] = 0x5A5A5A;
    memset(&e1, 0, sizeof e1);             /* npiq_init sets the probe mode's fields only: compare like with like */
    memset(&e2, 0, sizeof e2);
    npiq_init(&e1, 7u);
    npiq_init(&e2, 7u);
    npiq_render(&e1, a, 0u, 4096u);
    for (i = 0; i < 64 && a[i] == 0x5A5A5A; i++) {}
    T_CHECK(i == 64, "n = 0 wrote into the buffer");
    T_CHECK(memcmp(&e1, &e2, sizeof e1) == 0, "n = 0 changed the engine state");
    npiq_render(&e1, a, 32u, 4096u);
    npiq_render(&e2, b, 32u, 4096u);
    T_CHECK(memcmp(a, b, sizeof a) == 0, "n = 0 changed what follows");
}

static void test_denormal_floor(void)
{
    npiq_probe p;
    uint32_t i, bad = 0u, clicks = 0u;
    float l, r;
    npiq_probe_init(&p, FIXTURE_SEED);
    for (i = 0; i < FIXTURE_FRAMES; i++) {
        npiq_probe_tick(&p, &l, &r);
        if (p.env != 0.0f && p.env < 1.0e-6f) bad++;
        if (fpclassify(l) == FP_SUBNORMAL || fpclassify(r) == FP_SUBNORMAL) bad++;
        if (!isfinite(l) || !isfinite(r)) bad++;
        clicks += event_at[i];
    }
    T_CHECK(bad == 0u, "%u samples subnormal, non-finite or below the envelope floor", bad);
    T_CHECK(clicks >= 60u && clicks <= 90u, "%u clicks in 10 s (expected ~76)", clicks);
}

static const char *golden_path;

static void test_determinism_and_golden(void)
{
    int32_t *b = malloc(2u * FIXTURE_FRAMES * sizeof *b);
    static const uint32_t s256[] = { 256u };
    char h1[65], h2[65], want[65] = { 0 };
    FILE *f;

    T_CHECK(b != NULL, "malloc");
    if (!b) return;
    render_split(b, FIXTURE_FRAMES, FIXTURE_SEED, 4096u, s256, 1, NULL);
    T_CHECK(memcmp(ref256, b, 2u * FIXTURE_FRAMES * sizeof *b) == 0, "two renders with the same seed differ");
    wav_hash(ref256, FIXTURE_FRAMES, h1);

    render_split(b, FIXTURE_FRAMES, FIXTURE_SEED + 1u, 4096u, s256, 1, NULL);
    wav_hash(b, FIXTURE_FRAMES, h2);
    T_CHECK(strcmp(h1, h2) != 0, "a different seed gave the same WAV");
    free(b);

    f = fopen(golden_path, "r");
    T_CHECK(f != NULL, "cannot open %s (run make golden once)", golden_path);
    if (f) {
        T_CHECK(fscanf(f, "%64s", want) == 1, "cannot read a hash from %s", golden_path);
        fclose(f);
        T_CHECK(strcmp(h1, want) == 0, "fixture sha256 %s, golden %s", h1, want);
    }
    printf("fixture sha256 %s\n", h1);
}

static void test_block_independence(void)
{
    static const uint32_t fixed[] = { 1u, 7u, 64u, 128u, 256u, 1000u };
    static const uint32_t mixed[] = { 1u, 300u, 7u, 512u, 3u, 256u, 129u };
    int32_t *b = malloc(2u * FIXTURE_FRAMES * sizeof *b);
    uint8_t *bounds = malloc(FIXTURE_FRAMES);
    size_t k;
    uint32_t i, mid;

    T_CHECK(b && bounds, "malloc");
    if (!b || !bounds) { free(b); free(bounds); return; }

    for (k = 0; k <= sizeof fixed / sizeof fixed[0] + 1u; k++) {
        const char *name;
        char nb[32];
        memset(bounds, 0, FIXTURE_FRAMES);
        if (k < sizeof fixed / sizeof fixed[0]) {
            render_split(b, FIXTURE_FRAMES, FIXTURE_SEED, 4096u, &fixed[k], 1, bounds);
            sprintf(nb, "block %u", fixed[k]);
            name = nb;
        } else if (k == sizeof fixed / sizeof fixed[0]) {
            render_split(b, FIXTURE_FRAMES, FIXTURE_SEED, 4096u, mixed, sizeof mixed / sizeof mixed[0], bounds);
            name = "mixed sizes";
        } else {
            render_split(b, FIXTURE_FRAMES, FIXTURE_SEED, 4096u, NULL, 0, bounds);
            name = "random sizes 1..512";
        }
        T_CHECK(memcmp(ref256, b, 2u * FIXTURE_FRAMES * sizeof *b) == 0, "%s differs from block 256", name);
        /* an event that starts inside a block, not on a call boundary (none possible with block 1) */
        for (mid = 0u, i = 0; i < FIXTURE_FRAMES; i++)
            if (event_at[i] && !bounds[i]) mid++;
        if (!(k < sizeof fixed / sizeof fixed[0] && fixed[k] == 1u))
            T_CHECK(mid > 0u, "%s: no event starts mid-block", name);
    }
    free(b);
    free(bounds);
}

int main(int argc, char **argv)
{
    static const uint32_t s256[] = { 256u };

    ref256 = malloc(2u * FIXTURE_FRAMES * sizeof *ref256);
    event_at = malloc(FIXTURE_FRAMES);
    if (!ref256 || !event_at) {
        fprintf(stderr, "out of memory\n");
        return 2;
    }
    render_split(ref256, FIXTURE_FRAMES, FIXTURE_SEED, 4096u, s256, 1, NULL);
    find_events();

    if (argc == 2 && strcmp(argv[1], "--print-hash") == 0) {
        char h[65];
        wav_hash(ref256, FIXTURE_FRAMES, h);
        printf("%s\n", h);
        return 0;
    }
    if (argc != 2) {
        fprintf(stderr, "usage: test_core GOLDEN_SHA256_FILE | --print-hash\n");
        return 2;
    }

    printf("sizeof(npiq_engine) = %u\n", (unsigned)sizeof(npiq_engine));
    T_RUN(test_environment);
    T_RUN(test_budget);
    T_RUN(test_rng);
    T_RUN(test_mul64);
    T_RUN(test_output_stage);
    T_RUN(test_render_range_and_master);
    T_RUN(test_n_zero);
    T_RUN(test_denormal_floor);
    T_RUN(test_block_independence);
    golden_path = argv[1];
    T_RUN(test_determinism_and_golden);
    free(ref256);
    free(event_at);
    return T_EXIT();
}
