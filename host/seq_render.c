/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: play a sequencer scenario and write its events (CSV) and a click render (WAV).
 *
 *   seq_render --scenario NAME [--seconds T] [--block N | --random-blocks] [--csv F.csv] [--wav F.wav]
 *              [--audio F.wav]
 *   seq_render --demo DIR
 *
 * --wav: one impulse per event, amplitude velocity / 127 of full scale: the KIT's instrument 0 (kick) on the left
 * channel, every other event on the right. tests/check_onsets.py measures it without reading the CSV.
 * --audio: the KIT played by the sequencer (plan 03-02), each hit at its exact sample, through core/'s output stage
 * at unity. The other TRACKS have no voices yet and are silent.
 * --demo: the listening files for plan 03-02 into DIR: each instrument alone, "beat" and "rico". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/seq/seq.h"
#include "../core/voice/kit.h"
#include "../core/mix/out.h"
#include "seq_scenarios.h"
#include "wav.h"

#define MAX_BLOCK 4096u
#define MAX_EV    256u

static npiq_seq seq;
static npiq_pattern pat;
static npiq_event ev[MAX_EV];
static int32_t buf[2u * MAX_BLOCK];
static uint8_t bytes[2u * MAX_BLOCK * 3u];
static npiq_kit kit;
static float fbuf[2u * MAX_BLOCK];
static int32_t abuf[2u * MAX_BLOCK];

#define KIT_SEED 0x6B697431u   /* "kit1" */

static const char *const inst_name[NPIQ_KIT_N] = { "kick", "snare", "chat", "ohat", "clap", "ltom", "htom", "click" };

/* n frames of KIT sound into a 24-bit buffer; the events (offsets inside the block, in time order) trigger at their
 * sample: the render is cut at each one */
static void kit_block(const npiq_event *e, uint32_t ne, uint32_t n)
{
    uint32_t at = 0, k, i;
    for (i = 0; i < 2u * n; i++)
        fbuf[i] = 0.0f;
    for (k = 0; k <= ne; k++) {
        uint32_t to = k < ne ? e[k].offset : n;
        npiq_kit_render_add(&kit, &fbuf[2u * at], to - at);
        at = to;
        if (k < ne && e[k].track == NPIQ_TRACK_KIT)
            npiq_kit_trigger(&kit, e[k].inst, e[k].vel, e[k].cents);
    }
    for (i = 0; i < 2u * n; i++)
        abuf[i] = npiq_out_sample(fbuf[i], 1.0f);
}

static FILE *open_wav(const char *path, uint32_t frames)
{
    uint8_t h[WAV_HEADER_BYTES];
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        return NULL;
    }
    wav_header(h, frames, 44118u);
    fwrite(h, 1, sizeof h, f);
    return f;
}

static void write_frames(FILE *f, uint32_t n)
{
    wav_pack24(bytes, abuf, 2u * n);
    fwrite(bytes, 1, 2u * n * 3u, f);
}

/* a scenario's KIT sound for some seconds, at block 256 */
static int demo_scenario(const char *dir, const char *name, uint32_t seconds)
{
    char path[512];
    uint32_t frames = seconds * 44118u, done = 0;
    FILE *f;
    snprintf(path, sizeof path, "%s/%s.wav", dir, name);
    if (seq_scenario(&seq, &pat, name) != 0 || !(f = open_wav(path, frames)))
        return 1;
    npiq_kit_init(&kit, KIT_SEED);
    npiq_kit_use(&kit, pat.kit);
    while (done < frames) {
        uint32_t n = frames - done < 256u ? frames - done : 256u, ne = npiq_seq_block(&seq, n, ev, MAX_EV);
        kit_block(ev, ne, n);
        write_frames(f, n);
        done += n;
    }
    fclose(f);
    printf("%s\n", path);
    return 0;
}

/* each instrument alone: hits at velocity 127, 100, 64 and 127 again, 0.6 s apart */
static int demo_solo(const char *dir, uint32_t inst)
{
    static const uint32_t vel[4] = { 127u, 100u, 64u, 127u };
    char path[512];
    uint32_t frames = 44118u * 12u / 5u, done = 0, hit = 0;
    FILE *f;
    snprintf(path, sizeof path, "%s/kit_%u_%s.wav", dir, inst, inst_name[inst]);
    if (!(f = open_wav(path, frames)))
        return 1;
    npiq_kit_init(&kit, KIT_SEED);
    while (done < frames) {
        uint32_t n = frames - done < 256u ? frames - done : 256u, ne = 0;
        npiq_event e;
        if (hit < 4u && hit * 26470u >= done && hit * 26470u < done + n) {
            e.offset = hit * 26470u - done;
            e.track = NPIQ_TRACK_KIT;
            e.inst = (uint8_t)inst;
            e.vel = (uint8_t)vel[hit];
            e.cents = 0;
            ne = 1;
            hit++;
        }
        kit_block(&e, ne, n);
        write_frames(f, n);
        done += n;
    }
    fclose(f);
    printf("%s\n", path);
    return 0;
}

static int demo(const char *dir)
{
    uint32_t i;
    for (i = 0; i < NPIQ_KIT_N; i++)
        if (demo_solo(dir, i))
            return 1;
    return demo_scenario(dir, "beat", 10u) || demo_scenario(dir, "rico", 8u);
}

static int usage(void)
{
    fprintf(stderr, "usage: seq_render --scenario NAME [--seconds T] [--block N | --random-blocks] [--csv F] [--wav F] [--audio F]\n"
                    "       seq_render --demo DIR\n");
    return 2;
}

int main(int argc, char **argv)
{
    const char *name = NULL, *csv = NULL, *wav = NULL, *audio = NULL;
    unsigned long seconds = 4, block = 256;
    int random_blocks = 0, i;
    uint32_t frames, done = 0, rng = 0x12345u;
    FILE *fc = NULL, *fw = NULL, *fa = NULL;
    uint8_t h[WAV_HEADER_BYTES];

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--scenario") && i + 1 < argc) name = argv[++i];
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = strtoul(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--block") && i + 1 < argc) block = strtoul(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--random-blocks")) random_blocks = 1;
        else if (!strcmp(argv[i], "--csv") && i + 1 < argc) csv = argv[++i];
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav = argv[++i];
        else if (!strcmp(argv[i], "--audio") && i + 1 < argc) audio = argv[++i];
        else if (!strcmp(argv[i], "--demo") && i + 1 < argc) return demo(argv[++i]);
        else return usage();
    }
    if (!name || seconds < 1 || seconds > 600 || block < 1 || block > MAX_BLOCK)
        return usage();
    if (seq_scenario(&seq, &pat, name) != 0) {
        fprintf(stderr, "unknown scenario %s\n", name);
        return 2;
    }
    frames = (uint32_t)seconds * 44118u;
    if (csv && !(fc = fopen(csv, "w"))) { perror(csv); return 1; }
    if (wav && !(fw = fopen(wav, "wb"))) { perror(wav); return 1; }
    if (audio && !(fa = open_wav(audio, frames))) return 1;
    npiq_kit_init(&kit, KIT_SEED);
    npiq_kit_use(&kit, pat.kit);
    if (fc)
        fprintf(fc, "sample,track,inst,step,note,vel,dev,bounce,cents\n");
    if (fw) {
        wav_header(h, frames, 44118u);
        fwrite(h, 1, sizeof h, fw);
    }
    while (done < frames) {
        uint32_t n = (uint32_t)block, k, ne;
        if (random_blocks) {
            rng = rng * 1664525u + 1013904223u;
            n = 1u + (rng >> 16) % 512u;
        }
        if (n > frames - done)
            n = frames - done;
        ne = npiq_seq_block(&seq, n, ev, MAX_EV);
        memset(buf, 0, 2u * n * sizeof buf[0]);
        for (k = 0; k < ne; k++) {
            int32_t a = (int32_t)ev[k].vel * 8388607 / 127;
            int ch = (ev[k].track == NPIQ_TRACK_KIT && ev[k].inst == 0) ? 0 : 1;
            if (a > buf[2u * ev[k].offset + (uint32_t)ch])
                buf[2u * ev[k].offset + (uint32_t)ch] = a;
            if (fc)
                fprintf(fc, "%lu,%u,%u,%u,%u,%u,%ld,%u,%d\n", (unsigned long)(done + ev[k].offset), ev[k].track,
                        ev[k].inst, ev[k].step, ev[k].note, ev[k].vel, (long)ev[k].dev, ev[k].bounce, ev[k].cents);
        }
        if (fw) {
            wav_pack24(bytes, buf, 2u * n);
            fwrite(bytes, 1, 2u * n * 3u, fw);
        }
        if (fa) {
            kit_block(ev, ne, n);
            write_frames(fa, n);
        }
        done += n;
    }
    if (fc) fclose(fc);
    if (fw) fclose(fw);
    if (fa) fclose(fa);
    if (seq.dropped || seq.late) {
        fprintf(stderr, "seq_render: %lu dropped, %lu late\n", (unsigned long)seq.dropped, (unsigned long)seq.late);
        return seq.dropped ? 1 : 0;
    }
    return 0;
}
