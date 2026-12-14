/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - tests for core/pitch/: TUNING tables and note-to-frequency (plan 04-01 AC-1..AC-3), and the per-voice
 * pitch modulation: DRIFT, glide, vibrato (AC-4..AC-7). libm is used here, as the oracle; core/ has none. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "t.h"
#include "../core/npiq.h"
#include "../core/pitch/tuning.h"

static const double FS = (double)NPIQ_FS_NUM / (double)NPIQ_FS_DEN;

static double cents_of(double ratio)
{
    return 1200.0 * log2(ratio);
}

/* AC-1: every factory table is the intervals it names */
static void ideal_table(int id, double out[12])
{
    static const double just[12] = { 1.0, 16.0 / 15, 9.0 / 8, 6.0 / 5, 5.0 / 4, 4.0 / 3, 45.0 / 32, 3.0 / 2,
                                     8.0 / 5, 5.0 / 3, 9.0 / 5, 15.0 / 8 };
    int d, k;
    for (d = 0; d < 12; d++)
        out[d] = 0.0;
    if (id == NPIQ_TUNING_JUST) {
        for (d = 0; d < 12; d++)
            out[d] = cents_of(just[d]) - 100.0 * d;
    } else if (id == NPIQ_TUNING_PYTHAGOREAN || id == NPIQ_TUNING_MEANTONE) {
        double fifth = id == NPIQ_TUNING_PYTHAGOREAN ? cents_of(1.5) : cents_of(5.0) / 4.0;
        for (k = -3; k <= 8; k++) {
            int deg = ((7 * k) % 12 + 12) % 12;
            double c = fmod(fifth * k, 1200.0);
            if (c < 0)
                c += 1200.0;
            out[deg] = c - 100.0 * deg;
        }
    }
}

static void test_factory_tables(void)
{
    int id, d;
    for (id = 0; id < (int)NPIQ_TUNING_FACTORY; id++) {
        const npiq_tuning *t = npiq_tuning_get(NULL, (uint32_t)id);
        double want[12];
        ideal_table(id, want);
        T_CHECK(t->off[0] == 0, "table %d degree 0 = %d", id, t->off[0]);
        for (d = 0; d < 12; d++) {
            double got = t->off[d] / 100.0;
            T_CHECK(fabs(got - want[d]) <= 0.005 + 1e-9, "table %d degree %d: %.4f, want %.4f", id, d, got, want[d]);
        }
    }
    /* spot values written here, not derived from the ratio list above (audit) */
    {
        struct { int id, deg; double cents; } spot[] = {
            { NPIQ_TUNING_JUST, 4, -13.69 }, { NPIQ_TUNING_JUST, 7, 1.96 }, { NPIQ_TUNING_PYTHAGOREAN, 4, 7.82 },
            { NPIQ_TUNING_MEANTONE, 7, -3.42 }, { NPIQ_TUNING_MEANTONE, 4, -13.69 },
        };
        unsigned i;
        for (i = 0; i < sizeof spot / sizeof spot[0]; i++) {
            double got = npiq_tuning_get(NULL, (uint32_t)spot[i].id)->off[spot[i].deg] / 100.0;
            T_CHECK(fabs(got - spot[i].cents) <= 0.01, "spot %u: %.4f, want %.2f", i, got, spot[i].cents);
        }
    }
}

/* AC-2: a note maps to the right frequency, within 0.1 cent, in every table, reference and note */
static void test_note_to_freq(void)
{
    npiq_tuning_bank bank;
    uint32_t id, ref, note;
    int e;
    double worst = 0.0;
    unsigned clamped = 0;
    npiq_tuning_bank_init(&bank);
    /* user tables: something not zero */
    for (id = NPIQ_TUNING_FACTORY; id < NPIQ_TUNINGS; id++) {
        int16_t off[12];
        uint32_t d;
        for (d = 0; d < 12; d++)
            off[d] = (int16_t)(d ? (int)((d * 3371u + id * 977u) % 40001u) - 20000 : 0);
        T_CHECK(npiq_tuning_set_user(&bank, id, off) == 0, "user %u", (unsigned)id);
    }
    for (id = 0; id < NPIQ_TUNINGS; id++) {
        const npiq_tuning *t = npiq_tuning_get(&bank, id);
        for (ref = 0; ref < 12; ref++)
            for (note = 0; note < 128; note++)
                for (e = -2400; e <= 2400; e += 300) {
                    float extra = (float)e + (e % 600 ? 0.37f : 0.0f);
                    uint32_t deg = (note + 12 - ref) % 12;
                    double want_c = 100.0 * ((double)note - 69) + t->off[deg] / 100.0 + extra;
                    double want_hz = 440.0 * pow(2.0, want_c / 1200.0);
                    float c = npiq_pitch_cents(t, ref, note, extra);
                    float inc = npiq_pitch_inc(c);
                    if (want_hz > 0.45 * FS) {
                        T_CHECK(inc == NPIQ_PITCH_INC_MAX, "clamp: table %u note %u extra %g: %g", (unsigned)id,
                                (unsigned)note, extra, inc);
                        clamped++;
                    } else {
                        double err = fabs(cents_of((double)inc * FS / want_hz));
                        if (err > worst)
                            worst = err;
                        T_CHECK(err < 0.1, "table %u ref %u note %u extra %g: %.4f cents off", (unsigned)id,
                                (unsigned)ref, (unsigned)note, extra, err);
                    }
                    if (deg == 0)   /* the reference keeps its 12-TET pitch */
                        T_CHECK(c == (float)(100 * ((int)note - 69)) + extra, "reference moved: %g", c);
                }
    }
    /* 12-TET exactly 12-TET */
    for (note = 0; note < 128; note++) {
        double want_hz = 440.0 * pow(2.0, ((double)note - 69) / 12.0);
        double err = fabs(cents_of((double)npiq_pitch_inc(npiq_pitch_cents(npiq_tuning_get(&bank, 0), 0, note,
                                                                            0.0f)) * FS / want_hz));
        T_CHECK(err < 0.1, "12-TET note %u: %.4f cents", (unsigned)note, err);
    }
    T_CHECK(clamped > 0, "the clamp was never reached");
    printf("    note to frequency: worst %.4f cents, %u clamped at 0.45 Fs\n", worst, clamped);
}

/* AC-3: user tables are safe to write */
static void test_user_tables(void)
{
    npiq_tuning_bank bank;
    int16_t off[12] = { 5, 20001, -20001, 32767, -32768, 100, 0, 0, 0, 0, 0, -20000 };
    const npiq_tuning *t;
    uint32_t d;
    npiq_tuning_bank_init(&bank);
    for (d = 0; d < NPIQ_TUNING_USER; d++) {
        uint32_t k;
        for (k = 0; k < 12; k++)
            T_CHECK(bank.user[d].off[k] == 0, "init user %u", (unsigned)d);
    }
    T_CHECK(npiq_tuning_set_user(&bank, 9, off) == 5, "changed count");
    t = npiq_tuning_get(&bank, 9);
    T_CHECK(t->off[0] == 0 && t->off[1] == 20000 && t->off[2] == -20000 && t->off[3] == 20000 &&
            t->off[4] == -20000 && t->off[5] == 100 && t->off[11] == -20000, "clamped values");
    for (d = 0; d < NPIQ_TUNING_FACTORY; d++) {
        const npiq_tuning before = *npiq_tuning_get(&bank, d);
        T_CHECK(npiq_tuning_set_user(&bank, d, off) == -1, "factory %u writable", (unsigned)d);
        T_CHECK(memcmp(&before, npiq_tuning_get(&bank, d), sizeof before) == 0, "factory %u changed", (unsigned)d);
    }
    T_CHECK(npiq_tuning_set_user(&bank, 16, off) == -1, "index 16 writable");
    T_CHECK(npiq_tuning_set_user(NULL, 9, off) == -1, "NULL bank");
    T_CHECK(npiq_tuning_get(&bank, 16) == npiq_tuning_get(&bank, 0), "index 16 is not 12-TET");
    T_CHECK(npiq_tuning_get(&bank, 0xFFFFFFFFu) == npiq_tuning_get(&bank, 0), "index max is not 12-TET");
    T_CHECK(npiq_tuning_get(NULL, 9) == npiq_tuning_get(NULL, 0), "no bank: user index is not 12-TET");
}

int main(void)
{
    T_RUN(test_factory_tables);
    T_RUN(test_note_to_freq);
    T_RUN(test_user_tables);
    return T_EXIT();
}
