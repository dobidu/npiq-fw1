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
 * The wear visual (plan 05-06): stage-wear50 / stage-wear100 (basic at WEAR 50 / 100), time-wear100 (time-kit),
 * pitch-wear100 (pitch-fm), signal-p1-wear100 (signal-p1-wear's data), all at tick 5, and stage-clean (basic at WEAR
 * 100 with CLEAN SCREEN: basic's picture). --wear W --tick T --clean C set the model's on any scene. --sweep checks
 * AC-15 on the scene: every WEAR 33/50/66/83/100 x tick 0..15 against the WEAR 0 render (the measure identical, no
 * new red, CLEAN SCREEN = WEAR 0), prints the changed data share at WEAR 100, and with --visible P fails under P %.
 *
 * The SCENES (plan 07-01): stage2-morph (the STAGE's page 2, morph 30), stage-scenes (SCENE b, FM and TAPE muted).
 *
 * The TAPE (plan 06-04): sound-tape (SOUND page 1, 141 %, dub 50 %, overdubbing: the red write head), sound-tape-glitch
 * (repeat 1/8 reversed: the window, the flow head, the mode words), stage-tape (LANE 4's wave on the demo beat at 50 %:
 * the head away from the cursor), time-tape (TIME with focus TAPE, TRACK 4 32 steps: pages 3-4 past it), all from a
 * synthetic loop written here into a static line and a fixture npiq_tape (no render). --status-sweep checks AC-24 on
 * band 5 (every pixel inside its pictogram's fixed box, ui_status_box; the reel's pixels the same in its 3 states);
 * --knob-step checks AC-22 on sound-tape (each knob one unit moves its part of the figure, band 0 shows value + unit).
 *
 * ui/ draws band by band into one 240 x 40 ui_band; only this host tool assembles the 240 x 240 picture.
 * --text writes one line per text draw: x y w h size box_x1 clipped missing fg bg (fg/bg as RGB565 hex). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../ui/draw.h"
#include "../ui/stage.h"
#include "../ui/palette.h"
#include "../ui/wear.h"
#include "png.h"
#include "ui_fixtures.h"
#include "../core/seq/demo.h"
#include "../app/npiq/live.h"
#include "../app/npiq/layers.h"
#include "../ui/strings.h"
#include "../ui/opening.h"
#include "../core/npiq.h"

static npiq_engine pe;
static int32_t pbuf[2u * 256u];

/* ---- the TAPE's scenes (plan 06-04) ---- */
static int16_t tline[NPIQ_TAPE_LEN];
static npiq_tape tfix;
static npiq_tape_cfg tcfg;

/* half-rate samples a step at bpm100 (a sixteenth): Fs/2 x 60 / bpm / 4 = 2 250 000 000 / (17 x bpm100) / 4 */
static uint32_t tape_step(uint32_t bpm100)
{
    return (2250000000u / (17u * bpm100) + 2u) / 4u;
}

/* a synthetic loop of len samples: 8 slices, each a decaying triangle-wave hit of its own level, slice 6 silent, an
 * echo at half level mid-slice; deterministic, integer */
static void tape_loop(uint32_t len)
{
    static const int16_t level[8] = { 26000, 9000, 18000, 6000, 30000, 14000, 0, 21000 };
    uint32_t i, sl = len / 8u;
    for (i = 0; i < NPIQ_TAPE_LEN; i++)
        tline[i] = 0;
    for (i = 0; i < len; i++) {
        uint32_t k = i / sl > 7u ? 7u : i / sl, n = i - k * sl, ph = i % 48u;
        int32_t tri = ph < 24u ? (int32_t)ph * 2 - 24 : 72 - (int32_t)ph * 2;   /* -24 .. 24 */
        int32_t env = (int32_t)level[k] * (int32_t)(sl - (n < sl ? n : sl)) / (int32_t)sl;
        if (n >= sl / 2u)
            env += (int32_t)level[k] / 2 * (int32_t)(sl - n) / (int32_t)sl;
        tline[i] = (int16_t)(tri * env / 24 > 32767 ? 32767 : tri * env / 24);
    }
}

/* the fixture: a loop of len at rd (and a gesture when mode != 0), the settings; scan it whole and fill the model */
static void tape_fixture(ui_stage *m, uint32_t len, uint32_t rd, uint32_t rec, uint32_t w, int speed, uint32_t dub,
                         uint32_t mode, uint32_t gws, uint32_t gn, uint32_t fl, uint32_t steps)
{
    static const npiq_tape zero;
    live_tscan s = { 0, 0, 0, 0 };
    uint32_t k;
    tfix = zero;
    tape_loop(len);
    tfix.line = tline;
    tfix.len = len;
    tfix.rd.i = rd;
    tfix.rec = rec;
    tfix.w = w;
    tfix.firsts = 1;
    if (mode) {
        tfix.gon = 1;
        tfix.glitch_mode = mode;
        tfix.gws = gws;
        tfix.gn = gn;
        tfix.fl.i = fl;
    }
    tcfg.speed = (int8_t)(speed - 100);
    tcfg.rev = (uint8_t)((mode & 4u) != 0u);
    tcfg.dub = (uint8_t)dub;
    tcfg.input_off = 0;
    for (k = 0; k < UI_TAPE_BUCKETS / LIVE_TAPE_SCAN; k++)
        (void)live_tape_scan(&tfix, &m->tape, &s);
    (void)live_tape_fill(&tfix, &tcfg, steps, &m->tape);
    m->tape_rec = (uint8_t)(rec == NPIQ_TAPE_FIRST || rec == NPIQ_TAPE_DUB ? UI_TAPE_WRITING : UI_TAPE_IDLE);
}

/* 0: built; the scene's name otherwise unknown */
static int tape_scene(const char *scene, ui_stage *m)
{
    static npiq_pattern p;
    uint32_t bpm100 = npiq_pattern_tape_demo(&p), step = tape_step(bpm100);   /* TRACK 4: 16 steps, a sixteenth */
    if (!strcmp(scene, "sound-tape") || !strcmp(scene, "sound-tape-glitch")) {
        uint32_t len = 16u * step, g = scene[10] == '-';
        npiq_pattern_tape_clear(&p);
        live_stage_init(m, &p, bpm100);
        m->play = 1;
        if (g)   /* repeat 1/8 (5 337 at 124 bpm) reversed, from 5/8 of the loop; the flow at 0.7 */
            tape_fixture(m, len, len * 5u / 8u + 2000u, NPIQ_TAPE_IDLE, 0u, 100, 0u, 3u | 4u, len * 5u / 8u, 5337u,
                         len * 7u / 10u, 16u);
        else
            tape_fixture(m, len, len * 3u / 8u, NPIQ_TAPE_DUB, len * 3u / 8u + 7000u, 141, 50u, 0u, 0u, 0u, 0u, 16u);
        live_sound(&p.fm_sound, &p.cloud_sound, &tcfg, 0u, 0u, 0u, NPIQ_TRACK_TAPE, 1u, 0u, 0u, m);
        return 0;
    }
    if (!strcmp(scene, "sound2-tape-usb")) {   /* SOUND page 2, focus TAPE (plan 07-04): KNOB 1 the source, usb */
        npiq_pattern_tape_clear(&p);
        live_stage_init(m, &p, bpm100);
        live_sound(&p.fm_sound, &p.cloud_sound, &tcfg, 1u, 0u, 0u, NPIQ_TRACK_TAPE, 2u, 0u, 0u, m);
        return 0;
    }
    if (!strcmp(scene, "stage-tape")) {   /* the demo beat's TRACK 4 steps over the wave; playing step 9 at 50 %: the
                                           * head at a quarter of the loop, away from the cursor */
        uint32_t len = 16u * step;
        npiq_pattern_tape_clear(&p);
        npiq_pattern_tape_slices(&p);      /* 16 steps (06-02's demo): a dot on each, over the wave */
        live_stage_init(m, &p, bpm100);
        m->play = 1;
        m->focus = UI_TRK_TAPE;
        live_lane(&p, NPIQ_TRACK_TAPE, 9u, bpm100, ui_lens_tenths(m), &m->lane[NPIQ_TRACK_TAPE]);
        tape_fixture(m, len, len / 4u + 300u, NPIQ_TAPE_IDLE, 0u, 50, 0u, 0u, 0u, 0u, 0u, live_tape_steps(&p));
        return 0;
    }
    if (!strcmp(scene, "time-tape")) {    /* TRACK 4 32 steps: bands 1-2 the loop's halves, 3-4 past the length */
        uint32_t len = 32u * step;
        npiq_pattern_tape_clear(&p);
        npiq_pattern_tape_slices(&p);
        p.trk[NPIQ_TRACK_TAPE].length = 32u;
        live_stage_init(m, &p, bpm100);
        m->play = 1;
        live_time(&p, NPIQ_TRACK_TAPE, 0u, 21u, LIVE_NO_PAGE, bpm100, ui_lens_tenths(m), m);
        tape_fixture(m, len, len * 21u / 32u + 500u, NPIQ_TAPE_IDLE, 0u, 100, 0u, 0u, 0u, 0u, 0u, live_tape_steps(&p));
        return 0;
    }
    return 1;
}

/* AC-24 (audit M2): band 5 over the state combinations; every non-black pixel in exactly one box; the boxes do not
 * overlap; the reel's pixels the same in its 3 states; every box lit somewhere */
static int status_sweep(ui_band *band)
{
    static const uint16_t bpms[4] = { 1, 60, 124, 300 };
    static const uint8_t mutes[4] = { 0, 5, 10, 15 };
    static ui_stage m;
    static uint8_t reel_px[3][11 * 11];
    uint32_t used = 0, n = 0, v;
    int i, j, x, y, fails = 0;
    for (i = 0; i < UI_STATUS_BOXES; i++)
        for (j = i + 1; j < UI_STATUS_BOXES; j++) {
            const uint8_t *a = ui_status_box[i], *b = ui_status_box[j];
            if (a[0] < b[0] + b[2] && b[0] < a[0] + a[2] && a[1] < b[1] + b[3] && b[1] < a[1] + a[3]) {
                fprintf(stderr, "FAIL AC-24: boxes %d and %d overlap\n", i, j);
                fails++;
            }
        }
    for (v = 0; v < 4u * 2u * 2u * 2u * 3u * 2u * 4u * 2u * 3u * 2u; v++) {
        uint32_t r = v;
        static const ui_stage zero;
        m = zero;
        m.bpm = bpms[r % 4u]; r /= 4u;
        m.play = (uint8_t)(r % 2u); r /= 2u;
        m.rec = (uint8_t)(r % 2u); r /= 2u;
        m.scene_b = (uint8_t)(r % 2u); r /= 2u;
        m.clock = (uint8_t)(r % 3u); r /= 3u;
        m.clock_locked = (uint8_t)(r % 2u); r /= 2u;
        m.mute_mask = mutes[r % 4u]; r /= 4u;
        m.step_lock = (uint8_t)(r % 2u); r /= 2u;
        m.tape_rec = (uint8_t)(r % 3u); r /= 3u;
        m.batt_low = (uint8_t)(r % 2u);
        ui_stage_band(&m, 5, band);
        n++;
        for (y = 0; y < UI_BAND_H; y++)
            for (x = 0; x < UI_W; x++) {
                int in = -1, c = 0;
                if (band->px[y * UI_W + x] == UI_C_BLACK)
                    continue;
                for (i = 0; i < UI_STATUS_BOXES; i++) {
                    const uint8_t *a = ui_status_box[i];
                    if (x >= a[0] && x < a[0] + a[2] && y >= a[1] && y < a[1] + a[3]) {
                        in = i;
                        c++;
                    }
                }
                if (c != 1) {
                    if (fails < 10)
                        fprintf(stderr, "FAIL AC-24: state %u pixel %d,%d in %d boxes\n", (unsigned)v, x, y, c);
                    fails++;
                } else {
                    used |= 1u << in;
                }
            }
        if (m.bpm == 124u && !m.play && !m.rec && !m.scene_b && !m.clock && !m.clock_locked && !m.mute_mask &&
            !m.step_lock && !m.batt_low) {   /* the reel alone changes: its pixel set */
            const uint8_t *a = ui_status_box[8];
            for (y = 0; y < a[3]; y++)
                for (x = 0; x < a[2]; x++)
                    reel_px[m.tape_rec][y * 11 + x] = band->px[(a[1] + y) * UI_W + a[0] + x] != UI_C_BLACK;
        }
    }
    if (memcmp(reel_px[0], reel_px[1], sizeof reel_px[0]) || memcmp(reel_px[0], reel_px[2], sizeof reel_px[0])) {
        fprintf(stderr, "FAIL AC-24: the TAPE reel's pixels differ between its states\n");
        fails++;
    }
    if (used != (1u << UI_STATUS_BOXES) - 1u) {
        fprintf(stderr, "FAIL AC-24: a box is never lit (mask %x)\n", (unsigned)used);
        fails++;
    }
    printf("AC-24 status sweep%s: %u states, %d pictogram boxes fixed, the reel's pixels the same in 3 states\n",
           fails ? " FAILED" : " ok", (unsigned)n, UI_STATUS_BOXES);
    return fails;
}

/* the pixels of bands 1-2 that differ between two models */
static int fig_diff(const ui_stage *a, const ui_stage *b, ui_band *band)
{
    static uint16_t pa[UI_BAND_PX];
    int k, i, d = 0;
    for (k = 1; k <= 2; k++) {
        ui_stage_band(a, k, band);
        memcpy(pa, band->px, sizeof pa);
        ui_stage_band(b, k, band);
        for (i = 0; i < UI_BAND_PX; i++)
            d += pa[i] != band->px[i];
    }
    return d;
}

/* AC-22 on sound-tape: each knob one unit (speed 141 -> 142, rev, dub 50 -> 51, input 100 -> 99) moves its part of
 * the figure (speed: the marker 1 px; dub / input: the bar's end 1 px), and band 0 shows the value and its unit */
static int knob_step(ui_band *band)
{
    static ui_stage a, b;
    static const char *const name[4] = { "speed", "rev", "dub", "input" };
    int k, fails = 0;
    (void)tape_scene("sound-tape", &a);
    for (k = 0; k < 4; k++) {
        npiq_tape_cfg c = tcfg;
        int d, moved;
        b = a;
        if (k == 0) c.speed++;
        else if (k == 1) c.rev ^= 1u;
        else if (k == 2) c.dub++;
        else c.input_off++;
        (void)live_tape_fill(&tfix, &c, 16u, &b.tape);
        {
            static const npiq_fm_sound fm0;
            static const npiq_cloud_sound cl0;
            live_sound(&fm0, &cl0, &c, 0u, 0u, 0u, NPIQ_TRACK_TAPE, 1u, 0u, 0u, &b);
        }
        d = fig_diff(&a, &b, band);
        moved = k == 0 ? ui_tape_speed_x(b.tape.speed) - ui_tape_speed_x(a.tape.speed)
              : k == 2 ? ui_tape_bar_x(b.tape.dub) - ui_tape_bar_x(a.tape.dub)
              : k == 3 ? ui_tape_bar_x(a.tape.input) - ui_tape_bar_x(b.tape.input) : (b.tape.rev != a.tape.rev);
        if (d < 1 || moved != 1 || (k != 1 && b.sound.knob[k].unit != UI_S_PCT) ||
            (k == 1 && b.sound.knob[k].fmt != UI_KF_NAME)) {
            fprintf(stderr, "FAIL AC-22: %s one unit: %d px changed, its part moved %d px\n", name[k], d, moved);
            fails++;
        } else {
            printf("AC-22 %s: one unit moves its part 1 px (%d figure px changed), value and unit in band 0\n", name[k], d);
        }
    }
    return fails;
}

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
        if (peak_min < 0 && c < UI_SIG_COLS + 512u)   /* a fixed render (demo-close), then one snapshot */
            continue;
        peak = live_scope_snap(sc.clean, sc.worn, npiq_engine_scope_index(&pe), m->signal.res);
        if (peak_min < 0 || peak >= peak_min)
            break;
    }
    live_signal(&p.signal[t], &p.master, &p.fx, &p.pump, t, page, sel, m);
    m->signal.lens = (uint8_t)(peak_min > 0 ? UI_SLENS_6 : ui_scope_lens_for(peak));   /* wear: past the LENS */
}

static void rec_text(void *ctx, const ui_text_rec *r)
{
    FILE *f = ctx;
    fprintf(f, "%d %d %d %d %d %d %d %d %04x %04x\n", r->x, r->y, r->w, r->h, r->size, r->box_x1, r->clipped,
            r->missing, r->fg, r->bg);
}

/* the wear scenes (plan 05-06): a base scene with the model's wear, tick and CLEAN SCREEN set */
static const struct { const char *name, *base; uint8_t wear, tick, clean; } wear_scenes[] = {
    { "stage-wear50", "basic", 50, 5, 0 },
    { "stage-wear100", "basic", 100, 5, 0 },
    { "time-wear100", "time-kit", 100, 5, 0 },
    { "pitch-wear100", "pitch-fm", 100, 5, 0 },
    { "signal-p1-wear100", "signal-p1-wear", 100, 5, 0 },
    { "stage-clean", "basic", 100, 5, 1 },
};

/* the overlay scenes (plan 07-05): a base scene with a LAYER's legend (state) or the help (help 1: the base's screen
 * and page), from app/npiq/layers.c's tables, the emphasis as the app computes it (layers_hi) */
static const struct {
    const char *name, *base;
    uint8_t help, state, slot, focus, mutes, type;
} ovl_scenes[] = {
    { "legend-arp", "basic", 0, LAYER_ARP, 0, 0, 0, 0 },
    { "legend-save", "basic", 0, LAYER_SAVE, 0, 0, 0, 0 },
    { "legend-copy", "basic", 0, LAYER_COPY, 0, 0, 0, 0 },
    { "legend-fx", "basic", 0, LAYER_FX, 0, 0, 0, 0 },
    { "legend-rec-keys", "basic", 0, LAYER_REC_KEYS, 0, 0, 1u << UI_TRK_FM, 0 },
    { "legend-rec-steps", "basic", 0, LAYER_REC_STEPS, 0, 0, 0, STEPS_TYPE_MONO },
    { "legend-sel-keys", "basic", 0, LAYER_SEL_KEYS, 0, UI_TRK_KIT, 0, 0 },
    { "legend-sel-steps", "basic", 0, LAYER_SEL_STEPS, 0, UI_TRK_KIT, 0, STEPS_TYPE_MONO },
    { "help-stage", "basic", 1, 0, 0, 0, 0, 0 },
    { "help-stage2", "stage2-morph", 1, 0, 0, 0, 0, 0 },
    { "help-time", "time-kit", 1, 0, 0, 0, 0, 0 },
    { "help-time2", "time2-kit", 1, 0, 0, 0, 0, 0 },
    { "help-pitch", "pitch-fm", 1, 0, 0, 0, 0, 0 },
    { "help-pitch2", "pitch2-cloud", 1, 0, 0, 0, 0, 0 },
    { "help-sound", "sound-fm", 1, 0, 0, 0, 0, 0 },
    { "help-sound2", "sound2-fm", 1, 0, 0, 0, 0, 0 },
    { "help-signal", "signal-p1", 1, 0, 0, 0, 0, 0 },
    { "help-signal2", "signal-p2", 1, 0, 0, 0, 0, 0 },
    { "help-setup", "setup", 1, 0, 0, 0, 0, 0 },                  /* plan 07-06 */
    /* app-test's references (not in the golden): the app's boot screen under the overlay, as the simulator shows it */
    { "app-legend-arp", "demo", 0, LAYER_ARP, 0, 0, 0, 0 },
    { "app-legend-save", "demo", 0, LAYER_SAVE, 0, 0, 0, 0 },
    { "app-help-stage", "demo", 1, 0, 0, 0, 0, 0 },
};

static uint16_t sw0[UI_W * UI_BAND_H * UI_BANDS], sw1[UI_W * UI_BAND_H * UI_BANDS];
static uint8_t sw_prot[UI_W * UI_BAND_H * UI_BANDS];
static int sw_boxes;   /* the most text boxes one band recorded (UI_WEAR_RECTS must exceed it by >= 4) */

static void draw_screen(const ui_stage *m, ui_band *band, uint16_t *scr, uint8_t *prot)
{
    int i, k, x, y;
    for (i = 0; i < UI_BANDS; i++) {
        ui_stage_band(m, i, band);
        memcpy(scr + i * UI_BAND_PX, band->px, UI_BAND_PX * sizeof(uint16_t));
        if (!prot)
            continue;
        if (band->nwrect + band->wover > sw_boxes)
            sw_boxes = band->nwrect + band->wover;
        /* AC-15's measure: anything not in the data set and not black, every text box, left of UI_WEAR_X0, bands
         * 0 and 5 */
        for (k = 0; k < UI_BAND_PX; k++) {
            uint16_t c = band->px[k];
            prot[i * UI_BAND_PX + k] = (uint8_t)(i == 0 || i == 5 || k % UI_W < UI_WEAR_X0 ||
                                                 (!ui_wear_is_data_colour(c) && c != UI_C_BLACK));
        }
        for (k = 0; k < band->nwrect; k++)
            for (y = band->wrect[k][1]; y <= band->wrect[k][3]; y++)
                for (x = band->wrect[k][0]; x <= band->wrect[k][2]; x++)
                    prot[y * UI_W + x] = 1;
    }
}

/* AC-15 over the wear grid; returns the number of failures */
static int wear_sweep(const char *scene, ui_stage *m, ui_band *band, double visible)
{
    static const uint8_t wears[] = { 33, 50, 66, 83, 100 };
    ui_stage keep = *m;
    int w, t, i, fails = 0, data0 = 0, changed = 0;
    m->wear = 0;
    m->wear_tick = 0;
    m->clean = 0;
    draw_screen(m, band, sw0, sw_prot);
    for (i = 0; i < UI_W * UI_BAND_H * UI_BANDS; i++)
        data0 += ui_wear_is_data_colour(sw0[i]) && !sw_prot[i];
    for (w = 0; w < (int)sizeof wears; w++)
        for (t = 0; t < 16; t++) {
            int bad = 0, red = 0;
            m->wear = wears[w];
            m->wear_tick = (uint8_t)t;
            draw_screen(m, band, sw1, NULL);
            for (i = 0; i < UI_W * UI_BAND_H * UI_BANDS; i++) {
                bad += sw_prot[i] && sw1[i] != sw0[i];
                red += sw1[i] == UI_C_RED && sw0[i] != UI_C_RED;
                if (wears[w] == 100 && t == 5)
                    changed += ui_wear_is_data_colour(sw0[i]) && !sw_prot[i] && sw1[i] != sw0[i];
            }
            if (bad || red) {
                fprintf(stderr, "FAIL AC-15 %s: wear %d tick %d: %d measure px changed, %d new red px\n", scene,
                        wears[w], t, bad, red);
                fails++;
            }
        }
    m->wear = 100;
    m->wear_tick = 7;
    m->clean = 1;
    draw_screen(m, band, sw1, NULL);
    if (memcmp(sw0, sw1, sizeof sw0)) {
        fprintf(stderr, "FAIL CLEAN SCREEN %s: wear 100 with clean differs from wear 0\n", scene);
        fails++;
    }
    {
        double pct = data0 ? 100.0 * changed / data0 : 0.0;
        printf("wear sweep %s: 80 renders, measure identical%s; wear 100 tick 5 changes %.1f %% of %d data px; "
               "at most %d text boxes in a band\n", scene, fails ? " NOT" : "", pct, data0, sw_boxes);
        if (sw_boxes > UI_WEAR_RECTS - 4) {
            fprintf(stderr, "FAIL %s: %d text boxes in a band, UI_WEAR_RECTS %d leaves under 4 spare\n", scene,
                    sw_boxes, UI_WEAR_RECTS);
            fails++;
        }
        if (visible > 0 && pct < visible) {
            fprintf(stderr, "FAIL %s: wear 100 changes %.1f %% of the data, under %.1f %%\n", scene, pct, visible);
            fails++;
        }
    }
    *m = keep;
    return fails;
}

/* --bench N: the wear pass (WEAR 100) and the meter (ui_lum_band) on the scene's busiest band, host time (C clock()),
 * mean of N; the restore copy timed alone and taken off */
static void bench(const char *scene, ui_stage *m, ui_band *band, int n)
{
    static uint16_t keep[UI_BAND_PX];
    int k, i, best = 1, most = -1;
    clock_t t0;
    double tc, tp, tl;
    volatile uint32_t sink = 0;
    m->wear = 0;
    m->clean = 0;
    for (k = 1; k <= 4; k++) {
        int d = 0;
        ui_stage_band(m, k, band);
        for (i = 0; i < UI_BAND_PX; i++)
            d += ui_wear_is_data_colour(band->px[i]);
        if (d > most) {
            most = d;
            best = k;
        }
    }
    ui_stage_band(m, best, band);
    memcpy(keep, band->px, sizeof keep);
    t0 = clock();
    for (i = 0; i < n; i++) {
        memcpy(band->px, keep, sizeof keep);
        sink += band->px[i % UI_BAND_PX];
    }
    tc = (double)(clock() - t0);
    t0 = clock();
    for (i = 0; i < n; i++) {
        memcpy(band->px, keep, sizeof keep);
        (void)ui_wear_band(band, 100, (unsigned)i);
    }
    tp = (double)(clock() - t0) - tc;
    t0 = clock();
    for (i = 0; i < n; i++)
        sink += ui_lum_band(band);
    tl = (double)(clock() - t0);
    printf("bench %s band %d (%d data px): wear pass %.1f us, meter %.1f us (host, mean of %d)\n", scene, best, most,
           tp * 1e6 / CLOCKS_PER_SEC / n, tl * 1e6 / CLOCKS_PER_SEC / n, n);
    (void)sink;
}

/* the opening's scenes (plan 07-06): the frame time of each; "opening" alone takes --t */
static const struct { const char *name; uint32_t t; } open_scenes[] = {
    { "opening-0", 0 },
    { "opening-bidu-half", UI_OPEN_T_A + 5u * UI_OPEN_STEP_A },          /* step 6: 90 degrees */
    { "opening-npiq", UI_OPEN_T_A + 12u * UI_OPEN_STEP_A },              /* the hold: "npiq" drawn plainly */
    { "opening-fm-half", UI_OPEN_T_B + 5u * UI_OPEN_STEP_B },            /* the m at 90 degrees */
    { "opening-end", UI_OPEN_LEN },
};

/* -1: not an opening scene; else the frame time */
static long open_scene_t(const char *scene, long t_arg)
{
    int k;
    if (!strcmp(scene, "opening"))
        return t_arg < 0 ? 0 : t_arg;
    for (k = 0; k < (int)(sizeof open_scenes / sizeof open_scenes[0]); k++)
        if (!strcmp(scene, open_scenes[k].name))
            return (long)open_scenes[k].t;
    return -1;
}

int main(int argc, char **argv)
{
    const char *scene = NULL, *out = NULL, *text = NULL;
    int scale = 1, i, k, oi = -1, wear = -1, tick = -1, clean = -1, sweep = 0, nbench = 0;
    long t_arg = -1, topen;
    double visible = 0;
    const char *wname = NULL;
    static uint16_t screen[UI_W * UI_BAND_H * UI_BANDS];
    static uint16_t band_px[UI_BAND_PX];
    static ui_band band;
    static ui_stage m;
    FILE *tf = NULL;

    band.px = band_px;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--scene") && i + 1 < argc)
            scene = argv[++i];
        else if (!strcmp(argv[i], "--out") && i + 1 < argc)
            out = argv[++i];
        else if (!strcmp(argv[i], "--text") && i + 1 < argc)
            text = argv[++i];
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc)
            scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--wear") && i + 1 < argc)
            wear = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--tick") && i + 1 < argc)
            tick = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--clean") && i + 1 < argc)
            clean = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--visible") && i + 1 < argc)
            visible = atof(argv[++i]);
        else if (!strcmp(argv[i], "--sweep"))
            sweep = 1;
        else if (!strcmp(argv[i], "--status-sweep"))
            return status_sweep(&band) ? 1 : 0;
        else if (!strcmp(argv[i], "--knob-step"))
            return knob_step(&band) ? 1 : 0;
        else if (!strcmp(argv[i], "--bench") && i + 1 < argc)
            nbench = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--t") && i + 1 < argc)
            t_arg = atol(argv[++i]);
        else {
            fprintf(stderr, "usage: ui_render --scene NAME --out FILE.png [--scale N] [--text FILE.txt] [--wear W] "
                            "[--tick T] [--clean C] [--sweep [--visible P]] [--bench N] [--t MS]\n");
            return 2;
        }
    }
    if (!scene || (!out && !sweep && !nbench) || scale < 1 || scale > 8 || wear > 100 || tick > 255 || clean > 1) {
        fprintf(stderr, "ui_render: --scene and --out (or --sweep) are required; --scale 1..8, --wear 0..100\n");
        return 2;
    }
    if ((topen = open_scene_t(scene, t_arg)) >= 0) {   /* the opening: its own renderer, no wear, no text */
        if (sweep || nbench)
            return 0;                      /* the opening is never worn: nothing to sweep */
        for (i = 0; i < UI_BANDS; i++) {
            band.y0 = i * UI_BAND_H;
            ui_opening_band(&band, (uint32_t)topen);
            memcpy(screen + i * UI_BAND_PX, band.px, sizeof band_px);
        }
        if (text && (tf = fopen(text, "w")) != NULL)
            fclose(tf);                    /* an empty sidecar: no text boxes */
        if (png_write_rgb565(out, screen, UI_W, UI_BAND_H * UI_BANDS, scale) != 0) {
            fprintf(stderr, "ui_render: cannot write %s\n", out);
            return 1;
        }
        return 0;
    }
    for (k = 0; k < (int)(sizeof wear_scenes / sizeof wear_scenes[0]); k++)
        if (!strcmp(scene, wear_scenes[k].name)) {
            wname = scene;
            scene = wear_scenes[k].base;
            if (wear < 0)
                wear = wear_scenes[k].wear;
            if (tick < 0)
                tick = wear_scenes[k].tick;
            if (clean < 0)
                clean = wear_scenes[k].clean;
        }
    for (k = 0; k < (int)(sizeof ovl_scenes / sizeof ovl_scenes[0]); k++)
        if (!strcmp(scene, ovl_scenes[k].name)) {
            oi = k;
            scene = ovl_scenes[k].base;
        }
    band.px = band_px;
    if (!strcmp(scene, "stage2-morph") || !strcmp(scene, "stage-scenes")) {
        /* the SCENES (plan 07-01): stage2-morph the STAGE's page 2 at morph 30 (KNOB 1's label and the bar);
         * stage-scenes basic with SCENE b in force and FM and TAPE muted (their LANES' points the dotted ring) */
        int t, j;
        (void)ui_fixture(0, &m);
        if (!strcmp(scene, "stage2-morph")) {
            m.page = 2;
            m.morph = 30;
            m.knob_label[0] = UI_S_MORPH;
            m.knob_label[1] = UI_S_TEMPO;   /* KNOB 2 the tempo (plan 07-06 decision 1) */
            m.knob_label[2] = m.knob_label[3] = UI_KNOB_BLANK;
        } else {
            m.scene_b = 1;
            m.mute_mask = 1u << UI_TRK_FM | 1u << UI_TRK_TAPE;
            for (t = 0; t < UI_TRACKS; t++)
                for (j = 0; j < m.lane[t].n && (m.mute_mask >> t & 1u); j++)
                    m.lane[t].note[j].state = UI_DOT_MUTE;
        }
        k = 0;
    } else if (!strncmp(scene, "stage-clk-", 10)) {
        /* the status band's clock (plan 07-04, docs/MIDI.md "Clock in"): basic with a USB clock locked, a TRS clock
         * acquiring (not underlined), a clock lost, a clock set aside by the panel's STOP */
        (void)ui_fixture(0, &m);
        if (!strcmp(scene + 10, "usb"))
            m.clock = UI_CLOCK_USB, m.clock_locked = 1;
        else if (!strcmp(scene + 10, "trs"))
            m.clock = UI_CLOCK_TRS, m.clock_locked = 0;
        else if (!strcmp(scene + 10, "lost"))
            m.clock = UI_CLOCK_LOST, m.clock_locked = 0;
        else
            m.clock = UI_CLOCK_EXT, m.clock_locked = 0;
        k = 0;
    } else if (!strcmp(scene, "setup") || !strcmp(scene, "setup-cursor2") || !strcmp(scene, "app-setup")) {
        /* SETUP (plan 07-06): the rows as a first boot has them (clean off, the tempo, clock auto, midi on; about
         * below, scrolled to), the cursor on clean, or on clock (setup-cursor2). basic's status band; app-setup:
         * the app's boot screen's (app-test's reference, not in the golden) */
        static const uint8_t names[4] = { UI_S_CLEAN, UI_S_TEMPO, UI_S_CLOCK, UI_S_MIDI };
        static const uint8_t vals[4] = { UI_S_OFF, UI_SETUP_NUM, UI_S_AUTO, UI_S_ON };
        uint32_t bpm100x;
        if (!strcmp(scene, "app-setup")) {
            static npiq_pattern p;
            bpm100x = npiq_pattern_demo_beat(&p);
            npiq_pattern_tape_clear(&p);
            live_stage_init(&m, &p, bpm100x);
        } else {
            (void)ui_fixture(0, &m);
            bpm100x = (uint32_t)m.bpm * 100u;
        }
        m.screen = UI_SCREEN_SETUP;
        for (i = 0; i < 4; i++) {
            m.setup.name[i] = names[i];
            m.setup.val[i] = vals[i];
        }
        m.setup.num = (uint16_t)((bpm100x + 5u) / 10u);
        m.setup.cursor = (uint8_t)(!strcmp(scene, "setup-cursor2") ? 2 : 0);
        m.knob_label[0] = names[m.setup.cursor];
        m.knob_label[1] = m.knob_label[2] = m.knob_label[3] = UI_KNOB_BLANK;
        m.edit = -1;
        k = 0;
    } else if (!strcmp(scene, "demo")) {
        static npiq_pattern p;
        uint32_t bpm100 = npiq_pattern_demo_beat(&p);
        npiq_pattern_tape_clear(&p);       /* the app's boot pattern (plan 06-02, M6 (a)) */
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
        live_pitch(&pe.pat[pe.live].trk[t].slot.pitch, pe.fm.bank, t, pe.pitch_word[t == 2u], pe.pitch_drift[t == 2u], page, &m);
        k = 0;
    } else if (!tape_scene(scene, &m)) {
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
        live_sound(&p.fm_sound, &p.cloud_sound, &p.trk[NPIQ_TRACK_TAPE].slot.tape, 0u, fmp, 0u, t, page, op, 0u, &m);
        k = 0;
    } else if (!strncmp(scene, "signal", 6)) {
        /* SIGNAL (plan 05-05): signal-p1 WEAR 0 (clean = worn: a flat residual) on FM, signal-p1-wear WEAR 100 with a
         * residual past the LENS, signal-p1-sel SEL's row, signal-p2 / signal-p2-sel the PUMP figure, signal-off
         * PUMP off on the KIT */
        if (!strcmp(scene, "signal-p1"))
            signal_scene(&m, 1u, 1u, 0u, 0u, 0u, 0);
        else if (!strcmp(scene, "signal-p1-wear"))
            signal_scene(&m, 1u, 1u, 0u, 100u, 0u, 4096);
        else if (!strcmp(scene, "signal-p1-wear40"))   /* demo-close (plan 05-07): WEAR 40, a fixed render, the
                                                          * LENS from the residual; not a golden scene */
            signal_scene(&m, 1u, 1u, 0u, 40u, 0u, -1);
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
    if (oi >= 0) {                         /* the overlay over the base (plan 07-05) */
        if (ovl_scenes[oi].help) {
            m.ovl = UI_OVL_HELP;
            m.blk = layers_help(m.screen, m.page);
            m.hi = 0;
        } else {
            layer_now now = { 0, 0, 0, 0, 0 };
            now.slot = ovl_scenes[oi].slot, now.focus = ovl_scenes[oi].focus;
            now.mutes = ovl_scenes[oi].mutes, now.type = ovl_scenes[oi].type;
            m.ovl = UI_OVL_LEGEND;
            m.blk = layers_get((enum layer_state)ovl_scenes[oi].state);
            m.hi = layers_hi((enum layer_state)ovl_scenes[oi].state, &now);
        }
    }
    if (wear >= 0)
        m.wear = (uint8_t)wear;
    if (tick >= 0)
        m.wear_tick = (uint8_t)tick;
    if (clean >= 0)
        m.clean = (uint8_t)clean;
    if (nbench > 0) {
        bench(wname ? wname : scene, &m, &band, nbench);
        return 0;
    }
    if (sweep)
        return wear_sweep(wname ? wname : scene, &m, &band, visible) ? 1 : 0;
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
