/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the STAGE's LANES from the pattern (live.h). */
#include "live.h"
#include "../../ui/draw.h"
#include "../../ui/strings.h"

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
