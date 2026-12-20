/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the sound per TRACK (plan 04-08 AC-1, AC-2): own 0 is the factory patch bit for bit whatever the block
 * holds; own 1 with a byte copy of the factory patch is the same sound; own 1 edited makes the pool prepare that
 * patch and point at the engine's copy; only the edited TRACK changes; an unchanged block applies nothing; a sound and
 * a PITCH change in one call make one apply with the block over the new patch; own 1 wins over a factory request,
 * which plays once own goes back to 0; an FM play-mode change stops the voices; an edit acts at each voice's next
 * note on both engines; the pattern side clamps; random bytes in a block are safe. The sound_beat golden, its block
 * independence and the factory copies against fm_beat / cloud_beat are in the Makefile. Host only. */
#include <stdint.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/seq/demo.h"

#define SEED 0x6B697431u

static npiq_engine E, F;
static npiq_pattern P;
static int32_t buf[2u * 4096u], buf2[2u * 4096u];

static void start(npiq_engine *e, const npiq_pattern *p, uint32_t fm_patch, uint32_t cl_patch)
{
    npiq_init_instrument(e, SEED, NPIQ_DEMO_BEAT_BPM100, p);
    npiq_fm_patch_select(e, fm_patch);
    npiq_cloud_patch_select(e, cl_patch);
    npiq_transport(e, 1u);
}

static npiq_fm_sound fm_copy(uint32_t factory)
{
    npiq_fm_sound s;
    memset(&s, 0, sizeof s);
    s.own = 1u;
    s.factory = (uint8_t)factory;
    s.patch = npiq_fm_factory[factory];
    return s;
}

static npiq_cloud_sound cloud_copy(uint32_t factory)
{
    npiq_cloud_sound s;
    memset(&s, 0, sizeof s);
    s.own = 1u;
    s.factory = (uint8_t)factory;
    s.patch = npiq_cloud_factory[factory];
    return s;
}

/* write the sound blocks through the UI's path (edit, publish); the render takes them at its next call */
static void edit_sound(npiq_engine *e, const npiq_fm_sound *fm, const npiq_cloud_sound *cl)
{
    npiq_pattern *p;
    (void)npiq_edit_sync(e);
    p = npiq_edit_begin(e);
    T_CHECK(p != NULL, "editable");
    if (!p)
        return;
    if (fm)
        (void)npiq_pattern_fm_sound_set(p, fm);
    if (cl)
        (void)npiq_pattern_cloud_sound_set(p, cl);
    T_CHECK(npiq_edit_publish(e) == 0, "publish");
}

static int same_calls(npiq_engine *a, npiq_engine *b, uint32_t calls, uint32_t n)
{
    uint32_t c, same = 1;
    for (c = 0; c < calls; c++) {
        npiq_render(a, buf, n, NPIQ_MASTER_UNITY);
        npiq_render(b, buf2, n, NPIQ_MASTER_UNITY);
        if (memcmp(buf, buf2, sizeof(int32_t) * 2u * n) != 0)
            same = 0;
    }
    return (int)same;
}

/* own 0: the factory patch, whatever the rest of the block holds (factory byte and patch alike) */
static void test_own0_bit_for_bit(void)
{
    npiq_fm_sound fm = fm_copy(NPIQ_FM_P_BELL);
    npiq_cloud_sound cl = cloud_copy(NPIQ_CLOUD_P_DARK);
    fm.own = 0u;
    cl.own = 0u;
    fm.patch.alg = 3u;
    cl.patch.cutoff = 20u;
    (void)npiq_pattern_demo_beat(&P);
    start(&E, &P, NPIQ_FM_P_KEYS, NPIQ_CLOUD_P_WARM);
    (void)npiq_pattern_fm_sound_set(&P, &fm);
    (void)npiq_pattern_cloud_sound_set(&P, &cl);
    start(&F, &P, NPIQ_FM_P_KEYS, NPIQ_CLOUD_P_WARM);
    T_CHECK(same_calls(&E, &F, 2000u, 77u), "own 0 with any patch in the block: the same samples as the zeroed blocks");
    T_CHECK(F.sound_applies == 2u, "the two blocks differ from zero: taken once each (%u)", F.sound_applies);
    T_CHECK(E.sound_applies == 0u, "zero blocks: nothing taken (%u)", E.sound_applies);
    T_CHECK(F.fm_cur == &npiq_fm_factory[NPIQ_FM_P_KEYS] && F.cloud_cur == &npiq_cloud_factory[NPIQ_CLOUD_P_WARM],
            "own 0: the pools play the factory patches asked for");
}

/* own 1 with a byte copy of the factory patch (and no factory request): the same samples */
static void test_own1_copy_is_factory(void)
{
    npiq_fm_sound fm = fm_copy(NPIQ_FM_P_KEYS);
    npiq_cloud_sound cl = cloud_copy(NPIQ_CLOUD_P_WARM);
    (void)npiq_pattern_demo_beat(&P);
    start(&E, &P, NPIQ_FM_P_KEYS, NPIQ_CLOUD_P_WARM);
    (void)npiq_pattern_fm_sound_set(&P, &fm);
    (void)npiq_pattern_cloud_sound_set(&P, &cl);
    start(&F, &P, NPIQ_FM_P_OFF, NPIQ_CLOUD_P_OFF);
    T_CHECK(same_calls(&E, &F, 3000u, 128u), "own 1 with the factory copies: bit for bit the factory sound");
    T_CHECK(F.fm.patch == &F.fm_sound_in.patch && F.cloud.patch == &F.cloud_sound_in.patch,
            "the pools point at the engine's copies, never at a pattern");
}

/* own 1 edited: the pool prepares exactly that patch; only the edited TRACK changes; nothing more while unchanged */
static void test_own1_edited_and_counter(void)
{
    npiq_fm_sound fm = fm_copy(NPIQ_FM_P_KEYS);
    npiq_fm_prep want;
    npiq_cloud_prep cwant;
    const npiq_cloud_patch *cl_before;
    uint32_t c, applies;
    fm.patch.alg = 6u;
    fm.patch.fb = 5u;
    fm.patch.op[2].coarse = 7u;
    (void)npiq_pattern_demo_beat(&P);
    start(&E, &P, NPIQ_FM_P_KEYS, NPIQ_CLOUD_P_WARM);
    for (c = 0; c < 50u; c++)
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    cl_before = E.cloud.patch;
    memcpy(&cwant, &E.cloud.prep, sizeof cwant);
    applies = E.sound_applies;
    edit_sound(&E, &fm, NULL);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    memset(&want, 0, sizeof want);
    npiq_fm_prepare(&want, &E.fm_sound_in.patch);
    T_CHECK(E.fm.patch == &E.fm_sound_in.patch && E.fm_cur == &E.fm_sound_in.patch, "FM: the pool plays the copy");
    T_CHECK(memcmp(&want, &E.fm.prep, sizeof want) == 0, "FM: the pool's preparation = npiq_fm_prepare(that patch)");
    T_CHECK(E.fm_sound_in.patch.alg == 6u && E.fm_sound_in.patch.op[2].coarse == 7u, "the copy holds the edit");
    T_CHECK(E.sound_applies == applies + 1u, "one block taken (%u)", E.sound_applies - applies);
    T_CHECK(E.cloud.patch == cl_before && memcmp(&cwant, &E.cloud.prep, sizeof cwant) == 0,
            "the CLOUD is untouched by an FM edit");
    applies = E.sound_applies;
    for (c = 0; c < 10000u; c++)
        npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
    T_CHECK(E.sound_applies == applies, "10 000 calls with the block unchanged: nothing taken (%u)",
            E.sound_applies - applies);
}

/* a sound and a PITCH change in the same call: one set_patch, the PITCH block over the new patch */
static void test_sound_and_pitch_in_one_call(void)
{
    npiq_fm_sound fm = fm_copy(NPIQ_FM_P_KEYS);
    npiq_track_pitch tp = { 1u, NPIQ_TUNING_JUST, 2u, 0u, 0u, 0u, { 0u, 0u }, 5u, 0u, 10u, 0u };
    npiq_pattern *p;
    uint32_t pa;
    fm.patch.table = 0u;
    fm.patch.alg = 2u;
    (void)npiq_pattern_demo_beat(&P);
    start(&E, &P, NPIQ_FM_P_KEYS, NPIQ_CLOUD_P_WARM);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    pa = E.pitch_applies;
    (void)npiq_edit_sync(&E);
    p = npiq_edit_begin(&E);
    T_CHECK(p != NULL, "editable");
    if (!p)
        return;
    (void)npiq_pattern_fm_sound_set(p, &fm);
    (void)npiq_pattern_pitch_set(p, NPIQ_TRACK_FM, &tp);
    T_CHECK(npiq_edit_publish(&E) == 0, "publish");
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    T_CHECK(E.pitch_applies == pa + 1u && E.fm.patch == &E.fm_sound_in.patch, "both taken in the same call");
    T_CHECK(E.fm.table == NPIQ_TUNING_JUST && E.fm.ref == 2u, "the PITCH block is in force over the new patch");
}

/* own 1 wins over a factory request in the same call; the request plays once own goes back to 0 */
static void test_precedence(void)
{
    npiq_fm_sound fm = fm_copy(NPIQ_FM_P_KEYS);
    npiq_cloud_sound cl = cloud_copy(NPIQ_CLOUD_P_WARM);
    fm.patch.alg = 4u;
    cl.patch.cutoff = 60u;
    (void)npiq_pattern_demo_beat(&P);
    start(&E, &P, NPIQ_FM_P_KEYS, NPIQ_CLOUD_P_WARM);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    edit_sound(&E, &fm, &cl);
    npiq_fm_patch_select(&E, NPIQ_FM_P_BELL);
    npiq_cloud_patch_select(&E, NPIQ_CLOUD_P_GLASS);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    T_CHECK(E.fm_cur == &E.fm_sound_in.patch && E.cloud_cur == &E.cloud_sound_in.patch,
            "own 1 and a factory request in one call: the pattern's patches play");
    T_CHECK(E.fm_patch == NPIQ_FM_P_BELL && E.cloud_patch == NPIQ_CLOUD_P_GLASS, "the requests are remembered");
    fm.own = 0u;
    cl.own = 0u;
    edit_sound(&E, &fm, &cl);
    npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
    T_CHECK(E.fm_cur == &npiq_fm_factory[NPIQ_FM_P_BELL] && E.fm.patch == &npiq_fm_factory[NPIQ_FM_P_BELL],
            "own 0: the FM factory patch asked for plays");
    T_CHECK(E.cloud_cur == &npiq_cloud_factory[NPIQ_CLOUD_P_GLASS], "own 0: the CLOUD factory patch asked for plays");
}

/* an FM play-mode change from the pattern stops the voices, as a factory change does */
static void test_fm_mode_change(void)
{
    npiq_fm_sound fm = fm_copy(NPIQ_FM_P_KEYS);
    uint32_t c, i, on = 0;
    fm.patch.mode = NPIQ_FM_MONO;
    (void)npiq_pattern_demo_beat(&P);
    start(&E, &P, NPIQ_FM_P_KEYS, NPIQ_CLOUD_P_OFF);
    for (c = 0; c < 4000u && !on; c++) {
        npiq_render(&E, buf, 32u, NPIQ_MASTER_UNITY);
        for (i = 0; i < NPIQ_ENGINE_FM_VOICES; i++)
            on |= E.fm.v[i].on;
    }
    T_CHECK(on, "an FM voice sounds");
    edit_sound(&E, &fm, NULL);
    npiq_render(&E, buf, 1u, NPIQ_MASTER_UNITY);
    on = 0;
    for (i = 0; i < NPIQ_ENGINE_FM_VOICES; i++)
        on |= E.fm.v[i].on;
    T_CHECK(!on && E.fm.mode == NPIQ_FM_MONO, "poly -> mono from the pattern: every voice stopped (faded), mode mono");
    /* a held key's ownership goes with its voice (route_forget), as on a factory mode change */
    {
        npiq_note n;
        n.track = NPIQ_TRACK_FM;
        n.inst = 0;
        n.note = 72;
        n.vel = 100;
        n.id = 72u | (100u << 8);
        T_CHECK(npiq_note_push(&E, &n) == 0, "key pushed");
        npiq_render(&E, buf, 32u, NPIQ_MASTER_UNITY);
        T_CHECK(E.fm_r.live_own[2] != 0u, "the key owns its note (72: word 2)");
        fm.patch.mode = NPIQ_FM_POLY;
        edit_sound(&E, &fm, NULL);
        npiq_render(&E, buf, 32u, NPIQ_MASTER_UNITY);
        T_CHECK(E.fm_r.live_own[2] == 0u && E.fm.mode == NPIQ_FM_POLY, "mono -> poly: owners forgotten");
    }
}

/* a solo pattern: the FM and CLOUD play one long note on step 0 of 16 */
static void solo(npiq_pattern *p)
{
    uint32_t t, k;
    npiq_pattern_init(p);
    for (t = 0; t < NPIQ_TRACKS; t++)
        for (k = 0; k < NPIQ_STEPS_MAX; k++)
            p->trk[t].step[k].on = 0;
    p->trk[1].step[0].on = 1;
    p->trk[1].step[0].note = 60;
    p->trk[2].step[0].on = 1;
    p->trk[2].step[0].note = 55;
}

/* an edit acts at each voice's next note: a sounding note keeps its sound, the next one has the edit */
static void test_next_note(void)
{
    npiq_fm_sound fm = fm_copy(NPIQ_FM_P_KEYS);
    npiq_cloud_sound cl = cloud_copy(NPIQ_CLOUD_P_WARM);
    uint32_t c, ev, same = 1, differ = 0;
    solo(&P);
    (void)npiq_pattern_fm_sound_set(&P, &fm);
    (void)npiq_pattern_cloud_sound_set(&P, &cl);
    start(&E, &P, NPIQ_FM_P_OFF, NPIQ_CLOUD_P_OFF);
    start(&F, &P, NPIQ_FM_P_OFF, NPIQ_CLOUD_P_OFF);
    for (c = 0; c < 40u; c++) {                   /* both notes started (16 steps at 1/16 last ~1.9 s) */
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 256u, NPIQ_MASTER_UNITY);
    }
    T_CHECK(E.events >= 2u, "the notes started (%u events)", E.events);
    fm.patch.alg = 7u;
    fm.patch.op[0].level = 40u;
    cl.patch.cutoff = 100u;
    cl.patch.wave = NPIQ_CLOUD_PULSE;
    edit_sound(&F, &fm, &cl);
    ev = E.events;
    for (c = 0; c < 2000u; c++) {
        npiq_render(&E, buf, 64u, NPIQ_MASTER_UNITY);
        npiq_render(&F, buf2, 64u, NPIQ_MASTER_UNITY);
        if (memcmp(buf, buf2, sizeof(int32_t) * 2u * 64u) != 0) {
            if (E.events == ev)
                same = 0;
            else
                differ = 1;
        }
    }
    T_CHECK(F.sound_applies == E.sound_applies + 2u, "the edit was taken (both TRACKS)");
    T_CHECK(same, "until the next note the edited engine sounds the same (sounding notes keep their sound)");
    T_CHECK(differ, "from the next note the edit is heard");
}

/* the pattern side clamps */
static void test_clamp(void)
{
    npiq_fm_sound fm = fm_copy(NPIQ_FM_P_KEYS);
    npiq_cloud_sound cl = cloud_copy(NPIQ_CLOUD_P_WARM);
    npiq_pattern_init(&P);
    fm.own = 9u;
    fm.factory = 200u;
    fm.patch.alg = 200u;
    fm.patch.op[1].attack = 60000u;
    cl.own = 3u;
    cl.factory = 77u;
    cl.patch.osc = 0u;
    cl.patch.width = 99u;
    T_CHECK(npiq_pattern_fm_sound_set(&P, &fm) == 4, "four FM fields clamped");
    T_CHECK(P.fm_sound.own == 1u && P.fm_sound.factory == NPIQ_FM_FACTORY - 1u && P.fm_sound.patch.alg == 7u &&
            P.fm_sound.patch.op[1].attack == NPIQ_FM_TIME_MAX, "FM values held at their ranges");
    T_CHECK(npiq_pattern_cloud_sound_set(&P, &cl) == 4, "four CLOUD fields clamped");
    T_CHECK(P.cloud_sound.own == 1u && P.cloud_sound.factory == NPIQ_CLOUD_FACTORY - 1u &&
            P.cloud_sound.patch.osc == 1u && P.cloud_sound.patch.width == NPIQ_CLOUD_WIDTH_MAX,
            "CLOUD values held at their ranges");
    T_CHECK(sizeof(npiq_fm_sound) == 76u && sizeof(npiq_cloud_sound) == 52u, "block sizes");
}

static int finite_f(const float *f, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (!(f[i] == f[i]) || f[i] > 1e30f || f[i] < -1e30f)
            return 0;
    return 1;
}

/* random bytes written straight into the live pattern's blocks (a pattern loaded from storage may be unclamped):
 * no NaN or Inf in the pools, no out-of-range read (make sanitize) */
static void test_random_blocks(void)
{
    uint32_t c, i, x = 0x2545F491u, ok = 1, applied;
    uint8_t *fb, *cb;
    (void)npiq_pattern_demo_beat(&P);
    start(&E, &P, NPIQ_FM_P_KEYS, NPIQ_CLOUD_P_WARM);
    for (c = 0; c < 10000u; c++) {
        npiq_pattern *live = &E.pat[E.live & 1u];
        fb = (uint8_t *)&live->fm_sound;
        cb = (uint8_t *)&live->cloud_sound;
        for (i = 0; i < sizeof(npiq_fm_sound); i++) {
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            fb[i] = (uint8_t)x;
        }
        for (i = 0; i < sizeof(npiq_cloud_sound); i++) {
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            cb[i] = (uint8_t)x;
        }
        npiq_render(&E, buf, 16u + (x & 63u), NPIQ_MASTER_UNITY);
        if (!finite_f((const float *)&E.fm.prep, (uint32_t)(sizeof E.fm.prep / sizeof(float))) ||
            !finite_f(&E.cloud.prep.amp, 1u) || !finite_f(&E.cloud.prep.k, 1u))
            ok = 0;
        for (i = 0; i < NPIQ_ENGINE_FM_VOICES; i++)
            if (!finite_f(&E.fm.v[i].last, 1u))
                ok = 0;
    }
    applied = E.sound_applies;
    T_CHECK(ok, "10 000 random blocks: every prepared value and voice output finite");
    T_CHECK(applied >= 9990u, "random blocks are taken (%u)", applied);
}

int main(void)
{
    T_RUN(test_own0_bit_for_bit);
    T_RUN(test_own1_copy_is_factory);
    T_RUN(test_own1_edited_and_counter);
    T_RUN(test_sound_and_pitch_in_one_call);
    T_RUN(test_precedence);
    T_RUN(test_fm_mode_change);
    T_RUN(test_next_note);
    T_RUN(test_clamp);
    T_RUN(test_random_blocks);
    return T_EXIT();
}
