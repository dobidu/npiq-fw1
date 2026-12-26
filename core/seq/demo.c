/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the demo pattern (demo.h). Changing it changes the KIT golden: it is test data as much as a demo. */
#include "demo.h"
#include "../voice/fm_patches.h"
#include "../voice/cloud_patches.h"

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

uint32_t npiq_pattern_pitch_demo(npiq_pattern *p)
{
    static const uint8_t fm_notes[5] = { 60, 64, 67, 70, 72 };
    npiq_rico r = { 30u, 60u, 6u, 15u, 100, NPIQ_RICO_NORMAL, 0 };
    npiq_track_pitch fm = { 1u, 1u, 0u, 25u, 0u, 0u, 0, 0u, 50u, 0u, 500u, 0u };   /* JUST on C, DRIFT 25 */
    npiq_track_pitch cl = { 1u, 0u, 0u, 15u, 0u, 30u, 0, 0u, 30u, 0u, 500u, 0u };  /* 12-TET, spread 30 */
    uint32_t k, bpm100 = npiq_pattern_demo_beat(p);
    for (k = 0; k < 5; k++)
        p->trk[1].step[k].note = fm_notes[k];
    for (k = 0; k < 12; k += 2)
        p->trk[2].step[k].note = (uint8_t)((k & 2u) ? 55u : 48u);
    (void)npiq_pattern_rico_set(p, 1, 0, &r);
    p->trk[1].step[3].flags = NPIQ_STEP_RICOCHET;
    (void)npiq_pattern_pitch_set(p, 1, &fm);
    (void)npiq_pattern_pitch_set(p, 2, &cl);
    return bpm100;
}

/* a struct copy, byte by byte (core/ links no memcpy, which the compiler would call for a struct assignment) */
static void demo_copy(void *dst, const void *src, uint32_t n)
{
    volatile uint8_t *d = (volatile uint8_t *)dst;
    const uint8_t *q = (const uint8_t *)src;
    uint32_t i;
    for (i = 0; i < n; i++)
        d[i] = q[i];
}

uint32_t npiq_pattern_sound_demo(npiq_pattern *p)
{
    npiq_fm_sound fm;
    npiq_cloud_sound cl;
    uint32_t bpm100 = npiq_pattern_demo_beat(p);
    fm.own = 1u;
    fm.factory = NPIQ_FM_P_KEYS;
    fm.pad[0] = fm.pad[1] = 0;
    demo_copy(&fm.patch, &npiq_fm_factory[NPIQ_FM_P_KEYS], (uint32_t)sizeof fm.patch);
    fm.patch.alg = 1u;                 /* 2 > 1 with 3 > 1, 4 > 2: a brighter stack than KEYS' algorithm 5 */
    fm.patch.fb = 4u;
    fm.patch.op[1].coarse = 3u;
    fm.patch.op[3].level = 75u;
    fm.patch.op[0].decay = 250u;
    fm.patch.op[0].sustain = 50u;
    cl.own = 1u;
    cl.factory = NPIQ_CLOUD_P_WARM;
    cl.pad[0] = cl.pad[1] = 0;
    demo_copy(&cl.patch, &npiq_cloud_factory[NPIQ_CLOUD_P_WARM], (uint32_t)sizeof cl.patch);
    cl.patch.cutoff = 64u;
    cl.patch.reso = 70u;
    cl.patch.fenv = 36;
    cl.patch.flt.decay = 600u;
    (void)npiq_pattern_fm_sound_set(p, &fm);
    (void)npiq_pattern_cloud_sound_set(p, &cl);
    return bpm100;
}

void npiq_pattern_sound_edit(npiq_pattern *p)
{
    npiq_fm_sound fm;
    npiq_cloud_sound cl;
    demo_copy(&fm, &p->fm_sound, (uint32_t)sizeof fm);
    demo_copy(&cl, &p->cloud_sound, (uint32_t)sizeof cl);
    fm.patch.alg = 6u;
    fm.patch.fb = 6u;
    cl.patch.wave = NPIQ_CLOUD_PULSE;
    cl.patch.width = 30u;
    cl.patch.cutoff = 80u;
    cl.patch.osc = 1u;
    (void)npiq_pattern_fm_sound_set(p, &fm);
    (void)npiq_pattern_cloud_sound_set(p, &cl);
}

static void signal(npiq_pattern *p, uint32_t t, int32_t gain2, int32_t pan, uint32_t echo, uint32_t reverb)
{
    npiq_track_signal b;
    b.gain2 = (int8_t)gain2;
    b.pan = (int8_t)pan;
    b.echo = (uint8_t)echo;
    b.reverb = (uint8_t)reverb;
    b.pump = 0;
    b.mute = 0;
    b.pad[0] = b.pad[1] = 0;
    (void)npiq_pattern_signal_set(p, t, &b);
}

uint32_t npiq_pattern_mix_demo(npiq_pattern *p)
{
    uint32_t bpm100 = npiq_pattern_demo_beat(p);
    signal(p, 0u, 6, 0, 10u, 0u);          /* KIT +3 dB */
    signal(p, 1u, -12, 40, 30u, 20u);      /* FM -6 dB, right */
    signal(p, 2u, -18, -40, 0u, 50u);      /* CLOUD -9 dB, left */
    return bpm100;
}

uint32_t npiq_pattern_scene_demo(npiq_pattern *p, npiq_scene *a, npiq_scene *b)
{
    uint32_t bpm100 = npiq_pattern_mix_demo(p);
    npiq_scene_take(a, p);
    npiq_scene_take(b, p);                 /* not *b = *a: a struct copy is a memcpy call on the target */
    b->drag10[1] = 200;                    /* FM +20 ms */
    b->drag10[2] = -150;                   /* CLOUD -15 ms */
    b->kit_drag10[1] = 250;                /* snare +25 ms */
    b->kit_drag10[2] = -120;               /* closed hat -12 ms */
    b->jitter[1] = 30u;
    b->jitter[2] = 20u;
    b->kit_jitter[2] = 40u;
    b->cents[1] = 30;
    b->cents[2] = -40;
    b->wear = 45u;
    b->mutes = 1u << 1;                    /* the FM */
    return bpm100;
}

uint32_t npiq_scene_demo_m(uint32_t k)
{
    static const uint8_t m[NPIQ_SCENE_DEMO_STEPS] = { 0u, 25u, 50u, 75u, 100u, 100u, 50u, 0u };
    return m[k < NPIQ_SCENE_DEMO_STEPS ? k : NPIQ_SCENE_DEMO_STEPS - 1u];
}

uint32_t npiq_scene_demo_bar(uint32_t bpm100)
{
    return 4u * 60u * 100u * 44118u / bpm100;   /* NPIQ_FS_NOMINAL (core/npiq.h); 1 058 832 000 fits 32 bits */
}

void npiq_pattern_mix_edit(npiq_pattern *p)
{
    signal(p, 0u, -6, 0, 10u, 0u);         /* KIT -3 dB */
    signal(p, 1u, -12, 40, 60u, 20u);      /* FM echo 60 % */
    signal(p, 2u, -18, 20, 0u, 50u);       /* CLOUD panned +20 */
}

static void master(npiq_pattern *p, uint32_t macro, uint32_t rate)
{
    npiq_master_signal b;
    uint32_t k;
    b.wear = (uint8_t)macro;
    for (k = 0; k < NPIQ_WEAR_STAGES; k++)
        b.stage[k] = (uint8_t)NPIQ_WEAR_FOLLOW;
    b.stage[1] = (uint8_t)rate;            /* the rate stage (core/wear/wear.h NPIQ_WEAR_RATE) */
    b.pad = 0;
    (void)npiq_pattern_master_set(p, &b);
}

uint32_t npiq_pattern_wear_demo(npiq_pattern *p)
{
    uint32_t bpm100 = npiq_pattern_mix_demo(p);
    master(p, 60u, NPIQ_WEAR_FOLLOW);
    return bpm100;
}

void npiq_pattern_wear_edit(npiq_pattern *p)
{
    master(p, 100u, 30u);
}

void npiq_pattern_wear_off(npiq_pattern *p)
{
    master(p, 0u, NPIQ_WEAR_FOLLOW);
}

static void fx(npiq_pattern *p, uint32_t sync, uint32_t fb, uint32_t ret, uint32_t rret)
{
    npiq_fx_signal b;
    b.echo_time = 0u;
    b.echo_sync = (uint8_t)sync;
    b.echo_fb = (uint8_t)fb;
    b.echo_tone = 30u;
    b.echo_ret = (uint8_t)ret;
    b.rev_decay = 65u;                     /* T60 2.5 s */
    b.rev_damp = 40u;
    b.rev_ret = (uint8_t)rret;
    (void)npiq_pattern_fx_set(p, &b);
}

uint32_t npiq_pattern_fx_demo(npiq_pattern *p)
{
    uint32_t bpm100 = npiq_pattern_mix_demo(p);
    signal(p, 0u, 6, 0, 25u, 20u);         /* KIT: echo 25 %, reverb 20 % */
    signal(p, 1u, -12, 40, 40u, 25u);      /* FM: echo 40 %, reverb 25 % */
    signal(p, 2u, -18, -40, 0u, 40u);      /* CLOUD: reverb 40 % */
    fx(p, 7u, 70u, 80u, 70u);              /* echo 1/8D (3/16), feedback 70 %; returns 80 % and 70 % */
    return bpm100;
}

void npiq_pattern_fx_edit(npiq_pattern *p)
{
    fx(p, 9u, 115u, 80u, 70u);             /* echo 1/4, feedback 115 %: the glide and the loop's soft clip */
}

void npiq_pattern_fx_off(npiq_pattern *p)
{
    fx(p, 9u, 115u, 0u, 0u);               /* both returns at 0: the ramp out; the echo's loop runs on unheard */
}

static void pump(npiq_pattern *p, uint32_t key, uint32_t depth, uint32_t release)
{
    npiq_pump_signal b;
    b.key = (uint8_t)key;
    b.depth = (uint8_t)depth;
    b.attack = 30u;                        /* 0.5 ms x 100^0.30 = 1.99 ms */
    b.hold = 15u;                          /* 30 ms */
    b.release = (uint8_t)release;
    b.pad[0] = b.pad[1] = b.pad[2] = 0;
    (void)npiq_pattern_pump_set(p, &b);
}

static void pump_amount(npiq_pattern *p, uint32_t t, uint32_t amount)
{
    npiq_track_signal b;                   /* field by field: no struct copy (core/ links no memcpy) */
    b.gain2 = p->signal[t].gain2;
    b.pan = p->signal[t].pan;
    b.echo = p->signal[t].echo;
    b.reverb = p->signal[t].reverb;
    b.pump = (uint8_t)amount;
    b.mute = p->signal[t].mute;
    b.pad[0] = b.pad[1] = 0;
    (void)npiq_pattern_signal_set(p, t, &b);
}

uint32_t npiq_pattern_pump_demo(npiq_pattern *p)
{
    uint32_t bpm100 = npiq_pattern_mix_demo(p);
    pump_amount(p, 0u, 100u);              /* the KIT: the key's own TRACK, never ducked by its key */
    pump_amount(p, 1u, 100u);
    pump_amount(p, 2u, 70u);
    pump(p, 0u, 80u, 55u);                 /* the kick; release 20 ms x 100^0.55 = 251 ms */
    return bpm100;
}

void npiq_pattern_pump_edit(npiq_pattern *p)
{
    pump(p, 1u, 80u, 40u);                 /* the snare; release 20 ms x 100^0.40 = 126 ms */
}

void npiq_pattern_pump_off(npiq_pattern *p)
{
    pump(p, 1u, 0u, 40u);
}

void npiq_pattern_tape_clear(npiq_pattern *p)
{
    uint32_t k;
    for (k = 0; k < NPIQ_STEPS_MAX; k++) {
        p->trk[NPIQ_TRACK_TAPE].step[k].on = 0;
        p->trk[NPIQ_TRACK_TAPE].step[k].flags = 0;
    }
}

uint32_t npiq_pattern_tape_demo(npiq_pattern *p)
{
    uint32_t bpm100 = npiq_pattern_demo_beat(p);
    npiq_master_signal m = p->master;
    p->trk[NPIQ_TRACK_TAPE].length = 16u;  /* TRACK 4's loop: one bar */
    p->trk[NPIQ_TRACK_TAPE].div = NPIQ_DIV_16;
    npiq_pattern_tape_clear(p);            /* no slices (plan 06-02): the demo beat's TRACK 4 steps would chop it */
    m.wear = 30u;
    (void)npiq_pattern_master_set(p, &m);
    (void)npiq_pattern_tape_set(p, 100u, 0u, 50u, 50u);
    return bpm100;
}

void npiq_pattern_tape_slow(npiq_pattern *p)
{
    (void)npiq_pattern_tape_set(p, 50u, 0u, 50u, 50u);
}

void npiq_pattern_tape_rev(npiq_pattern *p)
{
    (void)npiq_pattern_tape_set(p, 100u, 1u, 50u, 50u);
}

void npiq_pattern_tape_slices(npiq_pattern *p)
{
    /* slice a step plays (note 48 + slice), its velocity: the bar re-ordered, a stutter on 0 and 4 */
    static const uint8_t slice[16] = { 0, 0, 5, 2, 4, 4, 7, 1, 0, 3, 6, 2, 4, 7, 5, 1 };
    static const uint8_t vel[16] = { 127, 70, 100, 80, 120, 60, 90, 75, 127, 85, 100, 65, 115, 70, 95, 80 };
    npiq_rico r = { 50u, 60u, 3u, 35u, 0, NPIQ_RICO_NORMAL, 0 };
    npiq_track_cfg *c = &p->trk[NPIQ_TRACK_TAPE];
    uint32_t k;
    for (k = 0; k < 16u; k++) {
        npiq_step *st = &c->step[k];
        st->on = 1;
        st->kit = 0;
        st->note = (uint8_t)(48u + slice[k]);
        st->vel = vel[k];
        st->prob = 100;
        st->cond_a = st->cond_b = 0;
        st->flags = 0;
    }
    c->step[5].prob = 70;
    c->step[13].prob = 70;
    c->drag10 = 40;                        /* +4 ms */
    c->jitter = 30;
    (void)npiq_pattern_rico_set(p, NPIQ_TRACK_TAPE, 0, &r);
    c->step[8].flags = NPIQ_STEP_RICOCHET;
}
