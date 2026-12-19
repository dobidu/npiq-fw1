/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only (plan 04-04): the CLOUD voice heard through its pool (NPIQ_CLOUD_VOICES_MAX voices, no
 * engine).
 *
 *   cloud_demo DIR [--short]
 *
 * Writes into DIR (24-bit stereo, the same sound on both sides). Every file opens with a 0.6 s probe: one saw, filter
 * open, no DRIFT, on the file's root note, which tests/check_cloud_wav.py measures within 1 cent. Then:
 *   chord_saw.wav    pad chords, 3 saws 18 cents wide (factory WARM)
 *   chord_pulse.wav  pad chords, 2 pulses at 30 % (factory GLASS)
 *   spread.wav       one note with 4 saws, the spread 0, 10, 20, 30, 40, 50 cents, a note each
 *   drift.wav        a chord with DRIFT 0, then the same chord with DRIFT 30 cents
 *   filter.wav       a resonant filter (reso 85) swept up 5 octaves by its envelope and back down
 *   slow.wav         4 s attack, 6 s release
 *   glide.wav        a line on 2 voices, each gliding 400 ms from its own last note
 *   methods.wav      saws on C5, C6, C7: the table method, then PolyBLEP
 *   golden.wav       10 s, both methods, both waves, steals and all_off: its sha256 is the cloud_demo golden
 *   expect.json      what tests/check_cloud_wav.py measures
 * --short: the probes and golden.wav only (make test). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"
#include "../core/npiq.h"
#include "../core/pitch/tuning.h"
#include "../core/voice/cloud.h"
#include "../core/voice/cloud_patches.h"

#define FS_F  ((double)NPIQ_FS_NUM / (double)NPIQ_FS_DEN)
#define BLOCK 256u
#define QMAX  256

typedef struct {
    uint32_t at;                 /* sample */
    int type;                    /* NPIQ_CLOUD_EV_*, or -1: patch, -2: method */
    uint32_t note, vel;
    const npiq_cloud_patch *patch;
} qev;

static npiq_cloud cl;
static qev q[QMAX];
static int nq;
static FILE *wav, *json;
static uint32_t frames;
static int json_first = 1, shortrun;
static float gain = 0.5f;
static const char *cur;

static void fail(const char *what)
{
    fprintf(stderr, "cloud_demo: %s\n", what);
    exit(1);
}

static void wav_open(const char *dir, const char *name)
{
    char path[512];
    uint8_t h[WAV_HEADER_BYTES];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    wav = fopen(path, "wb");
    if (!wav) {
        perror(path);
        exit(1);
    }
    memset(h, 0, sizeof h);
    fwrite(h, 1, sizeof h, wav);
    frames = 0;
    nq = 0;
    cur = name;
}

static void wav_close(void)
{
    uint8_t h[WAV_HEADER_BYTES];
    wav_header(h, frames, NPIQ_FS_NOMINAL);
    fseek(wav, 0, SEEK_SET);
    fwrite(h, 1, sizeof h, wav);
    fclose(wav);
}

static uint32_t at_s(double t)
{
    return frames + (uint32_t)(t * FS_F + 0.5);
}

static void push(double t, int type, uint32_t note, uint32_t vel, const npiq_cloud_patch *p)
{
    if (nq == QMAX) fail("queue full");
    q[nq].at = at_s(t); q[nq].type = type; q[nq].note = note; q[nq].vel = vel; q[nq].patch = p;
    nq++;
}

static void on(double t, uint32_t note, uint32_t vel) { push(t, NPIQ_CLOUD_EV_ON, note, vel, NULL); }
static void off(double t, uint32_t note) { push(t, NPIQ_CLOUD_EV_OFF, note, 0, NULL); }
static void patch_at(double t, const npiq_cloud_patch *p) { push(t, -1, 0, 0, p); }
static void method_at(double t, uint32_t m) { push(t, -2, m, 0, NULL); }

static int by_time(const void *a, const void *b)
{
    const qev *x = a, *y = b;
    if (x->at != y->at)
        return x->at < y->at ? -1 : 1;
    return x < y ? -1 : x > y;   /* stable: queue order within a sample */
}

/* render `secs` seconds, applying the queued events at their samples */
static void run(double secs)
{
    uint32_t end = at_s(secs), qi = 0;
    qsort(q, (size_t)nq, sizeof *q, by_time);
    while (frames < end) {
        uint32_t k = end - frames < BLOCK ? end - frames : BLOCK, i, ne = 0;
        float y[BLOCK];
        int32_t s[2 * BLOCK];
        uint8_t b[6 * BLOCK];
        npiq_cloud_event ev[NPIQ_CLOUD_EV_MAX];
        while (qi < (uint32_t)nq && q[qi].at == frames && q[qi].type < 0) {
            if (q[qi].type == -1)
                npiq_cloud_set_patch(&cl, q[qi].patch);
            else
                npiq_cloud_set_method(&cl, q[qi].note);
            qi++;
        }
        while (qi + ne < (uint32_t)nq && q[qi + ne].at < frames + k && q[qi + ne].type >= 0 &&
               ne < NPIQ_CLOUD_EV_MAX) {
            memset(&ev[ne], 0, sizeof ev[ne]);
            ev[ne].offset = (uint16_t)(q[qi + ne].at - frames);
            ev[ne].type = (uint8_t)q[qi + ne].type;
            ev[ne].note = (uint8_t)q[qi + ne].note;
            ev[ne].vel = (uint8_t)q[qi + ne].vel;
            ne++;
        }
        if (qi + ne < (uint32_t)nq && q[qi + ne].at < frames + k)
            k = q[qi + ne].at - frames;
        qi += ne;
        memset(y, 0, sizeof y);
        npiq_cloud_render(&cl, ev, ne, k, y);
        for (i = 0; i < k; i++) {
            float x = y[i] * gain;
            if (!isfinite(x) || fabsf(x) >= 1.0f)
                fail("a sample is not finite or clips");
            s[2 * i] = s[2 * i + 1] = (int32_t)(x * 8388607.0f);
        }
        wav_pack24(b, s, 2 * k);
        fwrite(b, 1, 6 * k, wav);
        frames += k;
    }
    nq = 0;
}

static void expect(double t0, double t1, double hz, double tol, const char *kind)
{
    fprintf(json, "%s\n  {\"file\": \"%s\", \"t0\": %.6f, \"t1\": %.6f, \"hz\": %.6f, \"tol\": %.2f, \"kind\": \"%s\"}",
            json_first ? "" : ",", cur, t0, t1, hz, tol, kind);
    json_first = 0;
}

static double now(void)
{
    return (double)frames / FS_F;
}

static void sound(double t0, double t1)
{
    expect(t0, t1, 0.0, 0.0, "sound");
}

static void base(npiq_cloud_patch *p)
{
    npiq_cloud_patch_init(p);
    p->amp.attack = 5;
    p->amp.release = 200;
    p->pmod.drift_rate = 30;
    p->pmod.vib_rate = 450;
    p->pmod.seed = 1;
}

/* the probe: one saw on `note` in `table`, filter open, no DRIFT; 0.6 s, measured 0.15..0.5 s */
static void probe(uint32_t note, uint32_t table)
{
    static npiq_cloud_patch p;
    double t = now();
    base(&p);
    p.table = (uint8_t)table;
    npiq_cloud_init(&cl, NPIQ_CLOUD_VOICES_MAX, &p, NULL, 1);
    gain = 0.4f;
    on(0.0, note, 127);
    off(0.55, note);
    run(0.6);
    expect(t + 0.15, t + 0.5,
           440.0 * pow(2.0, npiq_pitch_cents(npiq_tuning_get(NULL, table), 0, note, 0.0f) / 1200.0), 1.0, "note");
}

static void chords(const npiq_cloud_patch *p, uint32_t seed, float g)
{
    static const uint8_t c1[] = { 48, 55, 60, 64 }, c2[] = { 45, 52, 57, 60 }, c3[] = { 41, 48, 53, 57 };
    const uint8_t *cs[] = { c1, c2, c3 };
    uint32_t c, i;
    double t0 = now();
    npiq_cloud_init(&cl, NPIQ_CLOUD_VOICES_MAX, p, NULL, seed);
    gain = g;
    for (c = 0; c < 3; c++)
        for (i = 0; i < 4; i++) {
            on(4.0 * c + 0.01 * i, cs[c][i], 100);
            off(4.0 * c + 3.2, cs[c][i]);
        }
    run(15.0);
    for (c = 0; c < 3; c++)
        sound(t0 + 4.0 * c + 1.0, t0 + 4.0 * c + 3.0);
}

static void chord_saw(void) { chords(&npiq_cloud_factory[NPIQ_CLOUD_P_WARM], 2, 0.25f); }
static void chord_pulse(void) { chords(&npiq_cloud_factory[NPIQ_CLOUD_P_GLASS], 3, 0.2f); }

static void spread(void)
{
    static npiq_cloud_patch p[6];
    uint32_t i;
    double t0 = now();
    for (i = 0; i < 6; i++) {
        base(&p[i]);
        p[i].osc = 4;
        p[i].spread = (uint8_t)(10u * i);
        p[i].cutoff = 96;
        p[i].amp.attack = 100;
        p[i].amp.release = 300;
    }
    npiq_cloud_init(&cl, NPIQ_CLOUD_VOICES_MAX, &p[0], NULL, 4);
    gain = 0.3f;
    for (i = 0; i < 6; i++) {
        patch_at(2.0 * i, &p[i]);
        on(2.0 * i + 0.001, 57, 110);
        off(2.0 * i + 1.6, 57);
    }
    run(12.0);
    for (i = 0; i < 6; i++)
        sound(t0 + 2.0 * i + 0.2, t0 + 2.0 * i + 1.5);
}

static void drift(void)
{
    static npiq_cloud_patch p[2];
    static const uint8_t c[] = { 50, 57, 62, 65 };
    uint32_t k, i;
    double t0 = now();
    for (k = 0; k < 2; k++) {
        base(&p[k]);
        p[k].osc = 2;
        p[k].spread = 10;
        p[k].cutoff = 90;
        p[k].amp.attack = 300;
        p[k].amp.release = 800;
        p[k].pmod.drift_depth = (uint8_t)(30u * k);
        p[k].pmod.drift_rate = 40;
    }
    npiq_cloud_init(&cl, NPIQ_CLOUD_VOICES_MAX, &p[0], NULL, 5);
    gain = 0.2f;
    for (k = 0; k < 2; k++) {
        patch_at(6.0 * k, &p[k]);
        for (i = 0; i < 4; i++) {
            on(6.0 * k + 0.01 + 0.01 * i, c[i], 100);
            off(6.0 * k + 4.8, c[i]);
        }
    }
    run(12.0);
    sound(t0 + 0.5, t0 + 4.5);
    sound(t0 + 6.5, t0 + 10.5);
}

static void filter(void)
{
    static npiq_cloud_patch p;
    double t0 = now();
    base(&p);
    p.osc = 3;
    p.spread = 14;
    p.cutoff = 36;
    p.reso = 85;
    p.fenv = 60;
    p.flt.attack = 4000;
    p.flt.decay = 4000;
    p.flt.sustain = 0;
    p.amp.attack = 50;
    p.amp.release = 1000;
    npiq_cloud_init(&cl, NPIQ_CLOUD_VOICES_MAX, &p, NULL, 6);
    gain = 0.06f;
    on(0.0, 36, 110);
    on(0.01, 43, 110);
    off(8.5, 36);
    off(8.5, 43);
    run(10.0);
    sound(t0 + 0.5, t0 + 8.0);
}

static void slow(void)
{
    static npiq_cloud_patch p;
    double t0 = now();
    base(&p);
    p.osc = 3;
    p.spread = 20;
    p.cutoff = 80;
    p.amp.attack = 4000;
    p.amp.release = 6000;
    p.pmod.drift_depth = 10;
    npiq_cloud_init(&cl, NPIQ_CLOUD_VOICES_MAX, &p, NULL, 7);
    gain = 0.25f;
    on(0.0, 52, 100);
    on(0.0, 59, 100);
    on(0.0, 64, 100);
    off(6.0, 52);
    off(6.0, 59);
    off(6.0, 64);
    run(13.0);
    sound(t0 + 1.0, t0 + 9.0);
}

static void glide(void)
{
    static npiq_cloud_patch p;
    static const uint8_t line[] = { 60, 67, 63, 70, 58, 65, 62, 69 };
    uint32_t i;
    double t0 = now();
    base(&p);
    p.osc = 2;
    p.spread = 12;
    p.cutoff = 84;
    p.amp.attack = 60;
    p.amp.release = 400;
    p.pmod.glide_ms = 400;
    npiq_cloud_init(&cl, 2, &p, NULL, 8);
    gain = 0.3f;
    for (i = 0; i < sizeof line; i++) {
        on(0.8 * i, line[i], 100);
        off(0.8 * i + 1.4, line[i]);
    }
    run(8.5);
    sound(t0 + 0.2, t0 + 6.5);
}

static void methods(void)
{
    static npiq_cloud_patch p;
    uint32_t m, i;
    double t0 = now();
    base(&p);
    p.amp.release = 100;
    npiq_cloud_init(&cl, NPIQ_CLOUD_VOICES_MAX, &p, NULL, 9);
    gain = 0.3f;
    for (m = 0; m < 2; m++) {
        method_at(3.6 * m, m);
        for (i = 0; i < 3; i++) {
            on(3.6 * m + 1.1 * i + 0.001, 72u + 12u * i, 127);
            off(3.6 * m + 1.1 * i + 0.9, 72u + 12u * i);
        }
    }
    run(7.4);
    for (m = 0; m < 2; m++)
        for (i = 0; i < 3; i++)
            sound(t0 + 3.6 * m + 1.1 * i + 0.1, t0 + 3.6 * m + 1.1 * i + 0.8);
}

/* the golden: 10 s, a fixed seed; both methods, both waves, a moving filter, DRIFT, glide, steals and all_off */
static void golden(void)
{
    static npiq_cloud_patch p[2];
    uint32_t i;
    for (i = 0; i < 2; i++) {
        base(&p[i]);
        p[i].wave = (uint8_t)i;
        p[i].width = 35;
        p[i].osc = 3;
        p[i].spread = 22;
        p[i].cutoff = 70;
        p[i].reso = 60;
        p[i].fenv = 30;
        p[i].key = 50;
        p[i].amp.attack = 40; p[i].amp.decay = 600; p[i].amp.sustain = 70; p[i].amp.release = 900;
        p[i].flt.attack = 300; p[i].flt.decay = 900; p[i].flt.sustain = 30; p[i].flt.release = 700;
        p[i].vel_sens = 3;
        p[i].pmod.drift_depth = 18;
        p[i].pmod.drift_rate = 60;
        p[i].pmod.glide_ms = 150;
        p[i].pmod.vib_depth = 12;
        p[i].pmod.vib_delay_ms = 300;
    }
    npiq_cloud_init(&cl, NPIQ_CLOUD_VOICES_MAX, &p[0], NULL, 0x636C6F75u);
    gain = 0.1f;
    for (i = 0; i < 20; i++) {
        double t = 0.23 * i + 0.0007 * i * i;
        uint32_t note = 40u + (i * 7u) % 31u;
        if (i == 5) method_at(t - 0.01, NPIQ_CLOUD_BLEP);
        if (i == 10) patch_at(t - 0.01, &p[1]);
        if (i == 15) method_at(t - 0.01, NPIQ_CLOUD_TABLE);
        on(t, note, 30u + (i * 37u) % 97u);
        off(t + 0.4 + 0.05 * (i % 5), note);
    }
    push(6.5, NPIQ_CLOUD_EV_ALL_OFF, 0, 0, NULL);
    on(7.0, 45, 120);
    on(7.0, 52, 120);
    on(7.0, 57, 120);
    on(7.0, 64, 120);
    on(7.5, 69, 120);   /* a fifth note on 4 voices: a steal */
    off(9.0, 45);
    off(9.0, 52);
    off(9.0, 57);
    off(9.0, 64);
    off(9.0, 69);
    run(10.0);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; uint32_t note, table; void (*body)(void); } demos[] = {
        { "chord_saw.wav", 48, 0, chord_saw }, { "chord_pulse.wav", 48, 0, chord_pulse },
        { "spread.wav", 57, 0, spread }, { "drift.wav", 50, 1, drift }, { "filter.wav", 36, 0, filter },
        { "slow.wav", 52, 0, slow }, { "glide.wav", 60, 0, glide }, { "methods.wav", 72, 0, methods },
    };
    char path[512];
    size_t i;
    if (argc < 2) {
        fprintf(stderr, "usage: cloud_demo DIR [--short]\n");
        return 2;
    }
    shortrun = argc > 2 && strcmp(argv[2], "--short") == 0;
    snprintf(path, sizeof path, "%s/expect.json", argv[1]);
    json = fopen(path, "w");
    if (!json) {
        perror(path);
        return 1;
    }
    fputc('[', json);
    for (i = 0; i < sizeof demos / sizeof demos[0]; i++) {
        wav_open(argv[1], demos[i].name);
        probe(demos[i].note, demos[i].table);
        if (!shortrun)
            demos[i].body();
        wav_close();
    }
    wav_open(argv[1], "golden.wav");
    golden();
    wav_close();
    fputs("\n]\n", json);
    fclose(json);
    return 0;
}
