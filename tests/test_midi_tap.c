/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the MIDI tap (plan 07-03 AC-1, docs/CORE.md "MIDI tap"): the sound bit for bit the same with a tap as
 * without; the entries, as absolute frames, the same under every block split; each KIT hit, FM / CLOUD note on and
 * clock pulse at the frame the render played it (checked one frame a call against the render's own counters, not
 * the tap); in frame order; every sequenced note on of a pool gets its off; the MIDI-in mark; the room rule (offs
 * keep their room, ons are refused first, nothing written past cap). Host only. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/seq/demo.h"
#include "../core/tape/tape.h"

#define SEED 0x6D696469u
#define FRAMES 240000u                   /* 5.4 s: several bars of each demo */
#define MAXE 40000u

static npiq_engine E;
static npiq_pattern P;
static npiq_scene SA, SB;
static npiq_tape T;
static int16_t LINE[NPIQ_TAPE_LEN];
static int16_t fe[NPIQ_ECHO_LEN], fr_[NPIQ_REV_LEN];
static int32_t outa[2u * FRAMES], outb[2u * FRAMES];

typedef struct { uint32_t at; npiq_midi_ent x; } rec;
static rec RA[MAXE], RB[MAXE];
static uint32_t na, nb;
static npiq_midi_ent ENT[512];
static npiq_midi_tap TAP;

static uint32_t rng_s = 4242u;
static uint32_t rnd(void)
{
    rng_s = rng_s * 1664525u + 1013904223u;
    return rng_s >> 8;
}

enum { D_SCENE, D_PITCH, D_TAPE, D_N };

static void start(int demo)
{
    uint32_t bpm;
    if (demo == D_SCENE)
        bpm = npiq_pattern_scene_demo(&P, &SA, &SB);
    else if (demo == D_PITCH) {
        npiq_rico r = { 30u, 60u, 6u, 15u, 70, NPIQ_RICO_NORMAL, 0 };
        bpm = npiq_pattern_pitch_demo(&P);   /* RICOCHET rise on the FM: 70 cents a bounce (rounding matters) */
        (void)npiq_pattern_rico_set(&P, 1, 0, &r);
    }
    else {
        bpm = npiq_pattern_demo_beat(&P);
        npiq_pattern_tape_slices(&P);
    }
    npiq_init_instrument(&E, SEED, bpm, &P);
    npiq_fm_patch_select(&E, 4u);
    npiq_cloud_patch_select(&E, 1u);
    (void)npiq_engine_fx_attach(&E, fe, NPIQ_ECHO_LEN, fr_, NPIQ_REV_LEN);
    if (demo == D_TAPE)
        (void)npiq_engine_tape_attach(&E, &T, LINE, NPIQ_TAPE_LEN);
    npiq_transport(&E, 1u);
}

/* live notes pushed at call starts that are multiples of 4096 frames (the same frames under the splits that divide
 * 4096); id bit 31 on every other one */
static void live_at(uint32_t done)
{
    npiq_note n;
    uint32_t k = done / 4096u;
    if (done % 4096u || k == 0u)
        return;
    n.track = (uint8_t)(k % 3u);         /* KIT, FM, CLOUD */
    n.inst = (uint8_t)(k % 8u);
    n.note = (uint8_t)(48u + k % 24u);
    n.vel = (uint8_t)((k & 3u) == 3u && n.track ? 0u : 90u);   /* a key-up now and then (TRACKS 1, 2) */
    n.id = k | ((k & 1u) ? NPIQ_MIDI_ID_EXT : 0u);
    (void)npiq_note_push(&E, &n);
}

/* block 0: random 1..1000. tap: 0 none. live: push live notes. Returns the entries as absolute frames into r */
static uint32_t render(int demo, int32_t *out, uint32_t frames, uint32_t block, int tap, int live, rec *r)
{
    uint32_t done = 0, n_rec = 0, i;
    start(demo);
    if (tap) {
        TAP.e = ENT;
        TAP.cap = 512u;
        TAP.keep = 16u;
        npiq_engine_midi_tap(&E, &TAP);
    }
    while (done < frames) {
        uint32_t n = block ? block : 1u + rnd() % 1000u;
        if (n > frames - done)
            n = frames - done;
        if (live)
            live_at(done);
        if (tap) {
            TAP.n = 0;
            TAP.pos = 0;
        }
        npiq_render(&E, out + 2u * done, n, NPIQ_MASTER_UNITY);
        if (tap) {
            T_CHECK(TAP.pos == n, "pos = the call's frames (%u, %u)", (unsigned)TAP.pos, (unsigned)n);
            for (i = 0; i < TAP.n && n_rec < MAXE; i++) {
                if (i)
                    T_CHECK(ENT[i].frame >= ENT[i - 1u].frame, "frame order in a call");
                T_CHECK(ENT[i].frame < n, "inside the call");
                r[n_rec].at = done + ENT[i].frame;
                r[n_rec++].x = ENT[i];
            }
        }
        done += n;
    }
    return n_rec;
}

static int same(const rec *a, const rec *b, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (a[i].at != b[i].at || a[i].x.kind != b[i].x.kind || a[i].x.note != b[i].x.note ||
            a[i].x.vel != b[i].x.vel || a[i].x.semis != b[i].x.semis)
            return 0;
    return 1;
}

/* AC-1: no sample changes; the entries the same under every split */
static void test_identity(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 256u, 512u, 4096u, 0u };
    int d;
    uint32_t bi;
    for (d = 0; d < D_N; d++) {
        render(d, outa, FRAMES, 256u, 0, 0, RA);
        na = render(d, outb, FRAMES, 256u, 1, 0, RA);
        T_CHECK(memcmp(outa, outb, sizeof outa) == 0, "demo %d: the tap changes no sample", d);
        T_CHECK(na > 200u && na < MAXE, "demo %d: %u entries", d, (unsigned)na);
        T_CHECK(TAP.lost_on == 0u && TAP.lost_off == 0u, "demo %d: nothing lost", d);
        {
            uint32_t per[4] = { 0, 0, 0, 0 }, semis = 0, i;
            for (i = 0; i < na; i++)
                if (!(RA[i].x.kind & NPIQ_MIDI_PULSE) && (RA[i].x.kind & NPIQ_MIDI_ON)) {
                    per[RA[i].x.kind & NPIQ_MIDI_TRACK]++;
                    semis += RA[i].x.semis != 0;
                }
            printf("  demo %d: ons KIT %u FM %u CLOUD %u TAPE %u, %u with a rise\n", d, (unsigned)per[0],
                   (unsigned)per[1], (unsigned)per[2], (unsigned)per[3], (unsigned)semis);
            T_CHECK(per[0] > 50u && per[1] + per[2] > 20u && (d != D_TAPE || per[3] > 10u) &&
                    (d != D_PITCH || semis > 0u), "demo %d: every TRACK it plays is tapped", d);
        }
        for (bi = 0; bi < sizeof blocks / sizeof blocks[0]; bi++) {
            nb = render(d, outb, FRAMES, blocks[bi], 1, 0, RB);
            T_CHECK(memcmp(outa, outb, sizeof outa) == 0, "demo %d block %u: no sample changes", d, blocks[bi]);
            T_CHECK(nb == na && same(RA, RB, na), "demo %d block %u: the same entries (%u, %u)", d, blocks[bi],
                    (unsigned)na, (unsigned)nb);
        }
    }
}

/* live notes too, under the splits that keep their push frames */
static void test_identity_live(void)
{
    static const uint32_t blocks[] = { 1u, 64u, 512u, 4096u };
    uint32_t bi, i, ext = 0, plain = 0;
    render(D_SCENE, outa, FRAMES, 256u, 0, 1, RA);
    na = render(D_SCENE, outb, FRAMES, 256u, 1, 1, RA);
    T_CHECK(memcmp(outa, outb, sizeof outa) == 0, "live: the tap changes no sample");
    for (bi = 0; bi < 4u; bi++) {
        nb = render(D_SCENE, outb, FRAMES, blocks[bi], 1, 1, RB);
        T_CHECK(nb == na && same(RA, RB, na), "live, block %u: the same entries", blocks[bi]);
    }
    for (i = 0; i < na; i++)
        if (RA[i].at % 4096u == 0u && !(RA[i].x.kind & NPIQ_MIDI_PULSE) && (RA[i].x.kind & NPIQ_MIDI_ON) &&
            RA[i].x.vel == 90u) {
            if (RA[i].x.kind & NPIQ_MIDI_EXT)
                ext++;
            else
                plain++;
        }
    T_CHECK(ext > 10u && plain > 10u, "live notes tapped, the MIDI-in mark kept: %u marked, %u not", (unsigned)ext,
            (unsigned)plain);
    for (i = 0; i < na; i++)             /* a mark only on a live note (at a push frame) */
        if (RA[i].x.kind & NPIQ_MIDI_EXT)
            T_CHECK(RA[i].at % 4096u == 0u, "marked entry at %u is a live note", (unsigned)RA[i].at);
}

/* AC-1 against the render's own counters, one frame a call (no tap read here): each frame's KIT hits per
 * instrument, FM / CLOUD note ons and clock pulses */
static void test_reference(void)
{
    int d;
    for (d = 0; d < D_N; d++) {
        uint32_t f, i, bad = 0, ons = 0, pulses = 0;
        start(d);
        TAP.e = ENT;
        TAP.cap = 512u;
        TAP.keep = 16u;
        npiq_engine_midi_tap(&E, &TAP);
        for (f = 0; f < FRAMES / 2u; f++) {
            uint32_t h[NPIQ_KIT_INSTR], fm = E.fm_r.notes, cl = E.cloud_r.notes, tick = E.seq.clock.tick, k;
            uint32_t kit_e[NPIQ_KIT_INSTR], fm_e = 0, cl_e = 0, pu_e = 0, pu_r, j = 0;
            int32_t tc = E.seq.pat->trk[NPIQ_TRACK_FM].slot.pitch.cents;
            for (k = 0; k < NPIQ_KIT_INSTR; k++) {
                h[k] = E.inst_hits[k];
                kit_e[k] = 0;
            }
            TAP.n = 0;
            TAP.pos = 0;
            npiq_render(&E, outa, 1u, NPIQ_MASTER_UNITY);
            for (i = 0; i < TAP.n; i++) {
                const npiq_midi_ent *x = &ENT[i];
                if (x->frame != 0u)
                    bad++;
                if (x->kind & NPIQ_MIDI_PULSE)
                    pu_e++;
                else if (!(x->kind & NPIQ_MIDI_ON))
                    continue;
                else if ((x->kind & NPIQ_MIDI_TRACK) == NPIQ_TRACK_KIT)
                    kit_e[x->note & 7u]++;
                else if ((x->kind & NPIQ_MIDI_TRACK) == NPIQ_TRACK_FM) {
                    int32_t c, want;
                    fm_e++;
                    while (j < E.fm_r.nev && E.fm_r.ev[j].type != NPIQ_VEV_ON)
                        j++;
                    tc = tc < -NPIQ_PITCH_CENTS_MAX ? -NPIQ_PITCH_CENTS_MAX : (tc > NPIQ_PITCH_CENTS_MAX ? NPIQ_PITCH_CENTS_MAX : tc);
                    c = j < E.fm_r.nev ? E.fm_r.ev[j++].cents - tc : 0;
                    want = c >= 0 ? (c + 50) / 100 : -((50 - c) / 100);   /* half away from zero */
                    if (x->semis != want)
                        bad++;
                }
                else if ((x->kind & NPIQ_MIDI_TRACK) == NPIQ_TRACK_CLOUD)
                    cl_e++;
            }
            for (k = 0; k < NPIQ_KIT_INSTR; k++)
                if (E.inst_hits[k] - h[k] != kit_e[k])
                    bad++;
            if (E.fm_r.notes - fm != fm_e || E.cloud_r.notes - cl != cl_e)
                bad++;
            /* pulses: the ticks fallen in this frame that are multiples of 16 */
            pu_r = 0;
            for (k = tick; k != E.seq.clock.tick; k++)
                pu_r += (k % NPIQ_MIDI_TICKS_PER_PULSE) == 0u;
            if (pu_r != pu_e)
                bad++;
            ons += fm_e + cl_e;
            for (k = 0; k < NPIQ_KIT_INSTR; k++)
                ons += kit_e[k];
            pulses += pu_e;
        }
        T_CHECK(bad == 0u && ons > 50u && pulses > 100u,
                "demo %d: every entry at the frame the render played it (%u differ; %u ons, %u pulses)", d,
                (unsigned)bad, (unsigned)ons, (unsigned)pulses);
    }
}

/* every sequenced note on of a pool gets its off (balanced per note after STOP), the first pulse is the start,
 * 24 pulses a beat */
static void test_balance(void)
{
    static int32_t bal[4][128];
    uint32_t i, f, starts = 0, pulses = 0, first_pulse = 0xFFFFFFFFu, last_pulse = 0;
    int d, t, n, bad;
    for (d = 0; d < D_N; d++) {
        bad = 0;
        memset(bal, 0, sizeof bal);
        na = render(d, outa, FRAMES, 256u, 1, 0, RA);
        npiq_transport(&E, 0u);
        for (f = 0; f < 40u; f++) {      /* the stop's offs */
            TAP.n = 0;
            TAP.pos = 0;
            npiq_render(&E, outb, 256u, NPIQ_MASTER_UNITY);
            for (i = 0; i < TAP.n && na < MAXE; i++) {
                RA[na].at = FRAMES + f * 256u + ENT[i].frame;
                RA[na++].x = ENT[i];
            }
        }
        starts = pulses = 0;
        first_pulse = 0xFFFFFFFFu;
        for (i = 0; i < na; i++) {
            const npiq_midi_ent *x = &RA[i].x;
            uint32_t tr = x->kind & NPIQ_MIDI_TRACK;
            if (x->kind & NPIQ_MIDI_PULSE) {
                starts += (x->kind & NPIQ_MIDI_START) != 0u;
                if (first_pulse == 0xFFFFFFFFu)
                    first_pulse = i;
                pulses++;
                last_pulse = RA[i].at;
                continue;
            }
            if (tr == NPIQ_TRACK_FM || tr == NPIQ_TRACK_CLOUD)   /* a note's state: a retrigger is one on */
                bal[tr][x->note] = (x->kind & NPIQ_MIDI_ON) ? 1 : 0;
        }
        for (t = 1; t <= 2; t++)
            for (n = 0; n < 128; n++)
                if (bal[t][n])
                    bad++;
        T_CHECK(bad == 0, "demo %d: every pool note ends off after STOP (%d notes left on)", d, bad);
        T_CHECK(starts == 1u && (RA[first_pulse].x.kind & NPIQ_MIDI_START) && RA[first_pulse].at == 0u,
                "demo %d: one start pulse, the first, at frame 0", d);
        {
            /* 24 a beat: pulses over the played time at the demo's tempo, within one */
            uint32_t bpm100 = E.seq.clock.inc / 17u;
            double beats = (double)FRAMES * (bpm100 / 100.0) / 60.0 / (24000000.0 / 544.0);
            double want = beats * 24.0;
            T_CHECK(pulses + 1.0 >= want && pulses <= want + 1.0 && last_pulse < FRAMES,
                    "demo %d: %u pulses, %.1f expected", d, (unsigned)pulses, want);
        }
    }
}

/* the room rule: ons refused first (keep), offs after, nothing past cap */
static void test_room(void)
{
    static npiq_midi_ent small[6];
    uint32_t f, maxn = 0, offs = 0, lost_on = 0;
    start(D_SCENE);
    TAP.e = small;
    TAP.cap = 6u;
    TAP.keep = 3u;
    npiq_engine_midi_tap(&E, &TAP);
    T_CHECK(TAP.n == 0u && TAP.lost_on == 0u && TAP.lost_off == 0u, "attach zeroes the counts");
    TAP.lost_on = 5u;
    TAP.lost_off = 6u;
    npiq_engine_midi_tap(&E, &TAP);
    T_CHECK(TAP.lost_on == 0u && TAP.lost_off == 0u, "attach zeroes the counts again");
    for (f = 0; f < 400u; f++) {
        uint32_t i, ons = 0;
        TAP.n = 0;
        TAP.pos = 0;
        npiq_render(&E, outa, 4096u, NPIQ_MASTER_UNITY);
        for (i = 0; i < TAP.n; i++) {
            if ((small[i].kind & NPIQ_MIDI_ON) && !(small[i].kind & NPIQ_MIDI_PULSE))
                ons++;
            else
                offs++;
        }
        if (TAP.n > maxn)
            maxn = TAP.n;
        T_CHECK(ons <= 3u, "at most cap - keep note ons a call (%u)", (unsigned)ons);
    }
    lost_on = TAP.lost_on;
    T_CHECK(maxn == 6u && lost_on > 0u && offs > 0u, "full calls: cap kept (%u), ons refused (%u)", (unsigned)maxn,
            (unsigned)lost_on);
    npiq_engine_midi_tap(&E, NULL);
    T_CHECK(E.mtap == NULL, "NULL detaches");
    TAP.n = 3u;
    npiq_render(&E, outa, 4096u, NPIQ_MASTER_UNITY);
    T_CHECK(TAP.n == 3u, "detached: nothing written");
}

/* AC-7: 24 pulses a beat at 40 and 300 BPM and across tempo changes: each call's pulses = the ticks on a multiple of
 * 16 the clock passed in it */
static void test_tempo(void)
{
    static const uint32_t bpm[] = { 4000u, 30000u, 12000u, 30000u, 4000u };
    uint32_t seg, c, bad = 0, pulses = 0;
    start(D_SCENE);
    TAP.e = ENT;
    TAP.cap = 512u;
    TAP.keep = 16u;
    npiq_engine_midi_tap(&E, &TAP);
    for (seg = 0; seg < 5u; seg++) {
        npiq_set_bpm(&E, bpm[seg]);
        for (c = 0; c < 300u; c++) {
            uint32_t tick = E.seq.clock.tick, k, want = 0, got = 0, i;
            TAP.n = 0;
            TAP.pos = 0;
            npiq_render(&E, outa, 256u, NPIQ_MASTER_UNITY);
            for (k = tick; k != E.seq.clock.tick; k++)
                want += (k % NPIQ_MIDI_TICKS_PER_PULSE) == 0u;
            for (i = 0; i < TAP.n; i++)
                got += (ENT[i].kind & NPIQ_MIDI_PULSE) != 0u;
            bad += got != want;
            pulses += got;
        }
    }
    T_CHECK(bad == 0u && pulses > 400u, "40-300 BPM and changes: every pulse (%u calls off, %u pulses)", (unsigned)bad,
            (unsigned)pulses);
}

int main(void)
{
    T_RUN(test_identity);
    T_RUN(test_identity_live);
    T_RUN(test_reference);
    T_RUN(test_balance);
    T_RUN(test_tempo);
    T_RUN(test_room);
    return T_EXIT();
}
