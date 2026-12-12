/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host tests for core/clock and core/seq (plan 03-01): the exact clock, DRAG (AC-04), JITTER (AC-05),
 * polymeter (AC-07), probability, conditions, param-locks, block independence, tempo changes, counter wrap. */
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
static rec R0[MAXEV], R1[MAXEV];
static npiq_event EV[512];

/* the exact sample of tick T at a tempo: the first sample at or after T x DEN / inc (64-bit oracle) */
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
            || a[i].e.step != b[i].e.step || a[i].e.vel != b[i].e.vel || a[i].e.dev != b[i].e.dev)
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
    T_CHECK(seq_scenario(&S, "drag") == 0, "scenario");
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
    npiq_seq_init(&S, 12000);
    for (i = 1; i < 16; i++)
        S.trk[1].step[i].on = 1;                   /* step 0 off: nothing can fall before the start */
    S.trk[1].drag10 = -300;                        /* 30 ms early: lookahead */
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
    npiq_seq_init(&S, 12000);
    for (i = 1; i < 16; i++)
        S.trk[2].step[i].on = 1;
    S.trk[2].drag10 = -20000;
    half = (int32_t)((48u * NPIQ_CLOCK_DEN + (S.clock.inc >> 1)) / S.clock.inc);
    n = run(&S, 44118u * 2u, 256, R0);
    for (i = 0, bad = 0; i < n; i++)
        if (R0[i].e.dev != -half)
            bad++;
    T_CHECK(n > 0 && bad == 0, "clamp: %u of %u not at -%d", bad, n, half);

    /* a negative DRAG on step 0 at the start: placed at sample 0, counted late */
    npiq_seq_init(&S, 12000);
    S.trk[1].step[0].on = 1;
    S.trk[1].drag10 = -100;
    n = run(&S, 1000, 1000, R0);
    T_CHECK(n == 1 && R0[0].at == 0 && S.late == 1, "start: n %u at %u late %u", n, n ? R0[0].at : 0, S.late);
}

/* KIT instruments on one step, each with its own DRAG, come out in time order */
static void test_kit_instruments(void)
{
    uint32_t n, i, bad = 0;
    npiq_seq_init(&S, 9000);
    S.trk[0].step[0].on = 1;
    S.trk[0].step[0].kit = 0xFF;
    for (i = 0; i < 8; i++)
        S.kit_drag10[i] = (int16_t)(70 - 20 * (int32_t)i);    /* +7 ms .. -7 ms */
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
    npiq_seq_init(&S, 12000);
    for (i = 0; i < 16; i++)
        S.trk[3].step[i].on = 1;
    S.trk[3].jitter = (uint8_t)jitter;
    S.trk[3].live = (uint8_t)live;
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
        S.trk[3].div = NPIQ_DIV_32;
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
    npiq_seq_init(&S, 15000);
    S.trk[1].length = 16;
    S.trk[2].length = 5;
    for (i = 0; i < 16; i++)
        S.trk[1].step[i].on = S.trk[2].step[i].on = 1;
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
            npiq_seq_init(&S, 13000);
            S.trk[3].div = (uint8_t)d;
            for (i = 0; i < 16; i++)
                S.trk[3].step[i].on = 1;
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
    npiq_seq_init(&S, 30000);
    S.trk[1].div = NPIQ_DIV_32;
    for (i = 0; i < 16; i++) {
        S.trk[1].step[i].on = 1;
        S.trk[1].step[i].prob = (uint8_t)p;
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
        npiq_seq_init(&S, 30000);
        S.trk[1].length = 1;                       /* one step: one loop per step */
        S.trk[1].div = NPIQ_DIV_32;
        S.trk[1].step[0].on = 1;
        S.trk[1].step[0].cond_a = ab[c][0];
        S.trk[1].step[0].cond_b = ab[c][1];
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

    npiq_seq_init(&S, 30000);
    S.trk[1].div = NPIQ_DIV_32;
    for (i = 0; i < 16; i++) {
        S.trk[1].step[i].on = 1;
        S.trk[1].step[i].flags = NPIQ_STEP_FILL;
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
    npiq_seq_init(&S, 12000);
    for (i = 0; i < NPIQ_LOCKS_MAX; i++)
        if (npiq_seq_lock_set(&S, 1, i, NPIQ_LOCK_VEL, 10 + (int32_t)i) != 0)
            bad++;
    T_CHECK(bad == 0 && S.trk[1].nlocks == 16, "16 locks: %u refused", bad);
    T_CHECK(npiq_seq_lock_set(&S, 1, 20, NPIQ_LOCK_VEL, 99) == -1 && S.trk[1].nlocks == 16, "17th accepted");
    for (i = 0, bad = 0; i < 16; i++)
        if (S.trk[1].lock[i].value != 10 + (int32_t)i)
            bad++;
    T_CHECK(bad == 0, "17th overwrote a lock");
    T_CHECK(npiq_seq_lock_set(&S, 1, 3, NPIQ_LOCK_VEL, 77) == 0 && S.trk[1].nlocks == 16, "replace refused");
    npiq_seq_lock_clear(&S, 1, 3, NPIQ_LOCK_VEL);
    T_CHECK(S.trk[1].nlocks == 15, "clear");

    /* the time lock moves its step alone; a velocity lock sets the velocity */
    npiq_seq_init(&S, 12000);
    for (i = 1; i < 16; i++)
        S.trk[1].step[i].on = 1;
    (void)npiq_seq_lock_set(&S, 1, 5, NPIQ_LOCK_TIME, 100);
    (void)npiq_seq_lock_set(&S, 1, 9, NPIQ_LOCK_TIME, -30000);     /* held at half a step */
    (void)npiq_seq_lock_set(&S, 1, 7, NPIQ_LOCK_VEL, 33);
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
        T_CHECK(seq_scenario(&S, "beat") == 0, "scenario");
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
    npiq_seq_init(&S, 12000);
    for (t = 0; t < NPIQ_TRACKS; t++) {
        S.trk[t].length = (uint8_t)(16 - 3 * t);
        S.trk[t].jitter = 100;
        S.trk[t].drag10 = (int16_t)(t & 1 ? 400 : -400);
        for (i = 0; i < 16; i++) {
            S.trk[t].step[i].on = 1;
            S.trk[t].step[i].kit = 1;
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
                int32_t want = (last_step[tr] + 1) % S.trk[tr].length;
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
    T_CHECK(seq_scenario(&S, "beat") == 0, "scenario");
    n0 = run(&S, 44118u * 10u, 256, R0);
    T_CHECK(seq_scenario(&S, "beat") == 0, "scenario");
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
    return T_EXIT();
}
