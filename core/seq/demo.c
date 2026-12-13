/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the demo pattern (demo.h). Changing it changes the KIT golden: it is test data as much as a demo. */
#include "demo.h"

static void on(npiq_pattern *p, uint32_t t, uint32_t k, uint32_t kit, uint32_t vel)
{
    npiq_step *st = &p->trk[t].step[k];
    st->on = 1;
    st->kit = (uint8_t)(st->kit | kit);
    st->vel = (uint8_t)vel;
}

uint32_t npiq_pattern_demo_beat(npiq_pattern *p)
{
    uint32_t k;
    npiq_rico r = { 40u, 55u, 4u, 30u, 0, NPIQ_RICO_NORMAL, 0 };
    npiq_pattern_init(p);
    for (k = 0; k < 16; k++)
        on(p, 0, k, (k & 3) ? 1u << 2 : (1u << 0) | (1u << 2), 100);   /* kick + hat, hats */
    on(p, 0, 4, 1u << 1, 100);
    on(p, 0, 12, 1u << 1, 100);                                   /* snare */
    p->kit_drag10[1] = 150;
    p->kit_drag10[2] = -80;
    p->trk[0].jitter = 20;
    p->trk[0].live = 1;
    p->trk[0].step[6].prob = 50;
    p->trk[0].step[14].cond_a = 2;
    p->trk[0].step[14].cond_b = 4;
    p->trk[1].length = 5;
    for (k = 0; k < 5; k++)
        on(p, 1, k, 1, 90);
    p->trk[1].drag10 = 120;
    p->trk[2].length = 12;
    p->trk[2].div = NPIQ_DIV_8T;
    for (k = 0; k < 12; k += 2)
        on(p, 2, k, 1, 80);
    p->trk[2].jitter = 60;
    p->trk[3].length = 7;
    p->trk[3].div = NPIQ_DIV_32;
    for (k = 0; k < 7; k++)
        on(p, 3, k, 1, 50);
    p->trk[3].step[3].flags = NPIQ_STEP_FILL;
    p->trk[3].drag10 = -60;
    (void)npiq_pattern_lock_set(p, 2, 4, NPIQ_LOCK_TIME, 250);
    (void)npiq_pattern_lock_set(p, 2, 6, NPIQ_LOCK_VEL, 127);
    /* a RICOCHET kick on step 0: four quick bounces that the hat and the snare cut or overlap */
    (void)npiq_pattern_rico_set(p, NPIQ_TRACK_KIT, 0, &r);
    p->trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
    return NPIQ_DEMO_BEAT_BPM100;
}
