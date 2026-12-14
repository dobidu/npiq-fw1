/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only (plan 04-01): the pitch core heard through a test sine probe (not an engine).
 *
 *   pitch_demo DIR [--short]
 *
 * Writes into DIR:
 *   scale_0.wav .. scale_3.wav  C-major scale C4..C5 up and down, then the chords C-E-G and A-C-E, in factory tables
 *                               0-3 (reference C); 4-7 equal table 0 until Carlos defines them
 *   drift.wav                   A3 held, DRIFT 10, 30, 60 cents at 0.3 Hz, 8 s each
 *   glide.wav                   A2, a 2 s legato glide to A3, back to A2
 *   vibrato.wav                 A3, C4, E4, A4: vibrato 25 cents, 5.5 Hz, delay 600 ms
 *   expect.json                 what tests/check_pitch_wav.py measures
 * --short: only the scales (make test). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wav.h"
#include "../core/npiq.h"
#include "../core/util/dspmath.h"
#include "../core/pitch/tuning.h"
#include "../core/pitch/pmod.h"

#define FS_F    ((double)NPIQ_FS_NUM / (double)NPIQ_FS_DEN)
#define MAXV    4
#define CHUNK   256u

typedef struct {
    npiq_pmod pm[MAXV];
    float ph[MAXV];
    int on[MAXV];
} probe;

static double pow2c(double cents);
static FILE *wav;
static uint32_t frames;
static FILE *json;
static int json_first = 1;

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
}

static void wav_close(void)
{
    uint8_t h[WAV_HEADER_BYTES];
    wav_header(h, frames, NPIQ_FS_NOMINAL);
    fseek(wav, 0, SEEK_SET);
    fwrite(h, 1, sizeof h, wav);
    fclose(wav);
}

/* render `secs` seconds of the probe's sounding voices, a 5 ms fade at each end of the span */
static void render(probe *p, double secs)
{
    uint32_t n = (uint32_t)(secs * FS_F + 0.5), done = 0, fade = (uint32_t)(0.005 * FS_F);
    float inc[MAXV][CHUNK];
    while (done < n) {
        uint32_t k = n - done > CHUNK ? CHUNK : n - done, i, v;
        int32_t s[2 * CHUNK];
        uint8_t b[6 * CHUNK];
        for (v = 0; v < MAXV; v++)
            if (p->on[v])
                npiq_pmod_run_inc(&p->pm[v], k, inc[v]);
        for (i = 0; i < k; i++) {
            float x = 0.0f, g = 1.0f;
            uint32_t t = done + i;
            if (t < fade)
                g = (float)t / (float)fade;
            else if (n - t < fade)
                g = (float)(n - t) / (float)fade;
            for (v = 0; v < MAXV; v++)
                if (p->on[v]) {
                    p->ph[v] = npiq_wrap1(p->ph[v] + inc[v][i]);
                    x += 0.25f * npiq_sin_turn(p->ph[v]);
                }
            s[2 * i] = s[2 * i + 1] = (int32_t)(x * g * 8388607.0f);
        }
        wav_pack24(b, s, 2 * k);
        fwrite(b, 1, 6 * k, wav);
        done += k;
    }
    frames += n;
}

static void expect(const char *file, double t0, double t1, double cents, double tol, const char *kind)
{
    fprintf(json, "%s\n  {\"file\": \"%s\", \"t0\": %.6f, \"t1\": %.6f, \"hz\": %.6f, \"tol\": %.2f, \"kind\": \"%s\"}",
            json_first ? "" : ",", file, t0, t1, 440.0 * pow2c(cents), tol, kind);
    json_first = 0;
}

static void voices(probe *p, const npiq_pmod_cfg *c, int count, const float *cents)
{
    int v;
    for (v = 0; v < MAXV; v++) {
        p->on[v] = v < count;
        if (v < count) {
            npiq_pmod_init(&p->pm[v], c, cents[v]);
            p->ph[v] = 0.0f;
        }
    }
}

static void scales(const char *dir)
{
    static const int degs[] = { 0, 2, 4, 5, 7, 9, 11, 12, 11, 9, 7, 5, 4, 2, 0 };
    npiq_pmod_cfg c;
    probe p;
    int t;
    memset(&c, 0, sizeof c);
    npiq_pmod_cfg_clamp(&c);
    for (t = 0; t < 4; t++) {
        const npiq_tuning *tb = npiq_tuning_get(NULL, (uint32_t)t);
        char name[32];
        double at = 0.0;
        unsigned i;
        snprintf(name, sizeof name, "scale_%d.wav", t);
        wav_open(dir, name);
        for (i = 0; i < sizeof degs / sizeof degs[0]; i++) {
            float cc = npiq_pitch_cents(tb, 0, (uint32_t)(60 + degs[i]), 0.0f);
            voices(&p, &c, 1, &cc);
            render(&p, 0.5);
            expect(name, at + 0.1, at + 0.4, cc, 1.0, "note");
            at += 0.5;
        }
        {
            float ceg[3], ace[3];
            ceg[0] = npiq_pitch_cents(tb, 0, 60, 0.0f);
            ceg[1] = npiq_pitch_cents(tb, 0, 64, 0.0f);
            ceg[2] = npiq_pitch_cents(tb, 0, 67, 0.0f);
            ace[0] = npiq_pitch_cents(tb, 0, 57, 0.0f);
            ace[1] = npiq_pitch_cents(tb, 0, 60, 0.0f);
            ace[2] = npiq_pitch_cents(tb, 0, 64, 0.0f);
            voices(&p, &c, 3, ceg);
            render(&p, 2.0);
            voices(&p, &c, 3, ace);
            render(&p, 2.0);
        }
        wav_close();
    }
}

static void drift(const char *dir)
{
    static const unsigned depth[] = { 10, 30, 60 };
    npiq_pmod_cfg c;
    probe p;
    float a3 = npiq_pitch_cents(npiq_tuning_get(NULL, 0), 0, 57, 0.0f);
    unsigned i;
    memset(&c, 0, sizeof c);
    c.drift_rate = 30;
    c.seed = 0x6E706971u;
    npiq_pmod_cfg_clamp(&c);
    wav_open(dir, "drift.wav");
    voices(&p, &c, 1, &a3);
    for (i = 0; i < 3; i++) {
        c.drift_depth = (uint8_t)depth[i];
        npiq_pmod_set(&p.pm[0], &c);
        render(&p, 8.0);
        expect("drift.wav", 8.0 * i + 0.1, 8.0 * i + 7.9, a3, depth[i] + 2.0, "drift");
    }
    wav_close();
}

static void glide(const char *dir)
{
    npiq_pmod_cfg c;
    probe p;
    float a2 = npiq_pitch_cents(npiq_tuning_get(NULL, 0), 0, 45, 0.0f), a3 = a2 + 1200.0f;
    memset(&c, 0, sizeof c);
    c.glide_ms = 2000;
    npiq_pmod_cfg_clamp(&c);
    wav_open(dir, "glide.wav");
    voices(&p, &c, 1, &a2);
    render(&p, 1.0);
    expect("glide.wav", 0.2, 0.95, a2, 2.0, "note");
    npiq_pmod_note(&p.pm[0], a3, 1);
    render(&p, 4.0);
    expect("glide.wav", 3.1, 4.95, a3, 2.0, "note");
    npiq_pmod_note(&p.pm[0], a2, 1);
    render(&p, 4.0);
    expect("glide.wav", 7.1, 8.9, a2, 2.0, "note");
    wav_close();
}

static void vibrato(const char *dir)
{
    static const int notes[] = { 57, 60, 64, 69 };
    npiq_pmod_cfg c;
    probe p;
    float first = npiq_pitch_cents(npiq_tuning_get(NULL, 0), 0, 57, 0.0f);
    int i;
    memset(&c, 0, sizeof c);
    c.vib_depth = 25;
    c.vib_rate = 550;
    c.vib_delay_ms = 600;
    npiq_pmod_cfg_clamp(&c);
    wav_open(dir, "vibrato.wav");
    voices(&p, &c, 1, &first);
    for (i = 0; i < 4; i++) {
        npiq_pmod_note(&p.pm[0], npiq_pitch_cents(npiq_tuning_get(NULL, 0), 0, (uint32_t)notes[i], 0.0f), 0);
        render(&p, 2.5);
    }
    wav_close();
}

/* 2^(cents / 1200) in double for expect.json (host only) */
static double pow2c(double cents)
{
    double r = 1.0, x = cents / 1200.0;
    int i;
    while (x >= 1.0) { r *= 2.0; x -= 1.0; }
    while (x < 0.0) { r *= 0.5; x += 1.0; }
    {   /* 2^x on [0, 1): exp(x ln2) by its series */
        double t = 1.0, s = 1.0, y = x * 0.69314718055994530942;
        for (i = 1; i < 30; i++) {
            t *= y / i;
            s += t;
        }
        r *= s;
    }
    return r;
}

int main(int argc, char **argv)
{
    char path[512];
    int shortrun = argc > 2 && strcmp(argv[2], "--short") == 0;
    if (argc < 2) {
        fprintf(stderr, "usage: pitch_demo DIR [--short]\n");
        return 2;
    }
    snprintf(path, sizeof path, "%s/expect.json", argv[1]);
    json = fopen(path, "w");
    if (!json) {
        perror(path);
        return 1;
    }
    fprintf(json, "[");
    scales(argv[1]);
    if (!shortrun) {
        drift(argv[1]);
        glide(argv[1]);
        vibrato(argv[1]);
    }
    fprintf(json, "\n]\n");
    fclose(json);
    return 0;
}
