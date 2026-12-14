/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only (plan 04-02): the FM voice heard through its pool (NPIQ_FM_VOICES_MAX voices, no engine).
 *
 *   fm_demo DIR [--short]
 *
 * Writes into DIR (24-bit stereo, the same sound on both sides). Every file opens with a 0.6 s probe: operator 1 alone
 * (a sine) on the file's root note and table, which tests/check_fm_wav.py measures within 1 cent. Then:
 *   algos.wav  algorithms 0..7 in order on C3, 1 s each, one patch
 *   bass.wav   a 2-operator bass line (C2 E2 G2 A2, eighths at 120 bpm)
 *   bell.wav   inharmonic ratios (1 : 3.5, 2 : 7.23), long decays: C5, G5, E5
 *   lead.wav   mono-legato: 300 ms glide, vibrato 30 cents at 5.5 Hz after 400 ms
 *   chord.wav  4-note poly chords in the just table (1), DRIFT 15 cents at 0.3 Hz
 *   fb.wav     operator 4 alone, feedback 0 -> 7, one step a second
 *   alias.wav  a bright 2-operator patch (ratio 7, level 99) on C4 C5 C6 C7, without and then with the band cap
 *   expect.json what tests/check_fm_wav.py measures
 * --short: the probes only (make test). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"
#include "../core/npiq.h"
#include "../core/pitch/tuning.h"
#include "../core/voice/fm.h"

#define FS_F  ((double)NPIQ_FS_NUM / (double)NPIQ_FS_DEN)
#define BLOCK 256u
#define QMAX  256

typedef struct {
    uint32_t at;                 /* sample */
    int type;                    /* NPIQ_FM_EV_ON, NPIQ_FM_EV_OFF, or -1: patch */
    uint32_t note, vel;
    const npiq_fm_patch *patch;
} qev;

static npiq_fm fm;
static qev q[QMAX];
static int nq;
static FILE *wav, *json;
static uint32_t frames;
static int json_first = 1, shortrun;
static float gain = 0.5f;
static const char *cur;

static void fail(const char *what)
{
    fprintf(stderr, "fm_demo: %s\n", what);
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

/* queue, relative to the current end of the file, in seconds */
static void on(double t, uint32_t note, uint32_t vel)
{
    if (nq == QMAX) fail("queue full");
    q[nq].at = at_s(t); q[nq].type = NPIQ_FM_EV_ON; q[nq].note = note; q[nq].vel = vel; q[nq].patch = NULL;
    nq++;
}

static void off(double t, uint32_t note)
{
    if (nq == QMAX) fail("queue full");
    q[nq].at = at_s(t); q[nq].type = NPIQ_FM_EV_OFF; q[nq].note = note; q[nq].vel = 0; q[nq].patch = NULL;
    nq++;
}

static void patch_at(double t, const npiq_fm_patch *p)
{
    if (nq == QMAX) fail("queue full");
    q[nq].at = at_s(t); q[nq].type = -1; q[nq].patch = p;
    nq++;
}

static int by_time(const void *a, const void *b)
{
    const qev *x = a, *y = b;
    return x->at < y->at ? -1 : x->at > y->at ? 1 : 0;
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
        npiq_fm_event ev[NPIQ_FM_EV_MAX];
        while (qi < (uint32_t)nq && q[qi].at == frames && q[qi].type < 0)
            npiq_fm_set_patch(&fm, q[qi++].patch);
        /* events inside this block (a patch change cuts the block before it) */
        while (qi + ne < (uint32_t)nq && q[qi + ne].at < frames + k && q[qi + ne].type >= 0 && ne < NPIQ_FM_EV_MAX) {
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
        npiq_fm_render(&fm, ev, ne, k, y);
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

static void base(npiq_fm_patch *p)
{
    uint32_t k;
    memset(p, 0, sizeof *p);
    for (k = 0; k < NPIQ_FM_OPS; k++) {
        p->op[k].coarse = 1;
        p->op[k].level = 99;
        p->op[k].sustain = 99;
        p->op[k].release = 80;
    }
    p->level = 99;
    p->alg = 7;
    p->pmod.drift_rate = 30;
    p->pmod.vib_rate = 550;
    p->pmod.seed = 1;
}

/* the probe: operator 1 alone on `note` in `table`; 0.6 s, measured 0.15..0.55 s */
static void probe(uint32_t note, uint32_t table)
{
    static npiq_fm_patch p;
    double t = now();
    base(&p);
    p.op[1].level = p.op[2].level = p.op[3].level = 0;
    p.op[0].attack = 5;
    p.table = (uint8_t)table;
    npiq_fm_init(&fm, NPIQ_FM_VOICES_MAX, &p, NULL, 1);
    gain = 0.5f;
    on(0.0, note, 127);
    off(0.55, note);
    run(0.6);
    expect(t + 0.15, t + 0.5, 440.0 * pow(2.0, npiq_pitch_cents(npiq_tuning_get(NULL, table), 0, note, 0.0f) / 1200.0),
           1.0, "note");
}

static void sound(double t0, double t1)
{
    expect(t0, t1, 0.0, 0.0, "sound");
}

static void algos(void)
{
    static npiq_fm_patch p[NPIQ_FM_ALGS];
    uint32_t a;
    double t0 = now();
    for (a = 0; a < NPIQ_FM_ALGS; a++) {
        base(&p[a]);
        p[a].alg = (uint8_t)a;
        p[a].fb = 3;
        p[a].op[0].level = 99; p[a].op[0].decay = 1500; p[a].op[0].sustain = 80;
        p[a].op[1].coarse = 2; p[a].op[1].level = 80; p[a].op[1].decay = 600; p[a].op[1].sustain = 60;
        p[a].op[2].coarse = 3; p[a].op[2].level = 72; p[a].op[2].decay = 400; p[a].op[2].sustain = 50;
        p[a].op[3].coarse = 1; p[a].op[3].detune = 7; p[a].op[3].level = 75; p[a].op[3].decay = 900;
        p[a].op[3].sustain = 60;
        p[a].bandlimit = 1;
    }
    npiq_fm_init(&fm, NPIQ_FM_VOICES_MAX, &p[0], NULL, 2);
    gain = 0.45f;
    for (a = 0; a < NPIQ_FM_ALGS; a++) {
        patch_at((double)a, &p[a]);
        on((double)a + 0.001, 48, 110);
        off((double)a + 0.8, 48);
    }
    run(8.2);
    for (a = 0; a < NPIQ_FM_ALGS; a++)
        sound(t0 + a + 0.1, t0 + a + 0.7);
}

static void bass(void)
{
    static npiq_fm_patch p;
    static const uint8_t line[] = { 36, 36, 40, 36, 43, 36, 45, 43, 36, 36, 40, 36, 43, 45, 43, 40 };
    uint32_t i;
    double t0 = now();
    base(&p);
    p.alg = 0;
    p.op[2].level = p.op[3].level = 0;
    p.op[0].coarse = 0;                 /* 0.5 */
    p.op[0].decay = 900; p.op[0].sustain = 70; p.op[0].release = 60;
    p.op[1].coarse = 0; p.op[1].level = 86; p.op[1].decay = 250; p.op[1].sustain = 45; p.op[1].vel_sens = 4;
    p.bandlimit = 1;
    npiq_fm_init(&fm, NPIQ_FM_VOICES_MAX, &p, NULL, 3);
    gain = 0.5f;
    for (i = 0; i < sizeof line; i++) {
        on(0.25 * i, line[i], i % 2 ? 90 : 120);
        off(0.25 * i + 0.2, line[i]);
    }
    run(4.3);
    sound(t0 + 0.05, t0 + 3.9);
}

static void bell(void)
{
    static npiq_fm_patch p;
    static const uint8_t notes[] = { 72, 79, 76 };
    uint32_t i;
    double t0 = now();
    base(&p);
    p.alg = 4;                          /* 2 > [1], 4 > [3] */
    p.op[0].decay = 4000; p.op[0].sustain = 0; p.op[0].release = 2500;
    p.op[1].coarse = 3; p.op[1].fine = 50; p.op[1].level = 82; p.op[1].decay = 1800; p.op[1].sustain = 0;
    p.op[2].coarse = 2; p.op[2].level = 85; p.op[2].decay = 2500; p.op[2].sustain = 0; p.op[2].release = 2000;
    p.op[3].coarse = 7; p.op[3].fine = 23; p.op[3].level = 70; p.op[3].decay = 900; p.op[3].sustain = 0;
    p.bandlimit = 1;
    npiq_fm_init(&fm, NPIQ_FM_VOICES_MAX, &p, NULL, 4);
    gain = 0.4f;
    for (i = 0; i < sizeof notes; i++) {
        on(2.5 * i, notes[i], 110);
        off(2.5 * i + 0.3, notes[i]);
    }
    run(9.0);
    for (i = 0; i < sizeof notes; i++)
        sound(t0 + 2.5 * i + 0.05, t0 + 2.5 * i + 1.5);
}

static void lead(void)
{
    static npiq_fm_patch p;
    double t0 = now();
    base(&p);
    p.mode = NPIQ_FM_MONO;
    p.alg = 0;
    p.fb = 5;
    p.op[0].attack = 15; p.op[0].release = 200;
    p.op[1].coarse = 1; p.op[1].level = 74;
    p.op[2].coarse = 2; p.op[2].level = 62;
    p.op[3].coarse = 1; p.op[3].level = 58;
    p.pmod.glide_ms = 300;
    p.pmod.vib_depth = 30;
    p.pmod.vib_rate = 550;
    p.pmod.vib_delay_ms = 400;
    p.pmod.drift_depth = 5;
    p.bandlimit = 1;
    npiq_fm_init(&fm, NPIQ_FM_VOICES_MAX, &p, NULL, 5);
    gain = 0.45f;
    on(0.0, 57, 110);                   /* A3 */
    on(1.0, 60, 110);                   /* C4, legato */
    on(2.0, 64, 110);                   /* E4, legato */
    off(3.0, 64);                       /* back to C4 */
    off(3.6, 60);                       /* back to A3 */
    off(4.4, 57);
    on(4.8, 62, 110);                   /* D4, fresh */
    off(6.0, 62);
    run(6.6);
    sound(t0 + 0.1, t0 + 4.3);
    sound(t0 + 4.9, t0 + 5.9);
}

static void chord(void)
{
    static npiq_fm_patch p;
    static const uint8_t c1[] = { 60, 64, 67, 72 }, c2[] = { 57, 60, 64, 69 };
    uint32_t i;
    double t0 = now();
    base(&p);
    p.alg = 5;                          /* 4 > [1], [2], [3] */
    p.table = 1;                        /* 5-limit just */
    p.op[0].attack = 20; p.op[0].release = 600;
    p.op[1].coarse = 2; p.op[1].level = 70; p.op[1].release = 600;
    p.op[2].coarse = 1; p.op[2].detune = 4; p.op[2].level = 80; p.op[2].release = 600;
    p.op[3].coarse = 1; p.op[3].level = 60; p.op[3].decay = 1200; p.op[3].sustain = 40;
    p.pmod.drift_depth = 15;
    p.pmod.drift_rate = 30;
    p.bandlimit = 1;
    npiq_fm_init(&fm, NPIQ_FM_VOICES_MAX, &p, NULL, 6);
    gain = 0.2f;
    for (i = 0; i < 4; i++) {
        on(0.0 + 0.01 * i, c1[i], 100);
        off(4.0, c1[i]);
        on(4.5 + 0.01 * i, c2[i], 100);
        off(8.5, c2[i]);
    }
    run(9.5);
    sound(t0 + 0.2, t0 + 3.9);
    sound(t0 + 4.7, t0 + 8.4);
}

static void fbsteps(void)
{
    static npiq_fm_patch p[NPIQ_FM_FB_MAX + 1];
    uint32_t k;
    double t0 = now();
    for (k = 0; k <= NPIQ_FM_FB_MAX; k++) {
        base(&p[k]);
        p[k].op[0].level = p[k].op[1].level = p[k].op[2].level = 0;
        p[k].fb = (uint8_t)k;
    }
    npiq_fm_init(&fm, NPIQ_FM_VOICES_MAX, &p[0], NULL, 7);
    gain = 0.5f;
    for (k = 0; k <= NPIQ_FM_FB_MAX; k++) {
        patch_at((double)k, &p[k]);
        on((double)k + 0.001, 45, 127);
        off((double)k + 0.9, 45);
    }
    run(8.2);
    for (k = 0; k <= NPIQ_FM_FB_MAX; k++)
        sound(t0 + k + 0.1, t0 + k + 0.8);
}

static void alias(void)
{
    static npiq_fm_patch p[2];
    uint32_t c, i;
    double t0 = now();
    for (c = 0; c < 2; c++) {
        base(&p[c]);
        p[c].alg = 0;
        p[c].op[2].level = p[c].op[3].level = 0;
        p[c].op[1].coarse = 7;
        p[c].bandlimit = (uint8_t)c;
    }
    npiq_fm_init(&fm, NPIQ_FM_VOICES_MAX, &p[0], NULL, 8);
    gain = 0.4f;
    for (c = 0; c < 2; c++) {
        patch_at(3.6 * c, &p[c]);
        for (i = 0; i < 4; i++) {
            on(3.6 * c + 0.8 * i + 0.001, 60u + 12u * i, 127);
            off(3.6 * c + 0.8 * i + 0.7, 60u + 12u * i);
        }
    }
    run(7.4);
    for (c = 0; c < 2; c++)
        for (i = 0; i < 4; i++)
            sound(t0 + 3.6 * c + 0.8 * i + 0.05, t0 + 3.6 * c + 0.8 * i + 0.6);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; uint32_t note, table; void (*body)(void); } demos[] = {
        { "algos.wav", 48, 0, algos }, { "bass.wav", 36, 0, bass }, { "bell.wav", 72, 0, bell },
        { "lead.wav", 57, 0, lead }, { "chord.wav", 64, 1, chord }, { "fb.wav", 45, 0, fbsteps },
        { "alias.wav", 60, 0, alias },
    };
    char path[512];
    size_t i;
    if (argc < 2) {
        fprintf(stderr, "usage: fm_demo DIR [--short]\n");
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
    fputs("\n]\n", json);
    fclose(json);
    return 0;
}
