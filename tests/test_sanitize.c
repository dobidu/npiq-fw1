/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - a loaded pattern made safe (plan 07-02 AC-2): every pattern the app and the setters make passes
 * npiq_pattern_sanitize unchanged (0, byte-identical); random bytes come out with every field in range; a second call
 * changes nothing; random sanitized patterns render clean (run under make sanitize: ASan + UBSan, no out-of-bounds,
 * no NaN or Inf). Host only. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/budget.h"
#include "../core/seq/demo.h"
#include "../core/seq/sanitize.h"
#include "../core/pitch/tuning.h"
#include "../core/pitch/pmod.h"
#include "../core/voice/fm_patches.h"
#include "../core/voice/cloud_patches.h"

static npiq_pattern P, Q;
static uint32_t rs = 0x5A417E5u;

static uint32_t rnd(void)
{
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return rs;
}

static void noise(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    uint32_t i;
    for (i = 0; i < n; i++)
        b[i] = (uint8_t)rnd();
}

/* 0 changes and not a byte moved */
static void clean(const char *what)
{
    int n;
    memcpy(&Q, &P, sizeof P);
    n = npiq_pattern_sanitize(&P);
    T_CHECK(n == 0 && memcmp(&P, &Q, sizeof P) == 0, "%s: valid pattern untouched (%d changes)", what, n);
}

/* every pattern the app's demos, fixtures and edits make is valid */
static void test_valid(void)
{
    npiq_scene a, b;
    npiq_pattern_init(&P);
    clean("init");
    (void)npiq_pattern_demo_beat(&P);
    clean("demo_beat");
    npiq_pattern_tape_clear(&P);
    clean("demo_beat + tape_clear (the app's boot)");
    (void)npiq_pattern_pitch_demo(&P);
    clean("pitch_demo");
    (void)npiq_pattern_sound_demo(&P);
    clean("sound_demo");
    npiq_pattern_sound_edit(&P);
    clean("sound_edit");
    (void)npiq_pattern_mix_demo(&P);
    clean("mix_demo");
    npiq_pattern_mix_edit(&P);
    clean("mix_edit");
    (void)npiq_pattern_wear_demo(&P);
    clean("wear_demo");
    npiq_pattern_wear_edit(&P);
    clean("wear_edit");
    npiq_pattern_wear_off(&P);
    clean("wear_off");
    (void)npiq_pattern_fx_demo(&P);
    clean("fx_demo");
    npiq_pattern_fx_edit(&P);
    clean("fx_edit");
    npiq_pattern_fx_off(&P);
    clean("fx_off");
    (void)npiq_pattern_pump_demo(&P);
    clean("pump_demo");
    npiq_pattern_pump_edit(&P);
    clean("pump_edit");
    npiq_pattern_pump_off(&P);
    clean("pump_off");
    (void)npiq_pattern_tape_demo(&P);
    clean("tape_demo");
    npiq_pattern_tape_slow(&P);
    clean("tape_slow");
    npiq_pattern_tape_rev(&P);
    clean("tape_rev");
    npiq_pattern_tape_slices(&P);
    clean("tape_slices");
    (void)npiq_pattern_scene_demo(&P, &a, &b);
    clean("scene_demo");
    npiq_scene_apply(&a, &b, 37u, &P);
    clean("scene_demo morphed");
}

/* each setter at its ends, steps and locks at theirs: still valid */
static void test_ends(void)
{
    uint32_t t, i, k;
    for (k = 0; k < 2u; k++) {
        npiq_track_pitch pb;
        npiq_track_signal sg;
        npiq_master_signal ms;
        npiq_fx_signal fx;
        npiq_pump_signal pu;
        npiq_rico r;
        npiq_fm_sound fs;
        npiq_cloud_sound cs;
        npiq_pattern_init(&P);
        for (t = 0; t < NPIQ_TRACKS; t++) {
            npiq_track_cfg *c = &P.trk[t];
            c->length = (uint8_t)(k ? NPIQ_STEPS_MAX : 1u);
            c->div = (uint8_t)(k ? NPIQ_DIVS - 1u : 0u);
            c->jitter = (uint8_t)(k ? 100u : 0u);
            c->live = (uint8_t)k;
            c->drop = (uint8_t)(k ? 100u : 0u);
            c->drag10 = (int16_t)(k ? 32767 : -32768);
            c->seed = k ? 0xFFFFFFFFu : 0u;
            for (i = 0; i < NPIQ_STEPS_MAX; i++) {
                npiq_step *s = &c->step[i];
                s->on = (uint8_t)k;
                s->kit = (uint8_t)(t == NPIQ_TRACK_KIT && k ? 0xFFu : 0u);
                s->note = (uint8_t)(k ? 127u : 0u);
                s->vel = (uint8_t)(k ? 127u : 1u);
                s->prob = (uint8_t)(k ? 100u : 0u);
                s->cond_b = (uint8_t)(k ? 255u : 0u);
                s->cond_a = (uint8_t)(k ? 255u : 0u);
                s->flags = (uint8_t)(k ? NPIQ_STEP_FILL | NPIQ_STEP_RICOCHET : 0u);
            }
            for (i = 0; i < NPIQ_LOCKS_MAX; i++)
                (void)npiq_pattern_lock_set(&P, t, k ? NPIQ_STEPS_MAX - 1u - i : i, i & 1u,
                                            (i & 1u) ? (k ? 127 : 1) : (k ? 32767 : -32768));
            memset(&r, k ? 0xFF : 0x00, sizeof r);
            r.dir = (uint8_t)(k ? NPIQ_RICO_INVERTED : NPIQ_RICO_NORMAL);
            r.rise = (int16_t)(k ? 32767 : -32768);
            (void)npiq_pattern_rico_set(&P, t, 0u, &r);
            memset(&pb, k ? 0xFF : 0x00, sizeof pb);
            pb.cents = (int8_t)(k ? 127 : -128);
            if (t == 1u || t == 2u)
                (void)npiq_pattern_pitch_set(&P, t, &pb);
            memset(&sg, k ? 0x7F : 0x80, sizeof sg);
            (void)npiq_pattern_signal_set(&P, t, &sg);
        }
        (void)npiq_pattern_tape_set(&P, k ? 1000u : 0u, k ? 5u : 0u, k ? 1000u : 0u, k ? 1000u : 0u);
        for (i = 0; i < NPIQ_KIT_INSTR; i++) {
            memset(&r, k ? 0xFF : 0x00, sizeof r);
            (void)npiq_pattern_rico_set(&P, NPIQ_TRACK_KIT, i, &r);
            P.kit_drag10[i] = (int16_t)(k ? 32767 : -32768);
            P.kit_jitter[i] = (uint8_t)(k ? 100u : 0u);
            P.kit_drop[i] = (uint8_t)(k ? 100u : 0u);
            P.kit[i].tune = (int16_t)(k ? 32767 : -32768);
            P.kit[i].decay = (uint16_t)(k ? 65535u : 0u);
            P.kit[i].level = (uint8_t)(k ? 255u : 0u);
            P.kit[i].pan = (int8_t)(k ? 127 : -128);
            P.kit[i].color = (uint8_t)(k ? 255u : 0u);
            (void)npiq_kit_set_clamp(i, &P.kit[i]);
        }
        memset(&ms, k ? 0xFE : 0x00, sizeof ms);
        (void)npiq_pattern_master_set(&P, &ms);
        memset(&fx, k ? 0xFF : 0x00, sizeof fx);
        (void)npiq_pattern_fx_set(&P, &fx);
        memset(&pu, k ? 0xFF : 0x00, sizeof pu);
        (void)npiq_pattern_pump_set(&P, &pu);
        memset(&fs, k ? 0xFF : 0x00, sizeof fs);
        (void)npiq_pattern_fm_sound_set(&P, &fs);
        memset(&cs, k ? 0xFF : 0x00, sizeof cs);
        (void)npiq_pattern_cloud_sound_set(&P, &cs);
        clean(k ? "every field at its max" : "every field at its min");
    }
}

/* the ranges, written from sanitize.h independently of the code */
static int in_range(const npiq_pattern *p, char *why, size_t nwhy)
{
    uint32_t t, i, j;
#define BAD(...) do { snprintf(why, nwhy, __VA_ARGS__); return 0; } while (0)
    for (t = 0; t < NPIQ_TRACKS; t++) {
        const npiq_track_cfg *c = &p->trk[t];
        if (c->length < 1u || c->length > NPIQ_STEPS_MAX) BAD("t%u length %u", t, c->length);
        if (c->div >= NPIQ_DIVS) BAD("t%u div %u", t, c->div);
        if (c->jitter > 100u || c->drop > 100u || c->live > 1u) BAD("t%u jitter/drop/live", t);
        if (c->nlocks > NPIQ_LOCKS_MAX) BAD("t%u nlocks %u", t, c->nlocks);
        for (i = 0; i < c->nlocks; i++) {
            const npiq_lock *l = &c->lock[i];
            if (l->step >= NPIQ_STEPS_MAX || l->param >= NPIQ_LOCK_PARAMS) BAD("t%u lock %u", t, i);
            if (l->param == NPIQ_LOCK_VEL && (l->value < 1 || l->value > 127)) BAD("t%u lock %u vel", t, i);
            for (j = 0; j < i; j++)
                if (c->lock[j].step == l->step && c->lock[j].param == l->param) BAD("t%u lock %u dup", t, i);
        }
        for (i = c->nlocks; i < NPIQ_LOCKS_MAX; i++)
            if (c->lock[i].step || c->lock[i].param || c->lock[i].value) BAD("t%u unused lock %u", t, i);
        for (i = 0; i < NPIQ_STEPS_MAX; i++) {
            const npiq_step *s = &c->step[i];
            if (s->on > 1u || s->note > 127u || s->vel < 1u || s->vel > 127u || s->prob > 100u) BAD("t%u step %u", t, i);
            if (s->cond_a > s->cond_b) BAD("t%u step %u cond", t, i);
            if (s->flags & ~(NPIQ_STEP_FILL | NPIQ_STEP_RICOCHET)) BAD("t%u step %u flags", t, i);
        }
        if (t != NPIQ_TRACK_KIT) {
            const npiq_rico *r = &c->rico;
            if (r->grav < NPIQ_RICO_GRAV_MIN || r->grav > NPIQ_RICO_GRAV_MAX || r->bounce < NPIQ_RICO_BOUNCE_MIN ||
                r->bounce > NPIQ_RICO_BOUNCE_MAX || r->count < 1u || r->count > NPIQ_RICO_COUNT_MAX ||
                r->decay > NPIQ_RICO_DECAY_MAX || r->rise < -NPIQ_RICO_RISE_MAX || r->rise > NPIQ_RICO_RISE_MAX ||
                r->dir > NPIQ_RICO_INVERTED || r->pad)
                BAD("t%u rico", t);
        }
        if (t == NPIQ_TRACK_TAPE) {
            const npiq_tape_cfg *g = &c->slot.tape;
            if (g->speed < -75 || g->speed > 100 || g->rev > 1u || g->dub > 100u || g->input_off > 100u) BAD("tape");
            for (i = 0; i < 12u; i++)
                if (g->pad[i]) BAD("tape pad");
        } else {
            const npiq_track_pitch *b = &c->slot.pitch;
            int32_t cm = t == NPIQ_TRACK_KIT ? 0 : 50;
            if (b->own > 1u || b->table >= NPIQ_TUNINGS || b->ref >= NPIQ_TUNING_DEGREES ||
                b->drift_depth > NPIQ_PMOD_DRIFT_DEPTH_MAX || b->vib_depth > NPIQ_PMOD_VIB_DEPTH_MAX ||
                b->spread > NPIQ_PITCH_SPREAD_MAX || b->cents < -cm || b->cents > cm || b->pad ||
                b->drift_rate > NPIQ_PMOD_DRIFT_RATE_MAX || b->glide_ms > NPIQ_PMOD_GLIDE_MAX ||
                b->vib_rate > NPIQ_PMOD_VIB_RATE_MAX || b->vib_delay_ms > NPIQ_PMOD_VIB_DELAY_MAX)
                BAD("t%u pitch", t);
            if (b->own && (b->drift_rate < NPIQ_PMOD_DRIFT_RATE_MIN || b->vib_rate < NPIQ_PMOD_VIB_RATE_MIN))
                BAD("t%u pitch own rates", t);
        }
        {
            const npiq_track_signal *g = &p->signal[t];
            if ((g->gain2 != NPIQ_SIGNAL_GAIN2_OFF && (g->gain2 < NPIQ_SIGNAL_GAIN2_MIN || g->gain2 > NPIQ_SIGNAL_GAIN2_MAX)) ||
                g->pan < NPIQ_SIGNAL_PAN_MIN || g->pan > NPIQ_SIGNAL_PAN_MAX || g->echo > 100u || g->reverb > 100u ||
                g->pump > 100u || g->mute > 1u || g->pad[0] || g->pad[1])
                BAD("t%u signal", t);
        }
    }
    for (i = 0; i < NPIQ_KIT_INSTR; i++) {
        const npiq_rico *r = &p->kit_rico[i];
        const npiq_kit_set *s = &p->kit[i];
        if (p->kit_jitter[i] > 100u || p->kit_drop[i] > 100u) BAD("kit %u jitter/drop", i);
        if (r->grav < 1u || r->grav > 100u || r->bounce < 1u || r->bounce > 95u || r->count < 1u || r->count > 16u ||
            r->decay > 100u || r->rise < -1200 || r->rise > 1200 || r->dir > 1u || r->pad)
            BAD("kit %u rico", i);
        if (s->tune < -1200 || s->tune > 1200 || s->level > 100u || s->pan < -100 || s->pan > 100 || s->color > 100u ||
            s->pad)
            BAD("kit %u set", i);
    }
    if (p->fm_sound.own > 1u || p->fm_sound.factory >= NPIQ_FM_FACTORY) BAD("fm sound");
    if (p->cloud_sound.own > 1u || p->cloud_sound.factory >= NPIQ_CLOUD_FACTORY) BAD("cloud sound");
    {                                     /* an own patch: inside its setter's ranges (the setter changes nothing) */
        static npiq_pattern C;
        if (p->fm_sound.own) {
            npiq_fm_sound f = p->fm_sound;
            npiq_pattern_init(&C);
            if (npiq_pattern_fm_sound_set(&C, &f) != 0) BAD("fm own patch");
        }
        if (p->cloud_sound.own) {
            npiq_cloud_sound c = p->cloud_sound;
            npiq_pattern_init(&C);
            if (npiq_pattern_cloud_sound_set(&C, &c) != 0) BAD("cloud own patch");
        }
    }
    if (p->master.wear > 100u) BAD("wear");
    for (i = 0; i < NPIQ_WEAR_STAGES; i++)
        if (p->master.stage[i] > 100u && p->master.stage[i] != NPIQ_WEAR_FOLLOW) BAD("wear stage %u", i);
    if (p->fx.echo_sync > NPIQ_FX_SYNC_MAX || p->fx.echo_fb > NPIQ_FX_FB_MAX || p->fx.echo_tone > 100u ||
        p->fx.echo_ret > 100u || p->fx.rev_decay > 100u || p->fx.rev_damp > 100u || p->fx.rev_ret > 100u)
        BAD("fx");
    if (p->pump.key > NPIQ_PUMP_KEY_MAX || p->pump.depth > 100u || p->pump.attack > 100u || p->pump.hold > 100u ||
        p->pump.release > 100u)
        BAD("pump");
#undef BAD
    return 1;
}

static void test_random(void)
{
    uint32_t k, bad = 0, again = 0, changed = 0;
    char why[96] = "";
    for (k = 0; k < 2000u; k++) {
        int n;
        noise(&P, sizeof P);
        n = npiq_pattern_sanitize(&P);
        changed += n > 0;
        if (!in_range(&P, why, sizeof why) && bad++ == 0)
            fprintf(stderr, "  seed %u: %s\n", k, why);
        memcpy(&Q, &P, sizeof P);
        if ((npiq_pattern_sanitize(&P) != 0 || memcmp(&P, &Q, sizeof P) != 0) && again++ == 0)
            fprintf(stderr, "  seed %u: second call changed it\n", k);
    }
    T_CHECK(bad == 0, "%u of 2000 random patterns out of range after sanitize", bad);
    T_CHECK(again == 0, "%u of 2000 changed by a second call (idempotent)", again);
    T_CHECK(changed == 2000u, "every random pattern needed changes (%u)", changed);
}

/* a few fields one at a time: each found and counted */
static void test_counts(void)
{
    npiq_pattern_init(&P);
    P.trk[1].length = 0;
    T_CHECK(npiq_pattern_sanitize(&P) == 1 && P.trk[1].length == 1u, "length 0 -> 1, one change");
    P.trk[2].div = 200;
    T_CHECK(npiq_pattern_sanitize(&P) == 1 && P.trk[2].div == NPIQ_DIVS - 1u, "div held");
    P.trk[0].nlocks = 40;                 /* 16 zeroed locks: the first (step 0, TIME, 0) is valid, 15 repeat it */
    T_CHECK(npiq_pattern_sanitize(&P) == 16 && P.trk[0].nlocks == 1u, "nlocks over 16: 1 + 15 repeats dropped");
    P.trk[0].nlocks = 0;
    T_CHECK(npiq_pattern_sanitize(&P) == 0, "back to none");
    (void)npiq_pattern_lock_set(&P, 3u, 5u, NPIQ_LOCK_TIME, 120);
    (void)npiq_pattern_lock_set(&P, 3u, 6u, NPIQ_LOCK_VEL, 90);
    (void)npiq_pattern_lock_set(&P, 3u, 7u, NPIQ_LOCK_TIME, -40);
    P.trk[3].lock[1].step = 5;            /* now (5, VEL): fine */
    P.trk[3].lock[2].step = 5;            /* (5, TIME) again: a repeat, dropped */
    P.trk[3].lock[2].param = NPIQ_LOCK_TIME;
    T_CHECK(npiq_pattern_sanitize(&P) == 1 && P.trk[3].nlocks == 2u && P.trk[3].lock[0].value == 120 &&
                P.trk[3].lock[1].value == 90 && P.trk[3].lock[2].step == 0u,
            "a repeated lock dropped, the first kept, order kept, the slot zeroed");
    P.trk[3].lock[0].param = 9;
    T_CHECK(npiq_pattern_sanitize(&P) == 1 && P.trk[3].nlocks == 1u && P.trk[3].lock[0].param == NPIQ_LOCK_VEL,
            "an unknown parameter dropped, the next moved down");
    P.trk[0].slot.pitch.cents = 9;
    T_CHECK(npiq_pattern_sanitize(&P) == 1 && P.trk[0].slot.pitch.cents == 0, "KIT cents -> 0");
    P.trk[1].slot.pitch.table = 99;
    T_CHECK(npiq_pattern_sanitize(&P) == 1 && P.trk[1].slot.pitch.table == NPIQ_TUNINGS - 1u, "own 0: table held");
    P.trk[1].slot.pitch.own = 1;
    T_CHECK(npiq_pattern_sanitize(&P) > 0 && P.trk[1].slot.pitch.drift_rate == NPIQ_PMOD_DRIFT_RATE_MIN,
            "own 1: the setter's minimum rates");
    P.fm_sound.own = 7;
    T_CHECK(npiq_pattern_sanitize(&P) > 1 && P.fm_sound.own == 1u, "FM own 7 -> 1, then its patch clamped");
    P.cloud_sound.own = 9;
    T_CHECK(npiq_pattern_sanitize(&P) > 1 && P.cloud_sound.own == 1u, "CLOUD own 9 -> 1, then its patch clamped");
    P.kit[2].tune = 5000;
    T_CHECK(npiq_pattern_sanitize(&P) == 1 && P.kit[2].tune == 1200, "KIT tune held, one change");
    P.fm_sound.factory = 200;
    T_CHECK(npiq_pattern_sanitize(&P) == 1 && P.fm_sound.factory == NPIQ_FM_FACTORY - 1u, "FM factory index held");
    P.pump.key = 77;
    T_CHECK(npiq_pattern_sanitize(&P) == 1 && P.pump.key == NPIQ_PUMP_KEY_MAX, "PUMP key held");
    P.trk[3].slot.tape.input_off = 250;
    T_CHECK(npiq_pattern_sanitize(&P) == 1 && P.trk[3].slot.tape.input_off == 100u, "TAPE input held (input 0)");
}

static void test_scene(void)
{
    npiq_scene s, c;
    uint32_t k, bad = 0;
    npiq_pattern_init(&P);
    (void)npiq_pattern_scene_demo(&P, &s, &c);
    memcpy(&c, &s, sizeof s);
    T_CHECK(npiq_scene_sanitize(&s) == 0 && memcmp(&s, &c, sizeof s) == 0, "a taken SCENE untouched");
    for (k = 0; k < 2000u; k++) {
        uint32_t t;
        noise(&s, sizeof s);
        (void)npiq_scene_sanitize(&s);
        memcpy(&c, &s, sizeof s);
        for (t = 0; t < NPIQ_TRACKS; t++)
            bad += s.jitter[t] > 100u || s.cents[t] < ((t == 1u || t == 2u) ? -50 : 0) ||
                   s.cents[t] > ((t == 1u || t == 2u) ? 50 : 0);
        for (t = 0; t < NPIQ_KIT_INSTR; t++)
            bad += s.kit_jitter[t] > 100u;
        bad += s.wear > 100u || s.mutes > 15u || s.version != NPIQ_SCENE_VERSION || s.pad;
        bad += npiq_scene_sanitize(&s) != 0 || memcmp(&s, &c, sizeof s) != 0;
        /* a sanitized SCENE is what take gives back after apply (the app's round trip) */
        npiq_pattern_init(&P);
        npiq_scene_apply(&s, &s, 0u, &P);
        npiq_scene_take(&c, &P);
        bad += memcmp(&s, &c, sizeof s) != 0;
    }
    T_CHECK(bad == 0, "random SCENES: in range, idempotent, take(apply) == itself (%u bad)", bad);
}

/* AC-2 (audit M3): random sanitized patterns render clean. NPIQ_SAN_RENDERS overrides the count (make sanitize: 1 000) */
static npiq_engine E;
static int16_t ef[NPIQ_ECHO_LEN], er[NPIQ_REV_LEN], tl[NPIQ_TAPE_LEN];
static npiq_tape T;
static int32_t buf[2u * NPIQ_BLOCK_FRAMES];

static void test_render(void)
{
    const char *env = getenv("NPIQ_SAN_RENDERS");
    uint32_t runs = env ? (uint32_t)atoi(env) : 60u, k, b, i, bad = 0, loud = 0;
    for (k = 0; k < runs; k++) {
        uint32_t bpm = 3000u + rnd() % 27000u, heard = 0;
        noise(&P, sizeof P);
        (void)npiq_pattern_sanitize(&P);
        npiq_init_instrument(&E, rnd(), bpm, &P);
        (void)npiq_engine_fx_attach(&E, ef, NPIQ_ECHO_LEN, er, NPIQ_REV_LEN);
        memset(&T, 0, sizeof T);
        (void)npiq_engine_tape_attach(&E, &T, tl, NPIQ_TAPE_LEN);
        npiq_transport(&E, 1u);
        for (b = 0; b < 256u; b++) {   /* up to 1.5 s a pattern */
            uint32_t n = 1u + rnd() % NPIQ_BLOCK_FRAMES;
            if (b == 8u)
                npiq_engine_tape_arm(&E, 1u);
            npiq_render(&E, buf, n, NPIQ_MASTER_UNITY);
            for (i = 0; i < 2u * n; i++)   /* a NaN or Inf turned to int32 traps first (-fsanitize=float-cast-overflow) */
                bad += buf[i] == INT32_MIN,  /* the limiter never gives the most negative value */
                heard |= buf[i] != 0;
        }
        loud += heard;
    }
    T_CHECK(loud * 2u >= runs, "most random patterns sound (%u of %u): the render ran, not idled", loud, runs);
    T_CHECK(bad == 0, "%u random sanitized patterns x 256 blocks rendered", runs);
    printf("  rendered %u random sanitized patterns\n", runs);
}

int main(void)
{
    T_RUN(test_valid);
    T_RUN(test_ends);
    T_RUN(test_counts);
    T_RUN(test_random);
    T_RUN(test_scene);
    T_RUN(test_render);
    return T_EXIT();
}
