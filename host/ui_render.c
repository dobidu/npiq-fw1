/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - render a STAGE fixture to a PNG (docs/UI.md).
 *
 *   ui_render --scene NAME --out FILE.png [--scale N] [--text FILE.txt]
 *
 * --scene demo: not a fixture but the app's boot screen, built from the demo pattern through app/npiq/live.c (the
 * simulator's first screen is compared with it, pixel for pixel). --scene time-kit / time-fm: the TIME screen
 * (plan 03-06) from the demo pattern with a few instrument settings, through live_time. --scene time2-kit /
 * time2-fm: TIME page 2 (plan 03-07), the RICOCHET figure, through live_rico. --scene pitch-fm / pitch-cloud /
 * pitch2-cloud / pitch-kit: the PITCH screen (plan 04-07) through live_pitch, from the engine itself playing the PITCH
 * demo (core/seq/demo.c) until a set moment, so the voices' words are the render's own. --scene sound-fm / sound2-fm /
 * sound-cloud / sound2-cloud / sound-kit: the SOUND screen (plan 04-08) through live_sound, from the sound demo's
 * pattern; --scene sound-keys (app-test's reference, not in the golden): FM page 1 on the KEYS factory patch.
 *
 * ui/ draws band by band into one 240 x 40 ui_band; only this host tool assembles the 240 x 240 picture.
 * --text writes one line per text draw: x y w h size box_x1 clipped missing fg bg (fg/bg as RGB565 hex). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../ui/stage.h"
#include "png.h"
#include "ui_fixtures.h"
#include "../core/seq/demo.h"
#include "../app/npiq/live.h"
#include "../ui/strings.h"
#include "../core/npiq.h"

static npiq_engine pe;
static int32_t pbuf[2u * 256u];

/* the PITCH demo with KEYS and WARM, rendered in 256-frame calls until `until` says so (at most 4 000 calls) */
static uint32_t pitch_until(int (*until)(const npiq_engine *))
{
    static npiq_pattern p;
    uint32_t c, bpm100 = npiq_pattern_pitch_demo(&p);
    npiq_init_instrument(&pe, 0x6B697431u, bpm100, &p);
    npiq_fm_patch_select(&pe, 4u);
    npiq_cloud_patch_select(&pe, 1u);
    npiq_transport(&pe, 1u);
    for (c = 0; c < 4000u; c++) {
        npiq_render(&pe, pbuf, 256u, NPIQ_MASTER_UNITY);
        if (until(&pe))
            break;
    }
    return bpm100;
}

/* an FM voice on a rising bounce past the LENS (over-range) while the other sounds too */
static int fm_over(const npiq_engine *e)
{
    uint32_t a = e->pitch_word[0][0], b = e->pitch_word[0][1];
    return (a & NPIQ_PW_ON) && (b & NPIQ_PW_ON) && (npiq_pw_dev10(a) > 600 || npiq_pw_dev10(b) > 600);
}

/* both CLOUD voices sounding, DRIFT past 5 cents on one */
static int cloud_two(const npiq_engine *e)
{
    return (e->pitch_word[1][0] & NPIQ_PW_ON) && (e->pitch_word[1][1] & NPIQ_PW_ON) &&
           (e->pitch_drift[1][0] > 50 || e->pitch_drift[1][0] < -50);
}

/* SIGNAL (plan 05-05): the PUMP demo (key kick, FM and CLOUD ducked) with WEAR's macro at wear %, PUMP off if off,
 * rendered in 256-frame calls with the scope on; each call's PUMP word joins the curve (one column a call, as the
 * app's frames). With wear, it stops at the first call past the curve's width whose window holds a residual past
 * peak_min; else after the curve fills. */
static void signal_scene(ui_stage *m, uint32_t t, uint32_t page, uint32_t sel, uint32_t wear, uint32_t off,
                         int peak_min)
{
    static npiq_pattern p;
    static npiq_scope sc;
    uint32_t c, i, bpm100 = npiq_pattern_pump_demo(&p);
    int peak = 0;
    p.master.wear = (uint8_t)wear;
    if (off)
        npiq_pattern_pump_off(&p);
    npiq_init_instrument(&pe, 0x6B697431u, bpm100, &p);
    npiq_fm_patch_select(&pe, 4u);
    npiq_cloud_patch_select(&pe, 1u);
    (void)npiq_engine_scope_attach(&pe, &sc);
    npiq_engine_scope_on(&pe, 1u);
    npiq_transport(&pe, 1u);
    live_stage_init(m, &p, bpm100);
    m->play = 1;
    for (c = 0; c < 4000u; c++) {
        npiq_render(&pe, pbuf, 256u, NPIQ_MASTER_UNITY);
        for (i = 0; i + 1u < UI_SIG_COLS; i++)
            m->signal.curve[i] = m->signal.curve[i + 1u];
        m->signal.curve[UI_SIG_COLS - 1u] = (uint8_t)npiq_engine_pump_word(&pe);
        if (c < UI_SIG_COLS)
            continue;
        if (!peak_min)
            break;
        peak = live_scope_snap(sc.clean, sc.worn, npiq_engine_scope_index(&pe), m->signal.res);
        if (peak >= peak_min)
            break;
    }
    live_signal(&p.signal[t], &p.master, &p.fx, &p.pump, t, page, sel, m);
    m->signal.lens = (uint8_t)(peak_min ? UI_SLENS_6 : ui_scope_lens_for(peak));   /* wear: past the LENS */
}

static void rec_text(void *ctx, const ui_text_rec *r)
{
    FILE *f = ctx;
    fprintf(f, "%d %d %d %d %d %d %d %d %04x %04x\n", r->x, r->y, r->w, r->h, r->size, r->box_x1, r->clipped,
            r->missing, r->fg, r->bg);
}

int main(int argc, char **argv)
{
    const char *scene = NULL, *out = NULL, *text = NULL;
    int scale = 1, i, k;
    static uint16_t screen[UI_W * UI_BAND_H * UI_BANDS];
    static uint16_t band_px[UI_BAND_PX];
    static ui_band band;
    static ui_stage m;
    FILE *tf = NULL;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--scene") && i + 1 < argc)
            scene = argv[++i];
        else if (!strcmp(argv[i], "--out") && i + 1 < argc)
            out = argv[++i];
        else if (!strcmp(argv[i], "--text") && i + 1 < argc)
            text = argv[++i];
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc)
            scale = atoi(argv[++i]);
        else {
            fprintf(stderr, "usage: ui_render --scene NAME --out FILE.png [--scale N] [--text FILE.txt]\n");
            return 2;
        }
    }
    if (!scene || !out || scale < 1 || scale > 8) {
        fprintf(stderr, "ui_render: --scene and --out are required; --scale 1..8\n");
        return 2;
    }
    band.px = band_px;
    if (!strcmp(scene, "demo")) {
        static npiq_pattern p;
        uint32_t bpm100 = npiq_pattern_demo_beat(&p);
        live_stage_init(&m, &p, bpm100);
        k = 0;
    } else if (!strcmp(scene, "time-kit") || !strcmp(scene, "time-fm")) {
        /* TIME (plan 03-06) from the demo beat, playing on step 6: on the KIT the snare in focus with chance 70 %
         * (half dots), the hats JITTER 40 % (halos); on FM a 20-step pattern (pages 3-4 past its length) with
         * JITTER 30 and chance 40 % (hollow) */
        static npiq_pattern p;
        uint32_t bpm100 = npiq_pattern_demo_beat(&p), s;
        live_stage_init(&m, &p, bpm100);
        m.play = 1;
        if (scene[5] == 'k') {
            p.kit_drop[NPIQ_KIT_SNARE] = 30;
            p.kit_jitter[NPIQ_KIT_CHAT] = 40;
            p.kit_jitter[NPIQ_KIT_OHAT] = 40;
            live_time(&p, NPIQ_TRACK_KIT, NPIQ_KIT_SNARE, 5, LIVE_NO_PAGE, bpm100, ui_lens_tenths(&m), &m);
        } else {
            p.trk[1].length = 20;
            p.trk[1].jitter = 30;
            p.trk[1].drop = 60;
            for (s = 0; s < 20; s += 3)
                p.trk[1].step[s].on = 1;
            live_time(&p, 1, 0, 17, LIVE_NO_PAGE, bpm100, ui_lens_tenths(&m), &m);
        }
        m.knob_label[0] = UI_S_DRAG;
        m.knob_label[1] = UI_S_JITTER;
        m.knob_label[2] = UI_S_CHANCE;
        m.knob_label[3] = UI_S_RICO;
        k = 0;
    } else if (!strcmp(scene, "time2-kit") || !strcmp(scene, "time2-fm")) {
        /* TIME page 2 (plan 03-07) from the demo beat, playing on step 6. KIT: the kick's ball set to the defaults
         * (grav 10, bounce 60, count 8, decay 15; the demo's kick is shorter), the marker on bounce 3. FM: a 20-step pattern with RICOCHET steps,
         * inverted, rise +120 ct, count 5 but at rest after 4 (grav 60, bounce 40: the fifth gap under 2 ms), no
         * marker */
        static npiq_pattern p;
        uint32_t bpm100 = npiq_pattern_demo_beat(&p), s;
        live_stage_init(&m, &p, bpm100);
        m.play = 1;
        if (scene[6] == 'k') {
            npiq_rico r = { 10, 60, 8, 15, 0, NPIQ_RICO_NORMAL, 0 };
            (void)npiq_pattern_rico_set(&p, NPIQ_TRACK_KIT, NPIQ_KIT_KICK, &r);
            live_rico(&p, NPIQ_TRACK_KIT, NPIQ_KIT_KICK, 5, LIVE_NO_PAGE, bpm100, ui_lens_tenths(&m), 3, &m);
        } else {
            npiq_rico r = { 60, 40, 5, 25, 120, NPIQ_RICO_INVERTED, 0 };
            p.trk[1].length = 20;
            for (s = 0; s < 20; s += 3) {
                p.trk[1].step[s].on = 1;
                p.trk[1].step[s].flags = s % 2u ? NPIQ_STEP_RICOCHET : 0u;
            }
            (void)npiq_pattern_rico_set(&p, 1, 0, &r);
            live_rico(&p, 1, 0, 17, LIVE_NO_PAGE, bpm100, ui_lens_tenths(&m), -1, &m);
        }
        m.knob_label[0] = UI_S_GRAV;
        m.knob_label[1] = UI_S_BOUNCE;
        m.knob_label[2] = UI_S_BCOUNT;
        m.knob_label[3] = UI_S_DECAY;
        k = 0;
    } else if (!strncmp(scene, "pitch", 5)) {
        /* PITCH (plan 04-07): pitch-fm the FM in just intonation (own) with a bounce over the LENS; pitch-cloud and
         * pitch2-cloud the CLOUD in 12-TET with spread and DRIFT (pages 1 and 2); pitch-kit the KIT: no pitch */
        uint32_t t = !strcmp(scene, "pitch-fm") ? 1u : (!strcmp(scene, "pitch-kit") ? 0u : 2u);
        uint32_t page = !strcmp(scene, "pitch2-cloud") ? 2u : 1u, bpm100;
        if (strcmp(scene, "pitch-fm") && strcmp(scene, "pitch-cloud") && strcmp(scene, "pitch2-cloud") &&
            strcmp(scene, "pitch-kit")) {
            fprintf(stderr, "ui_render: unknown scene %s\n", scene);
            return 2;
        }
        bpm100 = pitch_until(t == 1u ? fm_over : cloud_two);
        live_stage_init(&m, &pe.pat[pe.live], bpm100);
        m.play = 1;
        live_pitch(&pe.pat[pe.live].trk[t].pitch, pe.fm.bank, t, pe.pitch_word[t == 2u], pe.pitch_drift[t == 2u], page, &m);
        k = 0;
    } else if (!strncmp(scene, "sound", 5)) {
        /* SOUND (plan 04-08) from the sound demo's pattern (an edited KEYS and an edited WARM, own 1): sound-fm page 1
         * with operator 2 in focus, sound2-fm page 2 on operator 1, sound-cloud and sound2-cloud pages 1 and 2,
         * sound-kit the KIT: no patch */
        static npiq_pattern p;
        uint32_t t, page, op, bpm100 = npiq_pattern_sound_demo(&p), fmp = 0u;
        if (!strcmp(scene, "sound-keys")) {   /* not in the golden: app-test's reference, KEYS as the factory has it */
            static const npiq_fm_sound none;
            p.fm_sound = none;
            fmp = NPIQ_FM_P_KEYS;
        }
        if (!strcmp(scene, "sound-fm") || !strcmp(scene, "sound2-fm") || !strcmp(scene, "sound-keys"))
            t = 1u;
        else if (!strcmp(scene, "sound-cloud") || !strcmp(scene, "sound2-cloud"))
            t = 2u;
        else if (!strcmp(scene, "sound-kit"))
            t = 0u;
        else {
            fprintf(stderr, "ui_render: unknown scene %s\n", scene);
            return 2;
        }
        page = scene[5] == '2' ? 2u : 1u;
        op = page == 2u || fmp ? 0u : 1u;
        live_stage_init(&m, &p, bpm100);
        m.play = 1;
        live_sound(&p.fm_sound, &p.cloud_sound, fmp, 0u, t, page, op, 0u, &m);
        k = 0;
    } else if (!strncmp(scene, "signal", 6)) {
        /* SIGNAL (plan 05-05): signal-p1 WEAR 0 (clean = worn: a flat residual) on FM, signal-p1-wear WEAR 100 with a
         * residual past the LENS, signal-p1-sel SEL's row, signal-p2 / signal-p2-sel the PUMP figure, signal-off
         * PUMP off on the KIT */
        if (!strcmp(scene, "signal-p1"))
            signal_scene(&m, 1u, 1u, 0u, 0u, 0u, 0);
        else if (!strcmp(scene, "signal-p1-wear"))
            signal_scene(&m, 1u, 1u, 0u, 100u, 0u, 4096);
        else if (!strcmp(scene, "signal-p1-sel"))
            signal_scene(&m, 1u, 1u, 1u, 0u, 0u, 0);
        else if (!strcmp(scene, "signal-p2"))
            signal_scene(&m, 1u, 2u, 0u, 0u, 0u, 0);
        else if (!strcmp(scene, "signal-p2-sel"))
            signal_scene(&m, 1u, 2u, 1u, 0u, 0u, 0);
        else if (!strcmp(scene, "signal-off"))
            signal_scene(&m, 0u, 1u, 0u, 0u, 1u, 0);
        else {
            fprintf(stderr, "ui_render: unknown scene %s\n", scene);
            return 2;
        }
        if (!strcmp(scene, "signal-p1")) {   /* WEAR 0: clean = worn (tests/test_scope.c), drawn flat */
            for (i = 0; i < UI_SIG_COLS; i++)
                m.signal.res[i] = 0;
        }
        k = 0;
    } else if ((k = ui_fixture_find(scene)) < 0 || ui_fixture(k, &m) != 0) {
        fprintf(stderr, "ui_render: unknown scene %s\n", scene);
        return 2;
    }
    if (text) {
        tf = fopen(text, "w");
        if (!tf) {
            perror(text);
            return 1;
        }
        band.text_hook = rec_text;
        band.hook_ctx = tf;
    }
    for (i = 0; i < UI_BANDS; i++) {
        ui_stage_band(&m, i, &band);
        memcpy(screen + i * UI_BAND_PX, band.px, sizeof band_px);
    }
    if (tf && fclose(tf) != 0) {
        perror(text);
        return 1;
    }
    if (png_write_rgb565(out, screen, UI_W, UI_BAND_H * UI_BANDS, scale) != 0) {
        fprintf(stderr, "ui_render: cannot write %s\n", out);
        return 1;
    }
    return 0;
}
