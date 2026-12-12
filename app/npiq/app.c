/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the app on fm1-base (docs/APP.md). Part of fm1-base's unity build (device/unity.c, host/plat_host.c),
 * after the platform: lcd_blit and the canvas cv_px are in scope.
 *
 *   audio   app_render -> npiq_render (core/, RAM code on the FM-1), nothing else touches the samples
 *   screen  app_frame  -> the STAGE (ui/), at most two 240 x 40 bands a frame, drawn into fm1-base's canvas and blitted
 *   input   the controls change the STAGE's view model (docs/CONTROLS.md); the sequencer that plays it is phase 3
 *
 * The view model is the UI's alone in this phase: the render reads nothing of it, so they share no state but the
 * MASTER the platform passes. Phase 3 hands values to the render through single-word or double-buffered fields. */
#include "../../core/npiq.h"
#include "../../ui/draw.h"
#include "../../ui/palette.h"
#include "../../ui/stage.h"
#include "../../ui/strings.h"
#include "../../host/ui_fixtures.h"

#define NPIQ_SEED 0x6E706971u            /* the fixture's seed (tests/golden): the simulator's audio is the golden's */
#define EDIT_HOLD_MS 800u                /* a knob column shows its value this long after the last turn (HANDOFF 5.5.3) */
#define SAY_MS 1300u
#define DRAG_MAX 50                      /* ms, either way; LENS +-50 ms shows it all */
#define JITTER_MAX 50
#define LENGTH_MAX 64
#define DIV_MAX 16

/* ------------------------------------------------------------------ audio --- */
static npiq_engine eng;

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    PLAT_FAR(npiq_render)(&eng, lr, n, master_q12);
}

void app_panic(void)
{
    npiq_init(&eng, NPIQ_SEED);           /* silence: the probe restarts (its clicks are seconds apart) */
}

/* --------------------------------------------------------------- settings --- */
#define SET_MAGIC 0x4E505131u            /* "NPQ1" */
typedef struct {
    uint32_t magic;
    uint32_t rsv;
} settings_t;
static settings_t set;

static void settings_load(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC) {
        set.magic = SET_MAGIC;
        set.rsv = 0;
    }
}

void app_init(void)
{
    npiq_init(&eng, NPIQ_SEED);
    settings_load();
}

/* ------------------------------------------------------------------ state --- */
/* per TRACK: what the controls set. DRAG moves the LANE's dots (the view model); the rest waits for phase 3. */
static struct {
    int16_t drag[UI_TRACKS];             /* ms */
    int16_t jitter[UI_TRACKS];           /* ms */
    int16_t length[UI_TRACKS];           /* steps */
    int16_t div[UI_TRACKS];
    int16_t pitch[UI_TRACKS];            /* cents (PRESETS: the PITCH DEVIATION) */
    int16_t wear[UI_TRACKS];             /* % (ALGORITHM: the SIGNAL DEVIATION) */
} trk;

static struct {
    ui_stage m;                          /* the STAGE's view model */
    ui_stage base;                       /* the boot scene, before DRAG */
    uint8_t dirty;                       /* bands to redraw, bit per band */
    uint32_t edit_at;                    /* when a knob was last turned */
    uint32_t btn;
    char say[24];
    uint32_t say_until;
    int bands_max;                       /* the most bands drawn in one frame (host checks: expect bands_max) */
    int frames;
} ui;

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static void lane_from_drag(int t)        /* the LANE's dots at the TRACK's DRAG */
{
    int k;
    const ui_lane *b = &ui.base.lane[t];
    ui_lane *l = &ui.m.lane[t];
    for (k = 0; k < b->n; k++)
        l->note[k].dev10 = (int16_t)(b->note[k].dev10 + 10 * trk.drag[t]);
    ui.dirty |= (uint8_t)(1u << (t + 1));
}

static void show_edit(int knob, int value, int unit)
{
    ui.m.edit = (int8_t)knob;
    ui.m.edit_value = (int16_t)value;
    ui.m.edit_unit = (uint8_t)unit;
    ui.edit_at = plat_ms();
    ui.dirty |= 1u;
}

static void set_drag(int t, int v)
{
    trk.drag[t] = (int16_t)clampi(v, -DRAG_MAX, DRAG_MAX);
    lane_from_drag(t);
}

/* ------------------------------------------------------------------ input --- */
static void input(void)
{
    uint32_t btn = plat_buttons();
    int sel = (int)(btn >> B_SEL & 1u), f = ui.m.focus, e, k;

    /* the three left encoders: the focus TRACK's three DEVIATIONS; with SEL held, the printed meaning (HANDOFF 5.5.5) */
    if ((e = plat_enc(EN_SELECT)) != 0) {
        if (sel) {
            ui.m.focus = (uint8_t)((f + e % UI_TRACKS + UI_TRACKS) % UI_TRACKS);
            ui.dirty |= 0x1Eu;           /* every LANE: focus, dimming and the LENS text move */
        } else {
            set_drag(f, trk.drag[f] + e);
            show_edit(0, trk.drag[f], UI_S_MS);
        }
    }
    if ((e = plat_enc(EN_PRESET)) != 0 && !sel)
        trk.pitch[f] = (int16_t)clampi(trk.pitch[f] + e, -50, 50);
    if ((e = plat_enc(EN_ALGO)) != 0 && !sel)
        trk.wear[f] = (int16_t)clampi(trk.wear[f] + e, 0, 100);

    /* KNOB 1-4 on the STAGE: DRAG, JITTER, length, div of the focus TRACK */
    for (k = 0; k < 4; k++) {
        if ((e = plat_enc(EN_K1 + k)) == 0)
            continue;
        if (k == 0) {
            set_drag(f, trk.drag[f] + e);
            show_edit(0, trk.drag[f], UI_S_MS);
        } else if (k == 1) {
            trk.jitter[f] = (int16_t)clampi(trk.jitter[f] + e, 0, JITTER_MAX);
            show_edit(1, trk.jitter[f], UI_S_MS);
        } else if (k == 2) {
            trk.length[f] = (int16_t)clampi(trk.length[f] + e, 1, LENGTH_MAX);
            show_edit(2, trk.length[f], UI_S_LENGTH);
        } else {
            trk.div[f] = (int16_t)clampi(trk.div[f] + e, 1, DIV_MAX);
            show_edit(3, trk.div[f], UI_S_DIV);
        }
    }
    if (ui.m.edit >= 0 && plat_ms() - ui.edit_at >= EDIT_HOLD_MS) {
        ui.m.edit = -1;                  /* back to the labels */
        ui.dirty |= 1u;
    }
    ui.btn = btn;
    plat_glow(1);
    plat_leds(btn, 0);
}

void app_input_only(void) { input(); }

/* ----------------------------------------------------------------- screen --- */
void app_say(const char *a, const char *b)    /* the platform's messages, in the knob band for a moment, lowercase */
{
    uint32_t i = 0;
    const char *p;
    for (p = a; p && *p && i < 22u; p++)
        ui.say[i++] = (char)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p);
    if (b && *b && i < 22u)
        ui.say[i++] = ' ';
    for (p = b; p && *p && i < 22u; p++)
        ui.say[i++] = (char)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p);
    ui.say[i] = 0;
    ui.say_until = plat_ms() + SAY_MS;
    ui.dirty |= 1u;
}

static void draw_band(int k)
{
    ui_band b;
    uint32_t i;
    b.px = cv_px;                        /* fm1-base's canvas (APP_CANVAS_PX 240 x 48): no buffer of our own */
    b.text_hook = 0;
    b.hook_ctx = 0;
    ui_stage_band(&ui.m, k, &b);
    if (k == 0 && ui.say[0] && plat_ms() < ui.say_until) {
        ui_fill(&b, 0, 0, UI_W, UI_BAND_H, UI_C_BLACK);
        ui_text(&b, 4, 14, UI_TEXT_LABEL, ui.say, UI_C_TEXT, UI_C_BLACK, UI_W - 1);
    }
    for (i = 0; i < UI_BAND_PX; i++)     /* fm1-base's lcd_blit sends the bytes as they are: the panel's order */
        cv_px[i] = swap16(cv_px[i]);
    lcd_blit(0, (uint32_t)(k * UI_BAND_H), UI_W, UI_BAND_H, cv_px);
}

void app_ui_init(void)
{
    ui_fixture(0, &ui.base);
    ui.m = ui.base;
    ui.dirty = 0x3Fu;
}

void app_frame(void)
{
    int k, drawn = 0;
    input();
    if (ui.say_until && plat_ms() >= ui.say_until) {
        ui.say_until = 0;
        ui.say[0] = 0;
        ui.dirty |= 1u;
    }
    for (k = 0; k < UI_BANDS && drawn < 2; k++)   /* HANDOFF 5.5.8: at most two bands a UI cycle */
        if (ui.dirty >> k & 1u) {
            draw_band(k);
            ui.dirty &= (uint8_t)~(1u << k);
            drawn++;
        }
    if (drawn > ui.bands_max)
        ui.bands_max = drawn;
    ui.frames++;
}

/* -------------------------------------------------------------- companion --- */
int app_file_busy(void) { return 0; }
void app_file_changed(uint32_t obj)
{
    if (obj == OBJ_SETTINGS)
        settings_load();
}

#ifdef PLAT_HOST
/* expect WHAT VALUE: drag, jitter, length, div, pitch, wear (the focus TRACK's), focus, edit (-1 or the knob column),
 * bands_max, dirty (bands waiting) */
int app_expect(const char *what, int *got)
{
    int f = ui.m.focus;
    if (!strcmp(what, "drag"))
        *got = trk.drag[f];
    else if (!strcmp(what, "jitter"))
        *got = trk.jitter[f];
    else if (!strcmp(what, "length"))
        *got = trk.length[f];
    else if (!strcmp(what, "div"))
        *got = trk.div[f];
    else if (!strcmp(what, "pitch"))
        *got = trk.pitch[f];
    else if (!strcmp(what, "wear"))
        *got = trk.wear[f];
    else if (!strcmp(what, "focus"))
        *got = f;
    else if (!strcmp(what, "edit"))
        *got = ui.m.edit;
    else if (!strcmp(what, "bands_max"))
        *got = ui.bands_max;
    else if (!strcmp(what, "dirty"))
        *got = ui.dirty;
    else
        return 0;
    return 1;
}
#endif
