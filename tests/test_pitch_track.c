/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - PITCH DEVIATION per TRACK (plan 04-07): AC-1 the PITCH block (own 0 = the patch's pitch bit for bit,
 * own 1 to 0.01 cent, FM in a just table while the CLOUD stays 12-TET, back to own 0, the KIT's and TAPE's blocks
 * inert, applied only on a change, TUNING at the next note and pitch modulation at once), AC-2 the RICOCHET rise
 * (per bounce, clamped to MIDI 0..127, live notes 0, a mono bounce glides), AC-3 the pitch words against the pools'
 * own pitch. The pitch_beat golden and block independence are in the Makefile. Host only. */
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/seq/demo.h"
#include "../core/voice/vpitch.h"

#define SEED 0x6B697431u
#define FS ((double)NPIQ_FS_NUM / (double)NPIQ_FS_DEN)

static npiq_engine E, F;
static npiq_pattern P;
static int32_t buf[2u * 4096u], buf2[2u * 4096u];

/* a pattern with only the FM and CLOUD TRACKS playing note `fm` / `cl` on step 0 (KIT steps off) */
static void solo(npiq_pattern *p, uint32_t fm, uint32_t cl)
{
    uint32_t t, k;
    npiq_pattern_init(p);
    for (t = 0; t < NPIQ_TRACKS; t++)
        for (k = 0; k < NPIQ_STEPS_MAX; k++)
            p->trk[t].step[k].on = 0;
    p->trk[1].step[0].on = fm != 0u;
    p->trk[1].step[0].note = (uint8_t)fm;
    p->trk[2].step[0].on = cl != 0u;
    p->trk[2].step[0].note = (uint8_t)cl;
}

static void start(npiq_engine *e, const npiq_pattern *p, uint32_t fm_patch, uint32_t cl_patch)
{
    npiq_init_instrument(e, SEED, NPIQ_DEMO_BEAT_BPM100, p);
    npiq_fm_patch_select(e, fm_patch);
    npiq_cloud_patch_select(e, cl_patch);
    npiq_transport(e, 1u);
}

/* write a TRACK's PITCH block through the UI's path (edit, publish); the render takes it at its next call */
static void edit_pitch(npiq_engine *e, uint32_t track, const npiq_track_pitch *b)
{
    npiq_pattern *p;
    (void)npiq_edit_sync(e);
    p = npiq_edit_begin(e);
    T_CHECK(p != NULL, "editable");
    if (!p)
        return;
    (void)npiq_pattern_pitch_set(p, track, b);
    T_CHECK(npiq_edit_publish(e) == 0, "publish");
}

static const npiq_track_pitch NONE = { 0u, 0u, 0u, 0u, 0u, 0u, 0, 0u, 0u, 0u, 0u, 0u };

/* the cents of a pitch increment (turns a sample) from A4 */
static double inc_cents(double inc)
{
    return 1200.0 * log2(inc * FS / 440.0);
}

/* AC-1: own 0 is the patch's pitch, whatever else the block holds; the KIT's and TAPE's blocks are inert */
static void test_own0_and_inert_blocks(void)
{
    npiq_track_pitch junk = { 0u, 3u, 7u, 80u, 60u, 90u, 0, 0u, 700u, 900u, 1100u, 3000u };
    npiq_track_pitch any = { 1u, 1u, 5u, 100u, 100u, 100u, 0, 0u, 1000u, 10000u, 1200u, 5000u };
    uint32_t c, same = 1;
    (void)npiq_pattern_demo_beat(&P);
    start(&E, &P, 4u, 1u);
    (void)npiq_pattern_pitch_set(&P, 1, &junk);
    (void)npiq_pattern_pitch_set(&P, 2, &junk);
    (void)npiq_pattern_pitch_set(&P, 0, &any);
    (void)npiq_pattern_pitch_set(&P, 3, &any);
    start(&F, &P, 4u, 1u);
    for (c = 0; c < 2000u; c++) {
        npiq_render(&E, buf, 77u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 77u, NPIQ_MASTER_UNITY);
        if (memcmp(buf, buf2, sizeof(int32_t) * 2u * 77u) != 0)
            same = 0;
    }
    T_CHECK(same, "own 0 (with any other values) and the KIT/TAPE blocks: the same samples as the zeroed blocks");
    T_CHECK(F.pitch_applies == 2u, "the FM and CLOUD blocks differ from zero: one apply each (%u)", F.pitch_applies);
    T_CHECK(E.pitch_applies == 0u, "zero blocks: nothing applied (%u)", E.pitch_applies);
}

/* render until the FM and CLOUD have a sounding voice with a note; returns the calls taken */
static uint32_t until_notes(npiq_engine *e, uint32_t fm_note, uint32_t cl_note, npiq_fm_voice **fv,
                            npiq_cloud_voice **cv)
{
    uint32_t c, i;
    *fv = NULL;
    *cv = NULL;
    for (c = 0; c < 4000u && (!*fv || !*cv); c++) {
        npiq_render(e, buf, 16u, NPIQ_MASTER_UNITY);
        for (i = 0; i < NPIQ_ENGINE_FM_VOICES; i++)
            if (e->fm.v[i].on && e->fm.v[i].note == fm_note)
                *fv = &e->fm.v[i];
        for (i = 0; i < NPIQ_ENGINE_CLOUD_VOICES; i++)
            if (e->cloud.v[i].on && e->cloud.v[i].note == cl_note)
                *cv = &e->cloud.v[i];
    }
    return c;
}

/* AC-1: own 1: FM in a just table on D, the CLOUD in 12-TET; a note's pitch = npiq_pitch_cents to 0.01 cent */
static void test_own1_pitch(void)
{
    npiq_track_pitch fm = { 1u, NPIQ_TUNING_JUST, 2u, 0u, 0u, 0u, 0, 0u, 5u, 0u, 10u, 0u };
    npiq_track_pitch cl = { 1u, NPIQ_TUNING_12TET, 0u, 0u, 0u, 0u, 0, 0u, 5u, 0u, 10u, 0u };
    npiq_fm_voice *fv;
    npiq_cloud_voice *cv;
    float want_fm = npiq_pitch_cents(npiq_tuning_get(NULL, NPIQ_TUNING_JUST), 2u, 66u, 0.0f);
    solo(&P, 66u, 66u);
    (void)npiq_pattern_pitch_set(&P, 1, &fm);
    (void)npiq_pattern_pitch_set(&P, 2, &cl);
    start(&E, &P, 4u, 1u);   /* KEYS (12-TET, DRIFT 15) and WARM */
    until_notes(&E, 66u, 66u, &fv, &cv);
    T_CHECK(fv && cv, "both notes sound");
    if (!fv || !cv)
        return;
    T_CHECK(fabsf(fv->pm.target - want_fm) < 0.01f, "FM just on D: %.4f, want %.4f", fv->pm.target, want_fm);
    T_CHECK(fabsf(want_fm + 300.0f) > 5.0f, "the just table moves F# (%.3f)", want_fm + 300.0f);
    T_CHECK(fabsf(cv->pm.target + 300.0f) < 0.01f, "CLOUD 12-TET: %.4f", cv->pm.target);
    T_CHECK(E.fm.table == NPIQ_TUNING_JUST && E.fm.ref == 2u, "FM tuning in force");
    T_CHECK(E.cloud.table == NPIQ_TUNING_12TET, "CLOUD tuning in force");
    T_CHECK(fv->pm.d_depth == 0.0f, "FM DRIFT from the block (0), not the patch's 15 (%.1f)", fv->pm.d_depth);
    /* back to own 0: the patch's pitch at the next note */
    edit_pitch(&E, 1, &NONE);
    npiq_render(&E, buf, 16u, NPIQ_MASTER_UNITY);
    T_CHECK(E.fm.table == npiq_fm_factory[4].table && E.fm.ref == npiq_fm_factory[4].ref, "own 0: the patch's tuning");
    T_CHECK(fv->pm.d_depth == (float)npiq_fm_factory[4].pmod.drift_depth, "own 0: the patch's DRIFT at once (%.1f)",
            fv->pm.d_depth);
}

/* write a TRACK's PITCH DEVIATION (plan 07-01) through the UI's path */
static void edit_cents(npiq_engine *e, uint32_t track, int32_t c, int32_t c2)
{
    npiq_pattern *p;
    (void)npiq_edit_sync(e);
    p = npiq_edit_begin(e);
    T_CHECK(p != NULL, "editable");
    if (!p)
        return;
    T_CHECK(npiq_pattern_cents_set(p, track, c) >= 0, "cents set");
    if (track == 1u)                     /* one edit for both pitched TRACKS: the CLOUD's too */
        T_CHECK(npiq_pattern_cents_set(p, 2u, c2) >= 0, "cents set");
    T_CHECK(npiq_edit_publish(e) == 0, "publish");
}

/* plan 07-01 AC-3: the PITCH DEVIATION in cents on FM and CLOUD, own 1 and own 0; a sounding note follows at the next
 * control tick; the setter clamps; KIT and TAPE refuse it */
static void test_cents(void)
{
    npiq_track_pitch fm = { 1u, NPIQ_TUNING_12TET, 0u, 0u, 0u, 0u, 0, 0u, 5u, 0u, 10u, 0u };   /* no DRIFT, no vibrato */
    npiq_track_pitch cl = { 1u, NPIQ_TUNING_12TET, 0u, 0u, 0u, 0u, 0, 0u, 5u, 0u, 10u, 0u };
    npiq_fm_voice *fv;
    npiq_cloud_voice *cv;
    static const int32_t cs[] = { -50, -17, 1, 33, 50 };
    uint32_t i;
    solo(&P, 69u, 69u);
    (void)npiq_pattern_pitch_set(&P, 1, &fm);
    (void)npiq_pattern_pitch_set(&P, 2, &cl);
    T_CHECK(npiq_pattern_cents_set(&P, 0u, 10) == -1 && npiq_pattern_cents_set(&P, 3u, 10) == -1, "KIT, TAPE refused");
    T_CHECK(npiq_pattern_cents_set(&P, 1u, 99) == 1 && P.trk[1].slot.pitch.cents == 50, "clamped to +50");
    T_CHECK(npiq_pattern_cents_set(&P, 2u, -99) == 1 && P.trk[2].slot.pitch.cents == -50, "clamped to -50");
    (void)npiq_pattern_cents_set(&P, 1u, 0);
    (void)npiq_pattern_cents_set(&P, 2u, 0);
    start(&E, &P, 4u, 1u);
    until_notes(&E, 69u, 69u, &fv, &cv);
    T_CHECK(fv && cv, "both notes sound");
    if (!fv || !cv)
        return;
    T_CHECK(fabsf(npiq_vpitch_now(&fv->pm)) < 1e-4f && fabsf(npiq_vpitch_now(&cv->pm)) < 1e-4f, "A4 at 0 cents (%.4f, %.4f)", npiq_vpitch_now(&fv->pm), npiq_vpitch_now(&cv->pm));
    for (i = 0; i < sizeof cs / sizeof cs[0]; i++) {
        double rf, rc, want = pow(2.0, cs[i] / 1200.0);
        edit_cents(&E, 1u, cs[i], cs[i]);
        npiq_render(&E, buf, 2u * NPIQ_PMOD_TICK, NPIQ_MASTER_UNITY);   /* the held notes: within one tick */
        T_CHECK(fv->pm.off == (float)cs[i] && cv->pm.off == (float)cs[i], "off %d", (int)cs[i]);
        T_CHECK(fabsf(npiq_vpitch_now(&fv->pm) - (float)cs[i]) < 1e-4f, "FM held note at %d: %.5f", (int)cs[i],
                npiq_vpitch_now(&fv->pm));
        T_CHECK(fabsf(npiq_vpitch_now(&cv->pm) - (float)cs[i]) < 1e-4f, "CLOUD held note at %d: %.5f", (int)cs[i],
                npiq_vpitch_now(&cv->pm));
        rf = (double)npiq_pitch_inc(npiq_vpitch_now(&fv->pm)) / (double)npiq_pitch_inc(0.0f);
        rc = (double)npiq_pitch_inc(npiq_vpitch_now(&cv->pm)) / (double)npiq_pitch_inc(0.0f);
        T_CHECK(fabs(rf / want - 1.0) < 1e-4 && fabs(rc / want - 1.0) < 1e-4, "ratio 2^(c/1200) at %d: %.6f %.6f",
                (int)cs[i], rf, rc);
    }
    /* own 0: the patch's pitch plus the cents (the block's other fields ignored) */
    {
        npiq_track_pitch z = NONE;
        z.cents = 20;
        edit_pitch(&E, 1, &z);
        npiq_render(&E, buf, 2u * NPIQ_PMOD_TICK, NPIQ_MASTER_UNITY);
        T_CHECK(fv->pm.off == 20.0f, "own 0 keeps the cents (%.1f)", fv->pm.off);
        T_CHECK(E.fm.table == npiq_fm_factory[4].table, "own 0: the patch's tuning");
    }
    /* a live note carries the TRACK's cents on its event (its rise is 0) */
    {
        npiq_note n = { 1u, 0u, 72u, 100u, 7u };
        uint32_t k, seen = 0;
        T_CHECK(npiq_note_push(&E, &n) == 0, "push");
        npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
        for (k = 0; k < E.fm_r.nev; k++)
            if (E.fm_r.ev[k].type == NPIQ_VEV_ON && E.fm_r.ev[k].note == 72u) {
                seen = 1;
                T_CHECK(E.fm_r.ev[k].cents == 20, "live note's cents %d", E.fm_r.ev[k].cents);
            }
        T_CHECK(seen, "the live note");
    }
    /* a pattern written without the setter (a load, a bug): the note's cents clamped as the pmod's copy is */
    {
        npiq_note n = { 1u, 0u, 74u, 100u, 7u };
        npiq_pattern *p;
        uint32_t k, seen = 0;
        (void)npiq_edit_sync(&E);
        p = npiq_edit_begin(&E);
        T_CHECK(p != NULL, "editable");
        if (!p)
            return;
        p->trk[1].slot.pitch.cents = 99;
        T_CHECK(npiq_edit_publish(&E) == 0, "publish");
        npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
        T_CHECK(npiq_note_push(&E, &n) == 0, "push");
        npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
        for (k = 0; k < E.fm_r.nev; k++)
            if (E.fm_r.ev[k].type == NPIQ_VEV_ON && E.fm_r.ev[k].note == 74u) {
                seen = 1;
                T_CHECK(E.fm_r.ev[k].cents == 50, "raw 99: the note's cents %d", E.fm_r.ev[k].cents);
            }
        T_CHECK(seen, "the live note");
        T_CHECK(fv->pm.off == 50.0f, "raw 99: the pmod's offset %.1f", fv->pm.off);
    }
}

/* AC-1: applied only on a change, at most once a call; a patch change and a block change in one call apply once */
static void test_apply_counter(void)
{
    npiq_track_pitch fm = { 1u, NPIQ_TUNING_JUST, 0u, 20u, 0u, 0u, 0, 0u, 50u, 0u, 500u, 0u };
    uint32_t c, a0;
    (void)npiq_pattern_demo_beat(&P);
    start(&E, &P, 4u, 1u);
    for (c = 0; c < 10000u; c++)
        npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pitch_applies == 0u, "unchanged block over 10 000 calls: 0 applies (%u)", E.pitch_applies);
    edit_pitch(&E, 1, &fm);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pitch_applies == 1u, "one change: one apply (%u)", E.pitch_applies);
    a0 = E.pitch_applies;
    for (c = 0; c < 1000u; c++)
        npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pitch_applies == a0, "then nothing (%u)", E.pitch_applies);
    /* a patch change and a block change in one call: the block over the new patch */
    fm.drift_depth = 40u;
    edit_pitch(&E, 1, &fm);
    npiq_fm_patch_select(&E, 1u);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pitch_applies == a0 + 1u, "patch + block in one call: one apply (%u)", E.pitch_applies);
    T_CHECK(E.fm_patch == 1u && E.fm.table == NPIQ_TUNING_JUST && E.fm.v[0].pm.d_depth == 40.0f,
            "the block over the new patch (table %u, DRIFT %.1f)", E.fm.table, E.fm.v[0].pm.d_depth);
    /* a patch change alone keeps the block in force */
    npiq_fm_patch_select(&E, 4u);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.fm.table == NPIQ_TUNING_JUST && E.fm.v[1].pm.d_depth == 40.0f, "a later patch keeps the block");
    T_CHECK(E.pitch_applies == a0 + 1u, "a patch change is not a block apply (%u)", E.pitch_applies);
    /* the CLOUD's block does not touch the FM */
    {
        npiq_track_pitch cl = { 1u, NPIQ_TUNING_MEANTONE, 0u, 70u, 0u, 50u, 0, 0u, 50u, 0u, 500u, 0u };
        edit_pitch(&E, 2, &cl);
        npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
        T_CHECK(E.cloud.table == NPIQ_TUNING_MEANTONE && E.cloud.v[0].depth == 70.0f, "CLOUD block in force");
        T_CHECK(E.fm.table == NPIQ_TUNING_JUST && E.fm.v[0].pm.d_depth == 40.0f, "FM untouched");
        T_CHECK(E.cloud.prep.sc[0] == npiq_cloud_spread(E.cloud.prep.n, 0, 50.0f) + (float)npiq_cloud_factory[1].tune,
                "CLOUD spread from the block (%.2f)", E.cloud.prep.sc[0]);
    }
}

/* AC-1: a sounding note keeps its TUNING pitch until its next note; the pitch modulation changes at once */
static void test_next_note_vs_at_once(void)
{
    npiq_track_pitch fm = { 1u, NPIQ_TUNING_JUST, 0u, 0u, 0u, 0u, 0, 0u, 5u, 0u, 10u, 0u };
    npiq_fm_voice *fv;
    npiq_cloud_voice *cv;
    float t0;
    solo(&P, 64u, 64u);
    P.trk[1].length = 1;    /* a note every step */
    start(&E, &P, 4u, 1u);
    until_notes(&E, 64u, 64u, &fv, &cv);
    T_CHECK(fv != NULL, "FM note");
    if (!fv)
        return;
    t0 = fv->pm.target;
    fm.drift_depth = 33u;
    edit_pitch(&E, 1, &fm);
    npiq_render(&E, buf, 8u, NPIQ_MASTER_UNITY);
    T_CHECK(fv->pm.target == t0, "the sounding note keeps its TUNING pitch (%.3f)", fv->pm.target);
    T_CHECK(fv->pm.d_depth == 33.0f, "DRIFT at once (%.1f)", fv->pm.d_depth);
    {
        uint32_t c, seen = 0;
        float want = npiq_pitch_cents(npiq_tuning_get(NULL, NPIQ_TUNING_JUST), 0u, 64u, 0.0f);
        for (c = 0; c < 2000u && !seen; c++) {
            uint32_t k;
            npiq_render(&E, buf, 16u, NPIQ_MASTER_UNITY);
            for (k = 0; k < E.fm_r.nev; k++)
                if (E.fm_r.ev[k].type == NPIQ_VEV_ON)
                    seen = 1;
        }
        T_CHECK(seen, "the next note");
        T_CHECK(fabsf(E.fm.v[0].pm.target - want) < 0.01f || fabsf(E.fm.v[1].pm.target - want) < 0.01f,
                "the next note in the just table (%.3f / %.3f, want %.3f)", E.fm.v[0].pm.target,
                E.fm.v[1].pm.target, want);
    }
}

/* AC-2: RICOCHET rise: bounce k at k x r cents over the TUNING pitch, on FM and CLOUD; held to MIDI 0..127 */
static void rise_run(uint32_t track, uint32_t note, int32_t rise, uint32_t count, uint32_t *bounces, uint32_t *bad,
                     float *last)
{
    npiq_rico r = { 100u, 80u, 1u, 0u, 0, NPIQ_RICO_NORMAL, 0 };
    uint32_t c, k, i;
    float lo = -6900.0f, hi = 5800.0f;
    r.count = (uint8_t)count;
    r.rise = (int16_t)rise;
    if (count > 8u) {       /* slower, livelier ball: all 16 bounces before the gaps reach NPIQ_RICO_MIN_GAP */
        r.grav = 30u;
        r.bounce = 95u;
    }
    solo(&P, track == 1u ? note : 0u, track == 2u ? note : 0u);
    P.trk[track].length = 16;
    P.trk[track].step[0].flags = NPIQ_STEP_RICOCHET;
    (void)npiq_pattern_rico_set(&P, track, 0, &r);
    start(&E, &P, 4u, 1u);
    *bounces = *bad = 0;
    for (c = 0; c < 3000u; c++) {
        npiq_route *rt = track == 1u ? &E.fm_r : &E.cloud_r;
        npiq_render(&E, buf, 16u, NPIQ_MASTER_UNITY);
        for (k = 0; k < rt->nev; k++) {
            const npiq_vev *v = &rt->ev[k];
            float want, got = 1e9f;
            if (v->type != NPIQ_VEV_ON)
                continue;
            want = (float)(100 * ((int32_t)v->note - 69)) + (float)v->cents;
            want = want < lo ? lo : (want > hi ? hi : want);
            if (track == 1u) {
                for (i = 0; i < NPIQ_ENGINE_FM_VOICES; i++)
                    if (E.fm.v[i].start == E.fm.count)
                        got = E.fm.v[i].pm.target;
            } else {
                for (i = 0; i < NPIQ_ENGINE_CLOUD_VOICES; i++)
                    if (E.cloud.v[i].start == E.cloud.count)
                        got = E.cloud.v[i].pm.target;
            }
            if (fabsf(got - want) > 0.01f || v->cents % (rise ? rise : 1) != 0)
                (*bad)++;
            if (v->cents != 0)
                (*bounces)++;
            *last = got;
        }
    }
}

static void test_rise(void)
{
    uint32_t b, bad;
    float last = 0.0f;
    rise_run(1u, 60u, 100, 4u, &b, &bad, &last);
    T_CHECK(b >= 4u && bad == 0u, "FM: %u bounces with rise, %u wrong", b, bad);
    rise_run(2u, 60u, -50, 4u, &b, &bad, &last);
    T_CHECK(b >= 4u && bad == 0u, "CLOUD: %u bounces with rise, %u wrong", b, bad);
    rise_run(1u, 100u, 1200, 16u, &b, &bad, &last);
    T_CHECK(b >= 16u && bad == 0u && last == 5800.0f, "FM count 16 rise +1200 held at MIDI 127 (%u bounces, %.1f, %u wrong)", b, last,
            bad);
    rise_run(2u, 20u, -1200, 16u, &b, &bad, &last);
    T_CHECK(b >= 16u && bad == 0u && last == -6900.0f, "CLOUD rise -1200 held at MIDI 0 (%u bounces, %.1f, %u wrong)", b, last, bad);
    /* rise 0: no event carries cents */
    rise_run(1u, 60u, 0, 4u, &b, &bad, &last);
    T_CHECK(b == 0u && bad == 0u, "rise 0: no cents (%u)", b);
}

/* AC-2: a live note has rise 0 */
static void test_live_rise0(void)
{
    npiq_note n = { 1u, 0u, 72u, 100u, 7u };
    uint32_t k, seen = 0;
    solo(&P, 0u, 0u);
    start(&E, &P, 4u, 1u);
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(npiq_note_push(&E, &n) == 0, "push");
    npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    for (k = 0; k < E.fm_r.nev; k++)
        if (E.fm_r.ev[k].type == NPIQ_VEV_ON && E.fm_r.ev[k].note == 72u) {
            seen = 1;
            T_CHECK(E.fm_r.ev[k].cents == 0, "live cents %d", E.fm_r.ev[k].cents);
        }
    T_CHECK(seen, "the live note");
}

/* AC-2: on a mono-legato patch a bounce under its hit's gate is a legato note: it glides */
static void test_mono_bounce_glides(void)
{
    npiq_rico r = { 100u, 80u, 3u, 0u, 200, NPIQ_RICO_NORMAL, 0 };
    uint32_t c, k, glided = 0, bounces = 0;
    solo(&P, 60u, 0u);
    P.trk[1].step[0].flags = NPIQ_STEP_RICOCHET;
    (void)npiq_pattern_rico_set(&P, 1, 0, &r);
    start(&E, &P, NPIQ_FM_P_LEAD, 0u);   /* mono-legato, 300 ms glide */
    T_CHECK(npiq_fm_factory[NPIQ_FM_P_LEAD].mode == NPIQ_FM_MONO, "LEAD is mono");
    for (c = 0; c < 3000u; c++) {
        npiq_render(&E, buf, 16u, NPIQ_MASTER_UNITY);
        for (k = 0; k < E.fm_r.nev; k++)
            if (E.fm_r.ev[k].type == NPIQ_VEV_ON && E.fm_r.ev[k].cents != 0) {
                bounces++;
                if (E.fm.v[0].pm.g_left > 0u)
                    glided++;
            }
    }
    T_CHECK(bounces >= 3u && glided == bounces, "mono bounces glide: %u of %u", glided, bounces);
}

/* AC-3: the words against the pools' own pitch, at call ends, to 0.1 cent */
static void test_words(void)
{
    uint32_t c, i, k, checked_fm = 0, checked_cl = 0, bad = 0, drift_bad = 0;
    (void)npiq_pattern_pitch_demo(&P);
    start(&E, &P, 4u, 1u);
    for (c = 0; c < 6000u; c++) {
        uint32_t n = 13u + (c * 29u) % 97u;
        npiq_render(&E, buf, n, NPIQ_MASTER_UNITY);
        for (i = 0; i < NPIQ_ENGINE_FM_VOICES; i++) {
            const npiq_fm_voice *v = &E.fm.v[i];
            npiq_pmod cp = v->pm;
            uint32_t w = E.pitch_word[0][i];
            double ref;
            T_CHECK((w & 127u) == v->note && ((w & NPIQ_PW_ON) != 0u) == (v->on != 0u), "FM word note/on");
            if (!v->on)
                continue;
            ref = inc_cents(npiq_pmod_hold(&cp, 1u)) - 100.0 * ((double)v->note - 69.0);
            if (fabs(npiq_pw_dev10(w) * 0.1 - ref) > 0.1)
                bad++;
            if (fabs(E.pitch_drift[0][i] * 0.1 - v->pm.drift_b) > 0.051)
                drift_bad++;
            checked_fm++;
        }
        for (i = 0; i < NPIQ_ENGINE_CLOUD_VOICES; i++) {
            const npiq_cloud_voice *v = &E.cloud.v[i];
            uint32_t w = E.pitch_word[1][i];
            double ref = 0.0, d = 0.0;
            T_CHECK((w & 127u) == v->note && ((w & NPIQ_PW_ON) != 0u) == (v->on != 0u), "CLOUD word note/on");
            /* the oscillators' steps are taken at a tick's first sample (or a note's): compare inside a tick */
            if (!v->on || v->pm.j == 0u || v->fresh)
                continue;
            for (k = 0; k < v->n; k++) {
                ref += inc_cents(v->o[k].c) - v->o[k].sc;
                d += v->o[k].d;
            }
            ref = ref / v->n - 100.0 * ((double)v->note - 69.0);
            if (fabs(npiq_pw_dev10(w) * 0.1 - ref) > 0.1)
                bad++;
            if (fabs(E.pitch_drift[1][i] * 0.1 - d / v->n) > 0.051)
                drift_bad++;
            checked_cl++;
        }
    }
    T_CHECK(checked_fm > 1000u && checked_cl > 1000u, "checked FM %u, CLOUD %u", checked_fm, checked_cl);
    T_CHECK(bad == 0u, "%u words off by more than 0.1 cent", bad);
    T_CHECK(drift_bad == 0u, "%u DRIFT words off", drift_bad);
}

/* the block's clamp is on the pattern's side */
static void test_clamp(void)
{
    npiq_track_pitch b = { 7u, 99u, 40u, 200u, 250u, 255u, 99, 9u, 0u, 60000u, 1u, 9999u };
    npiq_pattern_init(&P);
    T_CHECK(npiq_pattern_pitch_set(&P, 1, &b) == 11, "eleven fields clamped (cents, plan 07-01)");
    T_CHECK(npiq_pattern_pitch_set(&P, 4, &b) == -1, "bad TRACK");
    b = P.trk[1].slot.pitch;
    T_CHECK(b.own == 1u && b.table == 15u && b.ref == 11u && b.drift_depth == 100u && b.vib_depth == 100u &&
            b.spread == 100u && b.cents == 50 && b.pad == 0u && b.drift_rate == NPIQ_PMOD_DRIFT_RATE_MIN && b.glide_ms == 10000u &&
            b.vib_rate == NPIQ_PMOD_VIB_RATE_MIN && b.vib_delay_ms == 5000u, "clamped values");
    T_CHECK(sizeof(npiq_pattern) == 2792u, "sizeof(npiq_pattern) %u (2544 + 4 x 16 PITCH + 76 + 52 sound + 4 x 8 SIGNAL + 8 master + 8 FX + 8 PUMP, plan 05-04)",
            (unsigned)sizeof(npiq_pattern));
}

int main(void)
{
    T_RUN(test_own0_and_inert_blocks);
    T_RUN(test_own1_pitch);
    T_RUN(test_apply_counter);
    T_RUN(test_next_note_vs_at_once);
    T_RUN(test_rise);
    T_RUN(test_live_rise0);
    T_RUN(test_mono_bounce_glides);
    T_RUN(test_words);
    T_RUN(test_clamp);
    T_RUN(test_cents);
    return T_EXIT();
}
