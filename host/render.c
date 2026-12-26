/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: render core/ to a 24-bit stereo WAV.
 *
 *   npiq_render --out F.wav [--seed S] [--seconds T] [--block N | --random-blocks] [--master Q] [--instrument]
 *
 * --seed     engine seed (decimal or 0x hex; default 0x6E706971, "npiq")
 * --seconds  whole seconds at the nominal 44118 Hz (default 10)
 * --block    frames per npiq_render call, 1..4096 (default 256, the platform's block)
 * --random-blocks  call sizes drawn 1..512 from a generator seeded from --seed
 * --master   master_q12, 0..4096 (default 4096)
 * --instrument  instrument mode: the demo beat (core/seq/demo.c) playing from the first sample; the seed defaults
 *            to 0x6B697431 ("kit1"), the KIT golden's, so at unity the output is host/seq_render's "beat" audio
 * --fm-patch instrument mode: the FM TRACK's factory patch (enum npiq_fm_factory; default 0, silent); 4 with the
 *            demo beat is the FM golden (tests/golden/fm_beat.sha256, plan 04-03)
 * --cloud-patch instrument mode: the CLOUD TRACK's factory patch (enum npiq_cloud_factory; default 0, silent); 1
 *            with --fm-patch 4 and the demo beat is the CLOUD golden (tests/golden/cloud_beat.sha256, plan 04-06)
 * --pitch-demo  instrument mode: the PITCH demo (core/seq/demo.c npiq_pattern_pitch_demo) instead of the demo beat;
 *            with --fm-patch 4 --cloud-patch 1 it is the PITCH golden (tests/golden/pitch_beat.sha256, plan 04-07)
 * --sound-demo  instrument mode: the SOUND demo (core/seq/demo.c npiq_pattern_sound_demo, the patches in the
 *            pattern), its second edit handed over at NPIQ_SOUND_DEMO_SWITCH frames; the SOUND golden
 *            (tests/golden/sound_beat.sha256, plan 04-08)
 * --own-copy instrument mode with the demo beat: the sound blocks own 1 holding byte copies of the factory patches
 *            asked for by --fm-patch / --cloud-patch, and the factory requests left at 0: the same audio as without it
 *            (fm_beat, cloud_beat; plan 04-08 AC-1)
 * --mix-demo instrument mode: the MIX demo (core/seq/demo.c npiq_pattern_mix_demo, SIGNAL blocks per TRACK), its
 *            second edit handed over at exactly NPIQ_MIX_DEMO_SWITCH frames (a call ends there); with --fm-patch 4
 *            --cloud-patch 1 the MIX golden (tests/golden/mix_beat.sha256, plan 05-01)
 * --mix-tour instrument mode (make demo-mix, plan 05-01): the demo beat at the defaults for 10 s, then the TRACKS
 *            levelled and panned (the MIX demo's blocks), then from 20 s every TRACK +6 dB with the KIT's eight
 *            instruments on each beat at full velocity: pushed into the limiter
 * --wear-demo instrument mode: the WEAR demo (core/seq/demo.c npiq_pattern_wear_demo: the MIX demo with WEAR's macro
 *            at 60 %), its edits handed over at exactly NPIQ_WEAR_DEMO_SWITCH (macro 100 %, rate held at 30 %) and
 *            NPIQ_WEAR_DEMO_OFF frames (WEAR off; a call ends at each); with --fm-patch 4 --cloud-patch 1 the WEAR
 *            golden (tests/golden/wear_beat.sha256, plan 05-02)
 * --wear-tour instrument mode (make demo-wear, plan 05-02): the MIX demo with WEAR's macro swept 0 -> 100 % over 20 s
 *            (a step every 0.2 s), then each stage alone at 100 % for 3 s in chain order, then WEAR off
 * --fx-demo  instrument mode: the FX demo (core/seq/demo.c npiq_pattern_fx_demo: the MIX demo with sends, the echo
 *            and the reverb on), its edits handed over at exactly NPIQ_FX_DEMO_SWITCH (echo 1/4, feedback 115 %) and
 *            NPIQ_FX_DEMO_OFF frames (returns at 0; a call ends at each); with --fm-patch 4 --cloud-patch 1 the FX
 *            golden (tests/golden/fx_beat.sha256, plan 05-03)
 * --fx-tour  instrument mode (make demo-fx, plan 05-03): dub on the FX demo: 0-8 s feedback 40 %, then rising to
 *            120 % by 24 s until it self-oscillates, a time glide at 24 s (1/8D -> 1/2), the echo's return cut at 30 s
 *            (its loop runs on unheard), the transport stopped at 32 s: the reverb's tail
 * --pump-demo instrument mode: the PUMP demo (core/seq/demo.c npiq_pattern_pump_demo: the MIX demo with the kick as
 *            the key, depth 80 %), its edits handed over at exactly NPIQ_PUMP_DEMO_SWITCH (the snare as the key, a
 *            shorter release) and NPIQ_PUMP_DEMO_OFF frames (depth 0; a call ends at each); with --fm-patch 4
 *            --cloud-patch 1 the PUMP golden (tests/golden/pump_beat.sha256, plan 05-04)
 * --pump-tour instrument mode (make demo-pump, plan 05-04): the PUMP demo: 0-8 s off; 8-16 s depth 50 %, release an
 *            eighth; 16-24 s depth 90 %, release a quarter; 24-28 s the snare as the key; 28-32 s manual hits on every
 *            beat with the kick muted (an unplayed instrument as the key). The FM at 0 dB and the CLOUD at -3 dB, so the
 *            pump is heard. Peak, RMS and the mean depth x env every 2 s on stdout
 * --tape-demo instrument mode: the TAPE demo (core/seq/demo.c npiq_pattern_tape_demo, plan 06-01): the TAPE armed
 *            before the first call, the first bar recorded (the first pass), the second overdubbed at 50 %; at exactly
 *            NPIQ_TAPE_DEMO_SLOW frames disarmed and at 50 % speed, at NPIQ_TAPE_DEMO_REV reversed (a call ends at each).
 *            The golden tests/golden/tape_beat.sha256. The TAPE's length and clamps on stdout at the end
 * --tape-slices instrument mode: the TAPE's slices (plan 06-02, core/seq/demo.h npiq_pattern_tape_slices): as
 *            --tape-demo for the first pass and one overdub; at exactly NPIQ_TAPE_SLICES_ON frames disarmed and TRACK 4's
 *            steps playing slices, at NPIQ_TAPE_SLICES_REV reversed (a call ends at each). The golden
 *            tests/golden/tape_slices.sha256. The slice counters on stdout at the end
 * --tape-glitch instrument mode: the TAPE's glitch (plan 06-03): as --tape-demo for the first pass and one overdub; at
 *            NPIQ_TAPE_SLICES_ON frames disarmed (the loop fixed, 100 %), then from GLITCH_T0 a word every half second
 *            or so (GLITCH_EV): freeze; repeat 1/4, 1/8, 1/16, 1/32, 1/64 (a fresh press each); reverse; half speed;
 *            repeat 1/16 reversed; the flow between them. Every change on an even frame, a call ending at each (the
 *            take lands on the same half-rate sample at any block split). The golden tests/golden/tape_glitch.sha256.
 *            The glitch counters on stdout at the end. --tape-glitch-armed (make demo-tape only, never a golden): the
 *            same, the TAPE armed during the last gesture (decision 7a: the gesture printed into the loop).
 *            --tape-glitch-slow (make demo-phase6 only, never a golden; plan 06-05 P2): the same run to the disarm,
 *            which also sets the TAPE to 35 %; then 1 s of the loop at 35 %, half speed held 2 s (the read at
 *            17.5 %), the loop at 35 % again
 * --tape-hold instrument mode (make demo-tape): the TAPE demo armed throughout at dub 100 %, input 100 %: the clamp
 *            holds it (the count on stdout)
 * --scene-beat instrument mode: the SCENE demo (plan 07-01, core/seq/demo.h npiq_pattern_scene_demo): the MIX demo
 *            morphed from SCENE a (tight) to b (loose, the FM muted) and back, one morph step a bar, each applied with
 *            npiq_scene_apply at the bar's first frame (a call ends there); with --fm-patch 4 --cloud-patch 1 the
 *            golden tests/golden/scene_beat.sha256
 * Every instrument mode attaches an empty TAPE (plan 06-01): unarmed, it adds nothing (the older goldens prove it).
 * --no-limiter  host demos only: the master limiter bypassed (the bus goes to MASTER and the output stage's clamp),
 *            for make demo-mix's comparison file */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/npiq.h"
#include "../core/seq/demo.h"
#include "wav.h"

#define MAX_BLOCK 4096u

static int32_t buf[2u * MAX_BLOCK];
static uint8_t bytes[2u * MAX_BLOCK * 3u];
static int16_t fx_echo_line[NPIQ_ECHO_LEN];   /* the FX's delay lines (plan 05-03), as the app's */
static int16_t fx_rev_line[NPIQ_REV_LEN];
static npiq_engine eng;
static npiq_pattern demo;
static npiq_tape tape;                        /* the TAPE (plan 06-01), as the app's */
static int16_t tape_line[NPIQ_TAPE_LEN];

static int parse_u32(const char *s, uint32_t *out)
{
    char *end;
    unsigned long v = strtoul(s, &end, 0);
    if (*s == '\0' || *end != '\0' || v > 0xFFFFFFFFul)
        return 0;
    *out = (uint32_t)v;
    return 1;
}

/* the MIX tour's edits (host only): 0 = the MIX demo's blocks, 1 = everything +6 dB and the KIT on every beat */
static void tour_sig(npiq_pattern *p, uint32_t t, int32_t gain2, int32_t pan, uint32_t echo, uint32_t reverb)
{
    npiq_track_signal b;
    memset(&b, 0, sizeof b);
    b.gain2 = (int8_t)gain2;
    b.pan = (int8_t)pan;
    b.echo = (uint8_t)echo;
    b.reverb = (uint8_t)reverb;
    (void)npiq_pattern_signal_set(p, t, &b);
}

static void tour_edit(npiq_pattern *p, int stage)
{
    uint32_t k;
    if (stage == 0) {
        tour_sig(p, 0u, 6, 0, 10u, 0u);
        tour_sig(p, 1u, -12, 40, 30u, 20u);
        tour_sig(p, 2u, -18, -40, 0u, 50u);
        return;
    }
    for (k = 0; k < 16u; k += 4u) {
        p->trk[0].step[k].on = 1u;
        p->trk[0].step[k].kit = 0xFFu;
        p->trk[0].step[k].vel = 127u;
    }
    tour_sig(p, 0u, 12, 0, 0u, 0u);
    tour_sig(p, 1u, 12, 20, 0u, 0u);
    tour_sig(p, 2u, 12, -20, 0u, 0u);
}

/* a square root by Newton's method (the renderer links no libm, like the mutation scripts' builds of it) */
static double root(double x)
{
    double r = x > 1.0 ? x : 1.0;
    int k;
    if (x <= 0.0)
        return 0.0;
    for (k = 0; k < 200; k++)
        r = 0.5 * (r + x / r);
    return r;
}

static int usage(void)
{
    fprintf(stderr, "usage: npiq_render --out F.wav [--seed S] [--seconds T] "
                    "[--block N | --random-blocks] [--master Q] [--instrument [--fm-patch P] [--cloud-patch P] "
                    "[--pitch-demo | --sound-demo | --own-copy | --mix-demo | --mix-tour | --wear-demo | --wear-tour | --fx-demo | --fx-tour | "
                    "--pump-demo | --pump-tour | --scene-beat | --tape-demo | --tape-slices | --tape-glitch | --tape-glitch-armed | --tape-glitch-slow | --tape-hold] [--no-limiter]]\n");
    return 2;
}

/* --tape-glitch's script (plan 06-03): at GLITCH_T0 + k x GLITCH_HALF frames (both even: every change on an even frame,
 * the take on the same half-rate sample at any block split). mode, d (repeat 1/4 >> d), rev, half, press (+1 the
 * count: a fresh press), arm (--tape-glitch-armed only: 1 arm, 0 disarm, 2 as it was) */
typedef struct {
    uint8_t k, mode, d, rev, half, press, arm;
} glitch_ev;
#define GLITCH_T0 200000u
#define GLITCH_HALF 22058u
static const glitch_ev glitch_ev_list[] = {
    { 0, NPIQ_GLITCH_FREEZE, 0, 0, 0, 1, 2 }, { 2, NPIQ_GLITCH_NONE, 0, 0, 0, 0, 2 },
    { 3, NPIQ_GLITCH_REPEAT, 0, 0, 0, 1, 2 }, { 4, NPIQ_GLITCH_REPEAT, 1, 0, 0, 1, 2 },
    { 5, NPIQ_GLITCH_REPEAT, 2, 0, 0, 1, 2 }, { 6, NPIQ_GLITCH_REPEAT, 3, 0, 0, 1, 2 },
    { 7, NPIQ_GLITCH_REPEAT, 4, 0, 0, 1, 2 }, { 8, NPIQ_GLITCH_NONE, 0, 0, 0, 0, 2 },
    { 9, NPIQ_GLITCH_NONE, 0, 1, 0, 0, 2 }, { 11, NPIQ_GLITCH_NONE, 0, 0, 0, 0, 2 },
    { 12, NPIQ_GLITCH_NONE, 0, 0, 1, 0, 2 }, { 14, NPIQ_GLITCH_NONE, 0, 0, 0, 0, 2 },
    { 15, NPIQ_GLITCH_REPEAT, 2, 1, 0, 1, 1 }, { 17, NPIQ_GLITCH_NONE, 0, 0, 0, 0, 0 },
};
/* --tape-glitch-slow's script (plan 06-05): half speed from 1 s to 3 s after GLITCH_T0 */
static const glitch_ev glitch_slow_list[] = {
    { 2, NPIQ_GLITCH_NONE, 0, 0, 1, 0, 2 }, { 6, NPIQ_GLITCH_NONE, 0, 0, 0, 0, 2 },
};
#define GLITCH_N (tape_slow ? sizeof glitch_slow_list / sizeof glitch_slow_list[0] \
                            : sizeof glitch_ev_list / sizeof glitch_ev_list[0])
#define GLITCH_AT(i) (GLITCH_T0 + (tape_slow ? glitch_slow_list : glitch_ev_list)[i].k * GLITCH_HALF)
typedef char glitch_even[(GLITCH_T0 | GLITCH_HALF) % 2u == 0u && GLITCH_T0 > NPIQ_TAPE_SLICES_ON ? 1 : -1];

int main(int argc, char **argv)
{
    uint32_t seed = NPIQ_RNG_DEFAULT_SEED, seconds = 10u, block = 256u, master = NPIQ_MASTER_UNITY, fm_patch = 0u;
    uint32_t cloud_patch = 0u;
    int random_blocks = 0, instrument = 0, pitch_demo = 0, sound_demo = 0, own_copy = 0, mix_demo = 0, seed_given = 0, i;
    int mix_tour = 0, no_limiter = 0, stage = 0, wear_demo = 0, wear_sw = 0, wear_tour = 0, fx_demo = 0, fx_sw = 0, fx_tour = 0;
    int pump_demo = 0, pump_sw = 0, pump_tour = 0, tape_demo = 0, tape_sw = 0, tape_hold = 0, tape_slices = 0;
    int scene_beat = 0;
    uint32_t scene_k = 0, scene_len = 1u;
    npiq_scene scene_a, scene_b;
    int tape_glitch = 0, glitch_armed = 0, tape_slow = 0;
    uint32_t g_i = 0u, g_count = 0u, g_q = 0u;
    static const uint32_t glitch_at[2] = { NPIQ_TAPE_SLICES_ON, 0xFFFFFFFFu };
    static const uint32_t tape_at0[2] = { NPIQ_TAPE_DEMO_SLOW, NPIQ_TAPE_DEMO_REV };
    static const uint32_t slices_at[2] = { NPIQ_TAPE_SLICES_ON, NPIQ_TAPE_SLICES_REV };
    const uint32_t *tape_at = tape_at0;
    static const uint32_t pump_at[2] = { NPIQ_PUMP_DEMO_SWITCH, NPIQ_PUMP_DEMO_OFF };
    npiq_pump_signal pump_last;
    uint32_t kick_last = 1000u, beat_last = 0u, win = 0u;
    double win_sq = 0.0, win_word = 0.0;
    int32_t win_peak = 0;
    npiq_fx_signal fx_last;
    static const uint32_t fx_at[2] = { NPIQ_FX_DEMO_SWITCH, NPIQ_FX_DEMO_OFF };
    npiq_master_signal tour_last;
    static const uint32_t wear_at[2] = { NPIQ_WEAR_DEMO_SWITCH, NPIQ_WEAR_DEMO_OFF };
    int switched = 0;
    const char *out = NULL;
    uint32_t frames, done = 0u;
    uint8_t h[WAV_HEADER_BYTES];
    npiq_rng blocks;
    FILE *f;

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = (i + 1 < argc) ? argv[i + 1] : NULL;
        if (strcmp(a, "--random-blocks") == 0) { random_blocks = 1; continue; }
        if (strcmp(a, "--instrument") == 0) { instrument = 1; continue; }
        if (strcmp(a, "--pitch-demo") == 0) { pitch_demo = 1; continue; }
        if (strcmp(a, "--sound-demo") == 0) { sound_demo = 1; continue; }
        if (strcmp(a, "--own-copy") == 0) { own_copy = 1; continue; }
        if (strcmp(a, "--mix-demo") == 0) { mix_demo = 1; continue; }
        if (strcmp(a, "--mix-tour") == 0) { mix_tour = 1; continue; }
        if (strcmp(a, "--no-limiter") == 0) { no_limiter = 1; continue; }
        if (strcmp(a, "--wear-demo") == 0) { wear_demo = 1; continue; }
        if (strcmp(a, "--wear-tour") == 0) { wear_tour = 1; continue; }
        if (strcmp(a, "--fx-demo") == 0) { fx_demo = 1; continue; }
        if (strcmp(a, "--fx-tour") == 0) { fx_tour = 1; continue; }
        if (strcmp(a, "--pump-demo") == 0) { pump_demo = 1; continue; }
        if (strcmp(a, "--pump-tour") == 0) { pump_tour = 1; continue; }
        if (strcmp(a, "--tape-demo") == 0) { tape_demo = 1; continue; }
        if (strcmp(a, "--scene-beat") == 0) { scene_beat = 1; continue; }
        if (strcmp(a, "--tape-hold") == 0) { tape_hold = 1; continue; }
        if (strcmp(a, "--tape-slices") == 0) { tape_slices = 1; continue; }
        if (strcmp(a, "--tape-glitch") == 0) { tape_glitch = 1; continue; }
        if (strcmp(a, "--tape-glitch-armed") == 0) { tape_glitch = glitch_armed = 1; continue; }
        if (strcmp(a, "--tape-glitch-slow") == 0) { tape_glitch = tape_slow = 1; continue; }
        if (v == NULL) return usage();
        if (strcmp(a, "--out") == 0) out = v;
        else if (strcmp(a, "--seed") == 0) { if (!parse_u32(v, &seed)) return usage(); seed_given = 1; }
        else if (strcmp(a, "--seconds") == 0) { if (!parse_u32(v, &seconds)) return usage(); }
        else if (strcmp(a, "--block") == 0) { if (!parse_u32(v, &block)) return usage(); }
        else if (strcmp(a, "--master") == 0) { if (!parse_u32(v, &master)) return usage(); }
        else if (strcmp(a, "--cloud-patch") == 0) {
            if (!parse_u32(v, &cloud_patch) || cloud_patch >= NPIQ_CLOUD_FACTORY) return usage();
        }
        else if (strcmp(a, "--fm-patch") == 0) {
            if (!parse_u32(v, &fm_patch) || fm_patch >= NPIQ_FM_FACTORY) return usage();
        }
        else return usage();
        i++;
    }
    if (out == NULL || block == 0u || block > MAX_BLOCK || seconds == 0u || seconds > 3600u || ((pitch_demo || sound_demo || own_copy || mix_demo || mix_tour || no_limiter || wear_demo || wear_tour || fx_demo || fx_tour || pump_demo || pump_tour || tape_demo || tape_hold || tape_slices || tape_glitch) && !instrument) ||
        pitch_demo + sound_demo + own_copy + mix_demo + mix_tour + wear_demo + wear_tour + fx_demo + fx_tour + pump_demo +
        pump_tour + tape_demo + tape_hold + tape_slices + tape_glitch + scene_beat > 1)
        return usage();
    if (tape_glitch) {                     /* the TAPE demo's run, disarmed, then the gestures (plan 06-03) */
        tape_demo = 1;
        tape_at = glitch_at;
    }
    if (tape_slices) {                     /* the TAPE demo's run, with the slice edits (plan 06-02) */
        tape_demo = 1;
        tape_at = slices_at;
    }

    frames = seconds * NPIQ_FS_NOMINAL;
    f = fopen(out, "wb");
    if (f == NULL) {
        perror(out);
        return 1;
    }
    wav_header(h, frames, NPIQ_FS_NOMINAL);
    if (fwrite(h, 1, sizeof h, f) != sizeof h) {
        perror(out);
        fclose(f);
        return 1;
    }

    if (instrument) {
        uint32_t bpm100 = pitch_demo ? npiq_pattern_pitch_demo(&demo)
                        : sound_demo ? npiq_pattern_sound_demo(&demo)
                        : mix_demo ? npiq_pattern_mix_demo(&demo)
                        : wear_demo ? npiq_pattern_wear_demo(&demo)
                        : fx_demo || fx_tour ? npiq_pattern_fx_demo(&demo)
                        : pump_demo || pump_tour ? npiq_pattern_pump_demo(&demo)
                        : tape_demo || tape_hold ? npiq_pattern_tape_demo(&demo)
                        : scene_beat ? npiq_pattern_scene_demo(&demo, &scene_a, &scene_b)
                        : wear_tour ? npiq_pattern_mix_demo(&demo) : npiq_pattern_demo_beat(&demo);
        scene_len = npiq_scene_demo_bar(bpm100);
        if (own_copy) {
            npiq_fm_sound fs;
            npiq_cloud_sound cs;
            fs.own = cs.own = 1u;
            fs.factory = (uint8_t)fm_patch;
            cs.factory = (uint8_t)cloud_patch;
            fs.pad[0] = fs.pad[1] = cs.pad[0] = cs.pad[1] = 0;
            fs.patch = npiq_fm_factory[fm_patch];
            cs.patch = npiq_cloud_factory[cloud_patch];
            (void)npiq_pattern_fm_sound_set(&demo, &fs);
            (void)npiq_pattern_cloud_sound_set(&demo, &cs);
            fm_patch = cloud_patch = 0u;
        }
        if (!seed_given)
            seed = 0x6B697431u;
        if (tape_hold)
            (void)npiq_pattern_tape_set(&demo, 100u, 0u, 100u, 100u);
        npiq_init_instrument(&eng, seed, bpm100, &demo);
        (void)npiq_engine_fx_attach(&eng, fx_echo_line, NPIQ_ECHO_LEN, fx_rev_line, NPIQ_REV_LEN);
        (void)npiq_engine_tape_attach(&eng, &tape, tape_line, NPIQ_TAPE_LEN);
        if (tape_demo || tape_hold)
            npiq_engine_tape_arm(&eng, 1u);
        npiq_fm_patch_select(&eng, fm_patch);
        npiq_cloud_patch_select(&eng, cloud_patch);
        npiq_transport(&eng, 1u);
        g_q = (uint32_t)(((uint64_t)NPIQ_FS_NUM * 6000u + (uint64_t)NPIQ_FS_DEN * bpm100) /
                         (2ull * NPIQ_FS_DEN * bpm100));   /* 1/4 in half-rate samples, as the app (app.c) */
        eng.lim.off = no_limiter ? 1u : 0u;   /* host demos only (core/mix/limiter.h) */
    } else {
        npiq_init(&eng, seed);
    }
    npiq_rng_seed(&blocks, seed ^ 0x9E3779B9u);
    while (done < frames) {
        uint32_t n = random_blocks ? 1u + npiq_rng_next(&blocks) % 512u : block;
        if (n > frames - done)
            n = frames - done;
        if (scene_beat && scene_k < NPIQ_SCENE_DEMO_STEPS && done < scene_k * scene_len &&
            n > scene_k * scene_len - done)
            n = scene_k * scene_len - done;  /* a call ends at each bar's edit */
        if (scene_beat && scene_k < NPIQ_SCENE_DEMO_STEPS && done == scene_k * scene_len) {
            npiq_pattern *p;
            (void)npiq_edit_sync(&eng);
            p = npiq_edit_begin(&eng);
            if (p == NULL) {
                fprintf(stderr, "npiq_render: the SCENE demo's edit was refused\n");
                fclose(f);
                return 1;
            }
            npiq_scene_apply(&scene_a, &scene_b, npiq_scene_demo_m(scene_k), p);
            if (npiq_edit_publish(&eng) != 0) {
                fprintf(stderr, "npiq_render: the SCENE demo's edit was refused\n");
                fclose(f);
                return 1;
            }
            scene_k++;
        }
        if (mix_demo && !switched && done < NPIQ_MIX_DEMO_SWITCH && n > NPIQ_MIX_DEMO_SWITCH - done)
            n = NPIQ_MIX_DEMO_SWITCH - done;   /* a call ends at the switch: the edit is taken at that very sample */
        if (wear_demo && wear_sw < 2 && done < wear_at[wear_sw] && n > wear_at[wear_sw] - done)
            n = wear_at[wear_sw] - done;     /* a call ends at each WEAR edit */
        if (wear_demo && wear_sw < 2 && done == wear_at[wear_sw]) {
            npiq_pattern *p;
            (void)npiq_edit_sync(&eng);
            p = npiq_edit_begin(&eng);
            if (p == NULL) {
                fprintf(stderr, "npiq_render: the WEAR demo's edit was refused\n");
                fclose(f);
                return 1;
            }
            if (wear_sw == 0)
                npiq_pattern_wear_edit(p);
            else
                npiq_pattern_wear_off(p);
            if (npiq_edit_publish(&eng) != 0) {
                fprintf(stderr, "npiq_render: the WEAR demo's edit was refused\n");
                fclose(f);
                return 1;
            }
            wear_sw++;
        }
        if (fx_demo && fx_sw < 2 && done < fx_at[fx_sw] && n > fx_at[fx_sw] - done)
            n = fx_at[fx_sw] - done;         /* a call ends at each FX edit */
        if (fx_demo && fx_sw < 2 && done == fx_at[fx_sw]) {
            npiq_pattern *p;
            (void)npiq_edit_sync(&eng);
            p = npiq_edit_begin(&eng);
            if (p == NULL) {
                fprintf(stderr, "npiq_render: the FX demo's edit was refused\n");
                fclose(f);
                return 1;
            }
            if (fx_sw == 0)
                npiq_pattern_fx_edit(p);
            else
                npiq_pattern_fx_off(p);
            if (npiq_edit_publish(&eng) != 0) {
                fprintf(stderr, "npiq_render: the FX demo's edit was refused\n");
                fclose(f);
                return 1;
            }
            fx_sw++;
        }
        if (tape_demo && tape_sw < 2 && done < tape_at[tape_sw] && n > tape_at[tape_sw] - done)
            n = tape_at[tape_sw] - done;     /* a call ends at each TAPE edit */
        if (tape_glitch && tape_sw == 0 && done == tape_at[0]) {
            npiq_engine_tape_arm(&eng, 0u);   /* the loop fixed at 100 %: no edit */
            if (tape_slow) {                 /* --tape-glitch-slow: the TAPE to 35 % (demo only) */
                npiq_pattern *p;
                const npiq_tape_cfg *tc;
                (void)npiq_edit_sync(&eng);
                p = npiq_edit_begin(&eng);
                if (p == NULL) {
                    fprintf(stderr, "npiq_render: the TAPE demo's edit was refused\n");
                    fclose(f);
                    return 1;
                }
                tc = &p->trk[NPIQ_TRACK_TAPE].slot.tape;
                (void)npiq_pattern_tape_set(p, 35u, tc->rev, tc->dub, 100u - tc->input_off);
                if (npiq_edit_publish(&eng) != 0) {
                    fprintf(stderr, "npiq_render: the TAPE demo's edit was refused\n");
                    fclose(f);
                    return 1;
                }
            }
            printf("tape-glitch %.2f s: disarmed (len %u, passes %u)\n", done / (double)NPIQ_FS_NOMINAL,
                   (unsigned)tape.len, (unsigned)tape.passes);
            tape_sw = 2;
        }
        if (tape_glitch && g_i < GLITCH_N && done < GLITCH_AT(g_i) && n > GLITCH_AT(g_i) - done)
            n = GLITCH_AT(g_i) - done;     /* a call ends at each word: an even frame */
        if (tape_glitch && g_i < GLITCH_N && done == GLITCH_AT(g_i)) {
            const glitch_ev *g = &(tape_slow ? glitch_slow_list : glitch_ev_list)[g_i];
            uint32_t w;
            g_count += g->press;
            w = NPIQ_GLITCH_WORD(g->mode == NPIQ_GLITCH_REPEAT ? g_q >> g->d : 0u, g->mode || g->rev || g->half ? 127u : 0u,
                                 g->mode, g->rev, g->half, g_count);
            npiq_glitch_push(&eng, w);
            if (glitch_armed && g->arm != 2u)
                npiq_engine_tape_arm(&eng, g->arm);
            g_i++;
        }
        if (tape_demo && tape_sw < 2 && done == tape_at[tape_sw]) {
            npiq_pattern *p;
            (void)npiq_edit_sync(&eng);
            p = npiq_edit_begin(&eng);
            if (p == NULL) {
                fprintf(stderr, "npiq_render: the TAPE demo's edit was refused\n");
                fclose(f);
                return 1;
            }
            if (tape_sw == 0) {
                npiq_engine_tape_arm(&eng, 0u);
                if (tape_slices)
                    npiq_pattern_tape_slices(p);
                else
                    npiq_pattern_tape_slow(p);
            } else {
                npiq_pattern_tape_rev(p);
            }
            if (npiq_edit_publish(&eng) != 0) {
                fprintf(stderr, "npiq_render: the TAPE demo's edit was refused\n");
                fclose(f);
                return 1;
            }
            printf("tape-demo %.2f s: %s (len %u, passes %u, clamps %u)\n", done / (double)NPIQ_FS_NOMINAL,
                   tape_sw == 0 ? (tape_slices ? "disarmed, slices" : "disarmed, 50 % speed") : "100 % reversed",
                   (unsigned)tape.len,
                   (unsigned)tape.passes, (unsigned)tape.clamps);
            tape_sw++;
        }
        if (pump_demo && pump_sw < 2 && done < pump_at[pump_sw] && n > pump_at[pump_sw] - done)
            n = pump_at[pump_sw] - done;     /* a call ends at each PUMP edit */
        if (pump_demo && pump_sw < 2 && done == pump_at[pump_sw]) {
            npiq_pattern *p;
            (void)npiq_edit_sync(&eng);
            p = npiq_edit_begin(&eng);
            if (p == NULL) {
                fprintf(stderr, "npiq_render: the PUMP demo's edit was refused\n");
                fclose(f);
                return 1;
            }
            if (pump_sw == 0)
                npiq_pattern_pump_edit(p);
            else
                npiq_pattern_pump_off(p);
            if (npiq_edit_publish(&eng) != 0) {
                fprintf(stderr, "npiq_render: the PUMP demo's edit was refused\n");
                fclose(f);
                return 1;
            }
            pump_sw++;
        }
        if (pump_tour) {                     /* the block and the kick's level this moment wants; published when they differ */
            npiq_pump_signal b = demo.pump;
            uint32_t t10 = (uint32_t)((uint64_t)done * 10u / NPIQ_FS_NOMINAL), kick = demo.kit[0].level;
            uint32_t beat = (uint32_t)((uint64_t)done * 124u / (60u * NPIQ_FS_NOMINAL));   /* 124 BPM */
            b.depth = 0u;
            if (t10 >= 80u) {
                b.depth = 50u;
                b.release = 55u;             /* 251 ms: an eighth at 120 BPM */
            }
            if (t10 >= 160u) {
                b.depth = 90u;
                b.release = 69u;             /* 479 ms: a quarter at 124 BPM */
            }
            if (t10 >= 240u)
                b.key = 1u;                  /* the snare */
            if (t10 >= 280u) {
                b.key = 7u;                  /* the click: the demo never plays it, so only the hits key */
                kick = 0u;
                if (beat != beat_last)
                    npiq_engine_pump_hit(&eng);
            }
            beat_last = beat;
            if (done == 0u || memcmp(&b, &pump_last, sizeof b) != 0 || kick != kick_last) {
                npiq_pattern *p;
                (void)npiq_edit_sync(&eng);
                p = npiq_edit_begin(&eng);
                if (p != NULL) {
                    (void)npiq_pattern_pump_set(p, &b);
                    p->kit[0].level = (uint8_t)kick;
                    p->signal[1].gain2 = 0;  /* the tour: the FM at 0 dB and the CLOUD at -3 dB, so the pump is heard */
                    p->signal[2].gain2 = -6;
                    if (npiq_edit_publish(&eng) == 0) {
                        pump_last = b;
                        kick_last = kick;
                    }
                }
            }
            if (n > 1024u)
                n = 1024u;                   /* the hits and the edits land within 23 ms */
        }
        if (fx_tour) {                       /* the block this moment wants; published when it differs */
            npiq_fx_signal b = demo.fx;
            uint32_t t10 = (uint32_t)((uint64_t)done * 10u / NPIQ_FS_NOMINAL);   /* tenths of a second */
            b.echo_fb = 40u;
            if (t10 >= 80u)
                b.echo_fb = (uint8_t)(t10 >= 240u ? 120u : 40u + (t10 - 80u) / 5u * 80u / 32u);
            if (t10 >= 240u)
                b.echo_sync = 11u;
            if (t10 >= 300u)
                b.echo_ret = 0u;
            if (t10 >= 320u && fx_tour == 1) {
                npiq_transport(&eng, 0u);    /* once: the reverb's tail */
                fx_tour = 2;
            }
            if (done == 0u || memcmp(&b, &fx_last, sizeof b) != 0) {
                npiq_pattern *p;
                (void)npiq_edit_sync(&eng);
                p = npiq_edit_begin(&eng);
                if (p != NULL) {
                    (void)npiq_pattern_fx_set(p, &b);
                    if (npiq_edit_publish(&eng) == 0)
                        fx_last = b;
                }
            }
        }
        if (wear_tour) {                     /* the block this moment wants; published when it differs */
            npiq_master_signal b;
            uint32_t t10 = (uint32_t)((uint64_t)done * 10u / NPIQ_FS_NOMINAL), k;   /* tenths of a second */
            b.wear = 0u;
            b.pad = 0u;
            for (k = 0; k < NPIQ_WEAR_STAGES; k++)
                b.stage[k] = (uint8_t)NPIQ_WEAR_FOLLOW;
            if (t10 < 200u)
                b.wear = (uint8_t)(t10 / 2u * 100u / 99u > 100u ? 100u : t10 / 2u * 100u / 99u);
            else if (t10 < 380u)
                for (k = 0; k < NPIQ_WEAR_STAGES; k++)
                    b.stage[k] = (uint8_t)(k == (t10 - 200u) / 30u ? 100u : 0u);
            if (done == 0u || memcmp(&b, &tour_last, sizeof b) != 0) {
                npiq_pattern *p;
                (void)npiq_edit_sync(&eng);
                p = npiq_edit_begin(&eng);
                if (p != NULL) {
                    (void)npiq_pattern_master_set(p, &b);
                    if (npiq_edit_publish(&eng) == 0)
                        tour_last = b;
                }
            }
        }
        if (mix_tour && stage < 2 && done >= (uint32_t)(stage + 1) * 10u * NPIQ_FS_NOMINAL) {
            npiq_pattern *p;
            (void)npiq_edit_sync(&eng);
            p = npiq_edit_begin(&eng);
            if (p == NULL || (tour_edit(p, stage), npiq_edit_publish(&eng)) != 0) {
                fprintf(stderr, "npiq_render: the MIX tour's edit was refused\n");
                fclose(f);
                return 1;
            }
            stage++;
        }
        if (mix_demo && !switched && done == NPIQ_MIX_DEMO_SWITCH) {
            npiq_pattern *p;
            (void)npiq_edit_sync(&eng);
            p = npiq_edit_begin(&eng);
            if (p == NULL || (npiq_pattern_mix_edit(p), npiq_edit_publish(&eng)) != 0) {
                fprintf(stderr, "npiq_render: the MIX demo's edit was refused\n");
                fclose(f);
                return 1;
            }
            switched = 1;
        }
        if (sound_demo && !switched && done >= NPIQ_SOUND_DEMO_SWITCH) {
            npiq_pattern *p;
            (void)npiq_edit_sync(&eng);
            p = npiq_edit_begin(&eng);
            if (p == NULL || (npiq_pattern_sound_edit(p), npiq_edit_publish(&eng)) != 0) {
                fprintf(stderr, "npiq_render: the SOUND demo's edit was refused\n");
                fclose(f);
                return 1;
            }
            switched = 1;
        }
        npiq_render(&eng, buf, n, master);
        if (pump_tour) {                     /* peak and RMS every 2 s */
            uint32_t k;
            for (k = 0; k < 2u * n; k++) {
                int32_t a = buf[k] < 0 ? -buf[k] : buf[k];
                win_peak = a > win_peak ? a : win_peak;
                win_sq += (double)buf[k] * (double)buf[k];
            }
            win += n;
            win_word += (double)npiq_engine_pump_word(&eng) * n;
            if (win >= 2u * NPIQ_FS_NOMINAL || done + n == frames) {
                printf("pump-tour %2u-%2u s: peak %.3f rms %.3f, mean depth x env %.2f\n", (done + n - win) / NPIQ_FS_NOMINAL,
                       (done + n + NPIQ_FS_NOMINAL / 2u) / NPIQ_FS_NOMINAL, win_peak / 8388607.0,
                       root(win_sq / (2.0 * win)) / 8388607.0, win_word / win / 255.0);
                win = 0u;
                win_sq = 0.0;
                win_word = 0.0;
                win_peak = 0;
            }
        }
        wav_pack24(bytes, buf, 2u * n);
        if (fwrite(bytes, 1, 6u * n, f) != 6u * n) {
            perror(out);
            fclose(f);
            return 1;
        }
        done += n;
    }
    if (fclose(f) != 0) {
        perror(out);
        return 1;
    }
    if (tape_demo || tape_hold)
        printf("tape: len %u half-rate samples (%.3f s), first passes %u, passes %u, clamps %u\n", (unsigned)tape.len,
               tape.len / (NPIQ_FS_NOMINAL / 2.0), (unsigned)tape.firsts, (unsigned)tape.passes, (unsigned)tape.clamps);
    if (tape_glitch)
        printf("glitch: %u takes, %u skipped, %u late, %u window wraps, clamps %u\n", (unsigned)tape.glitches,
               (unsigned)tape.glitch_skips, (unsigned)tape.glitch_late, (unsigned)tape.glitch_wraps,
               (unsigned)tape.clamps);
    if (tape_slices)
        printf("slices: %u jumps, %u skipped, %u late, %u moved ahead of the write head\n", (unsigned)tape.slices,
               (unsigned)tape.slice_skips, (unsigned)tape.slice_late, (unsigned)tape.slice_near);
    return 0;
}
