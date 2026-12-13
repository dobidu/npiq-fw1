/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the app on fm1-base (docs/APP.md). Part of fm1-base's unity build (device/unity.c, host/plat_host.c),
 * after the platform: lcd_blit and the canvas cv_px are in scope.
 *
 *   audio   app_render -> npiq_render (core/, RAM code on the FM-1) in instrument mode: the sequencer plays the
 *           pattern, the KIT sounds TRACK 0; nothing else touches the samples
 *   screen  app_frame  -> the STAGE (ui/), drawn from the pattern and the render's playheads (live.c), at most two
 *           240 x 40 bands a frame, into fm1-base's canvas
 *   input   the controls edit the pattern through core/'s handover (npiq_edit_*): the app writes only the buffer the
 *           render does not read, publishes it with one word, and the render takes it at its next block start;
 *           PLAY writes the transport word (docs/CONTROLS.md)
 *
 * The render and the UI share only those words and the two patterns (docs/CORE.md, "Pattern handover"). */
#include "../../core/npiq.h"
#include "../../core/seq/demo.h"
#include "../../ui/draw.h"
#include "../../ui/palette.h"
#include "../../ui/stage.h"
#include "../../ui/strings.h"
#include "live.h"

#define KIT_SEED 0x6B697431u             /* the KIT golden's seed (tests/golden/kit_beat.sha256): the simulator plays it */
#define EDIT_HOLD_MS 800u                /* a knob column shows its value this long after the last turn (HANDOFF 5.5.3) */
#define SAY_MS 1300u
#define JITTER_MAX 100                   /* % of half a step */
#define LENGTH_MAX 64

/* KNOB 4 shows the divisor as the note value: 1/32, 1/16T, 1/16, 1/8T, 1/8, 1/4 (enum npiq_div's order) */
static const int16_t div_shown[NPIQ_DIVS] = { 32, 24, 16, 12, 8, 4 };

/* ------------------------------------------------------------------ audio --- */
static npiq_engine eng;
static npiq_pattern boot_pat;            /* the demo beat the app starts with */
static uint32_t bpm100;

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    PLAT_FAR(npiq_render)(&eng, lr, n, master_q12);
}

/* ------------------------------------------------------------------ state --- */
/* what the controls asked for that the handover has not taken yet: applied at the next npiq_edit_begin, so no detent
 * is lost while a publish is pending (AC-4) */
static struct {
    int drag10[UI_TRACKS];
    int jitter[UI_TRACKS];
    int length[UI_TRACKS];
    int div[UI_TRACKS];
    int any;
} want;

static int16_t pitch[UI_TRACKS];         /* cents (PRESETS: the PITCH DEVIATION; no sound until phase 4) */
static int16_t wear[UI_TRACKS];          /* % (ALGORITHM: the SIGNAL DEVIATION; phase 5) */

static struct {
    ui_stage m;                          /* the STAGE's view model */
    uint8_t dirty;                       /* bands to redraw, bit per band */
    uint8_t seen_ph[UI_TRACKS];          /* the playheads the LANES show */
    uint8_t seen_play;
    uint32_t edit_at;                    /* when a knob was last turned */
    uint32_t btn;
    char say[24];
    uint32_t say_until;
    int bands_max;                       /* the most bands drawn in one frame (host checks: expect bands_max) */
    int frames;
    uint32_t publishes;                  /* host checks */
} ui;

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* the newest pattern the UI wrote (core/'s npiq_edit_view: its own buffer, or the one it published) */
static const npiq_pattern *view(void)
{
    return npiq_edit_view(&eng);
}

static void lanes_all(void)
{
    ui.dirty |= 0x1Eu;
}

static void lane_build(int t)
{
    const npiq_pattern *p = view();
    live_lane(p, (uint32_t)t, ui.seen_ph[t], bpm100, ui_lens_tenths(&ui.m), &ui.m.lane[t]);
}

static void show_edit(int knob, int value, int unit)
{
    ui.m.edit = (int8_t)knob;
    ui.m.edit_value = (int16_t)value;
    ui.m.edit_unit = (uint8_t)unit;
    ui.edit_at = plat_ms();
    ui.dirty |= 1u;
}

/* DRAG is held within half a step by the sequencer: the knob stops there (tenths of ms) */
static int drag_reach10(const npiq_pattern *p, int t, int div)
{
    (void)p;
    (void)t;
    return (int)live_ms10((int32_t)npiq_seq_half_step((uint32_t)div, bpm100));
}

/* the knob values of TRACK t once the pending deltas are in */
static int cur_div(int t)    { return clampi(view()->trk[t].div + want.div[t], 0, NPIQ_DIVS - 1); }
static int cur_drag10(int t)
{
    int r = drag_reach10(view(), t, cur_div(t));
    return clampi(view()->trk[t].drag10 + want.drag10[t], -r, r);
}
static int cur_jitter(int t) { return clampi(view()->trk[t].jitter + want.jitter[t], 0, JITTER_MAX); }
static int cur_length(int t) { return clampi(view()->trk[t].length + want.length[t], 1, LENGTH_MAX); }

/* the handover, once a frame: bring a taken pattern up to date, then publish what the controls asked for */
static void handover(void)
{
    npiq_pattern *w;
    int t;
    if (npiq_edit_state(&eng) == NPIQ_EDIT_STALE)
        (void)npiq_edit_sync(&eng);
    if (!want.any || (w = npiq_edit_begin(&eng)) == 0)
        return;
    for (t = 0; t < UI_TRACKS; t++) {
        npiq_track_cfg *c = &w->trk[t];
        int d = clampi(c->div + want.div[t], 0, NPIQ_DIVS - 1), r = drag_reach10(w, t, d);
        c->div = (uint8_t)d;                         /* first: DRAG's reach depends on it */
        c->drag10 = (int16_t)clampi(c->drag10 + want.drag10[t], -r, r);
        c->jitter = (uint8_t)clampi(c->jitter + want.jitter[t], 0, JITTER_MAX);
        c->length = (uint8_t)clampi(c->length + want.length[t], 1, LENGTH_MAX);
        want.drag10[t] = want.jitter[t] = want.length[t] = want.div[t] = 0;
    }
    want.any = 0;
    if (npiq_edit_publish(&eng) == 0)
        ui.publishes++;
    lanes_all();
    ui.m.step_ms10 = live_step_ms10(w, ui.m.focus, bpm100);
}

void app_panic(void)
{
    /* the platform calls this from the main loop while the audio interrupt may still render: the engine is told, not
     * re-initialised (npiq_init_instrument under the render would tear it; RT review 03-03) */
    npiq_panic(&eng);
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
    bpm100 = npiq_pattern_demo_beat(&boot_pat);
    npiq_init_instrument(&eng, KIT_SEED, bpm100, &boot_pat);
    settings_load();
}

/* ------------------------------------------------------------------ input --- */
/* one knob turned e detents for TRACK f: the delta is kept until the handover takes it, held within the range */
static void knob(int k, int f, int e)
{
    const npiq_track_cfg *c = &view()->trk[f];
    if (k == 0) {
        int r = drag_reach10(view(), f, cur_div(f));
        want.drag10[f] = clampi(c->drag10 + want.drag10[f] + 10 * e, -r, r) - c->drag10;   /* 1 ms a detent */
        show_edit(0, cur_drag10(f) / 10, UI_S_MS);
    } else if (k == 1) {
        want.jitter[f] = clampi(c->jitter + want.jitter[f] + e, 0, JITTER_MAX) - c->jitter;
        show_edit(1, cur_jitter(f), UI_S_PCT);
    } else if (k == 2) {
        want.length[f] = clampi(c->length + want.length[f] + e, 1, LENGTH_MAX) - c->length;
        show_edit(2, cur_length(f), UI_S_LENGTH);
    } else {
        want.div[f] = clampi(c->div + want.div[f] + e, 0, NPIQ_DIVS - 1) - c->div;
        show_edit(3, div_shown[cur_div(f)], UI_S_DIV);
    }
    want.any = 1;
}

static void input(void)
{
    uint32_t btn = plat_buttons();
    int sel = (int)(btn >> B_SEL & 1u), f = ui.m.focus, e, k;

    /* PLAY toggles the transport (one word; the render takes it at its next block start) */
    if ((btn & ~ui.btn) >> B_PLAY & 1u)
        npiq_transport(&eng, !eng.play_req);

    /* the three left encoders: the focus TRACK's three DEVIATIONS; with SEL held, the printed meaning (HANDOFF 5.5.5) */
    if ((e = plat_enc(EN_SELECT)) != 0) {
        if (sel) {
            ui.m.focus = (uint8_t)((f + e % UI_TRACKS + UI_TRACKS) % UI_TRACKS);
            ui.m.step_ms10 = live_step_ms10(view(), ui.m.focus, bpm100);
            lanes_all();                 /* every LANE: focus, dimming and the LENS text move */
        } else {
            knob(0, f, e);
        }
    }
    if ((e = plat_enc(EN_PRESET)) != 0 && !sel)
        pitch[f] = (int16_t)clampi(pitch[f] + e, -50, 50);
    if ((e = plat_enc(EN_ALGO)) != 0 && !sel)
        wear[f] = (int16_t)clampi(wear[f] + e, 0, 100);

    /* KNOB 1-4 on the STAGE: DRAG, JITTER, length, div of the focus TRACK */
    for (k = 0; k < 4; k++)
        if ((e = plat_enc(EN_K1 + k)) != 0)
            knob(k, ui.m.focus, e);
    if (ui.m.edit >= 0 && plat_ms() - ui.edit_at >= EDIT_HOLD_MS) {
        ui.m.edit = -1;                  /* back to the labels */
        ui.dirty |= 1u;
    }
    ui.btn = btn;
    plat_glow(1);
    plat_leds(eng.playing ? btn | (1u << B_PLAY) : btn, 0);
}

void app_input_only(void)
{
    input();
    handover();
}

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
    if (k >= 1 && k <= UI_TRACKS)
        lane_build(k - 1);               /* from the pattern, at the playhead the render last published */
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
    live_stage_init(&ui.m, view(), bpm100);
    {
        int t;
        for (t = 0; t < UI_TRACKS; t++)
            ui.seen_ph[t] = NPIQ_PLAYHEAD_NONE;
    }
    ui.dirty = 0x3Fu;
}

/* what changed in the render since the last frame: playheads (LANE cursors and pages) and the transport */
static void follow_render(void)
{
    int t;
    for (t = 0; t < UI_TRACKS; t++) {
        uint8_t ph = (uint8_t)eng.playhead[t];
        if (ph != ui.seen_ph[t]) {
            ui.seen_ph[t] = ph;
            ui.dirty |= (uint8_t)(1u << (t + 1));
        }
    }
    if ((uint8_t)eng.playing != ui.seen_play) {
        ui.seen_play = (uint8_t)eng.playing;
        ui.m.play = ui.seen_play;
        ui.dirty |= 1u << 5;
    }
}

void app_frame(void)
{
    int k, drawn = 0;
    input();
    handover();
    follow_render();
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
/* expect WHAT VALUE (docs/APP.md):
 *   drag (ms), jitter (%), length, div (shown value), pitch, wear: the focus TRACK's, as the controls left them
 *   focus, edit (-1 or the knob column), bands_max, dirty (bands waiting)
 *   play (the render's transport), cursor0..3 (the LANE's cursor column, -1 none), kit_dev (the last KIT hit's
 *   DEVIATION, samples), kit_dev0..7 (each instrument's), kit_hits, events, publishes, dropped */
int app_expect(const char *what, int *got)
{
    int f = ui.m.focus;
    if (!strcmp(what, "drag"))
        *got = cur_drag10(f) / 10;
    else if (!strcmp(what, "jitter"))
        *got = cur_jitter(f);
    else if (!strcmp(what, "length"))
        *got = cur_length(f);
    else if (!strcmp(what, "div"))
        *got = div_shown[cur_div(f)];
    else if (!strcmp(what, "pitch"))
        *got = pitch[f];
    else if (!strcmp(what, "wear"))
        *got = wear[f];
    else if (!strcmp(what, "focus"))
        *got = f;
    else if (!strcmp(what, "edit"))
        *got = ui.m.edit;
    else if (!strcmp(what, "bands_max"))
        *got = ui.bands_max;
    else if (!strcmp(what, "dirty"))
        *got = ui.dirty;
    else if (!strcmp(what, "play"))
        *got = (int)eng.playing;
    else if (!strncmp(what, "cursor", 6) && what[6] >= '0' && what[6] <= '3' && !what[7])
        *got = ui.m.lane[what[6] - '0'].cursor ? ui.m.lane[what[6] - '0'].cursor - 1 : -1;
    else if (!strcmp(what, "kit_dev"))
        *got = (int)eng.kit_dev;
    else if (!strncmp(what, "kit_dev", 7) && what[7] >= '0' && what[7] <= '7' && !what[8])
        *got = (int)eng.inst_dev[what[7] - '0'];
    else if (!strcmp(what, "kit_hits"))
        *got = (int)eng.kit_hits;
    else if (!strcmp(what, "events"))
        *got = (int)eng.events;
    else if (!strcmp(what, "publishes"))
        *got = (int)ui.publishes;
    else if (!strcmp(what, "dropped"))
        *got = (int)eng.seq.dropped;
    else
        return 0;
    return 1;
}
#endif
