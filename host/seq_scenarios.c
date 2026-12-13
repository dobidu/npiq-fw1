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

static void on(npiq_pattern *p, uint32_t t, uint32_t k, uint32_t kit, uint32_t vel)
{
    npiq_step *st = &p->trk[t].step[k];
    st->on = 1;
    st->kit = (uint8_t)(st->kit | kit);
    st->vel = (uint8_t)vel;
}

int seq_scenario(npiq_seq *s, npiq_pattern *p, const char *name)
{
    uint32_t k;
    if (same(name, "drag")) {
        npiq_pattern_init(p);
        npiq_seq_init(s, p, SCEN_DRAG_BPM100);
        for (k = 0; k < 16; k += 4)
            on(p, NPIQ_TRACK_KIT, k, 1u << 0, 127);       /* kick */
        on(p, NPIQ_TRACK_KIT, 4, 1u << 1, 127);
        on(p, NPIQ_TRACK_KIT, 12, 1u << 1, 127);          /* snare, on the kick's steps */
        p->kit_drag10[1] = SCEN_DRAG_SNARE_MS10;
        return 0;
    }
    if (same(name, "rico")) {
        npiq_rico r = { SCEN_RICO_KICK_GRAV, SCEN_RICO_KICK_BOUNCE, SCEN_RICO_KICK_COUNT, SCEN_RICO_KICK_DECAY, 0,
                        NPIQ_RICO_NORMAL, 0 };
        npiq_pattern_init(p);
        npiq_seq_init(s, p, SCEN_RICO_BPM100);
        on(p, NPIQ_TRACK_KIT, 0, 1u << 0, 127);
        on(p, NPIQ_TRACK_KIT, 8, 1u << 1, 127);
        p->trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
        p->trk[0].step[8].flags = NPIQ_STEP_RICOCHET;
        (void)npiq_pattern_rico_set(p, NPIQ_TRACK_KIT, 0, &r);
        r.grav = SCEN_RICO_SNARE_GRAV;
        r.bounce = SCEN_RICO_SNARE_BOUNCE;
        r.count = SCEN_RICO_SNARE_COUNT;
        r.decay = SCEN_RICO_SNARE_DECAY;
        r.rise = SCEN_RICO_SNARE_RISE;
        r.dir = NPIQ_RICO_INVERTED;
        (void)npiq_pattern_rico_set(p, NPIQ_TRACK_KIT, 1, &r);
        p->kit_drag10[1] = SCEN_RICO_SNARE_MS10;
        return 0;
    }
    if (same(name, "beat")) {
        npiq_seq_init(s, p, npiq_pattern_demo_beat(p));
        return 0;
    }
    return -1;
}
