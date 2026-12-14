/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host tests for core/clock and core/seq (plan 03-01): the exact clock, DRAG (AC-04), JITTER (AC-05),
 * polymeter (AC-07), probability, conditions, param-locks, block independence, tempo changes, counter wrap;
 * RICOCHET (AC-06, plan 03-02): exact gaps, inverted, rest, decay, rise, one ball per voice, safe settings. */
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/clock/clock.h"
#include "../core/seq/seq.h"
#include "../core/util/hash.h"
#include "../host/seq_scenarios.h"

#define MAXEV 200000u

typedef struct { uint32_t at; npiq_event e; } rec;

static npiq_seq S;
static npiq_pattern P;   /* the pattern S plays */
static rec R0[MAXEV], R1[MAXEV];
static npiq_event EV[512];

/* the exact sample of tick T at a tempo: the first sample at or after T x DEN / inc (64-bit oracle) */
static void seq_init(uint32_t bpm100)
{
    npiq_pattern_init(&P);
    npiq_seq_init(&S, &P, bpm100);
}

static uint32_t tick_sample(uint64_t T, uint32_t bpm100)
{
    uint64_t inc = (uint64_t)bpm100 * NPIQ_CLOCK_K;
    return (uint32_t)((T * NPIQ_CLOCK_DEN + inc - 1u) / inc);
}

static uint32_t rng_state = 1;
static uint32_t rnd(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state >> 8;
}

/* block 0 = random sizes 1..1000 */
static uint32_t run(npiq_seq *s, uint32_t frames, uint32_t block, rec *out)
{
    uint32_t done = 0, n_out = 0;
    rng_state = 7;
    while (done < frames) {
        uint32_t n = block ? block : 1u + rnd() % 1000u, k, ne;
        if (n > frames - done)
            n = frames - done;
        ne = npiq_seq_block(s, n, EV, 512);
        for (k = 0; k < ne && n_out < MAXEV; k++) {
            out[n_out].at = done + EV[k].offset;
            out[n_out].e = EV[k];
            n_out++;
        }
        done += n;
    }
    return n_out;
}

static int same_events(const rec *a, const rec *b, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (a[i].at != b[i].at || a[i].e.track != b[i].e.track || a[i].e.inst != b[i].e.inst
            || a[i].e.step != b[i].e.step || a[i].e.vel != b[i].e.vel || a[i].e.dev != b[i].e.dev
            || a[i].e.bounce != b[i].e.bounce || a[i].e.cents != b[i].e.cents)
            return 0;
    return 1;
}

/* ---- AC-1: the clock -------------------------------------------------------------------------------------- */

static void test_clock_exact(void)
{
    static const uint32_t bpms[] = { 2000, 2001, 6000, 9000, 12000, 12345, 13333, 17437, 24000, 29999, 30000 };
    uint32_t b, i, bad = 0, total = 0;
    for (b = 0; b < sizeof bpms / sizeof bpms[0]; b++) {
        npiq_clock c;
        uint32_t s, T = 0;
        npiq_clock_init(&c, bpms[b], 0);
        for (s = 0; s < 1000000u; s++) {
            uint32_t k = npiq_clock_advance(&c, 1);
            for (i = 0; i < k; i++, T++)
                if (tick_sample(T, bpms[b]) != s)
                    bad++;
        }
        /* ticks in [0, N): T with ceil(T DEN / inc) <= N - 1 */
        if ((uint64_t)T != ((uint64_t)999999u * bpms[b] * NPIQ_CLOCK_K) / NPIQ_CLOCK_DEN + 1u)
            bad++;
        total += T;
    }
    T_CHECK(bad == 0, "%u ticks off their exact sample", bad);
    T_CHECK(total > 0, "no ticks");
}

static void test_clock_blocks(void)
{
    static const uint32_t blocks[] = { 1, 7, 64, 256, 1000, 4096, 0 };
    static uint32_t ref[300000], got[300000];
    uint32_t nref = 0, b;
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        npiq_clock c;
        uint32_t done = 0, n_got = 0, bad = 0, i;
        npiq_clock_init(&c, 17437, 0);
        rng_state = 3;
        while (done < 2000000u) {
            uint32_t n = blocks[b] ? blocks[b] : 1u + rnd() % 4096u, k, j;
            if (n > 2000000u - done)
                n = 2000000u - done;
            for (j = 0; npiq_clock_samples_to(&c, j) < n; j++)
                got[n_got++] = done + npiq_clock_samples_to(&c, j);
            k = npiq_clock_advance(&c, n);
            if (k != j)
                bad++;
            done += n;
        }
        if (b == 0) {
            memcpy(ref, got, n_got * sizeof got[0]);
            nref = n_got;
        }
        for (i = 0; i < n_got && i < nref; i++)
            if (got[i] != ref[i])
                bad++;
        T_CHECK(bad == 0 && n_got == nref, "block %u: %u differences, %u vs %u ticks", blocks[b], bad, n_got, nref);
    }
}

static void test_clock_tempo_change(void)
{
    npiq_clock c;
    uint32_t before, after, bad = 0, i;
    static const uint32_t seq[] = { 12000, 30000, 2000, 30000, 7777, 12001 };
    npiq_clock_init(&c, 12000, 0);
    npiq_clock_advance(&c, 1234);
    for (i = 0; i < sizeof seq / sizeof seq[0]; i++) {
        uint32_t old = c.inc;
        before = npiq_clock_samples_to(&c, 0);
        npiq_clock_set_bpm(&c, seq[i]);
        after = npiq_clock_samples_to(&c, 0);
        /* the time left to the next tick scales by old / new tempo, to within a sample */
        {
            uint64_t want = (uint64_t)before * old / c.inc;
            if (after + 1u < want || after > want + 1u + old / c.inc)
                bad++;
        }
        if (c.u < 1u || c.u > NPIQ_CLOCK_DEN)
            bad++;
        npiq_clock_advance(&c, 1 + i * 333u);
    }
    T_CHECK(bad == 0, "%u tempo changes misplaced the next tick", bad);
}

/* ---- AC-2: DRAG (AC-04) ------------------------------------------------------------------------------------ */

static void test_drag(void)
{
    uint32_t n, i, kicks = 0, snares = 0, bad = 0;
    int32_t want = npiq_seq_ms10_to_samples(SCEN_DRAG_SNARE_MS10);
    T_CHECK(seq_scenario(&S, &P, "drag") == 0, "scenario");
    n = run(&S, 44118u * 8u, 256, R0);
    for (i = 0; i < n; i++) {
        const npiq_event *e = &R0[i].e;
        /* the step number since the start: the event's step plus 16 per loop (4 kicks or 2 snares a loop) */
        uint32_t k = e->step + 16u * (e->inst == 0 ? kicks / 4u : snares / 2u);
        uint32_t grid = tick_sample((uint64_t)k * 96u, SCEN_DRAG_BPM100);
        if (e->inst == 0) {
            kicks++;
            if (R0[i].at != grid || e->dev != 0)
                bad++;
        } else {
            snares++;
            if ((int32_t)(R0[i].at - grid) < want - 1 || (int32_t)(R0[i].at - grid) > want + 1)
                bad++;
        }
    }
    T_CHECK(want == 882, "20 ms = %d samples, want 882 (20 x 44.1176)", want);
    T_CHECK(kicks == 17 && snares == 8, "%u kicks, %u snares (8 s = 64 steps, and step 64 on the last sample)", kicks, snares);
    T_CHECK(bad == 0, "%u events off (kick on the grid, snare +882 +-1)", bad);
    T_CHECK(S.dropped == 0 && S.late == 0, "dropped %u late %u", S.dropped, S.late);
}

static void test_drag_negative_and_clamp(void)
{
    uint32_t n, i, bad = 0, early = 0;
    int32_t half;
    seq_init(12000);
    for (i = 1; i < 16; i++)
        P.trk[1].step[i].on = 1;                   /* step 0 off: nothing can fall before the start */
    P.trk[1].drag10 = -300;                        /* 30 ms early: lookahead */
    n = run(&S, 44118u * 4u, 64, R0);
    for (i = 0; i < n; i++) {
        uint32_t k = R0[i].e.step + 16u * (i / 15u);
        uint32_t grid = tick_sample((uint64_t)k * 96u, 12000);
        if ((int32_t)(R0[i].at - grid) != npiq_seq_ms10_to_samples(-300))
            bad++;
        if (R0[i].at < grid)
            early++;
    }
    T_CHECK(n == 15u * 2u && bad == 0 && early == n, "n %u, %u off, %u early", n, bad, early);
    T_CHECK(S.late == 0 && S.dropped == 0, "late %u dropped %u", S.late, S.dropped);

    /* DRAG beyond half a step is held at half a step (1/16 at 120 BPM: 48 ticks = 2757.35 -> 2757 samples) */
    seq_init(12000);
    for (i = 1; i < 16; i++)
        P.trk[2].step[i].on = 1;
    P.trk[2].drag10 = -20000;
    half = (int32_t)((48u * NPIQ_CLOCK_DEN + (S.clock.inc >> 1)) / S.clock.inc);
    n = run(&S, 44118u * 2u, 256, R0);
    for (i = 0, bad = 0; i < n; i++)
        if (R0[i].e.dev != -half)
            bad++;
    T_CHECK(n > 0 && bad == 0, "clamp: %u of %u not at -%d", bad, n, half);

    /* a negative DRAG on step 0 at the start: placed at sample 0, counted late */
    seq_init(12000);
    P.trk[1].step[0].on = 1;
    P.trk[1].drag10 = -100;
    n = run(&S, 1000, 1000, R0);
    T_CHECK(n == 1 && R0[0].at == 0 && S.late == 1, "start: n %u at %u late %u", n, n ? R0[0].at : 0, S.late);
}

/* KIT instruments on one step, each with its own DRAG, come out in time order */
static void test_kit_instruments(void)
{
    uint32_t n, i, bad = 0;
    seq_init(9000);
    P.trk[0].step[0].on = 1;
    P.trk[0].step[0].kit = 0xFF;
    for (i = 0; i < 8; i++)
        P.kit_drag10[i] = (int16_t)(70 - 20 * (int32_t)i);    /* +7 ms .. -7 ms */
    S.run[0].next_grid = 0;
    n = run(&S, 44118u, 256, R0);
    for (i = 1; i < n; i++)
        if (R0[i].at < R0[i - 1].at)
            bad++;
    T_CHECK(n == 8 && bad == 0, "n %u, %u out of order", n, bad);
    T_CHECK(R0[0].e.inst == 7 || S.late > 0, "first event inst %u", R0[0].e.inst);
}

/* ---- AC-3: JITTER (AC-05) ---------------------------------------------------------------------------------- */

static void jitter_setup(uint32_t jitter, uint32_t live)
{
    uint32_t i;
    seq_init(12000);
    for (i = 0; i < 16; i++)
        P.trk[3].step[i].on = 1;
    P.trk[3].jitter = (uint8_t)jitter;
    P.trk[3].live = (uint8_t)live;
}

static void test_jitter(void)
{
    uint32_t n, i, same = 0, out_of_range = 0, nonzero = 0;
    int32_t half = (int32_t)((48u * NPIQ_CLOCK_DEN + ((12000u * NPIQ_CLOCK_K) >> 1)) / (12000u * NPIQ_CLOCK_K));
    int32_t amp = 60 * half / 100;

    jitter_setup(60, 0);
    n = run(&S, 44118u * 6u, 128, R0);             /* 3 loops of 16 steps (2 s each) */
    T_CHECK(n >= 47, "n %u", n);
    for (i = 16; i < 32; i++)
        if (R0[i].e.dev == R0[i - 16].e.dev && R0[i].e.step == R0[i - 16].e.step)
            same++;
    for (i = 0; i < n; i++) {
        if (R0[i].e.dev < -amp || R0[i].e.dev > amp)
            out_of_range++;
        if (R0[i].e.dev)
            nonzero++;
    }
    T_CHECK(same == 16, "fixed seed: loop 2 equals loop 1 on %u of 16 steps", same);
    T_CHECK(out_of_range == 0 && nonzero > 30, "range +-%d: %u out, %u non-zero", amp, out_of_range, nonzero);

    jitter_setup(60, 1);
    n = run(&S, 44118u * 6u, 128, R0);
    for (i = 16, same = 0; i < 32; i++)
        if (R0[i].e.dev == R0[i - 16].e.dev)
            same++;
    T_CHECK(same < 4, "live seed: loop 2 equals loop 1 on %u of 16 steps", same);

    jitter_setup(0, 1);
    n = run(&S, 44118u * 4u, 128, R0);
    for (i = 0, nonzero = 0; i < n; i++)
        if (R0[i].e.dev)
            nonzero++;
    T_CHECK(nonzero == 0, "JITTER 0: %u offsets", nonzero);

    /* uniform over its range: four quarter bins over 4 000 live offsets */
    {
        uint32_t bins[4] = { 0, 0, 0, 0 };
        int64_t sum = 0;
        int32_t q;
        jitter_setup(100, 1);
        P.trk[3].div = NPIQ_DIV_32;
        npiq_seq_set_bpm(&S, 30000);
        q = (int32_t)((24u * NPIQ_CLOCK_DEN + 255000u) / 510000u) / 2;   /* a quarter of the range */
        n = run(&S, 44118u * 110u, 512, R0);
        for (i = 0; i < n; i++) {
            int32_t d = R0[i].e.dev;
            sum += d;
            bins[d < -q ? 0 : (d < 0 ? 1 : (d < q ? 2 : 3))]++;
        }
        T_CHECK(n > 4000, "n %u", n);
        for (i = 0; i < 4; i++)
            T_CHECK(bins[i] > n / 4u - n / 20u && bins[i] < n / 4u + n / 20u, "bin %u: %u of %u", i, bins[i], n);
        T_CHECK(sum / (int64_t)n > -20 && sum / (int64_t)n < 20, "mean %ld", (long)(sum / (int64_t)n));
    }
}

static void test_hash_avalanche(void)
{
    uint32_t i, b;
    uint64_t flips = 0;
    for (i = 0; i < 10000; i++)
        for (b = 0; b < 32; b++) {
            uint32_t x = i * 0x9E3779B9u, d = npiq_hash32(x) ^ npiq_hash32(x ^ (1u << b));
            uint32_t c = 0;
            while (d) {
                c += d & 1u;
                d >>= 1;
            }
            flips += c;
        }
    T_CHECK(flips > 10000ull * 32ull * 155ull / 10ull && flips < 10000ull * 32ull * 165ull / 10ull,
            "avalanche: %.3f bits of 32 per flipped input bit", (double)flips / (10000.0 * 32.0));
}

/* ---- AC-4: polymeter (AC-07) ------------------------------------------------------------------------------- */

static void test_polymeter(void)
{
    uint32_t n, i, ka = 0, kb = 0, first = 0;
    static uint8_t a_step[200], b_step[200];
    seq_init(15000);
    P.trk[1].length = 16;
    P.trk[2].length = 5;
    for (i = 0; i < 16; i++)
        P.trk[1].step[i].on = P.trk[2].step[i].on = 1;
    n = run(&S, 44118u * 18u, 256, R0);
    for (i = 0; i < n; i++) {
        if (R0[i].e.track == 1 && ka < 200) a_step[ka++] = R0[i].e.step;
        if (R0[i].e.track == 2 && kb < 200) b_step[kb++] = R0[i].e.step;
    }
    T_CHECK(ka >= 161 && kb >= 161, "%u / %u steps", ka, kb);
    for (i = 1; i < 161; i++)
        if (a_step[i] == 0 && b_step[i] == 0) {
            first = i;
            break;
        }
    T_CHECK(first == 80, "16 and 5 meet again at step %u, want 80", first);

    /* divisors: the step length in ticks, exactly */
    {
        static const uint32_t want[NPIQ_DIVS] = { 48, 64, 96, 128, 192, 384 };
        uint32_t d, bad = 0;
        for (d = 0; d < NPIQ_DIVS; d++) {
            seq_init(13000);
            P.trk[3].div = (uint8_t)d;
            for (i = 0; i < 16; i++)
                P.trk[3].step[i].on = 1;
            n = run(&S, 44118u * 6u, 300, R0);
            if (npiq_seq_ticks_per_step(d) != want[d])
                bad++;
            for (i = 0; i < n; i++)
                if (R0[i].at != tick_sample((uint64_t)i * want[d], 13000))
                    bad++;
        }
        T_CHECK(bad == 0, "%u divisor steps off the exact grid", bad);
    }
}

/* ---- AC-5: probability, conditions, fill, locks ------------------------------------------------------------ */

static uint32_t count_track(uint32_t n, uint32_t t)
{
    uint32_t i, c = 0;
    for (i = 0; i < n; i++)
        c += R0[i].e.track == t;
    return c;
}

static void prob_setup(uint32_t p)
{
    uint32_t i;
    seq_init(30000);
    P.trk[1].div = NPIQ_DIV_32;
    for (i = 0; i < 16; i++) {
        P.trk[1].step[i].on = 1;
        P.trk[1].step[i].prob = (uint8_t)p;
    }
}

static void test_probability(void)
{
    uint32_t n, c, frames = tick_sample(1999ull * 48ull, 30000) + 1u, n2;   /* steps 0..1999 */
    prob_setup(50);
    n = run(&S, frames, 256, R0);
    c = count_track(n, 1);
    T_CHECK(c >= 900 && c <= 1100, "50 %%: %u of 2000", c);
    prob_setup(50);
    n2 = run(&S, frames, 0, R1);
    T_CHECK(n2 == n && same_events(R0, R1, n), "50 %% not repeatable across runs and block sizes");
    prob_setup(0);
    n = run(&S, frames, 256, R0);
    T_CHECK(count_track(n, 1) == 0, "0 %%: %u", count_track(n, 1));
    prob_setup(100);
    n = run(&S, frames, 256, R0);
    T_CHECK(count_track(n, 1) == 2000, "100 %%: %u", count_track(n, 1));
}

static void test_conditions(void)
{
    static const uint8_t ab[4][2] = { { 1, 2 }, { 2, 2 }, { 1, 4 }, { 3, 4 } };
    uint32_t c, n, i, bad = 0;
    for (c = 0; c < 4; c++) {
        seq_init(30000);
        P.trk[1].length = 1;                       /* one step: one loop per step */
        P.trk[1].div = NPIQ_DIV_32;
        P.trk[1].step[0].on = 1;
        P.trk[1].step[0].cond_a = ab[c][0];
        P.trk[1].step[0].cond_b = ab[c][1];
        n = run(&S, tick_sample(40ull * 48ull, 30000), 256, R0);
        for (i = 0; i < n; i++) {
            uint32_t loop = (uint32_t)(((uint64_t)R0[i].at * 30000u * NPIQ_CLOCK_K + NPIQ_CLOCK_DEN * 24ull)
                                       / NPIQ_CLOCK_DEN / 48u);
            if (loop % ab[c][1] != (uint32_t)ab[c][0] - 1u)
                bad++;
        }
        if (n != 40u / ab[c][1])
            bad++;
    }
    T_CHECK(bad == 0, "%u condition errors", bad);

    seq_init(30000);
    P.trk[1].div = NPIQ_DIV_32;
    for (i = 0; i < 16; i++) {
        P.trk[1].step[i].on = 1;
        P.trk[1].step[i].flags = NPIQ_STEP_FILL;
    }
    n = run(&S, 44118u, 256, R0);
    T_CHECK(n == 0, "fill off: %u events", n);
    S.fill = 1;
    n = run(&S, 44118u, 256, R0);
    T_CHECK(n >= 39, "fill on: %u events", n);
}

static void test_locks(void)
{
    uint32_t i, n, bad = 0;
    seq_init(12000);
    for (i = 0; i < NPIQ_LOCKS_MAX; i++)
        if (npiq_pattern_lock_set(&P, 1, i, NPIQ_LOCK_VEL, 10 + (int32_t)i) != 0)
            bad++;
    T_CHECK(bad == 0 && P.trk[1].nlocks == 16, "16 locks: %u refused", bad);
    T_CHECK(npiq_pattern_lock_set(&P, 1, 20, NPIQ_LOCK_VEL, 99) == -1 && P.trk[1].nlocks == 16, "17th accepted");
    for (i = 0, bad = 0; i < 16; i++)
        if (P.trk[1].lock[i].value != 10 + (int32_t)i)
            bad++;
    T_CHECK(bad == 0, "17th overwrote a lock");
    T_CHECK(npiq_pattern_lock_set(&P, 1, 3, NPIQ_LOCK_VEL, 77) == 0 && P.trk[1].nlocks == 16, "replace refused");
    npiq_pattern_lock_clear(&P, 1, 3, NPIQ_LOCK_VEL);
    T_CHECK(P.trk[1].nlocks == 15, "clear");

    /* the time lock moves its step alone; a velocity lock sets the velocity */
    seq_init(12000);
    for (i = 1; i < 16; i++)
        P.trk[1].step[i].on = 1;
    (void)npiq_pattern_lock_set(&P, 1, 5, NPIQ_LOCK_TIME, 100);
    (void)npiq_pattern_lock_set(&P, 1, 9, NPIQ_LOCK_TIME, -30000);     /* held at half a step */
    (void)npiq_pattern_lock_set(&P, 1, 7, NPIQ_LOCK_VEL, 33);
    n = run(&S, 44118u * 2u, 256, R0);
    for (i = 0, bad = 0; i < n; i++) {
        const npiq_event *e = &R0[i].e;
        int32_t want = e->step == 5 ? npiq_seq_ms10_to_samples(100) : (e->step == 9 ? -2757 : 0);
        if (e->dev != want || e->vel != (e->step == 7 ? 33 : 100))
            bad++;
    }
    T_CHECK(n == 15 && bad == 0, "locks: n %u, %u wrong", n, bad);
}

/* ---- the whole: block independence, tempo changes, wrap ---------------------------------------------------- */

static void test_block_independence(void)
{
    static const uint32_t blocks[] = { 1, 7, 64, 256, 1000, 4096, 0 };
    uint32_t b, n0 = 0;
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        uint32_t n;
        T_CHECK(seq_scenario(&S, &P, "beat") == 0, "scenario");
        n = run(&S, 44118u * 30u, blocks[b], b == 0 ? R0 : R1);
        if (b == 0)
            n0 = n;
        else
            T_CHECK(n == n0 && same_events(R0, R1, n), "block %u: %u vs %u events or different", blocks[b], n, n0);
        T_CHECK(S.dropped == 0, "dropped %u", S.dropped);
    }
    T_CHECK(n0 > 1000, "beat: %u events", n0);
}

static void test_tempo_changes(void)
{
    static const uint32_t tempi[] = { 12000, 30000, 2000, 30000, 9000, 2000, 25000 };
    uint32_t i, t, bad = 0, done = 0, n_out = 0;
    int32_t last_step[NPIQ_TRACKS], last_at[NPIQ_TRACKS];
    seq_init(12000);
    for (t = 0; t < NPIQ_TRACKS; t++) {
        P.trk[t].length = (uint8_t)(16 - 3 * t);
        P.trk[t].jitter = 100;
        P.trk[t].drag10 = (int16_t)(t & 1 ? 400 : -400);
        for (i = 0; i < 16; i++) {
            P.trk[t].step[i].on = 1;
            P.trk[t].step[i].kit = 1;
        }
        last_step[t] = -1;
        last_at[t] = -1;
    }
    for (i = 0; i < sizeof tempi / sizeof tempi[0]; i++) {
        uint32_t k, ne, end = done + 44118u * 2u;
        npiq_seq_set_bpm(&S, tempi[i]);
        while (done < end) {
            ne = npiq_seq_block(&S, 256, EV, 512);
            for (k = 0; k < ne; k++) {
                uint32_t tr = EV[k].track, at = done + EV[k].offset;
                int32_t want = (last_step[tr] + 1) % P.trk[tr].length;
                if ((int32_t)EV[k].step != want || (int32_t)at < last_at[tr])
                    bad++;
                last_step[tr] = EV[k].step;
                last_at[tr] = (int32_t)at;
                n_out++;
            }
            done += 256;
        }
    }
    T_CHECK(bad == 0 && n_out > 500, "tempo jumps: %u events lost, doubled or reordered of %u", bad, n_out);
    T_CHECK(S.dropped == 0, "dropped %u", S.dropped);
}

static void test_wrap(void)
{
    uint32_t n0, n1, t;
    T_CHECK(seq_scenario(&S, &P, "beat") == 0, "scenario");
    n0 = run(&S, 44118u * 10u, 256, R0);
    T_CHECK(seq_scenario(&S, &P, "beat") == 0, "scenario");
    S.clock.tick = 0xFFFFF000u;                    /* the tick counter crosses 2^32 during the run */
    S.clock.sample = 0xFFFFFFFFu - 10000u;
    for (t = 0; t < NPIQ_TRACKS; t++) {
        uint32_t i;
        S.run[t].next_grid = 0xFFFFF000u;
        for (i = 0; i < NPIQ_KIT_INSTR; i++)
            S.run[t].last[i] = S.clock.sample;     /* as npiq_seq_init leaves them: at the start */
    }
    n1 = run(&S, 44118u * 10u, 256, R1);
    T_CHECK(n0 == n1 && same_events(R0, R1, n0), "wrap: %u vs %u events or different", n0, n1);
    T_CHECK(S.clock.tick < 0x1000000u, "tick did not wrap: %u", S.clock.tick);
}

/* ---- RICOCHET (plan 03-02) --------------------------------------------------------------------------------- */

/* the hit and bounces of one ball: KIT instrument 0 on step 0, alone, at 120 BPM over 1.9 s (one bar is 2 s) */
static uint32_t one_ball(const npiq_rico *r, uint32_t vel, uint32_t block, rec *out)
{
    seq_init(12000);
    P.trk[0].step[0].on = 1;
    P.trk[0].step[0].kit = 1;
    P.trk[0].step[0].vel = (uint8_t)vel;
    P.trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
    T_CHECK(npiq_pattern_rico_set(&P, 0, 0, r) == 0, "rico_set");
    return run(&S, 44118u * 19u / 10u, block, out);
}

/* the exact bounce offsets from the quantized values, in 64-bit integers: Q7 cumulative sums of
 * I1 x (r_q8/256)^k scaled by 256^k are exact; the sequencer's truncated product must stay within 1 sample */
static void test_rico_exact(void)
{
    npiq_rico r = { 10, 70, 8, 20, 0, NPIQ_RICO_NORMAL, 0 };
    uint32_t n, i, k, bad = 0;
    double i1 = npiq_rico_first_gap_q7(10) / 128.0, q = npiq_rico_r_q8(70) / 256.0, acc = 0, g = i1;
    T_CHECK(npiq_rico_first_gap_q7(10) == 1129412u, "I1(grav 10) = %u Q7, want 1129412 (200 ms x Fs / 1000 x 128)",
            npiq_rico_first_gap_q7(10));
    T_CHECK(npiq_rico_r_q8(70) == 179u && npiq_rico_r_q8(95) == 243u && npiq_rico_r_q8(1) == 3u, "r_q8");
    n = one_ball(&r, 127, 256, R0);
    T_CHECK(n == 9, "hit + 8 bounces: %u", n);
    for (k = 1; k < n; k++) {
        acc += g;
        g *= q;
        if (R0[k].e.bounce != k || (double)R0[k].at - (double)R0[0].at - acc > 1.0
            || (double)R0[k].at - (double)R0[0].at - acc < -1.0)
            bad++;
    }
    T_CHECK(bad == 0, "bounce times: %u off by more than 1 sample", bad);

    /* inverted: the same gaps, reversed; each block size gives the same */
    for (i = 0; i < n; i++)
        R1[i] = R0[i];
    r.dir = NPIQ_RICO_INVERTED;
    n = one_ball(&r, 127, 7, R0);
    for (k = 1, bad = 0; k < n; k++) {
        uint32_t gi = R0[k].at - R0[k - 1].at, gn = R1[n - k].at - R1[n - k - 1].at;
        if (gi + 1 < gn || gn + 1 < gi)
            bad++;
        if (k > 1 && gi <= R0[k - 1].at - R0[k - 2].at)
            bad++;                                       /* inverted gaps grow */
    }
    T_CHECK(n == 9 && bad == 0, "inverted: n %u, %u gaps wrong", n, bad);
}

static void test_rico_rest_decay_rise(void)
{
    npiq_rico r = { 100, 30, 16, 0, 0, NPIQ_RICO_NORMAL, 0 };
    uint32_t n, k, bad = 0;
    /* grav 100: I1 = 20 ms = 882 samples; r = 77/256: 882, 265, then 79.8 < 88 (2 ms): at rest after 2 */
    n = one_ball(&r, 100, 256, R0);
    T_CHECK(n == 3, "at rest after 2 bounces: %u events", n);
    for (k = 1; k < n; k++)
        if (R0[k].e.vel != 100 || R0[k].at - R0[k - 1].at < NPIQ_RICO_MIN_GAP)
            bad++;
    T_CHECK(bad == 0, "decay 0 keeps the velocity; gaps >= min");

    r.grav = 10; r.bounce = 80; r.count = 16; r.decay = 10; r.rise = -150;
    n = one_ball(&r, 127, 64, R0);
    for (k = 1, bad = 0; k < n; k++) {
        double want = 127.0;
        uint32_t j;
        for (j = 0; j < k; j++)
            want *= 0.9;
        if (want < 1.0) want = 1.0;
        if (R0[k].e.vel > R0[k - 1].e.vel || R0[k].e.vel >= 127 || (double)R0[k].e.vel - want > 0.51
            || (double)R0[k].e.vel - want < -0.51 || R0[k].e.cents != -150 * (int32_t)k)
            bad++;
    }
    T_CHECK(n == 17 && bad == 0, "decay/rise: n %u, %u wrong", n, bad);
    T_CHECK(R0[0].e.bounce == 0 && R0[0].e.cents == 0 && R0[0].e.vel == 127, "the hit is untouched");
}

/* npiq_rico_gaps is the ball (plan 03-07, AC-1): for 2 000 random settings, one RICOCHET hit alone (64 quarter
 * steps at 40 BPM: 96 s before the step comes back, longer than any ball) sounds bounce k at
 * t0 + ((g0 + ... + g(k-1) + 64) >> 7) exactly, with the keep16 velocities, and no more bounces than n */
static void test_rico_gaps(void)
{
    static const uint32_t blocks[] = { 64u, 256u, 1000u };
    uint32_t c, bad_n = 0, bad_t = 0, bad_v = 0, longest = 0, rs = 12345u, n_rest = 0, n_inv = 0;
    for (c = 0; c < 2000u; c++) {
        npiq_rico r;
        uint32_t gap[NPIQ_RICO_COUNT_MAX], n, ne, k, cum = 0, vel8, frames, vel;
        rs = rs * 1664525u + 1013904223u; r.grav = (uint8_t)(1u + (rs >> 8) % 100u);
        if (c % 4u == 0u) r.grav = (uint8_t)(1u + (rs >> 20) % 5u);       /* long balls often */
        rs = rs * 1664525u + 1013904223u; r.bounce = (uint8_t)(1u + (rs >> 8) % 95u);
        rs = rs * 1664525u + 1013904223u; r.count = (uint8_t)(1u + (rs >> 8) % 16u);
        rs = rs * 1664525u + 1013904223u; r.decay = (uint8_t)((rs >> 8) % 101u);
        rs = rs * 1664525u + 1013904223u; r.dir = (uint8_t)((rs >> 12) & 1u);
        r.rise = 0; r.pad = 0;
        if (c == 0u) { r.grav = 1; r.bounce = 95; r.count = 16; r.dir = 0; }   /* the longest ball */
        if (c == 1u) { r.grav = 100; r.bounce = 1; r.count = 16; }             /* one 20 ms gap, then rest */
        vel = 1u + c % 127u;
        n = npiq_rico_gaps(&r, gap);
        for (k = 0; k < n; k++)
            cum += gap[k];
        n_rest += n < r.count;
        n_inv += r.dir == NPIQ_RICO_INVERTED;
        if (((cum + 64u) >> 7) > longest)
            longest = (cum + 64u) >> 7;
        seq_init(4000u);
        P.trk[0].length = 64;
        P.trk[0].div = NPIQ_DIV_4;
        P.trk[0].step[0].on = 1;
        P.trk[0].step[0].kit = 1;
        P.trk[0].step[0].vel = (uint8_t)vel;
        P.trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
        (void)npiq_pattern_rico_set(&P, 0, 0, &r);
        frames = ((cum + 64u) >> 7) + 1000u;
        ne = run(&S, frames, blocks[c % 3u], R0);
        if (ne != n + 1u) {
            bad_n++;
            continue;
        }
        vel8 = vel << 8;
        for (k = 1, cum = 0; k <= n; k++) {
            uint32_t v;
            cum += gap[k - 1u];
            vel8 = (vel8 * npiq_rico_keep16(r.decay)) >> 16;
            v = (vel8 + 128u) >> 8;
            if (R0[k].at != R0[0].at + ((cum + 64u) >> 7) || R0[k].e.bounce != k)
                bad_t++;
            if (R0[k].e.vel != (v < 1u ? 1u : v))
                bad_v++;
        }
    }
    T_CHECK(bad_n == 0 && bad_t == 0 && bad_v == 0, "rico_gaps vs the ball: %u counts, %u onsets, %u velocities wrong",
            bad_n, bad_t, bad_v);
    T_CHECK(longest > 44118u * 22u && longest < 44118u * 23u, "longest ball %u samples (about 22.3 s)", longest);
    T_CHECK(n_rest > 100u && n_inv > 500u, "coverage: %u rested early, %u inverted", n_rest, n_inv);
    {   /* the rule itself, from docs/SEQ.md and not from the shared helper: every grav x bounce x count x dir;
         * a gap under 88 x 128 (2 ms) ends the ball. Some gaps sit right at the boundary. */
        uint32_t gr, bo, co, di, wrong = 0, edge = 0;
        for (gr = 1; gr <= 100u; gr++)
            for (bo = 1; bo <= 95u; bo++)
                for (co = 1; co <= 16u; co++)
                    for (di = 0; di < 2u; di++) {
                        npiq_rico r;
                        uint32_t got[NPIQ_RICO_COUNT_MAX], want[NPIQ_RICO_COUNT_MAX], n, m = 0, k;
                        uint32_t g = (2u * 192000000u + 17u * gr) / (34u * gr), rq = (256u * bo + 50u) / 100u;
                        r.grav = (uint8_t)gr; r.bounce = (uint8_t)bo; r.count = (uint8_t)co; r.decay = 0;
                        r.rise = 0; r.dir = (uint8_t)di; r.pad = 0;
                        while (m < co && g >= 88u * 128u) {
                            if (g < 89u * 128u)
                                edge++;
                            want[m++] = g;
                            g = (uint32_t)(((uint64_t)g * rq) >> 8);
                        }
                        n = npiq_rico_gaps(&r, got);
                        if (n != m)
                            wrong++;
                        else
                            for (k = 0; k < n; k++)
                                if (got[k] != want[di ? n - 1u - k : k])
                                    wrong++;
                    }
        T_CHECK(wrong == 0 && edge > 0, "rico_gaps vs the documented rule: %u wrong (%u gaps in the 2 ms edge)", wrong, edge);
    }
    {
        npiq_rico r = { 100, 1, 16, 0, 0, NPIQ_RICO_NORMAL, 0 }, bad = { 0, 255, 255, 255, 0, 9, 0 };
        uint32_t g[NPIQ_RICO_COUNT_MAX];
        T_CHECK(npiq_rico_gaps(&r, g) == 1u && g[0] == npiq_rico_first_gap_q7(100), "grav 100 bounce 1: one gap");
        T_CHECK(npiq_rico_gaps(&bad, g) == 16u && g[0] == npiq_rico_first_gap_q7(1), "raw settings clamped");
        T_CHECK(npiq_rico_keep16(0) == 65536u && npiq_rico_keep16(100) == 0u && npiq_rico_keep16(255) == 0u
                && npiq_rico_keep16(15) == 55706u, "keep16");
    }
}

/* one ball per voice: a later hit cuts the earlier ball's bounces at or after it, by time, whatever the block size;
 * the snare's ball on the same step is not touched */
static void test_rico_cut(void)
{
    static const uint32_t blocks[] = { 256, 1, 7, 64, 1000, 4096, 0 };
    npiq_rico r = { 10, 90, 16, 5, 0, NPIQ_RICO_NORMAL, 0 };
    uint32_t b, n, n0 = 0, k, cut_at = 0, bad = 0, kick_b = 0, snare_b = 0;
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        seq_init(12000);
        P.trk[0].step[0].on = 1;
        P.trk[0].step[0].kit = 3;                       /* kick + snare, both RICOCHET */
        P.trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
        P.trk[0].step[2].on = 1;
        P.trk[0].step[2].kit = 1;                       /* a plain kick at 250 ms, pulled early by -60 ms: 190 ms */
        (void)npiq_pattern_lock_set(&P, 0, 2, NPIQ_LOCK_TIME, -600);
        (void)npiq_pattern_rico_set(&P, 0, 0, &r);
        r.grav = 50;
        (void)npiq_pattern_rico_set(&P, 0, 1, &r);
        r.grav = 10;
        n = run(&S, 44118u * 19u / 10u, blocks[b], b == 0 ? R0 : R1);
        if (b == 0) {
            n0 = n;
            for (k = 0; k < n; k++)
                if (R0[k].e.inst == 0 && R0[k].e.bounce == 0 && R0[k].e.step == 2)
                    cut_at = R0[k].at;
            for (k = 0; k < n; k++) {
                if (R0[k].e.inst == 0 && R0[k].e.bounce > 0) {
                    kick_b++;
                    if (R0[k].at >= cut_at)
                        bad++;
                }
                if (R0[k].e.inst == 1 && R0[k].e.bounce > 0)
                    snare_b++;
            }
        } else {
            T_CHECK(n == n0 && same_events(R0, R1, n), "cut: block %u differs", blocks[b]);
        }
        T_CHECK(S.dropped == 0, "dropped");
    }
    /* kick: the 200 ms first bounce falls after the 190 ms hit, so it never sounds; the snare keeps its 16 */
    T_CHECK(cut_at > 0 && kick_b == 0 && bad == 0, "kick bounces after the cut: %u (at %u)", kick_b, cut_at);
    T_CHECK(snare_b == 16, "snare's ball cut by the kick's hit: %u bounces", snare_b);
}

/* the cut is made when the hit is emitted, not when it is queued (half a step earlier): bounces that fall before
 * the hit all sound. A plain kick at 250 ms is queued at 187.5 ms; the ball's bounces at about 187, 209, 228 and
 * 245 ms must survive in every block size (a cut at queue time loses them) */
static void test_rico_cut_keeps(void)
{
    static const uint32_t blocks[] = { 256, 1, 7, 1000, 4096 };
    npiq_rico r = { 50, 90, 16, 5, 0, NPIQ_RICO_NORMAL, 0 };
    uint32_t b, n, k, cut_at, want, got, late, g, rq, cum, at;
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        seq_init(12000);
        P.trk[0].step[0].on = 1;
        P.trk[0].step[0].kit = 1;
        P.trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
        P.trk[0].step[2].on = 1;
        P.trk[0].step[2].kit = 1;                       /* a plain kick on the grid at 250 ms */
        (void)npiq_pattern_rico_set(&P, 0, 0, &r);
        n = run(&S, 44118u * 4u / 10u, blocks[b], R1);
        for (k = 0, cut_at = 0; k < n; k++)
            if (R1[k].e.inst == 0 && R1[k].e.bounce == 0 && R1[k].e.step == 2)
                cut_at = R1[k].at;
        g = npiq_rico_first_gap_q7(r.grav);             /* the bounces of a hit at sample 0, before the cut */
        rq = npiq_rico_r_q8(r.bounce);
        for (want = 0, cum = 0; want < r.count; want++) {
            cum += g;
            at = (cum + 64u) >> 7;
            if (at >= cut_at)
                break;
            g = (g * rq) >> 8;
        }
        for (k = 0, got = 0, late = 0; k < n; k++)
            if (R1[k].e.inst == 0 && R1[k].e.bounce > 0) {
                got++;
                late += R1[k].at >= cut_at;
            }
        if (b == 0)
            printf("     cut keeps: %u bounces before the hit at sample %u\n", got, cut_at);
        T_CHECK(cut_at > 0 && want >= 4 && got == want && late == 0, "block %u: %u bounces before the cut, want %u",
                blocks[b], got, want);
    }
}

/* a ball is in ms: a tempo change while it bounces moves nothing; nor does the counter wrapping */
static void test_rico_tempo_wrap(void)
{
    npiq_rico r = { 5, 85, 16, 5, 0, NPIQ_RICO_NORMAL, 0 };
    uint32_t n0, n1, k, done = 0, bad = 0;
    n0 = one_ball(&r, 127, 256, R0);
    seq_init(12000);
    P.trk[0].step[0].on = 1;
    P.trk[0].step[0].kit = 1;
    P.trk[0].step[0].vel = 127;
    P.trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
    P.trk[0].length = 64;                                /* the next step 0 is 12.8 s away even at 300 BPM */
    P.trk[0].div = NPIQ_DIV_4;
    (void)npiq_pattern_rico_set(&P, 0, 0, &r);
    for (n1 = 0; done < 44118u * 19u / 10u; done += 256) {
        uint32_t ne;
        if (done == 256u * 20u)
            npiq_seq_set_bpm(&S, 30000);                 /* 116 ms in: the ball is in the air */
        ne = npiq_seq_block(&S, 256, EV, 512);
        for (k = 0; k < ne; k++)
            if (EV[k].bounce > 0 || EV[k].step == 0) {
                R1[n1].at = done + EV[k].offset;
                R1[n1++].e = EV[k];
            }
    }
    for (k = 0; k < n0 && k < n1; k++)
        if (R0[k].at != R1[k].at || R0[k].e.bounce != R1[k].e.bounce)
            bad++;
    T_CHECK(n0 == 8 && n1 == n0 && bad == 0, "tempo change moved the ball: %u of %u", bad, n0);

    seq_init(12000);
    P.trk[0].step[0].on = 1;
    P.trk[0].step[0].kit = 1;
    P.trk[0].step[0].vel = 127;
    P.trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
    (void)npiq_pattern_rico_set(&P, 0, 0, &r);
    S.clock.tick = 0xFFFFFF00u;
    S.clock.sample = 0xFFFFFFFFu - 3000u;               /* wraps during the ball */
    S.run[0].next_grid = 0xFFFFFF00u;
    for (k = 0; k < NPIQ_KIT_INSTR; k++)
        S.run[0].last[k] = S.clock.sample;
    n1 = run(&S, 44118u * 19u / 10u, 256, R1);
    T_CHECK(n1 == n0 && same_events(R0, R1, n0), "wrap during a ball: %u vs %u", n1, n0);
}

/* AC-2b: any value in the settings, through the setter or written raw, is safe */
static void test_rico_settings_safe(void)
{
    static const uint8_t u8x[] = { 0, 1, 95, 96, 100, 101, 255 };
    static const int16_t rx[] = { -32768, -1201, 0, 1201, 32767 };
    npiq_rico r = { 0, 255, 255, 255, 32767, 9, 0 };
    uint32_t a, b, c, n, k, bad = 0, runs = 0;
    T_CHECK(npiq_pattern_rico_set(&P, 0, 0, &r) == 0 && P.kit_rico[0].grav == 1 && P.kit_rico[0].bounce == 95
            && P.kit_rico[0].count == 16 && P.kit_rico[0].decay == 100 && P.kit_rico[0].rise == 1200
            && P.kit_rico[0].dir == NPIQ_RICO_NORMAL, "setter clamps");
    T_CHECK(npiq_pattern_rico_set(&P, 0, 8, &r) == -1 && npiq_pattern_rico_set(&P, 4, 0, &r) == -1, "bad voice accepted");
    for (a = 0; a < sizeof u8x; a++)
        for (b = 0; b < sizeof u8x; b++)
            for (c = 0; c < sizeof rx / sizeof rx[0]; c++) {
                seq_init(30000);
                P.trk[0].step[0].on = 1;
                P.trk[0].step[0].kit = 1;
                P.trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
                P.kit_rico[0].grav = u8x[a];             /* raw, past the setter: the render clamps again */
                P.kit_rico[0].bounce = u8x[b];
                P.kit_rico[0].count = u8x[(a + b) % sizeof u8x];
                P.kit_rico[0].decay = u8x[(a * 3 + b) % sizeof u8x];
                P.kit_rico[0].rise = rx[c];
                P.kit_rico[0].dir = (uint8_t)(a + c);
                n = run(&S, 44118u * 2u, 256, R0);
                runs++;
                for (k = 1; k < n; k++)
                    if (R0[k].at <= R0[k - 1].at || R0[k].e.vel < 1 || R0[k].e.bounce > 16
                        || R0[k].e.cents > 16 * 1200 || R0[k].e.cents < -16 * 1200)
                        bad++;
                if (S.dropped)
                    bad++;
            }
    T_CHECK(bad == 0, "extreme settings: %u bad events in %u runs", bad, runs);
}


/* ---- plan 03-05: the clock's span helpers and npiq_seq_where (AC-2) ---- */

/* ---- plan 03-06: per-instrument JITTER and chance ------------------------------------------------------------ */

/* the KIT: every step plays all eight instruments, 1/32 at 300 BPM (one step = 48 ticks) */
static void kit_all_setup(uint32_t live)
{
    uint32_t i;
    seq_init(30000);
    P.trk[0].div = NPIQ_DIV_32;
    P.trk[0].live = (uint8_t)live;
    for (i = 0; i < 16; i++) {
        P.trk[0].step[i].on = 1;
        P.trk[0].step[i].kit = 0xFFu;
    }
}

static uint32_t count_inst(uint32_t n, uint32_t inst)
{
    uint32_t i, c = 0;
    for (i = 0; i < n; i++)
        c += R0[i].e.track == 0 && R0[i].e.inst == inst && R0[i].e.bounce == 0;
    return c;
}

/* JITTER reach = min(100, TRACK + instrument) % of half a step, from the instrument's own hash: raising one
 * instrument's JITTER leaves every other instrument's offsets as they were */
static void test_inst_jitter(void)
{
    int32_t half = (int32_t)((24u * NPIQ_CLOCK_DEN + 255000u) / 510000u);   /* 1/32 = 48 ticks */
    uint32_t n, n1, i, bad = 0, moved = 0;
    int32_t mx = 0;
    static const uint8_t tj[3] = { 0, 30, 80 }, ij[3] = { 40, 50, 70 };
    uint32_t c;
    for (c = 0; c < 3; c++) {
        int32_t amp = (int32_t)((tj[c] + ij[c] > 100u ? 100u : (uint32_t)tj[c] + ij[c]) * (uint32_t)half / 100u);
        int32_t amp_other = (int32_t)((uint32_t)tj[c] * (uint32_t)half / 100u);
        kit_all_setup(1);
        P.trk[0].jitter = tj[c];
        P.kit_jitter[3] = ij[c];
        n = run(&S, 44118u * 20u, 256, R0);
        mx = 0;
        {
            uint32_t edge = 0, n3 = 0;
            for (i = 0; i < n; i++) {
                int32_t d = R0[i].e.dev < 0 ? -R0[i].e.dev : R0[i].e.dev;
                if (R0[i].e.inst == 3) {
                    n3++;
                    edge += d >= half;              /* held at 100: uniform, so (almost) never on the clamp */
                    if (d > amp)
                        bad++;
                    if (d > mx)
                        mx = d;
                } else if (d > amp_other)
                    bad++;
            }
            T_CHECK(bad == 0 && mx > amp - amp / 20, "TRACK %u + inst %u: %u out of reach, max %d of %d", tj[c],
                    ij[c], bad, mx, amp);
            T_CHECK(edge * 50u < n3, "TRACK %u + inst %u: %u of %u on the half-step clamp (sum not held at 100)",
                    tj[c], ij[c], edge, n3);
        }
    }
    /* one instrument's JITTER does not move the others */
    kit_all_setup(1);
    P.trk[0].jitter = 30;
    n = run(&S, 44118u * 4u, 256, R1);
    kit_all_setup(1);
    P.trk[0].jitter = 30;
    P.kit_jitter[5] = 60;
    n1 = run(&S, 44118u * 4u, 256, R0);
    for (i = 0, bad = 0; i < n && i < n1; i++) {
        /* events of one step are sorted by time: compare per (step, instrument) by search */
        uint32_t j;
        if (R1[i].e.inst == 5)
            continue;
        for (j = 0; j < n1; j++)
            if (R0[j].e.inst == R1[i].e.inst && R0[j].e.step == R1[i].e.step && R0[j].at / 2000u == R1[i].at / 2000u)
                break;
        if (j == n1 || R0[j].e.dev != R1[i].e.dev)
            bad++;
    }
    for (i = 0; i < n1; i++)
        moved += R0[i].e.inst == 5 && R0[i].e.dev != 0;
    T_CHECK(bad == 0 && moved > 0 && n == n1, "other instruments moved: %u (inst 5 non-zero %u; %u vs %u)", bad, moved,
            n, n1);
    /* the plan the UI draws (no JITTER) is unchanged */
    P.kit_jitter[5] = 100;
    T_CHECK(npiq_seq_planned_dev(&P, 0, 5, 3, 30000) == 0, "planned_dev moved by JITTER");
}

/* chance: drop 0 always, 100 never, C within 2 points over 10 000 loops, independent of the step's own chance;
 * the other instruments untouched; repeatable across block sizes */
static void test_inst_chance(void)
{
    uint32_t n, a, b, k, others = 0, n2;
    kit_all_setup(0);
    P.trk[0].length = 1;                            /* one step: one loop per step */
    P.kit_drop[1] = 100;                            /* snare never */
    P.kit_drop[2] = 30;                             /* hat 70 % */
    n = run(&S, tick_sample(10000ull * 48ull, 30000), 256, R0);
    a = count_inst(n, 1);
    b = count_inst(n, 2);
    for (k = 0; k < 8; k++)
        if (k != 1 && k != 2)
            others += count_inst(n, k) != 10000u;
    T_CHECK(a == 0, "chance 0: %u hits", a);
    T_CHECK(b >= 6800u && b <= 7200u, "chance 70: %u of 10000", b);
    T_CHECK(others == 0, "%u instruments at 100 %% missed hits", others);
    kit_all_setup(0);
    P.trk[0].length = 1;
    P.kit_drop[1] = 100;
    P.kit_drop[2] = 30;
    n2 = run(&S, tick_sample(10000ull * 48ull, 30000), 0, R1);
    T_CHECK(n2 == n && same_events(R0, R1, n), "chance not repeatable across block sizes");
    /* the step's own chance first, then the instrument's: joint rate = product (50 % x 60 % = 30 %) */
    kit_all_setup(0);
    P.trk[0].length = 1;
    P.trk[0].step[0].prob = 50;
    P.kit_drop[0] = 40;                             /* the kick: instrument 0, the step's own hash inputs but the salt */
    P.kit_drop[4] = 40;
    n = run(&S, tick_sample(10000ull * 48ull, 30000), 256, R0);
    b = count_inst(n, 2);                           /* the hat at 100 %: the loops the step plays */
    T_CHECK(b >= 4800u && b <= 5200u, "step 50 %%: hat %u", b);
    for (k = 0; k < 2; k++) {
        a = count_inst(n, k ? 4u : 0u);
        /* the instrument's roll is not the step's: ~60 % of the step's loops, ~30 % in all */
        T_CHECK(a * 100u >= b * 56u && a * 100u <= b * 64u && a >= 2800u && a <= 3200u,
                "step 50 %% x %s 60 %%: %u of the step's %u loops (want ~60 %%)", k ? "clap" : "kick", a, b);
    }
    /* kick and clap roll apart: both play in ~36 % of the step's loops (0.6 x 0.6), not ~60 % (one roll) */
    {
        uint32_t i, j, both = 0;
        for (i = 0; i < n; i = j) {
            uint32_t m = 0;
            for (j = i; j < n && R0[j].at == R0[i].at; j++)
                m |= 1u << R0[j].e.inst;
            both += (m & 0x11u) == 0x11u;
        }
        T_CHECK(both * 100u >= b * 32u && both * 100u <= b * 40u, "kick and clap together: %u of %u (want ~36 %%)",
                both, b);
    }
    /* off the KIT: the TRACK's chance */
    prob_setup(100);
    P.trk[1].drop = 75;
    n = run(&S, tick_sample(1999ull * 48ull, 30000) + 1u, 256, R0);
    a = count_track(n, 1);
    T_CHECK(a >= 440u && a <= 560u, "TRACK chance 25 %%: %u of 2000", a);
    prob_setup(100);
    P.trk[1].drop = 100;
    n = run(&S, tick_sample(1999ull * 48ull, 30000) + 1u, 256, R0);
    T_CHECK(count_track(n, 1) == 0, "TRACK chance 0: %u", count_track(n, 1));
}

/* a skipped RICOCHET throw: no bounces, and the ball in flight is not cut */
static void test_inst_chance_rico(void)
{
    uint32_t n, i, bounces = 0, hits = 0;
    seq_init(12000);
    P.trk[0].step[0].on = 1;
    P.trk[0].step[0].kit = 1u;
    P.trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
    P.kit_drop[0] = 100;
    n = run(&S, 44118u * 4u, 256, R0);
    for (i = 0; i < n; i++) {
        bounces += R0[i].e.bounce != 0;
        hits += R0[i].e.bounce == 0;
    }
    T_CHECK(n == 0 && bounces == 0 && hits == 0, "chance 0 RICOCHET step: %u events (%u bounces)", n, bounces);
    /* step 0 throws the kick's ball, step 2 is a plain kick: chance 50 % on the kick. In a loop where step 2 sounds
     * the ball is cut there; where it is skipped, the ball keeps bouncing past step 2's time */
    {
        npiq_rico r = { 10u, 85u, 16u, 5u, 0, NPIQ_RICO_NORMAL, 0 };
        uint32_t step_s = 44118u * 125u / 1000u, loop_s = 4u * step_s, lp, cut_ok = 0, kept_ok = 0, wrong = 0;
        seq_init(12000);
        P.trk[0].length = 4;
        P.trk[0].step[0].on = 1;
        P.trk[0].step[0].kit = 1u;
        P.trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
        P.trk[0].step[2].on = 1;
        P.trk[0].step[2].kit = 1u;
        P.kit_drop[0] = 50;
        (void)npiq_pattern_rico_set(&P, NPIQ_TRACK_KIT, 0, &r);
        n = run(&S, loop_s * 200u, 256, R0);
        for (lp = 0; lp < 199u; lp++) {
            uint32_t t0 = lp * loop_s, thrown = 0, hit2 = 0, after2 = 0;
            for (i = 0; i < n; i++) {
                uint32_t at = R0[i].at;
                if (at < t0 || at >= t0 + loop_s)
                    continue;
                if (R0[i].e.bounce == 0 && R0[i].e.step == 0)
                    thrown = 1;
                if (R0[i].e.bounce == 0 && R0[i].e.step == 2)
                    hit2 = 1;
                if (R0[i].e.bounce != 0 && R0[i].e.step == 0 && at > t0 + 2u * step_s + 4u)
                    after2++;
            }
            if (!thrown)
                continue;
            if (hit2) {
                if (after2)
                    wrong++;
                else
                    cut_ok++;
            } else {
                if (after2)
                    kept_ok++;
                else
                    wrong++;
            }
        }
        T_CHECK(wrong == 0 && cut_ok > 20 && kept_ok > 20, "RICOCHET vs chance: %u wrong, %u cut, %u kept", wrong,
                cut_ok, kept_ok);
    }
}

static void test_clock_span(void)
{
    static const uint32_t bpms[] = { 2000u, 2001u, 6000u, 12000u, 17777u, 29999u, 30000u };
    uint32_t b, k, bad = 0, checks = 0;
    for (b = 0; b < sizeof bpms / sizeof bpms[0]; b++) {
        npiq_clock c;
        npiq_clock_init(&c, bpms[b], 0);
        rng_state = 11u + b;
        for (k = 0; k < 400u; k++) {
            uint32_t j;
            npiq_clock_advance(&c, 1u + rnd() % 3000u);
            for (j = 0; j <= NPIQ_CLOCK_SPAN_TICKS; j++) {
                uint32_t want = tick_sample((uint64_t)c.tick + j, bpms[b]) - c.sample;
                checks++;
                if (npiq_clock_samples_ahead(&c, j) != want)
                    bad++;
                if (j <= NPIQ_CLOCK_LOOKAHEAD_TICKS && npiq_clock_samples_to(&c, j) != want)
                    bad++;
                if (j >= 1u && j <= c.tick) {
                    uint32_t since = c.sample - tick_sample((uint64_t)c.tick - j, bpms[b]);
                    checks++;
                    if (npiq_clock_samples_since(&c, j) != since)
                        bad++;
                }
            }
        }
    }
    T_CHECK(bad == 0, "%u of %u span checks wrong", bad, checks);
}

/* the oracle: TRACK t's grids are k x tps ticks at a steady tempo from sample 0; the nearest to sample S (a tie to the
 * later), dev = S - its grid, pos = k mod len */
static void where_oracle(uint32_t S, uint32_t tps, uint32_t len, uint32_t bpm, uint32_t *pos, int32_t *dev)
{
    uint64_t k = ((uint64_t)S * bpm * NPIQ_CLOCK_K) / ((uint64_t)tps * NPIQ_CLOCK_DEN);   /* near the grid before S */
    uint32_t g0, g1;
    while (k > 0 && tick_sample(k * tps, bpm) > S)
        k--;
    while (tick_sample((k + 1u) * tps, bpm) <= S)
        k++;
    g0 = tick_sample(k * tps, bpm);
    g1 = tick_sample((k + 1u) * tps, bpm);
    if (S - g0 < g1 - S) {
        *pos = (uint32_t)(k % len);
        *dev = (int32_t)(S - g0);
    } else {
        *pos = (uint32_t)((k + 1u) % len);
        *dev = -(int32_t)(g1 - S);
    }
}

static void test_where(void)
{
    uint32_t cs, bad = 0, checks = 0, out_of_half = 0, exact = 0, behind = 0, ahead = 0;
    int32_t worst_excess = 0;
    for (cs = 0; cs < 1000u; cs++) {
        uint32_t bpm, t, k, total;
        rng_state = 1000u + cs;
        bpm = cs % 7u == 0u ? 2000u : cs % 7u == 1u ? 30000u : 2000u + rnd() % 28001u;
        seq_init(bpm);
        for (t = 0; t < NPIQ_TRACKS; t++) {
            P.trk[t].div = (uint8_t)((cs + t) % NPIQ_DIVS);
            P.trk[t].length = (uint8_t)(1u + rnd() % NPIQ_STEPS_MAX);
        }
        total = 0;
        for (k = 0; k < 12u; k++) {
            uint32_t n = 1u + rnd() % (k & 1u ? 4096u : 300u);
            npiq_seq_block(&S, n, EV, 512);
            total += n;
            for (t = 0; t < NPIQ_TRACKS; t++) {
                npiq_where w;
                uint32_t pos, tps = npiq_seq_ticks_per_step(P.trk[t].div), len = P.trk[t].length;
                int32_t dev, half;
                npiq_seq_where(&S, t, &w);
                where_oracle(total, tps, len, bpm, &pos, &dev);
                half = (int32_t)npiq_seq_half_step(P.trk[t].div, bpm);
                checks++;
                if (w.pos != pos || w.dev != dev || w.len != len || w.div != P.trk[t].div || w.half != half) {
                    if (bad < 5u)
                        fprintf(stderr, "  where bpm %u div %u len %u at %u: got pos %u dev %d, want pos %u dev %d\n",
                                bpm, P.trk[t].div, len, total, w.pos, w.dev, pos, dev);
                    bad++;
                }
                if (dev > half || dev < -half) {
                    int32_t ex = dev > half ? dev - half : -half - dev;
                    out_of_half++;
                    if (ex > worst_excess)
                        worst_excess = ex;
                }
                exact += dev == 0;
                behind += dev > 0;
                ahead += dev < 0;
            }
        }
    }
    T_CHECK(bad == 0, "%u of %u stamps differ from the oracle", bad, checks);
    T_CHECK(out_of_half == 0, "%u stamps beyond half a step (worst by %d samples)", out_of_half, worst_excess);
    T_CHECK(behind > 0 && ahead > 0, "the cases never put a grid behind (%u) or ahead (%u)", behind, ahead);
    printf("  where: %u stamps = oracle (%u late, %u early, %u on the grid), 1000 cases, 6 divisions, 20..300 BPM\n",
           checks, behind, ahead, exact);
}

/* a take exactly on a grid: dev 0; and before the first step is due (just started): step 0, dev 0 */
static void test_where_exact(void)
{
    uint32_t bpm = 12345u, g;
    npiq_where w;
    seq_init(bpm);
    P.trk[0].div = NPIQ_DIV_4;
    P.trk[0].length = 5;
    npiq_seq_where(&S, 0, &w);
    T_CHECK(w.pos == 0 && w.dev == 0, "at the start: pos %u dev %d", w.pos, w.dev);
    g = tick_sample(7u * 384u, bpm);              /* step 7 = pos 2 of 5 */
    npiq_seq_block(&S, g - 100u, EV, 512);
    npiq_seq_block(&S, 100u, EV, 512);
    npiq_seq_where(&S, 0, &w);
    T_CHECK(w.pos == 2 && w.dev == 0, "on step 7's grid: pos %u dev %d (want 2, 0)", w.pos, w.dev);
    npiq_seq_block(&S, 1u, EV, 512);
    npiq_seq_where(&S, 0, &w);
    T_CHECK(w.pos == 2 && w.dev == 1, "one sample after: pos %u dev %d", w.pos, w.dev);
}

int main(void)
{
    T_RUN(test_clock_exact);
    T_RUN(test_clock_blocks);
    T_RUN(test_clock_tempo_change);
    T_RUN(test_drag);
    T_RUN(test_drag_negative_and_clamp);
    T_RUN(test_kit_instruments);
    T_RUN(test_jitter);
    T_RUN(test_hash_avalanche);
    T_RUN(test_polymeter);
    T_RUN(test_probability);
    T_RUN(test_conditions);
    T_RUN(test_locks);
    T_RUN(test_block_independence);
    T_RUN(test_tempo_changes);
    T_RUN(test_wrap);
    T_RUN(test_rico_exact);
    T_RUN(test_rico_rest_decay_rise);
    T_RUN(test_rico_cut);
    T_RUN(test_rico_cut_keeps);
    T_RUN(test_rico_tempo_wrap);
    T_RUN(test_rico_settings_safe);
    T_RUN(test_clock_span);
    T_RUN(test_where);
    T_RUN(test_where_exact);
    T_RUN(test_inst_jitter);
    T_RUN(test_inst_chance);
    T_RUN(test_inst_chance_rico);
    T_RUN(test_rico_gaps);
    return T_EXIT();
}
