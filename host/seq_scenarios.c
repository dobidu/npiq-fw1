/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - host only: sequencer scenarios (seq_scenarios.h). */
#include "seq_scenarios.h"

static int same(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static void on(npiq_seq *s, uint32_t t, uint32_t k, uint32_t kit, uint32_t vel)
{
    npiq_step *st = &s->trk[t].step[k];
    st->on = 1;
    st->kit = (uint8_t)(st->kit | kit);
    st->vel = (uint8_t)vel;
}

int seq_scenario(npiq_seq *s, const char *name)
{
    uint32_t k;
    if (same(name, "drag")) {
        npiq_seq_init(s, SCEN_DRAG_BPM100);
        for (k = 0; k < 16; k += 4)
            on(s, NPIQ_TRACK_KIT, k, 1u << 0, 127);       /* kick */
        on(s, NPIQ_TRACK_KIT, 4, 1u << 1, 127);
        on(s, NPIQ_TRACK_KIT, 12, 1u << 1, 127);          /* snare, on the kick's steps */
        s->kit_drag10[1] = SCEN_DRAG_SNARE_MS10;
        return 0;
    }
    if (same(name, "beat")) {
        npiq_seq_init(s, 12400u);
        for (k = 0; k < 16; k++)
            on(s, 0, k, (k & 3) ? 1u << 2 : (1u << 0) | (1u << 2), 100);   /* kick + hat, hats */
        on(s, 0, 4, 1u << 1, 100);
        on(s, 0, 12, 1u << 1, 100);                                   /* snare */
        s->kit_drag10[1] = 150;
        s->kit_drag10[2] = -80;
        s->trk[0].jitter = 20;
        s->trk[0].live = 1;
        s->trk[0].step[6].prob = 50;
        s->trk[0].step[14].cond_a = 2;
        s->trk[0].step[14].cond_b = 4;
        s->trk[1].length = 5;
        for (k = 0; k < 5; k++)
            on(s, 1, k, 1, 90);
        s->trk[1].drag10 = 120;
        s->trk[2].length = 12;
        s->trk[2].div = NPIQ_DIV_8T;
        for (k = 0; k < 12; k += 2)
            on(s, 2, k, 1, 80);
        s->trk[2].jitter = 60;
        s->trk[3].length = 7;
        s->trk[3].div = NPIQ_DIV_32;
        for (k = 0; k < 7; k++)
            on(s, 3, k, 1, 50);
        s->trk[3].step[3].flags = NPIQ_STEP_FILL;
        s->trk[3].drag10 = -60;
        (void)npiq_seq_lock_set(s, 2, 4, NPIQ_LOCK_TIME, 250);
        (void)npiq_seq_lock_set(s, 2, 6, NPIQ_LOCK_VEL, 127);
        return 0;
    }
    return -1;
}
