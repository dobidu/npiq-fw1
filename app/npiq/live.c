/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE's LANES from the pattern (live.h). */
#include "live.h"
#include "../../ui/draw.h"
#include "../../ui/strings.h"
#include "../../core/pitch/tuning.h"
#include "../../core/voice/vpitch.h"
#include "../../core/voice/fm_patches.h"
#include "../../core/voice/cloud_patches.h"
#include "../../core/engine.h"   /* NPIQ_TRACK_FM, NPIQ_TRACK_CLOUD */
#include "../../core/fx/fx.h"
#include "../../core/pump/pump.h"

#define LIVE_HALO_MAX 5     /* px: a halo stays inside its 12 px step column */

int32_t live_ms10(int32_t samples)
{
    return samples >= 0 ? (samples * 17 + 37) / 75 : -((-samples * 17 + 37) / 75);
}

uint16_t live_step_ms10(const npiq_pattern *p, uint32_t t, uint32_t bpm100)
{
    uint32_t tps = npiq_seq_ticks_per_step(t < NPIQ_TRACKS ? p->trk[t].div : NPIQ_DIV_16);
    if (bpm100 == 0u)
        return 0;
    /* tps / 384 beats; a beat is 60 000 000 / bpm100 tenths of ms (tps x 156 250 <= 60 000 000: 32 bits) */
    return (uint16_t)((tps * 156250u + bpm100 / 2u) / bpm100);
}

/* the chance a hit sounds, %: the step's probability x the instrument's (TRACK's) chance (100 - drop) */
static uint8_t dot_state(const npiq_step *st, uint32_t drop)
{
    uint32_t chance = drop >= 100u ? 0u : 100u - drop;
    uint32_t p = (st->prob > 100u ? 100u : st->prob) * chance / 100u;
    if (p == 0u)
        return UI_DOT_MUTE;
    if (p < 50u)
        return UI_DOT_HOLLOW;
    if (p < 100u || st->cond_b != 0u || (st->flags & NPIQ_STEP_FILL))
        return UI_DOT_HALF;
    return UI_DOT_FULL;
}

/* JITTER halo, px: the reach of min(100, jitter) % of half a step at lens10, at most LIVE_HALO_MAX */
static uint8_t halo_px(uint32_t jitter, uint32_t div, uint32_t bpm100, int lens10)
{
    int32_t reach;
    int px;
    if (jitter == 0u)
        return 0;
    reach = (int32_t)((jitter > 100u ? 100u : jitter) * npiq_seq_half_step(div, bpm100) / 100u);
    px = ui_lens_px(live_ms10(reach), lens10);
    return (uint8_t)(px > LIVE_HALO_MAX ? LIVE_HALO_MAX : px);
}

static uint32_t lane_len(const npiq_track_cfg *c)
{
    return c->length == 0u ? 1u : (c->length > NPIQ_STEPS_MAX ? NPIQ_STEPS_MAX : c->length);
}

void live_lane(const npiq_pattern *p, uint32_t t, uint32_t ph, uint32_t bpm100, int lens10, ui_lane *out)
{
    live_lane_page(p, t, ph, ph < lane_len(&p->trk[t]) ? ph / UI_PAGE_STEPS : 0u, bpm100, lens10, out);
}

/* page `page` of TRACK t, only the KIT instruments in `only` (off the KIT: any non-zero); a page past the length is
 * empty. The STAGE (live_lane_page) and TIME (live_time) share it, so both draw the same rule. */
static void fill_page(const npiq_pattern *p, uint32_t t, uint32_t ph, uint32_t page, uint32_t only, uint32_t bpm100,
                      int lens10, ui_lane *out)
{
    const npiq_track_cfg *c = &p->trk[t];
    uint32_t len = lane_len(c), k, end, i;
    uint8_t halo[NPIQ_KIT_INSTR], state_drop[NPIQ_KIT_INSTR];
    out->n = 0;
    out->page = (uint8_t)page;
    out->cursor = (uint8_t)(ph < len && ph / UI_PAGE_STEPS == page ? ph % UI_PAGE_STEPS + 1u : 0u);
    for (i = 0; i < NPIQ_KIT_INSTR; i++) {
        int kit = t == NPIQ_TRACK_KIT;
        halo[i] = halo_px((uint32_t)c->jitter + (kit ? p->kit_jitter[i] : 0u), c->div, bpm100, lens10);
        state_drop[i] = kit ? p->kit_drop[i] : c->drop;
        if (!kit)
            break;
    }
    end = page * UI_PAGE_STEPS + UI_PAGE_STEPS;
    if (end > len)
        end = len;
    for (k = page * UI_PAGE_STEPS; k < end; k++) {
        const npiq_step *st = &c->step[k];
        uint32_t mask = t == NPIQ_TRACK_KIT ? st->kit & only : (only ? 1u : 0u);
        if (!st->on)
            continue;
        for (i = 0; mask && i < NPIQ_KIT_INSTR; i++, mask >>= 1) {
            ui_note *n;
            if (!(mask & 1u) || out->n >= UI_NOTES_MAX)
                continue;
            n = &out->note[out->n++];
            n->step = (uint8_t)(k - page * UI_PAGE_STEPS);
            n->state = dot_state(st, state_drop[i]);
            n->halo = halo[i];
            n->dev10 = (int16_t)live_ms10(npiq_seq_planned_dev(p, t, i, k, bpm100));
            n->rico = 0;
            if (st->flags & NPIQ_STEP_RICOCHET) {
                uint32_t cnt = t == NPIQ_TRACK_KIT ? p->kit_rico[i].count : c->rico.count;
                n->rico = (uint8_t)(cnt == 0u ? 1u : (cnt > 4u ? 4u : cnt));
            }
        }
    }
}

void live_lane_page(const npiq_pattern *p, uint32_t t, uint32_t ph, uint32_t page, uint32_t bpm100, int lens10,
                    ui_lane *out)
{
    uint32_t len = lane_len(&p->trk[t]);
    if (page > (len - 1u) / UI_PAGE_STEPS)
        page = (len - 1u) / UI_PAGE_STEPS;
    fill_page(p, t, ph, page, 0xFFu, bpm100, lens10, out);
}

uint32_t live_kit_group(uint32_t inst)
{
    return inst == NPIQ_KIT_KICK ? 0u : (inst == NPIQ_KIT_SNARE ? 1u
         : (inst == NPIQ_KIT_CHAT || inst == NPIQ_KIT_OHAT ? 2u : 3u));
}

void live_time(const npiq_pattern *p, uint32_t t, uint32_t inst, uint32_t ph, uint32_t steps_page, uint32_t bpm100,
               int lens10, ui_stage *m)
{
    static const uint8_t group_mask[4] = { 1u << NPIQ_KIT_KICK, 1u << NPIQ_KIT_SNARE,
                                           (1u << NPIQ_KIT_CHAT) | (1u << NPIQ_KIT_OHAT),
                                           (1u << NPIQ_KIT_CLAP) | (1u << NPIQ_KIT_LTOM) | (1u << NPIQ_KIT_HTOM)
                                               | (1u << NPIQ_KIT_CLICK) };
    static const uint8_t group_label[4] = { UI_S_KICK, UI_S_SNARE, UI_S_HATS, UI_S_REST };
    uint32_t len, last, page, k;
    if (t >= NPIQ_TRACKS)
        t = NPIQ_TRACK_KIT;
    len = lane_len(&p->trk[t]);
    last = (len - 1u) / UI_PAGE_STEPS;
    page = steps_page != LIVE_NO_PAGE ? (steps_page > last ? last : steps_page) : (ph < len ? ph / UI_PAGE_STEPS : 0u);
    m->screen = UI_SCREEN_TIME;
    m->page = 1;                                  /* live_rico sets 2 */
    m->focus = (uint8_t)t;
    m->step_ms10 = live_step_ms10(p, t, bpm100);
    for (k = 0; k < 4u; k++) {
        uint32_t first = (t == NPIQ_TRACK_KIT ? page : k) * UI_PAGE_STEPS;
        m->band_track[k] = (uint8_t)t;
        m->band_steps[k] = (uint8_t)(len > first ? (len - first > UI_PAGE_STEPS ? UI_PAGE_STEPS : len - first) : 0u);
        if (t == NPIQ_TRACK_KIT) {
            m->band_label[k] = group_label[k];
            m->band_num[k] = 0;
            fill_page(p, t, ph, page, group_mask[k], bpm100, lens10, &m->lane[k]);
        } else {
            m->band_label[k] = UI_KNOB_BLANK;
            m->band_num[k] = (uint8_t)(first + 1u);
            fill_page(p, t, ph, k, 1u, bpm100, lens10, &m->lane[k]);
        }
    }
    m->band_focus = (uint8_t)(t == NPIQ_TRACK_KIT ? live_kit_group(inst < NPIQ_KIT_INSTR ? inst : 0u) : page);
}

/* samples -> ms, rounded (Fs = 24 000 000 / 544: ms = samples x 544 / 24 000; samples < 2^21 here) */
static uint32_t samples_ms(uint32_t s)
{
    return (s * 544u + 12000u) / 24000u;
}

static void rico_figure(const npiq_rico *rs, uint32_t track, uint32_t label, int mark, ui_rico *r)
{
    static const uint16_t tick_set[] = { 10u, 20u, 50u, 100u, 200u, 500u, 1000u, 2000u, 5000u };
    uint32_t g[NPIQ_RICO_COUNT_MAX], at[NPIQ_RICO_COUNT_MAX + 1u], n = npiq_rico_gaps(rs, g), k, cum = 0, gmax = 1;
    uint32_t total, total_ms, keep = npiq_rico_keep16(rs->decay), vel8 = 127u << 8, w = UI_FIG_X1 - UI_FIG_X0, ti;
    at[0] = 0;
    for (k = 0; k < n; k++) {
        cum += g[k];
        at[k + 1u] = (cum + 64u) >> 7;            /* bounce k + 1's sample after the hit, as the sequencer rounds */
        if (g[k] > gmax)
            gmax = g[k];
    }
    total = n ? at[n] : 1u;
    total_ms = samples_ms(total);
    r->n = (uint8_t)n;
    r->mark = (int8_t)(mark >= 0 && (uint32_t)mark <= n ? mark : -1);
    r->inv = (uint8_t)(rs->dir == NPIQ_RICO_INVERTED);
    r->rise = rs->rise;
    r->track = (uint8_t)track;
    r->label = (uint8_t)label;
    r->total_ms = (uint16_t)(total_ms > 65535u ? 65535u : total_ms);
    for (k = 0; k <= n; k++) {
        r->x[k] = (uint8_t)(UI_FIG_X0 + (at[k] * w + total / 2u) / total);
        if (k > 0u)
            vel8 = (vel8 * keep) >> 16;
        {
            uint32_t b = (vel8 * UI_BAR_H + (127u << 7)) / (127u << 8);
            r->bar[k] = (uint8_t)(b < 1u ? 1u : b);
        }
    }
    for (k = 0; k < n; k++) {
        float q = (float)g[k] / (float)gmax;
        int h = (int)((float)UI_FIG_H * q * q + 0.5f);
        r->h[k] = (uint8_t)(h < 1 ? 1 : h);
    }
    /* the ticks that fit in the ball's exact length (samples, not the rounded ms): floor(total x 544 / (T x 24 000));
     * total < 2^20 samples, so total x 544 < 2^30 */
    for (ti = 0; ti + 1u < sizeof tick_set / sizeof tick_set[0]
                 && total * 544u / (tick_set[ti] * 24000u) > UI_FIG_TICKS; ti++)
        ;
    r->tick_ms = tick_set[ti];
    {
        uint32_t nt = n ? total * 544u / (tick_set[ti] * 24000u) : 0u;
        r->ticks = (uint8_t)(nt > UI_FIG_TICKS ? UI_FIG_TICKS : nt);
    }
    for (k = 0; k < r->ticks; k++) {
        /* tick k + 1 at (k + 1) x T ms: samples = ms x 24 000 / 544, on the landings' scale */
        uint32_t s = ((k + 1u) * tick_set[ti] * 24000u + 272u) / 544u;
        r->tick_x[k] = (uint8_t)(UI_FIG_X0 + (s * w + total / 2u) / total);
    }
}

void live_rico(const npiq_pattern *p, uint32_t t, uint32_t inst, uint32_t ph, uint32_t steps_page, uint32_t bpm100,
               int lens10, int mark, ui_stage *m)
{
    uint32_t f;
    live_time(p, t, inst, ph, steps_page, bpm100, lens10, m);
    t = m->focus;
    inst = inst < NPIQ_KIT_INSTR ? inst : 0u;
    f = m->band_focus & 3u;
    if (f != 2u) {                                /* band 3 shows page 1's focus band */
        m->lane[2] = m->lane[f];
        m->band_track[2] = m->band_track[f];
        m->band_label[2] = m->band_label[f];
        m->band_num[2] = m->band_num[f];
        m->band_steps[2] = m->band_steps[f];
        m->band_focus = 2;
    }
    m->page = 2;
    if (t == NPIQ_TRACK_KIT)
        rico_figure(&p->kit_rico[inst], t, UI_S_KICK + inst, mark, &m->rico);
    else
        rico_figure(&p->trk[t].rico, t, t == 1u ? UI_S_FM : (t == 2u ? UI_S_CLOUD : UI_S_TAPE), mark, &m->rico);
}

void live_stage_init(ui_stage *m, const npiq_pattern *p, uint32_t bpm100)
{
    static const ui_stage zero;
    uint32_t t;
    *m = zero;
    m->focus = UI_TRK_KIT;
    m->lens = UI_LENS_25;
    m->knob_label[0] = UI_S_DRAG;
    m->knob_label[1] = UI_S_JITTER;
    m->knob_label[2] = UI_S_LENGTH;
    m->knob_label[3] = UI_S_DIV;
    m->edit = -1;
    m->bpm = (uint16_t)((bpm100 + 50u) / 100u);
    m->clock = UI_CLOCK_INT;
    m->clock_locked = 1;
    m->step_ms10 = live_step_ms10(p, NPIQ_TRACK_KIT, bpm100);
    for (t = 0; t < UI_TRACKS; t++)
        live_lane(p, t, 0xFFu, bpm100, ui_lens_tenths(m), &m->lane[t]);
}

/* ---- PITCH (plan 04-07) ---- */

void live_pitch_patch(uint32_t t, const npiq_fm_patch *fm, const npiq_cloud_patch *cl, npiq_track_pitch *out)
{
    const npiq_pmod_cfg *c;
    out->own = 0;
    out->pad = 0;                        /* cents: the block's own, kept (plan 07-01) */
    if (t == NPIQ_TRACK_CLOUD) {
        const npiq_cloud_patch *p = cl;
        out->table = p->table;
        out->ref = p->ref;
        out->spread = p->spread;
        c = &p->pmod;
    } else {
        const npiq_fm_patch *p = fm;
        out->table = p->table;
        out->ref = p->ref;
        out->spread = 0;
        c = &p->pmod;
    }
    out->drift_depth = c->drift_depth;
    out->drift_rate = c->drift_rate;
    out->glide_ms = c->glide_ms;
    out->vib_depth = c->vib_depth;
    out->vib_rate = c->vib_rate;
    out->vib_delay_ms = c->vib_delay_ms;
}

/* tenths of a cent from hundredths, half away from zero */
static int16_t tenths_of(int32_t h)
{
    return (int16_t)(h >= 0 ? (h + 5) / 10 : -((-h + 5) / 10));
}

static void knob(ui_pitch *pt, ui_stage *m, int i, uint32_t label, uint32_t fmt, int32_t v, uint32_t unit)
{
    m->knob_label[i] = (uint8_t)label;
    pt->kfmt[i] = (uint8_t)fmt;
    pt->kval[i] = (int16_t)v;
    pt->kunit[i] = (uint8_t)unit;
    pt->knum[i] = 0;
}

void live_pitch(const npiq_track_pitch *shown, const npiq_tuning_bank *bank, uint32_t t, const volatile uint32_t *word,
                const volatile int32_t *drift, uint32_t page, ui_stage *m)
{
    static const uint8_t table_name[NPIQ_TUNING_FACTORY] = { UI_S_T_12TET, UI_S_T_JUST, UI_S_T_PYTH, UI_S_T_MEAN,
                                                             UI_S_T_AUTH, UI_S_T_AUTH, UI_S_T_AUTH, UI_S_T_AUTH };
    ui_pitch *pt = &m->pitch;
    uint32_t k, tb = shown->table % NPIQ_TUNINGS, name, num;
    const npiq_tuning *tun = NPIQ_FAR(npiq_tuning_get)(bank, tb);
    static const ui_pitch zero;
    *pt = zero;
    m->screen = UI_SCREEN_PITCH;
    m->page = (uint8_t)(page == 2u ? 2u : 1u);
    m->focus = (uint8_t)(t < NPIQ_TRACKS ? t : 0u);
    pt->track = m->focus;
    if (t != NPIQ_TRACK_FM && t != NPIQ_TRACK_CLOUD) {
        pt->empty = 1;
        for (k = 0; k < 4u; k++)
            m->knob_label[k] = UI_KNOB_BLANK;
        return;
    }
    name = tb < NPIQ_TUNING_FACTORY ? table_name[tb] : UI_S_T_USER;
    num = tb < 4u ? 0u : (tb < NPIQ_TUNING_FACTORY ? tb - 3u : tb - NPIQ_TUNING_FACTORY + 1u);
    pt->table_label = (uint8_t)name;
    pt->table_num = (uint8_t)num;
    pt->ref = (uint8_t)(shown->ref % NPIQ_TUNING_DEGREES);
    pt->patch = shown->own == 0u;
    pt->depth = shown->drift_depth;
    for (k = 0; k < UI_PITCH_CLASSES; k++)
        pt->tun10[k] = tenths_of(tun->off[(k + NPIQ_TUNING_DEGREES - pt->ref) % NPIQ_TUNING_DEGREES]);
    pt->focus_voice = 0;
    for (k = UI_PITCH_VOICES; k-- > 0u;) {
        uint32_t w = word[k], c = (w & 127u) % 12u;
        int32_t d = npiq_pw_dev10(w), dr = drift[k];
        pt->v_on[k] = (w & NPIQ_PW_ON) != 0u;
        pt->v_class[k] = (uint8_t)c;
        pt->v_dev10[k] = (int16_t)d;
        pt->v_drift10[k] = (int16_t)(dr > 32767 ? 32767 : (dr < -32767 ? -32767 : dr));
        pt->v_mod10[k] = (int16_t)(d - pt->tun10[c] - pt->v_drift10[k]);
        if (pt->v_on[k])
            pt->focus_voice = (uint8_t)k;   /* the first sounding voice */
    }
    if (m->page == 2u) {
        knob(pt, m, 0, UI_S_RATE, UI_KF_HZ, shown->drift_rate, UI_KNOB_BLANK);
        knob(pt, m, 1, UI_S_VIB, UI_KF_INT, shown->vib_depth, UI_S_CT);
        knob(pt, m, 2, UI_S_VRATE, UI_KF_HZ, shown->vib_rate, UI_KNOB_BLANK);
        knob(pt, m, 3, UI_S_DELAY, UI_KF_TIME, shown->vib_delay_ms, UI_KNOB_BLANK);
    } else {
        knob(pt, m, 0, UI_S_TUNING, UI_KF_NAME, 0, name);
        pt->knum[0] = (uint8_t)num;
        knob(pt, m, 1, UI_S_DRIFT, UI_KF_INT, shown->drift_depth, UI_S_CT);
        knob(pt, m, 2, UI_S_GLIDE, UI_KF_TIME, shown->glide_ms, UI_KNOB_BLANK);
        if (t == NPIQ_TRACK_CLOUD)
            knob(pt, m, 3, UI_S_UNISON, UI_KF_INT, shown->spread, UI_S_CT);
        else
            knob(pt, m, 3, UI_S_UNISON, UI_KF_NAME, 0, UI_S_DASH);
    }
}

/* ---- SOUND (plan 04-08) ---- */

uint32_t live_note_hz(uint32_t note)
{
    static const uint16_t semi[12] = { 10000, 10595, 11225, 11892, 12599, 13348, 14142, 14983, 15874, 16818, 17818,
                                       18877 };   /* 2^(s / 12) x 10 000 */
    int32_t d = (int32_t)(note > 127u ? 127u : note) - 69, o = d >= 0 ? d / 12 : -((-d + 11) / 12);
    uint32_t f = 440u * semi[d - 12 * o];
    if (o >= 0)
        return (f * (1u << o) + 5000u) / 10000u;
    return (f + 5000u * (1u << -o)) / (10000u << -o);
}

uint32_t live_ratio100(uint32_t coarse, uint32_t fine)
{
    uint32_t base = coarse == 0u ? 50u : (coarse > NPIQ_FM_COARSE_MAX ? NPIQ_FM_COARSE_MAX : coarse) * 100u;
    return (base * (100u + (fine > NPIQ_FM_FINE_MAX ? NPIQ_FM_FINE_MAX : fine)) + 50u) / 100u;
}

static void kv(ui_kv *k, uint32_t label, uint32_t fmt, int32_t v, uint32_t unit)
{
    k->label = (uint8_t)label;
    k->fmt = (uint8_t)fmt;
    k->v = (int16_t)v;
    k->unit = (uint8_t)unit;
    k->num = 0;
}

/* a knob column: its label in the stage, its value in the view */
static void sknob(ui_stage *m, int i, uint32_t label, uint32_t fmt, int32_t v, uint32_t unit)
{
    m->knob_label[i] = (uint8_t)label;
    kv(&m->sound.knob[i], label, fmt, v, unit);
}

static void env_of(ui_env *e, uint32_t a, uint32_t d, uint32_t s, uint32_t r)
{
    e->a = (uint16_t)a;
    e->d = (uint16_t)d;
    e->s = (uint8_t)s;
    e->r = (uint16_t)r;
    e->pad = 0;
}

/* four value rows from row k: attack, decay, sustain, release */
static void env_rows(ui_kv *row, const ui_env *e)
{
    kv(&row[0], UI_S_ATK, UI_KF_TIME, e->a, UI_KNOB_BLANK);
    kv(&row[1], UI_S_DEC, UI_KF_TIME, e->d, UI_KNOB_BLANK);
    kv(&row[2], UI_S_SUS, UI_KF_INT, e->s, UI_KNOB_BLANK);
    kv(&row[3], UI_S_REL, UI_KF_TIME, e->r, UI_KNOB_BLANK);
}

static void env_knobs(ui_stage *m, const ui_env *e)
{
    sknob(m, 0, UI_S_ATK, UI_KF_TIME, e->a, UI_KNOB_BLANK);
    sknob(m, 1, UI_S_DEC, UI_KF_TIME, e->d, UI_KNOB_BLANK);
    sknob(m, 2, UI_S_SUS, UI_KF_INT, e->s, UI_KNOB_BLANK);
    sknob(m, 3, UI_S_REL, UI_KF_TIME, e->r, UI_KNOB_BLANK);
}

void live_sound(const npiq_fm_sound *fm, const npiq_cloud_sound *cl, const npiq_tape_cfg *tp, uint32_t usb,
                uint32_t fm_patch, uint32_t cloud_patch, uint32_t t, uint32_t page, uint32_t op, uint32_t sel,
                ui_stage *m)
{
    static const ui_sound zero;
    ui_sound *sd = &m->sound;
    uint32_t k;
    *sd = zero;
    m->screen = UI_SCREEN_SOUND;
    m->page = (uint8_t)(page == 2u ? 2u : 1u);
    m->focus = (uint8_t)(t < NPIQ_TRACKS ? t : 0u);
    sd->track = m->focus;
    for (k = 0; k < UI_SOUND_ROWS; k++)
        sd->row[k].label = UI_KNOB_BLANK;
    for (k = 0; k < 4u; k++)
        m->knob_label[k] = UI_KNOB_BLANK;
    if (t == NPIQ_TRACK_FM) {
        const npiq_fm_patch *p = fm->own ? &fm->patch : &npiq_fm_factory[fm_patch < NPIQ_FM_FACTORY ? fm_patch : 0u];
        const npiq_fm_op_set *o = &p->op[op & 3u];
        sd->kind = UI_SND_FM;
        sd->patch = fm->own == 0u;
        sd->alg = (uint8_t)(p->alg & 7u);
        sd->fb = (uint8_t)(p->fb > NPIQ_FM_FB_MAX ? NPIQ_FM_FB_MAX : p->fb);
        sd->op = (uint8_t)(op & 3u);
        sd->band = p->bandlimit != 0u;
        sd->mono = p->mode == NPIQ_FM_MONO;
        sd->out = p->level;
        for (k = 0; k < NPIQ_FM_OPS; k++) {
            sd->level[k] = p->op[k].level;
            sd->ratio[k] = (uint16_t)live_ratio100(p->op[k].coarse, p->op[k].fine);
        }
        env_of(&sd->env[0], o->attack, o->decay, o->sustain, o->release);
        kv(&sd->row[0], UI_S_RATIO, UI_KF_RATIO, sd->ratio[op & 3u], UI_KNOB_BLANK);
        kv(&sd->row[1], UI_S_LEVEL, UI_KF_INT, o->level, UI_KNOB_BLANK);
        kv(&sd->row[2], UI_S_DETUNE, UI_KF_SINT, o->detune, UI_S_CT);
        kv(&sd->row[3], UI_S_VEL, UI_KF_INT, o->vel_sens, UI_KNOB_BLANK);
        env_rows(&sd->row[4], &sd->env[0]);
        if (m->page == 2u && sel) {
            sknob(m, 0, UI_S_MODE, UI_KF_NAME, 0, sd->mono ? UI_S_MONO : UI_S_POLY);
            sknob(m, 1, UI_S_VOICE, UI_KF_INT, p->level, UI_KNOB_BLANK);
            sknob(m, 2, UI_S_BAND, UI_KF_NAME, 0, sd->band ? UI_S_ON : UI_S_OFF);
        } else if (m->page == 2u) {
            env_knobs(m, &sd->env[0]);
        } else if (sel) {
            sknob(m, 0, UI_S_COARSE, UI_KF_INT, o->coarse, UI_KNOB_BLANK);
            sknob(m, 1, UI_S_FINE, UI_KF_INT, o->fine, UI_KNOB_BLANK);
            sknob(m, 2, UI_S_DETUNE, UI_KF_SINT, o->detune, UI_S_CT);
            sknob(m, 3, UI_S_VEL, UI_KF_INT, o->vel_sens, UI_KNOB_BLANK);
        } else {
            sknob(m, 0, UI_S_ALG, UI_KF_INT, sd->alg + 1, UI_KNOB_BLANK);
            sknob(m, 1, UI_S_FB, UI_KF_INT, sd->fb, UI_KNOB_BLANK);
            sknob(m, 2, UI_S_OP, UI_KF_INT, sd->op + 1, UI_KNOB_BLANK);
            sknob(m, 3, UI_S_LEVEL, UI_KF_INT, o->level, UI_KNOB_BLANK);
        }
    } else if (t == NPIQ_TRACK_CLOUD) {
        const npiq_cloud_patch *p =
            cl->own ? &cl->patch : &npiq_cloud_factory[cloud_patch < NPIQ_CLOUD_FACTORY ? cloud_patch : 0u];
        sd->kind = UI_SND_CLOUD;
        sd->patch = cl->own == 0u;
        sd->wave = p->wave == NPIQ_CLOUD_PULSE;
        sd->width = p->width;
        sd->osc = p->osc;
        sd->cutoff = p->cutoff;
        sd->reso = p->reso;
        sd->fenv = p->fenv;
        env_of(&sd->env[0], p->amp.attack, p->amp.decay, p->amp.sustain, p->amp.release);
        env_of(&sd->env[1], p->flt.attack, p->flt.decay, p->flt.sustain, p->flt.release);
        if (m->page == 2u) {
            env_rows(&sd->row[0], &sd->env[0]);
            env_rows(&sd->row[4], &sd->env[1]);
            env_knobs(m, &sd->env[sel ? 1 : 0]);
        } else {
            kv(&sd->row[0], UI_S_WAVE, UI_KF_NAME, 0, sd->wave ? UI_S_PULSE : UI_S_SAW);
            kv(&sd->row[1], UI_S_WIDTH, UI_KF_INT, p->width, UI_S_PCT);
            kv(&sd->row[2], UI_S_OSC, UI_KF_INT, p->osc, UI_KNOB_BLANK);
            kv(&sd->row[3], UI_S_TUNE, UI_KF_SINT, p->tune, UI_S_CT);
            kv(&sd->row[4], UI_S_KEY, UI_KF_INT, p->key, UI_S_PCT);
            kv(&sd->row[5], UI_S_LEVEL, UI_KF_INT, p->level, UI_KNOB_BLANK);
            kv(&sd->row[6], UI_S_RESO, UI_KF_INT, p->reso, UI_KNOB_BLANK);
            kv(&sd->row[7], UI_S_FENV, UI_KF_SINT, p->fenv, UI_S_ST);
            if (sel) {
                sknob(m, 0, UI_S_WAVE, UI_KF_NAME, 0, sd->wave ? UI_S_PULSE : UI_S_SAW);
                sknob(m, 1, UI_S_WIDTH, UI_KF_INT, p->width, UI_S_PCT);
                sknob(m, 2, UI_S_TUNE, UI_KF_SINT, p->tune, UI_S_CT);
                sknob(m, 3, UI_S_KEY, UI_KF_INT, p->key, UI_S_PCT);
            } else {
                sknob(m, 0, UI_S_CUTOFF, UI_KF_FREQ, (int32_t)live_note_hz(p->cutoff), UI_KNOB_BLANK);
                sknob(m, 1, UI_S_RESO, UI_KF_INT, p->reso, UI_KNOB_BLANK);
                sknob(m, 2, UI_S_FENV, UI_KF_SINT, p->fenv, UI_S_ST);
                sknob(m, 3, UI_S_OSC, UI_KF_INT, p->osc, UI_KNOB_BLANK);
            }
        }
    } else {
        sd->empty = 1;
        if (t == NPIQ_TRACK_TAPE && m->page == 1u && !sel) {   /* plan 06-01: the TAPE's settings */
            sd->kind = UI_SND_TAPE;
            sknob(m, 0, UI_S_SPEED, UI_KF_INT, 100 + tp->speed, UI_S_PCT);
            sknob(m, 1, UI_S_REV, UI_KF_NAME, 0, tp->rev ? UI_S_REV : UI_S_FWD);
            sknob(m, 2, UI_S_DUB, UI_KF_INT, tp->dub > 100u ? 100 : tp->dub, UI_S_PCT);
            sknob(m, 3, UI_S_INPUT, UI_KF_INT, tp->input_off > 100u ? 0 : 100 - tp->input_off, UI_S_PCT);
        } else if (t == NPIQ_TRACK_TAPE && !sel) {   /* plan 07-04: page 2, KNOB 1 the source */
            sd->kind = UI_SND_TAPE;
            sknob(m, 0, UI_S_SOURCE, UI_KF_NAME, 0, usb ? UI_S_CLK_USB : UI_S_BUS);
        }
    }
}

/* ---- SIGNAL (plan 05-05) ---- */

uint32_t live_echo_pos(const npiq_fx_signal *f)
{
    if (f->echo_sync >= 1u && f->echo_sync <= NPIQ_FX_SYNC_MAX)
        return f->echo_sync - 1u;
    return NPIQ_FX_SYNC_MAX + f->echo_time;
}

void live_echo_set(npiq_fx_signal *f, uint32_t pos)
{
    if (pos >= LIVE_ECHO_POSITIONS)
        pos = LIVE_ECHO_POSITIONS - 1u;
    if (pos < NPIQ_FX_SYNC_MAX) {
        f->echo_sync = (uint8_t)(pos + 1u);
    } else {
        f->echo_sync = 0;
        f->echo_time = (uint8_t)(pos - NPIQ_FX_SYNC_MAX);
    }
}

/* the echo's time in ms for echo_time (echo_sync 0), as the render sets it (half-rate samples) */
static uint32_t echo_ms(uint32_t time)
{
    uint32_t c;
    float h = NPIQ_FAR(npiq_fx_echo_target)(time, 0u, 0u, &c);
    return samples_ms((uint32_t)(2.0f * h + 0.5f));
}

static void gkv(ui_stage *m, int i, uint32_t label, uint32_t fmt, int32_t v, uint32_t unit)
{
    m->knob_label[i] = (uint8_t)label;
    kv(&m->signal.knob[i], label, fmt, v, unit);
}

static void key_kv(ui_kv *k, uint32_t label, uint32_t key)
{
    uint32_t name = key < NPIQ_KIT_INSTR ? UI_S_KICK + key : (key == NPIQ_PUMP_KEY_FM ? UI_S_FM : UI_S_CLOUD);
    kv(k, label, UI_KF_NAME, (int32_t)key, name);
}

void live_signal(const npiq_track_signal *ts, const npiq_master_signal *ms, const npiq_fx_signal *fx,
                 const npiq_pump_signal *pu, uint32_t t, uint32_t page, uint32_t sel, ui_stage *m)
{
    ui_signal *sg = &m->signal;
    uint32_t k;
    m->screen = UI_SCREEN_SIGNAL;
    m->page = (uint8_t)(page == 2u ? 2u : 1u);
    m->focus = (uint8_t)(t < NPIQ_TRACKS ? t : 0u);
    sg->track = m->focus;
    sg->depth = pu->depth;
    sg->off = pu->depth == 0u;
    sg->attack10 = (uint16_t)live_ms10((int32_t)npiq_pump_attack_n(pu->attack));
    sg->hold = (uint16_t)samples_ms(npiq_pump_hold_n(pu->hold));
    sg->release = (uint16_t)samples_ms((uint32_t)(npiq_pump_release_tau(pu->release) + 0.5f));
    for (k = 0; k < UI_SIG_ROWS; k++)
        sg->row[k].label = UI_KNOB_BLANK;
    if (m->page == 2u) {
        if (sel) {
            key_kv(&sg->knob[0], UI_S_KEY, pu->key);
            m->knob_label[0] = UI_S_KEY;
            gkv(m, 1, UI_S_DECAY, UI_KF_INT, fx->rev_decay, UI_KNOB_BLANK);
            gkv(m, 2, UI_S_DAMP, UI_KF_INT, fx->rev_damp, UI_KNOB_BLANK);
            gkv(m, 3, UI_S_RETURN, UI_KF_INT, fx->rev_ret, UI_S_PCT);
        } else {
            gkv(m, 0, UI_S_DEPTH, UI_KF_INT, pu->depth, UI_S_PCT);
            gkv(m, 1, UI_S_ATTACK, UI_KF_MS10, sg->attack10, UI_KNOB_BLANK);
            gkv(m, 2, UI_S_HOLD, UI_KF_TIME, sg->hold, UI_KNOB_BLANK);
            gkv(m, 3, UI_S_REL, UI_KF_TIME, sg->release, UI_KNOB_BLANK);
        }
        key_kv(&sg->row[0], UI_S_KEY, pu->key);
        kv(&sg->row[1], UI_S_DEPTH, UI_KF_INT, pu->depth, UI_S_PCT);
        kv(&sg->row[2], UI_S_ATK, UI_KF_MS10, sg->attack10, UI_KNOB_BLANK);
        kv(&sg->row[3], UI_S_HOLD, UI_KF_TIME, sg->hold, UI_KNOB_BLANK);
        kv(&sg->row[4], UI_S_REL, UI_KF_TIME, sg->release, UI_KNOB_BLANK);
    } else {
        if (sel) {
            uint32_t pos = live_echo_pos(fx);
            if (pos < NPIQ_FX_SYNC_MAX)
                gkv(m, 0, UI_S_TIME, UI_KF_NAME, (int32_t)pos, UI_S_SY_32 + pos);
            else
                gkv(m, 0, UI_S_TIME, UI_KF_TIME, (int32_t)echo_ms(fx->echo_time), UI_KNOB_BLANK);
            gkv(m, 1, UI_S_FB, UI_KF_INT, fx->echo_fb, UI_S_PCT);
            gkv(m, 2, UI_S_TONE, UI_KF_INT, fx->echo_tone, UI_KNOB_BLANK);
            gkv(m, 3, UI_S_RETURN, UI_KF_INT, fx->echo_ret, UI_S_PCT);
        } else {
            gkv(m, 0, UI_S_WEAR, UI_KF_INT, ms->wear, UI_S_PCT);
            gkv(m, 1, UI_S_PUMP, UI_KF_INT, ts->pump, UI_S_PCT);
            gkv(m, 2, UI_S_ECHO, UI_KF_INT, ts->echo, UI_S_PCT);
            gkv(m, 3, UI_S_REVERB, UI_KF_INT, ts->reverb, UI_S_PCT);
        }
        kv(&sg->row[0], UI_S_WEAR, UI_KF_INT, ms->wear, UI_S_PCT);
        key_kv(&sg->row[1], UI_S_KEY, pu->key);
        kv(&sg->row[2], UI_S_ERET, UI_KF_INT, fx->echo_ret, UI_S_PCT);
        kv(&sg->row[3], UI_S_RRET, UI_KF_INT, fx->rev_ret, UI_S_PCT);
    }
}

int live_scope_snap(const volatile int16_t *clean, const volatile int16_t *worn, uint32_t n, int16_t *res)
{
    uint32_t i;
    int peak = 0;
    for (i = 0; i < UI_SIG_COLS; i++) {
        uint32_t j = (n - UI_SIG_COLS + i) & (NPIQ_SCOPE_LEN - 1u);
        int32_t d = (int32_t)worn[j] - (int32_t)clean[j];
        if (d > 32767)
            d = 32767;
        else if (d < -32767)
            d = -32767;
        res[i] = (int16_t)d;
        if (d < 0)
            d = -d;
        if (d > peak)
            peak = (int)d;
    }
    return peak;
}

typedef char live_scope_window_fits[UI_SIG_COLS <= NPIQ_SCOPE_LEN ? 1 : -1];

int live_scope_keep(uint32_t n0, uint32_t n1)
{
    return n1 - n0 <= NPIQ_SCOPE_LEN - UI_SIG_COLS;
}

int live_scope_lens(int cur, int peak, uint32_t now, uint32_t *since)
{
    int want = ui_scope_lens_for(peak);
    if (want == cur || now - *since < 1000u)
        return cur;
    *since = now;
    return want;
}

/* ---- the TAPE on the screens (plan 06-04) ---- */

/* the render writes these words meanwhile: read each once, through volatile (audit M4) */
static uint32_t v32(const volatile uint32_t *w)
{
    return *w;
}

uint32_t live_tape_scan(const npiq_tape *t, ui_tape *u, live_tscan *s)
{
    uint32_t len, firsts, erased, k, changed = 0;
    const volatile int16_t *line;
    if (!t || !t->line || (len = v32(&t->len)) == 0u || len > NPIQ_TAPE_LEN) {
        if (s->len) {                    /* emptied: the table restarts from zero */
            for (k = 0; k < UI_TAPE_BUCKETS; k++)
                u->peak[k] = 0;
            changed = 1;
        }
        s->len = 0;
        s->next = 0;
        return changed;
    }
    firsts = v32(&t->firsts);
    erased = v32(&t->erase_ack);
    if (len != s->len || firsts != s->firsts || erased != s->erased) {   /* a new loop: restart */
        for (k = 0; k < UI_TAPE_BUCKETS; k++)
            u->peak[k] = 0;
        s->len = len;
        s->firsts = firsts;
        s->erased = erased;
        s->next = 0;
        changed = 1;
    }
    line = t->line;   /* adding the qualifier needs no cast */
    for (k = 0; k < LIVE_TAPE_SCAN; k++) {
        uint32_t b = (s->next + k) % UI_TAPE_BUCKETS;
        uint32_t lo = b * len / UI_TAPE_BUCKETS, hi = (b + 1u) * len / UI_TAPE_BUCKETS, i, m = 0;   /* < 2^25 */
        for (i = lo; i < hi; i++) {
            int v = line[i];
            uint32_t a = (uint32_t)(v < 0 ? -v : v);
            if (a > m)
                m = a;
        }
        m >>= 7;
        if (m > 255u)
            m = 255u;
        if (u->peak[b] != (uint8_t)m) {
            u->peak[b] = (uint8_t)m;
            changed = 1;
        }
    }
    s->next = (s->next + LIVE_TAPE_SCAN) % UI_TAPE_BUCKETS;
    return changed;
}

static uint32_t clamp_pos(uint32_t p, uint32_t len)
{
    return len && p < len ? p : 0u;
}

uint32_t live_tape_fill(const npiq_tape *t, const npiq_tape_cfg *c, uint32_t steps, ui_tape *u)
{
    uint32_t len = 0, w = 0, rd = 0, fl = 0, gws = 0, gn = 0, gon = 0, mode = 0, rec = 0, moved, set;
    int speed = 100 + (c ? c->speed : 0);
    if (t && t->line) {
        len = v32(&t->len);
        if (len > NPIQ_TAPE_LEN)
            len = 0;
        rec = v32(&t->rec);
        w = clamp_pos(v32(&t->w), len);
        rd = clamp_pos(v32(&t->rd.i), len);
        gon = v32(&t->gon) != 0u;
        if (gon) {
            fl = clamp_pos(v32(&t->fl.i), len);
            gws = clamp_pos(v32(&t->gws), len);
            gn = v32(&t->gn);
            if (gn > len)
                gn = len;
            mode = v32(&t->glitch_mode) & 15u;
        }
    }
    if (speed < UI_SPEED_MIN)
        speed = UI_SPEED_MIN;
    if (speed > UI_SPEED_MAX)
        speed = UI_SPEED_MAX;
    if (steps < 1u)
        steps = 1u;
    if (steps > NPIQ_STEPS_MAX)
        steps = NPIQ_STEPS_MAX;
    moved = len != u->len || w != u->w || rd != u->rd || fl != u->fl || gws != u->gws || gn != u->gn ||
            gon != u->gon || mode != u->mode;
    u->len = len;
    u->w = w;
    u->rd = rd;
    u->fl = fl;
    u->gws = gws;
    u->gn = gn;
    u->gon = (uint8_t)gon;
    u->mode = (uint8_t)mode;
    u->writing = (uint8_t)(rec == NPIQ_TAPE_FIRST || rec == NPIQ_TAPE_DUB);
    {
        uint32_t rev = c ? c->rev != 0u : 0u, dub = c ? (c->dub > 100u ? 100u : c->dub) : 0u;
        uint32_t input = c ? 100u - (c->input_off > 100u ? 100u : c->input_off) : 100u;
        set = steps != u->steps || (uint32_t)speed != u->speed || rev != u->rev || dub != u->dub || input != u->input;
        u->steps = (uint8_t)steps;
        u->speed = (uint8_t)speed;
        u->rev = (uint8_t)rev;
        u->dub = (uint8_t)dub;
        u->input = (uint8_t)input;
    }
    return (moved ? LIVE_TAPE_MOVED : 0u) | (set ? LIVE_TAPE_SET : 0u);
}

uint32_t live_tape_steps(const npiq_pattern *p)
{
    return lane_len(&p->trk[NPIQ_TRACK_TAPE]);
}
