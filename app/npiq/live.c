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

static uint8_t dot_state(const npiq_step *st)
{
    if (st->prob == 0u)
        return UI_DOT_MUTE;
    if (st->prob < 50u)
        return UI_DOT_HOLLOW;
    if (st->prob < 100u || st->cond_b != 0u || (st->flags & NPIQ_STEP_FILL))
        return UI_DOT_HALF;
    return UI_DOT_FULL;
}

static uint32_t lane_len(const npiq_track_cfg *c)
{
    return c->length == 0u ? 1u : (c->length > NPIQ_STEPS_MAX ? NPIQ_STEPS_MAX : c->length);
}

void live_lane(const npiq_pattern *p, uint32_t t, uint32_t ph, uint32_t bpm100, int lens10, ui_lane *out)
{
    live_lane_page(p, t, ph, ph < lane_len(&p->trk[t]) ? ph / UI_PAGE_STEPS : 0u, bpm100, lens10, out);
}

void live_lane_page(const npiq_pattern *p, uint32_t t, uint32_t ph, uint32_t page, uint32_t bpm100, int lens10,
                    ui_lane *out)
{
    const npiq_track_cfg *c = &p->trk[t];
    uint32_t len = lane_len(c), k, end, halo = 0;
    if (page > (len - 1u) / UI_PAGE_STEPS)
        page = (len - 1u) / UI_PAGE_STEPS;
    out->n = 0;
    out->cursor = (uint8_t)(ph < len && ph / UI_PAGE_STEPS == page ? ph % UI_PAGE_STEPS + 1u : 0u);
    if (c->jitter) {
        uint32_t j = c->jitter > 100u ? 100u : c->jitter;
        int32_t reach = (int32_t)(j * npiq_seq_half_step(c->div, bpm100) / 100u);
        int px = ui_lens_px(live_ms10(reach), lens10);
        halo = (uint32_t)(px > LIVE_HALO_MAX ? LIVE_HALO_MAX : px);
    }
    end = page * UI_PAGE_STEPS + UI_PAGE_STEPS;
    if (end > len)
        end = len;
    for (k = page * UI_PAGE_STEPS; k < end; k++) {
        const npiq_step *st = &c->step[k];
        uint32_t mask = t == NPIQ_TRACK_KIT ? st->kit : 1u, i;
        if (!st->on)
            continue;
        for (i = 0; mask && i < NPIQ_KIT_INSTR; i++, mask >>= 1) {
            ui_note *n;
            if (!(mask & 1u) || out->n >= UI_NOTES_MAX)
                continue;
            n = &out->note[out->n++];
            n->step = (uint8_t)(k - page * UI_PAGE_STEPS);
            n->state = dot_state(st);
            n->halo = (uint8_t)halo;
            n->dev10 = (int16_t)live_ms10(npiq_seq_planned_dev(p, t, i, k, bpm100));
            n->rico = 0;
            if (st->flags & NPIQ_STEP_RICOCHET) {
                uint32_t cnt = t == NPIQ_TRACK_KIT ? p->kit_rico[i].count : c->rico.count;
                n->rico = (uint8_t)(cnt == 0u ? 1u : (cnt > 4u ? 4u : cnt));
            }
        }
    }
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
