/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: play a sequencer scenario and write its events (CSV) and a click render (WAV).
 *
 *   seq_render --scenario NAME [--seconds T] [--block N | --random-blocks] [--csv F.csv] [--wav F.wav]
 *
 * The WAV has one impulse per event, amplitude velocity / 127 of full scale: the KIT's instrument 0 (kick) on the
 * left channel, every other event on the right. tests/check_onsets.py measures it without reading the CSV. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/seq/seq.h"
#include "seq_scenarios.h"
#include "wav.h"

#define MAX_BLOCK 4096u
#define MAX_EV    256u

static npiq_seq seq;
static npiq_event ev[MAX_EV];
static int32_t buf[2u * MAX_BLOCK];
static uint8_t bytes[2u * MAX_BLOCK * 3u];

static int usage(void)
{
    fprintf(stderr, "usage: seq_render --scenario NAME [--seconds T] [--block N | --random-blocks] [--csv F] [--wav F]\n");
    return 2;
}

int main(int argc, char **argv)
{
    const char *name = NULL, *csv = NULL, *wav = NULL;
    unsigned long seconds = 4, block = 256;
    int random_blocks = 0, i;
    uint32_t frames, done = 0, rng = 0x12345u;
    FILE *fc = NULL, *fw = NULL;
    uint8_t h[WAV_HEADER_BYTES];

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--scenario") && i + 1 < argc) name = argv[++i];
        else if (!strcmp(argv[i], "--seconds") && i + 1 < argc) seconds = strtoul(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--block") && i + 1 < argc) block = strtoul(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--random-blocks")) random_blocks = 1;
        else if (!strcmp(argv[i], "--csv") && i + 1 < argc) csv = argv[++i];
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav = argv[++i];
        else return usage();
    }
    if (!name || seconds < 1 || seconds > 600 || block < 1 || block > MAX_BLOCK)
        return usage();
    if (seq_scenario(&seq, name) != 0) {
        fprintf(stderr, "unknown scenario %s\n", name);
        return 2;
    }
    frames = (uint32_t)seconds * 44118u;
    if (csv && !(fc = fopen(csv, "w"))) { perror(csv); return 1; }
    if (wav && !(fw = fopen(wav, "wb"))) { perror(wav); return 1; }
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
        done += n;
    }
    if (fc) fclose(fc);
    if (fw) fclose(fw);
    if (seq.dropped || seq.late) {
        fprintf(stderr, "seq_render: %lu dropped, %lu late\n", (unsigned long)seq.dropped, (unsigned long)seq.late);
        return seq.dropped ? 1 : 0;
    }
    return 0;
}
