/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - SCENES and their morph (plan 07-01 AC-4): the ends exact, every field monotone and within 1 of the
 * rounded lerp, the mutes switching at 50, out-of-range inputs clamped, nothing else in the pattern touched, apply
 * idempotent, take(apply(A, A, m)) == A. Host only. */
#include <stdint.h>
#include <string.h>

#include "t.h"
#include "../core/seq/scene.h"
#include "../core/npiq.h"
#include "../core/seq/demo.h"

static npiq_pattern P, Q, R;
static uint32_t rs = 0x5CE11u;

static uint32_t rnd(void)
{
    rs ^= rs << 13;
    rs ^= rs >> 17;
    rs ^= rs << 5;
    return rs;
}

static int32_t rin(int32_t lo, int32_t hi)
{
    return lo + (int32_t)(rnd() % (uint32_t)(hi - lo + 1));
}

/* a pattern of random bytes: every field the SCENE does not own must come out untouched */
static void noise(npiq_pattern *p)
{
    uint8_t *b = (uint8_t *)p;
    uint32_t i;
    for (i = 0; i < (uint32_t)sizeof *p; i++)
        b[i] = (uint8_t)rnd();
}

static void rscene(npiq_scene *s)
{
    uint32_t t, i;
    memset(s, 0, sizeof *s);
    for (t = 0; t < NPIQ_TRACKS; t++) {
        s->drag10[t] = (int16_t)rin(-2500, 2500);
        s->jitter[t] = (uint8_t)rin(0, 100);
        s->cents[t] = (int8_t)(t == 1u || t == 2u ? rin(-50, 50) : 0);
    }
    for (i = 0; i < NPIQ_KIT_INSTR; i++) {
        s->kit_drag10[i] = (int16_t)rin(-2500, 2500);
        s->kit_jitter[i] = (uint8_t)rin(0, 100);
    }
    s->wear = (uint8_t)rin(0, 100);
    s->mutes = (uint8_t)rin(0, 15);
    s->version = NPIQ_SCENE_VERSION;
}

static int32_t lerp_ref(int32_t a, int32_t b, uint32_t m)
{
    double d = (double)(b - a) * (double)m / 100.0;   /* the step from a, rounded half away from zero */
    return a + (int32_t)(d >= 0 ? d + 0.5 : d - 0.5);
}

/* p with the SCENE fields of a morph written the reference way */
static void expect(npiq_pattern *p, const npiq_scene *a, const npiq_scene *b, uint32_t m)
{
    uint32_t t, i, mu = m >= 50u ? b->mutes : a->mutes;
    for (t = 0; t < NPIQ_TRACKS; t++) {
        p->trk[t].drag10 = (int16_t)lerp_ref(a->drag10[t], b->drag10[t], m);
        p->trk[t].jitter = (uint8_t)lerp_ref(a->jitter[t], b->jitter[t], m);
        if (t == 1u || t == 2u)
            p->trk[t].slot.pitch.cents = (int8_t)lerp_ref(a->cents[t], b->cents[t], m);
        p->signal[t].mute = (uint8_t)((mu >> t) & 1u);
    }
    for (i = 0; i < NPIQ_KIT_INSTR; i++) {
        p->kit_drag10[i] = (int16_t)lerp_ref(a->kit_drag10[i], b->kit_drag10[i], m);
        p->kit_jitter[i] = (uint8_t)lerp_ref(a->kit_jitter[i], b->kit_jitter[i], m);
    }
    p->master.wear = (uint8_t)lerp_ref(a->wear, b->wear, m);
}

static void test_layout_and_take(void)
{
    npiq_scene s;
    uint32_t t;
    T_CHECK(sizeof(npiq_scene) == 44u, "sizeof(npiq_scene) %u", (unsigned)sizeof(npiq_scene));
    npiq_pattern_init(&P);
    npiq_scene_take(&s, &P);
    T_CHECK(s.version == NPIQ_SCENE_VERSION && s.pad == 0u && s.mutes == 0u && s.wear == P.master.wear,
            "take of a default pattern");
    for (t = 0; t < NPIQ_TRACKS; t++)
        T_CHECK(s.drag10[t] == 0 && s.jitter[t] == P.trk[t].jitter && s.cents[t] == 0, "TRACK %u", t);
    P.signal[2].mute = 1;
    P.trk[1].slot.pitch.cents = -7;
    P.trk[0].slot.pitch.cents = 9;            /* the KIT's slot: not a SCENE field */
    P.trk[3].drag10 = -123;
    P.kit_jitter[5] = 44;
    P.master.wear = 77;
    npiq_scene_take(&s, &P);
    T_CHECK(s.mutes == 4u && s.cents[1] == -7 && s.cents[0] == 0 && s.drag10[3] == -123 && s.kit_jitter[5] == 44 &&
            s.wear == 77u, "take reads the SCENE fields");
    T_CHECK(npiq_scene_near_b(0) == 0u && npiq_scene_near_b(49) == 0u && npiq_scene_near_b(50) == 1u &&
            npiq_scene_near_b(100) == 1u, "near B from 50");
}

static void test_ends_and_rest(void)
{
    npiq_scene a, b;
    uint32_t k, m, bad = 0;
    for (k = 0; k < 200u; k++) {
        rscene(&a);
        rscene(&b);
        noise(&P);
        for (m = 0; m <= 100u; m += (k & 1u) ? 1u : 25u) {
            npiq_pattern_copy(&Q, &P);
            npiq_scene_apply(&a, &b, m, &Q);
            npiq_pattern_copy(&R, &P);
            expect(&R, &a, &b, m);
            bad += memcmp(&Q, &R, sizeof Q) != 0;
        }
    }
    T_CHECK(bad == 0u, "every morph = the reference lerp, the rest of the pattern untouched (%u off)", bad);
    rscene(&a);
    rscene(&b);
    npiq_pattern_init(&P);
    npiq_scene_apply(&a, &b, 0u, &P);
    npiq_scene_take(&b, &P);                 /* b = take(apply(a, b, 0)) */
    T_CHECK(memcmp(&a, &b, sizeof a) == 0, "m 0 is exactly A");
    rscene(&a);
    rscene(&b);
    {
        npiq_scene c;
        npiq_scene_apply(&a, &b, 100u, &P);
        npiq_scene_take(&c, &P);
        T_CHECK(memcmp(&b, &c, sizeof b) == 0, "m 100 is exactly B");
        npiq_scene_apply(&a, &b, 250u, &Q);
        npiq_scene_take(&c, &Q);
        T_CHECK(memcmp(&b, &c, sizeof b) == 0, "m over 100 held at 100");
    }
}

static void test_monotone(void)
{
    npiq_scene a, b;
    uint32_t k, m, t, bad = 0;
    int32_t prev[3];
    for (k = 0; k < 300u; k++) {
        rscene(&a);
        rscene(&b);
        npiq_pattern_init(&P);
        prev[0] = a.drag10[1];
        prev[1] = a.cents[2];
        prev[2] = a.wear;
        for (m = 0; m <= 100u; m++) {
            int32_t v[3];
            npiq_scene_apply(&a, &b, m, &P);
            v[0] = P.trk[1].drag10;
            v[1] = P.trk[2].slot.pitch.cents;
            v[2] = P.master.wear;
            for (t = 0; t < 3u; t++) {
                int32_t lo = t == 0 ? a.drag10[1] : t == 1 ? a.cents[2] : a.wear;
                int32_t hi = t == 0 ? b.drag10[1] : t == 1 ? b.cents[2] : b.wear;
                if ((hi >= lo && v[t] < prev[t]) || (hi < lo && v[t] > prev[t]))
                    bad++;
                if ((double)v[t] - ((double)lo + (double)(hi - lo) * m / 100.0) > 1.0 ||
                    ((double)lo + (double)(hi - lo) * m / 100.0) - (double)v[t] > 1.0)
                    bad++;
                prev[t] = v[t];
            }
        }
    }
    T_CHECK(bad == 0u, "monotone from A to B, within 1 of the lerp (%u off)", bad);
}

static void test_mutes(void)
{
    npiq_scene a, b;
    uint32_t m;
    rscene(&a);
    rscene(&b);
    a.mutes = 0x5u;
    b.mutes = 0xAu;
    for (m = 0; m <= 100u; m++) {
        uint32_t t, got = 0;
        npiq_scene_apply(&a, &b, m, &P);
        for (t = 0; t < NPIQ_TRACKS; t++)
            got |= (uint32_t)P.signal[t].mute << t;
        T_CHECK(got == (m < 50u ? 0x5u : 0xAu), "mutes at %u: %x", m, got);
    }
}

static void test_clamps(void)
{
    npiq_scene a, c;
    rscene(&a);
    a.jitter[0] = 200;
    a.kit_jitter[3] = 255;
    a.cents[1] = 99;
    a.cents[2] = -99;
    a.cents[0] = 30;                          /* KIT: never written */
    a.wear = 180;
    a.mutes = 0xF3u;
    a.version = 9;
    a.pad = 5;
    npiq_pattern_init(&P);
    P.trk[0].slot.pitch.cents = 0;
    npiq_scene_apply(&a, &a, 37u, &P);
    T_CHECK(P.trk[0].jitter == 100u && P.kit_jitter[3] == 100u && P.trk[1].slot.pitch.cents == 50 &&
            P.trk[2].slot.pitch.cents == -50 && P.trk[0].slot.pitch.cents == 0 && P.master.wear == 100u,
            "inputs clamped, the KIT's slot untouched");
    T_CHECK(P.signal[0].mute == 1u && P.signal[1].mute == 1u && P.signal[2].mute == 0u && P.signal[3].mute == 0u,
            "mute bits above the four TRACKS ignored");
    npiq_scene_take(&c, &P);
    T_CHECK(c.version == NPIQ_SCENE_VERSION && c.pad == 0u, "take sets the version, zeroes the pad");
}

static void test_idempotent_roundtrip(void)
{
    npiq_scene a, b, c;
    uint32_t k, m, bad = 0, rt = 0;
    for (k = 0; k < 200u; k++) {
        rscene(&a);
        rscene(&b);
        m = rnd() % 101u;
        noise(&P);
        npiq_scene_apply(&a, &b, m, &P);
        npiq_pattern_copy(&Q, &P);
        npiq_scene_apply(&a, &b, m, &Q);
        bad += memcmp(&P, &Q, sizeof P) != 0;
        npiq_scene_apply(&a, &a, m, &P);
        npiq_scene_take(&c, &P);
        rt += memcmp(&a, &c, sizeof a) != 0;
    }
    T_CHECK(bad == 0u, "apply twice = once (%u off)", bad);
    T_CHECK(rt == 0u, "take(apply(A, A, m)) == A (%u off)", rt);
}

static npiq_engine E, F;
static npiq_pattern D;
static int32_t buf[2u * 64u];

static void boot(npiq_engine *e, const npiq_pattern *p, uint32_t bpm100)
{
    npiq_init_instrument(e, 0x6B697431u, bpm100, p);
    npiq_fm_patch_select(e, 4u);
    npiq_cloud_patch_select(e, 1u);
    npiq_transport(e, 1u);
}

/* plan 07-01 AC-6 / S1: the SCENE demo morphed a bar at a time (as host/render --scene-beat) against the same beat
 * never morphed: the events per bar (counted half a step before each bar line, so DRAG and JITTER never move a note
 * across) are the same; in the bars at 100 % the FM and CLOUD carry B's cents and the FM's gains are 0 */
static void test_engine_bars(void)
{
    npiq_scene a, b;
    uint32_t bpm100 = npiq_pattern_scene_demo(&D, &a, &b), L = npiq_scene_demo_bar(bpm100), k, f = 0, bad = 0;
    uint32_t half = L / 32u, ce = 0, cf = 0, checked = 0;
    boot(&E, &D, bpm100);
    boot(&F, &D, bpm100);
    for (k = 0; k < NPIQ_SCENE_DEMO_STEPS; k++) {
        npiq_pattern *p;
        uint32_t end = (k + 1u) * L - half;
        (void)npiq_edit_sync(&E);
        p = npiq_edit_begin(&E);
        T_CHECK(p != NULL, "editable at bar %u", k);
        if (!p)
            return;
        npiq_scene_apply(&a, &b, npiq_scene_demo_m(k), p);
        T_CHECK(npiq_edit_publish(&E) == 0, "published");
        while (f < end) {
            uint32_t n = end - f < 64u ? end - f : 64u;
            npiq_render(&E, buf, n, NPIQ_MASTER_UNITY);
            npiq_render(&F, buf, n, NPIQ_MASTER_UNITY);
            f += n;
        }
        if (k > 0u) {
            bad += (E.events - ce) != (F.events - cf);
            checked++;
        }
        ce = E.events;
        cf = F.events;
        if (npiq_scene_demo_m(k) == 100u) {
            uint32_t g, z = 1;
            for (g = 0; g < NPIQ_MIX_GAINS; g++)
                z &= E.mixch[1].g[g] == 0.0f;
            T_CHECK(z, "bar %u: the FM muted (its gains 0)", k);
            T_CHECK(E.fm.v[0].pm.off == 30.0f && E.cloud.v[0].pm.off == -40.0f, "bar %u: B's cents (%g, %g)", k,
                    E.fm.v[0].pm.off, E.cloud.v[0].pm.off);
        }
        while (f < (k + 1u) * L) {
            uint32_t n = (k + 1u) * L - f < 64u ? (k + 1u) * L - f : 64u;
            npiq_render(&E, buf, n, NPIQ_MASTER_UNITY);
            npiq_render(&F, buf, n, NPIQ_MASTER_UNITY);
            f += n;
        }
    }
    T_CHECK(bad == 0u && checked == NPIQ_SCENE_DEMO_STEPS - 1u && E.events == F.events,
            "the events per bar as never morphed (%u bars off, %u / %u events)", bad, (unsigned)E.events,
            (unsigned)F.events);
}

int main(void)
{
    T_RUN(test_layout_and_take);
    T_RUN(test_ends_and_rest);
    T_RUN(test_monotone);
    T_RUN(test_mutes);
    T_RUN(test_clamps);
    T_RUN(test_idempotent_roundtrip);
    T_RUN(test_engine_bars);
    return T_EXIT();
}
