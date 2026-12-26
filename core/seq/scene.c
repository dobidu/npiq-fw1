/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - SCENES and their morph (see scene.h, docs/SEQ.md "SCENES"). */
#include "scene.h"

#define SCENE_FM 1u      /* the pitched TRACKS (core/engine.h NPIQ_TRACK_FM, NPIQ_TRACK_CLOUD) */
#define SCENE_CLOUD 2u
#define SCENE_JITTER_MAX 100

static int32_t scene_clamp(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* a + round((b - a) m / 100), half away from zero; |b - a| <= 65 535 and m <= 100: the product fits 32 bits */
static int32_t scene_lerp(int32_t a, int32_t b, uint32_t m)
{
    int32_t d = (b - a) * (int32_t)m;
    int32_t q = d >= 0 ? (d + 50) / 100 : -((-d + 50) / 100);
    return a + q;
}

static uint32_t scene_pitched(uint32_t t)
{
    return t == SCENE_FM || t == SCENE_CLOUD;
}

/* s scene_clamped to the ranges, into c (the inputs are never written) */
static void scene_clamped(const npiq_scene *s, npiq_scene *c)
{
    uint32_t t, i;
    for (t = 0; t < NPIQ_TRACKS; t++) {
        c->drag10[t] = s->drag10[t];
        c->jitter[t] = (uint8_t)scene_clamp(s->jitter[t], 0, SCENE_JITTER_MAX);
        c->cents[t] = (int8_t)(scene_pitched(t) ? scene_clamp(s->cents[t], -NPIQ_PITCH_CENTS_MAX, NPIQ_PITCH_CENTS_MAX) : 0);
    }
    for (i = 0; i < NPIQ_KIT_INSTR; i++) {
        c->kit_drag10[i] = s->kit_drag10[i];
        c->kit_jitter[i] = (uint8_t)scene_clamp(s->kit_jitter[i], 0, SCENE_JITTER_MAX);
    }
    c->wear = (uint8_t)scene_clamp(s->wear, 0, (int32_t)NPIQ_WEAR_MAX);
    c->mutes = (uint8_t)(s->mutes & ((1u << NPIQ_TRACKS) - 1u));
    c->version = (uint8_t)NPIQ_SCENE_VERSION;
    c->pad = 0;
}

void npiq_scene_take(npiq_scene *s, const npiq_pattern *p)
{
    uint32_t t, i, mutes = 0;
    /* written once, clamped as read (no copy loop: clang 4.0.1 makes one a memcpy call, which core/ cannot link) */
    for (t = 0; t < NPIQ_TRACKS; t++) {
        s->drag10[t] = p->trk[t].drag10;
        s->jitter[t] = (uint8_t)scene_clamp(p->trk[t].jitter, 0, SCENE_JITTER_MAX);
        s->cents[t] = (int8_t)(scene_pitched(t) ? scene_clamp(p->trk[t].slot.pitch.cents, -NPIQ_PITCH_CENTS_MAX,
                                                              NPIQ_PITCH_CENTS_MAX)
                                                : 0);
        mutes |= (p->signal[t].mute != 0u) << t;
    }
    for (i = 0; i < NPIQ_KIT_INSTR; i++) {
        s->kit_drag10[i] = p->kit_drag10[i];
        s->kit_jitter[i] = (uint8_t)scene_clamp(p->kit_jitter[i], 0, SCENE_JITTER_MAX);
    }
    s->wear = (uint8_t)scene_clamp(p->master.wear, 0, (int32_t)NPIQ_WEAR_MAX);
    s->mutes = (uint8_t)mutes;
    s->version = (uint8_t)NPIQ_SCENE_VERSION;
    s->pad = 0;
}

uint32_t npiq_scene_near_b(uint32_t m)
{
    return m >= NPIQ_SCENE_MUTE_AT;
}

void npiq_scene_apply(const npiq_scene *a, const npiq_scene *b, uint32_t m, npiq_pattern *p)
{
    npiq_scene x, y;
    uint32_t t, i, mutes;
    if (m > NPIQ_SCENE_MORPH_MAX)
        m = NPIQ_SCENE_MORPH_MAX;
    scene_clamped(a, &x);
    scene_clamped(b, &y);
    mutes = npiq_scene_near_b(m) ? y.mutes : x.mutes;
    for (t = 0; t < NPIQ_TRACKS; t++) {
        p->trk[t].drag10 = (int16_t)scene_lerp(x.drag10[t], y.drag10[t], m);
        p->trk[t].jitter = (uint8_t)scene_lerp(x.jitter[t], y.jitter[t], m);
        if (scene_pitched(t))
            p->trk[t].slot.pitch.cents = (int8_t)scene_lerp(x.cents[t], y.cents[t], m);
        p->signal[t].mute = (uint8_t)((mutes >> t) & 1u);
    }
    for (i = 0; i < NPIQ_KIT_INSTR; i++) {
        p->kit_drag10[i] = (int16_t)scene_lerp(x.kit_drag10[i], y.kit_drag10[i], m);
        p->kit_jitter[i] = (uint8_t)scene_lerp(x.kit_jitter[i], y.kit_jitter[i], m);
    }
    p->master.wear = (uint8_t)scene_lerp(x.wear, y.wear, m);
}
