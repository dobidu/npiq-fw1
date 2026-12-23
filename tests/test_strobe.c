/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host tests for the strobe meter and guard (app/npiq/strobe.c, plan 05-06 AC-4). */
#include "t.h"
#include "../app/npiq/strobe.h"

static strobe S;
static uint32_t hold_max;   /* the longest a guarded swing waited, ms */

/* a whole grey screen at luminance l, drawn at ms (primes the anchors) */
static void screen(uint32_t l, uint32_t ms)
{
    int b;
    for (b = 0; b < STROBE_BANDS; b++)
        strobe_note(&S, b, l);
    strobe_frame(&S, ms);
}

static void test_steady(void)
{
    uint32_t ms;
    strobe_init(&S);
    screen(2000, 0);
    for (ms = 33; ms < 5000; ms += 33) {
        strobe_note(&S, 1, 2000);
        strobe_note(&S, 2, 2000);
        strobe_frame(&S, ms);
    }
    T_CHECK(S.flash_max == 0, "steady: %d", S.flash_max);
}

/* bands 1-2 swing black <-> white `rate` times a second for 3 s, every swing drawn (a change at t and one at
 * t + 1 000 ms are not in one window) */
static int blink(int rate, int guard, int *held)
{
    uint32_t ms, next = 100, since = 0;
    int on = 0, i, wait = 0;
    strobe_init(&S);
    hold_max = 0;
    screen(0, 0);
    *held = 0;
    for (ms = 25, i = 0; ms < 3100; ms += 25, i++) {   /* 40 frames a second: the swings land on frames */
        if (ms >= next || wait) {
            if (guard && (!strobe_may(&S, 1, ms) || !strobe_may(&S, 2, ms))) {
                if (!wait) {
                    ++*held;
                    since = ms;
                }
                wait = 1;
                if (ms - since > hold_max)
                    hold_max = ms - since;
                strobe_frame(&S, ms);
                continue;
            }
            if (!wait)
                next += 1000u / (unsigned)rate;
            wait = 0;
            on ^= 1;
            strobe_note(&S, 1, on ? 10000u : 0u);
            strobe_note(&S, 2, on ? 10000u : 0u);
        }
        strobe_frame(&S, ms);
    }
    return S.flash_max;
}

static void test_blink(void)
{
    int held, f;
    f = blink(2, 0, &held);
    T_CHECK(f == 2, "2 Hz counts %d", f);
    f = blink(4, 0, &held);
    T_CHECK(f == 4, "4 Hz counts %d", f);
    f = blink(8, 0, &held);
    T_CHECK(f == 8, "8 Hz counts %d", f);
    f = blink(2, 1, &held);
    T_CHECK(f == 2 && held == 0, "2 Hz guarded: %d, held %d", f, held);
    f = blink(4, 1, &held);
    T_CHECK(f == 3 && held > 0, "4 Hz guarded: %d, held %d", f, held);
    f = blink(8, 1, &held);
    T_CHECK(f == 3 && held > 0, "8 Hz guarded: %d, held %d", f, held);
    T_CHECK(hold_max < 1000u, "a swing held %u ms", (unsigned)hold_max);
}

/* one band alone is never a region; in a run of two its full swing moves the mean 50 % */
static void test_regions(void)
{
    uint32_t ms;
    int on = 0;
    strobe_init(&S);
    screen(0, 0);
    T_CHECK(strobe_count(&S, 1, 1, 0) == 0, "a one-band region");
    for (ms = 100; ms < 1000; ms += 100) {
        on ^= 1;
        strobe_note(&S, 3, on ? 10000u : 0u);
        strobe_frame(&S, ms);
    }
    T_CHECK(strobe_count(&S, 2, 3, 950) >= 8 && strobe_count(&S, 3, 4, 950) >= 8, "two-band runs count band 3's swings");
    T_CHECK(strobe_count(&S, 0, 1, 950) == 0, "a run without band 3 counts nothing");
    T_CHECK(!strobe_may(&S, 3, 950), "guard: band 3 held");
    T_CHECK(!strobe_may(&S, 0, 950), "guard: band 0 held too (the run 0-3 holds band 3)");
    T_CHECK(strobe_may(&S, 3, 2000), "the window passes: band 3 free after 1 s");
}

/* a 9 % wobble counts nothing; drifting 9 % a step past the anchor counts when it reaches 10 % */
static void test_hysteresis(void)
{
    uint32_t ms;
    int on = 0;
    strobe_init(&S);
    screen(5000, 0);
    for (ms = 50; ms < 3000; ms += 50) {
        on ^= 1;
        strobe_note(&S, 2, on ? 5900u : 5000u);
        strobe_note(&S, 3, on ? 5900u : 5000u);
        strobe_frame(&S, ms);
    }
    T_CHECK(S.flash_max == 0, "9 %% wobble counted %d", S.flash_max);
    strobe_init(&S);
    screen(5000, 0);
    strobe_note(&S, 2, 5900);
    strobe_note(&S, 3, 5900);
    strobe_frame(&S, 100);
    T_CHECK(S.flash_max == 0, "9 %% step counted");
    strobe_note(&S, 2, 6000);
    strobe_note(&S, 3, 6000);
    strobe_frame(&S, 200);
    T_CHECK(S.flash_max == 1, "10 %% from the anchor not counted: %d", S.flash_max);
}

/* the first screen, drawn two bands a frame, is no change */
static void test_prime(void)
{
    int b;
    strobe_init(&S);
    for (b = 0; b < STROBE_BANDS; b += 2) {
        strobe_note(&S, b, 8000);
        strobe_note(&S, b + 1, 3000);
        strobe_frame(&S, (uint32_t)b * 20u);
    }
    T_CHECK(S.flash_max == 0, "the first screen counted %d", S.flash_max);
}

int main(void)
{
    T_RUN(test_steady);
    T_RUN(test_blink);
    T_RUN(test_regions);
    T_RUN(test_hysteresis);
    T_RUN(test_prime);
    return T_EXIT();
}
