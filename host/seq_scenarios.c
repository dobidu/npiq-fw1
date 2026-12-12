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
    if (same(name, "rico")) {
        npiq_rico r = { SCEN_RICO_KICK_GRAV, SCEN_RICO_KICK_BOUNCE, SCEN_RICO_KICK_COUNT, SCEN_RICO_KICK_DECAY, 0,
                        NPIQ_RICO_NORMAL, 0 };
        npiq_seq_init(s, SCEN_RICO_BPM100);
        on(s, NPIQ_TRACK_KIT, 0, 1u << 0, 127);
        on(s, NPIQ_TRACK_KIT, 8, 1u << 1, 127);
        s->trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
        s->trk[0].step[8].flags = NPIQ_STEP_RICOCHET;
        (void)npiq_seq_rico_set(s, NPIQ_TRACK_KIT, 0, &r);
        r.grav = SCEN_RICO_SNARE_GRAV;
        r.bounce = SCEN_RICO_SNARE_BOUNCE;
        r.count = SCEN_RICO_SNARE_COUNT;
        r.decay = SCEN_RICO_SNARE_DECAY;
        r.rise = SCEN_RICO_SNARE_RISE;
        r.dir = NPIQ_RICO_INVERTED;
        (void)npiq_seq_rico_set(s, NPIQ_TRACK_KIT, 1, &r);
        s->kit_drag10[1] = SCEN_RICO_SNARE_MS10;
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
        {   /* a RICOCHET kick on step 0: four quick bounces that the hat and the snare cut or overlap */
            npiq_rico r = { 40u, 55u, 4u, 30u, 0, NPIQ_RICO_NORMAL, 0 };
            (void)npiq_seq_rico_set(s, NPIQ_TRACK_KIT, 0, &r);
            s->trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
        }
        return 0;
    }
    return -1;
}
