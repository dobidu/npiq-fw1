/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the engine in instrument mode (plan 03-03): AC-1 the pattern plays, AC-2 transport, AC-3 the
 * pattern handover (RT-01), the event bound. Host only. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "t.h"
#include "../core/npiq.h"
#include "../core/budget.h"
#include "../core/mix/out.h"
#include "../core/seq/demo.h"

#define KIT_SEED 0x6B697431u
#define FS 44118u

static npiq_engine E1, E2, E3;
static npiq_pattern D;           /* the demo beat */
static uint32_t demo_bpm;

/* ---- helpers ---- */

static void init_demo(npiq_engine *e)
{
    demo_bpm = npiq_pattern_demo_beat(&D);
    npiq_init_instrument(e, KIT_SEED, demo_bpm, &D);
}

/* frames rendered in calls of `block` (0: random 1..512), written to out (2 x frames) */
static uint32_t rng = 1u;
static void render(npiq_engine *e, int32_t *out, uint32_t frames, uint32_t block)
{
    uint32_t done = 0;
    while (done < frames) {
        uint32_t n = block;
        if (n == 0u) {
            rng = rng * 1664525u + 1013904223u;
            n = 1u + (rng >> 16) % 512u;
        }
        if (n > frames - done)
            n = frames - done;
        npiq_render(e, out + 2u * done, n, NPIQ_MASTER_UNITY);
        done += n;
    }
}

static int all_zero(const int32_t *a, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (a[i] != 0)
            return 0;
    return 1;
}

/* the first index where a and b differ, or n */
static uint32_t first_diff(const int32_t *a, const int32_t *b, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        if (a[i] != b[i])
            return i;
    return n;
}

/* the same thing without the engine: the sequencer and the KIT driven as host/seq_render drives them */
static npiq_seq rs;
static npiq_kit rk;
static npiq_event rev[256];
static float rf[2u * 4096u];
static uint32_t reference_of(const npiq_pattern *p, uint32_t bpm100, int32_t *out, uint32_t frames,
                             uint32_t *events)
{
    uint32_t done = 0, total = 0;
    npiq_seq_init(&rs, p, bpm100);
    npiq_kit_init(&rk, KIT_SEED);
    npiq_kit_use(&rk, p->kit);
    while (done < frames) {
        uint32_t n = frames - done < 4096u ? frames - done : 4096u, ne = npiq_seq_block(&rs, n, rev, 256u), at = 0, k, i;
        for (i = 0; i < 2u * n; i++)
            rf[i] = 0.0f;
        for (k = 0; k <= ne; k++) {
            uint32_t to = k < ne ? rev[k].offset : n;
            npiq_kit_render_add(&rk, &rf[2u * at], to - at);
            at = to;
            if (k < ne && rev[k].track == NPIQ_TRACK_KIT)
                npiq_kit_trigger(&rk, rev[k].inst, rev[k].vel, rev[k].cents);
        }
        for (i = 0; i < 2u * n; i++)
            out[2u * done + i] = npiq_out_sample(rf[i], 1.0f);
        total += ne;
        done += n;
    }
    *events = total;
    return rs.dropped;
}

static uint32_t reference(int32_t *out, uint32_t frames, uint32_t *events)
{
    demo_bpm = npiq_pattern_demo_beat(&D);
    return reference_of(&D, demo_bpm, out, frames, events);
}

/* ---- AC-1 ---- */

static void test_unity(void)
{
    T_CHECK(npiq_out_gain(NPIQ_MASTER_UNITY) == 1.0f, "unity gain is not exactly 1.0f: the equality with "
            "host/seq_render (which uses 1.0f) would not be the same path");
}

static void test_plays_the_pattern(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 256u, 1000u, 4096u, 0u };
    uint32_t frames = 4u * FS, ev_ref = 0, b;
    int32_t *ref = malloc(2u * frames * sizeof *ref), *got = malloc(2u * frames * sizeof *got);
    T_CHECK(ref && got, "malloc");
    if (!ref || !got)
        return;
    T_CHECK(reference(ref, frames, &ev_ref) == 0, "reference dropped events");
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        uint32_t d;
        init_demo(&E1);
        npiq_transport(&E1, 1u);
        render(&E1, got, frames, blocks[b]);
        d = first_diff(ref, got, 2u * frames);
        T_CHECK(d == 2u * frames, "block %u: differs from the sequencer + KIT at frame %u", blocks[b], d / 2u);
        T_CHECK(E1.events == ev_ref, "block %u: %u events, reference %u (TRACKS 1-3 sequenced)", blocks[b],
                (unsigned)E1.events, ev_ref);
        T_CHECK(E1.seq.dropped == 0u, "block %u: dropped %u", blocks[b], (unsigned)E1.seq.dropped);
    }
    T_CHECK(E1.kit_hits < E1.events, "TRACKS 1-3 emitted nothing (%u KIT of %u)", (unsigned)E1.kit_hits,
            (unsigned)E1.events);
    printf("     demo beat: %u events in 4 s (%u on the KIT), equal to the sequencer + KIT in 7 block patterns\n",
           (unsigned)E1.events, (unsigned)E1.kit_hits);
    free(ref);
    free(got);
}

static void test_n_zero(void)
{
    static npiq_engine a, b;
    int32_t buf[64];
    uint32_t i;
    init_demo(&a);
    npiq_transport(&a, 1u);
    for (i = 0; i < 64u; i++)
        buf[i] = 0x5A5A5A;
    render(&a, buf, 10u, 10u);         /* playing, mid-pattern */
    memcpy(&b, &a, sizeof a);
    for (i = 0; i < 64u; i++)
        buf[i] = 0x5A5A5A;
    npiq_render(&a, buf, 0u, NPIQ_MASTER_UNITY);
    for (i = 0; i < 64u && buf[i] == 0x5A5A5A; i++) {}
    T_CHECK(i == 64u, "n = 0 wrote into the buffer");
    T_CHECK(memcmp(&a, &b, sizeof a) == 0, "n = 0 changed the engine");
}

static void test_silence(void)
{
    uint32_t frames = 8u * FS;
    int32_t *buf = malloc(2u * frames * sizeof *buf);
    if (!buf)
        return;
    init_demo(&E1);
    render(&E1, buf, FS, 256u);
    T_CHECK(all_zero(buf, 2u * FS), "stopped and idle: not exact zeros");
    npiq_transport(&E1, 1u);
    render(&E1, buf, 2u * FS, 256u);
    T_CHECK(!all_zero(buf, 2u * 2u * FS), "playing: silent");
    npiq_transport(&E1, 0u);
    render(&E1, buf, frames, 256u);
    T_CHECK(all_zero(buf + 2u * 6u * FS, 2u * 2u * FS), "stopped: the tails do not end in exact zeros");
    free(buf);
}

/* ---- AC-2: transport ---- */

static void test_start(void)
{
    uint32_t frames = 3u * FS;
    int32_t *a = malloc(2u * frames * sizeof *a), *b = malloc(2u * frames * sizeof *b);
    if (!a || !b)
        return;
    init_demo(&E1);
    render(&E1, a, 12345u, 100u);                /* stopped a while */
    T_CHECK(E1.playhead[0] == NPIQ_PLAYHEAD_NONE, "playhead while stopped %u", (unsigned)E1.playhead[0]);
    npiq_transport(&E1, 1u);
    render(&E1, a, frames, 256u);
    init_demo(&E2);
    npiq_transport(&E2, 1u);
    render(&E2, b, frames, 256u);
    T_CHECK(first_diff(a, b, 2u * frames) == 2u * frames, "a start differs from a fresh engine started there");
    T_CHECK(E1.playhead[0] < 16u && E1.playhead[1] < 5u, "playheads %u %u", (unsigned)E1.playhead[0],
            (unsigned)E1.playhead[1]);

    /* two starts of the same pattern sound the same (JITTER seed and loop reset): start, 2 s, stop, ring out, start */
    init_demo(&E1);
    npiq_transport(&E1, 1u);
    render(&E1, a, 2u * FS, 256u);
    npiq_transport(&E1, 0u);
    render(&E1, b, 6u * FS < frames ? 6u * FS : frames, 256u);
    render(&E1, b, 2u * FS, 256u);               /* silent by now */
    npiq_transport(&E1, 1u);
    render(&E1, b, 2u * FS, 256u);
    T_CHECK(first_diff(a, b, 2u * 2u * FS) == 2u * 2u * FS, "a second start differs from the first");

    /* play_req is a level: stop and play again before the next block = nothing happened */
    init_demo(&E1);
    init_demo(&E2);
    npiq_transport(&E1, 1u);
    npiq_transport(&E2, 1u);
    render(&E1, a, FS, 256u);
    render(&E2, b, FS, 256u);
    npiq_transport(&E1, 0u);
    npiq_transport(&E1, 1u);
    render(&E1, a, FS, 256u);
    render(&E2, b, FS, 256u);
    T_CHECK(first_diff(a, b, 2u * FS) == 2u * FS, "two toggles between blocks changed the output");
    free(a);
    free(b);
}

static void test_stop(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 256u, 1000u, 0u };
    uint32_t at = 3u * FS + 77u, tail = 3u * FS, b, ev, i, first_event = 0;
    int32_t *a = malloc(2u * tail * sizeof *a), *c = malloc(2u * tail * sizeof *c);
    int32_t *keep = malloc(2u * tail * sizeof *keep), *pre = malloc(2u * at * sizeof *pre);
    if (!a || !c || !keep || !pre)
        return;
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        init_demo(&E1);
        npiq_transport(&E1, 1u);
        render(&E1, pre, at, blocks[b]);         /* the last call ends exactly at `at` */
        npiq_transport(&E1, 0u);
        ev = E1.events;
        render(&E1, b == 0 ? keep : c, tail, blocks[b]);
        T_CHECK(E1.events == ev, "block %u: %u events after the stop", blocks[b], (unsigned)(E1.events - ev));
        T_CHECK(E1.seq.balls_on == 0u, "block %u: balls left", blocks[b]);
        T_CHECK(E1.playhead[0] == NPIQ_PLAYHEAD_NONE, "block %u: playhead after stop", blocks[b]);
        if (b)
            T_CHECK(first_diff(keep, c, 2u * tail) == 2u * tail, "block %u: a stop at the same sample sounds "
                    "different", blocks[b]);
    }
    /* no cut: up to the next event the playing engine would have emitted, the stopped one sounds the same */
    init_demo(&E2);
    npiq_transport(&E2, 1u);
    render(&E2, pre, at, 256u);
    ev = E2.events;
    for (i = 0; i < tail && first_event == 0u; i++) {
        npiq_render(&E2, a + 2u * i, 1u, NPIQ_MASTER_UNITY);
        if (E2.events != ev)
            first_event = i;
    }
    T_CHECK(first_event > 100u, "no event-free stretch after the stop (%u)", first_event);
    T_CHECK(first_diff(a, keep, 2u * first_event) == 2u * first_event, "the stop cut the sounding voices");
    T_CHECK(!all_zero(keep, 2u * first_event), "nothing rang out after the stop");
    free(a);
    free(c);
    free(keep);
    free(pre);
}

/* ---- AC-3: the handover ---- */

static void test_states(void)
{
    npiq_pattern *w;
    int32_t buf[2];
    init_demo(&E1);
    T_CHECK(npiq_edit_state(&E1) == NPIQ_EDIT_EDITABLE, "initial state %u", (unsigned)npiq_edit_state(&E1));
    T_CHECK(npiq_edit_sync(&E1) == 0, "sync while editable");
    w = npiq_edit_begin(&E1);
    T_CHECK(w != NULL && w != npiq_live_pattern(&E1), "begin gave %p (live %p)", (void *)w,
            (const void *)npiq_live_pattern(&E1));
    if (!w)
        return;
    w->trk[0].jitter = 77;
    T_CHECK(npiq_edit_publish(&E1) == 0, "publish refused");
    T_CHECK(npiq_edit_state(&E1) == NPIQ_EDIT_PENDING, "after publish: %u", (unsigned)npiq_edit_state(&E1));
    T_CHECK(npiq_edit_begin(&E1) == NULL, "PENDING: begin allowed");
    T_CHECK(npiq_edit_publish(&E1) == -1, "PENDING: publish allowed");
    T_CHECK(npiq_edit_sync(&E1) == -1, "PENDING: sync allowed");
    npiq_render(&E1, buf, 1u, NPIQ_MASTER_UNITY);
    T_CHECK(npiq_edit_state(&E1) == NPIQ_EDIT_STALE, "after the render: %u", (unsigned)npiq_edit_state(&E1));
    T_CHECK(npiq_live_pattern(&E1)->trk[0].jitter == 77 && E1.seq.pat == npiq_live_pattern(&E1)
            && E1.kit.use == npiq_live_pattern(&E1)->kit, "the render did not take the published pattern");
    T_CHECK(npiq_edit_begin(&E1) == NULL, "STALE: begin allowed (an edit there would undo the last one)");
    T_CHECK(npiq_edit_publish(&E1) == -1, "STALE: publish allowed");
    T_CHECK(npiq_edit_sync(&E1) == 0, "STALE: sync refused");
    T_CHECK(npiq_edit_state(&E1) == NPIQ_EDIT_EDITABLE, "after sync: %u", (unsigned)npiq_edit_state(&E1));
    w = npiq_edit_begin(&E1);
    T_CHECK(w != NULL && w != npiq_live_pattern(&E1) && w->trk[0].jitter == 77, "sync did not bring the "
            "writable pattern up to date");

    /* two edits in a row both survive */
    if (!w)
        return;
    w->kit_drag10[3] = 111;
    (void)npiq_edit_publish(&E1);
    npiq_render(&E1, buf, 1u, NPIQ_MASTER_UNITY);
    (void)npiq_edit_sync(&E1);
    w = npiq_edit_begin(&E1);
    if (!w)
        return;
    w->kit_drag10[4] = 222;
    (void)npiq_edit_publish(&E1);
    npiq_render(&E1, buf, 1u, NPIQ_MASTER_UNITY);
    T_CHECK(npiq_live_pattern(&E1)->kit_drag10[3] == 111 && npiq_live_pattern(&E1)->kit_drag10[4] == 222
            && npiq_live_pattern(&E1)->trk[0].jitter == 77, "an edit was lost across two publishes");
}

/* the edits of the interleaving test, one field each */
static void edit_field(npiq_pattern *p, uint32_t k)
{
    switch (k) {
    case 0: p->kit_drag10[0] = 300; break;
    case 1: p->trk[0].jitter = 90; break;
    case 2: p->kit[0].tune = 700; break;
    case 3: p->kit[2].decay = 400; break;
    case 4: p->kit_rico[0].grav = 90; break;
    case 5: p->kit_rico[0].count = 12; break;
    case 6: p->trk[0].step[2].on = 1; break;
    case 7: p->trk[0].step[2].kit = 0x22; break;
    case 8: p->trk[1].drag10 = -200; break;
    default: p->trk[0].length = 12; break;
    }
}
#define EDIT_FIELDS 10u

static void test_interleaving(void)
{
    uint32_t pre = FS + 333u, post = 3u * FS, k, total = pre + EDIT_FIELDS + post;
    int32_t *a = malloc(2u * total * sizeof *a), *b = malloc(2u * total * sizeof *b), *c = malloc(2u * total * sizeof *c);
    npiq_pattern *w;
    if (!a || !b || !c)
        return;
    /* E1: one field written between renders of 1 sample */
    init_demo(&E1);
    npiq_transport(&E1, 1u);
    render(&E1, a, pre, 64u);
    w = npiq_edit_begin(&E1);
    for (k = 0; k < EDIT_FIELDS && w; k++) {
        edit_field(w, k);
        npiq_render(&E1, a + 2u * (pre + k), 1u, NPIQ_MASTER_UNITY);
    }
    (void)npiq_edit_publish(&E1);
    render(&E1, a + 2u * (pre + EDIT_FIELDS), post, 64u);
    /* E2: the same renders; all the fields written at once just before the publish (the swap forced there) */
    init_demo(&E2);
    npiq_transport(&E2, 1u);
    render(&E2, b, pre, 64u);
    for (k = 0; k < EDIT_FIELDS; k++)
        npiq_render(&E2, b + 2u * (pre + k), 1u, NPIQ_MASTER_UNITY);
    w = npiq_edit_begin(&E2);
    for (k = 0; k < EDIT_FIELDS && w; k++)
        edit_field(w, k);
    (void)npiq_edit_publish(&E2);
    render(&E2, b + 2u * (pre + EDIT_FIELDS), post, 64u);
    /* E3: never edited */
    init_demo(&E3);
    npiq_transport(&E3, 1u);
    render(&E3, c, total, 64u);

    k = first_diff(a, b, 2u * total);
    T_CHECK(k == 2u * total, "field-by-field edits leaked into the render at frame %u", k / 2u);
    k = first_diff(a, c, 2u * total);
    T_CHECK(k >= 2u * (pre + EDIT_FIELDS), "the render heard an edit before its publish (frame %u)", k / 2u);
    T_CHECK(k < 2u * total, "the published pattern was never heard");
    printf("     interleaving: %u single-field writes between 1-sample renders; the new pattern is heard from "
           "frame %u (publish at %u)\n", EDIT_FIELDS, k / 2u, pre + EDIT_FIELDS);
    free(a);
    free(b);
    free(c);
}

/* publish an edit made by fn at the current sample */
static void publish(npiq_engine *e, void (*fn)(npiq_pattern *))
{
    npiq_pattern *w;
    int32_t dummy[2];
    if (npiq_edit_state(e) != NPIQ_EDIT_EDITABLE) {
        while (npiq_edit_state(e) == NPIQ_EDIT_PENDING)
            npiq_render(e, dummy, 1u, NPIQ_MASTER_UNITY);
        (void)npiq_edit_sync(e);
    }
    w = npiq_edit_begin(e);
    if (w) {
        fn(w);
        (void)npiq_edit_publish(e);
    }
}

static void drag_all(npiq_pattern *p)
{
    uint32_t i;
    for (i = 0; i < NPIQ_KIT_INSTR; i++)
        p->kit_drag10[i] = (int16_t)(p->kit_drag10[i] + 200);
}

static void tune_kick(npiq_pattern *p)
{
    p->kit[0].tune = 900;
}

/* a KIT hit log from 1-sample renders: sample and dev of each (samples with two hits are skipped) */
#define LOG_MAX 4096u
typedef struct { uint32_t at; int32_t dev; } hit;
static hit L1[LOG_MAX], L2[LOG_MAX];
static uint32_t log_hits(npiq_engine *e, uint32_t from, uint32_t frames, hit *log, int32_t *out)
{
    uint32_t i, n = 0;
    for (i = 0; i < frames; i++) {
        uint32_t h = e->kit_hits;
        npiq_render(e, out ? out + 2u * i : (int32_t[2]){ 0, 0 }, 1u, NPIQ_MASTER_UNITY);
        if (e->kit_hits == h + 1u && n < LOG_MAX) {
            log[n].at = from + i;
            log[n].dev = e->kit_dev;
            n++;
        }
    }
    return n;
}

static void test_swap_semantics(void)
{
    /* DRAG +20 ms on every KIT instrument published at sample P: every hit from P + one step + a chunk on carries
     * it (the lookahead's bound, docs/CORE.md): its sample and DEVIATION are the unedited engine's + 20 ms (JITTER
     * is the same hash of seed, step and loop; no clamp at these values) */
    uint32_t P = 2u * FS + 5000u, frames = 3u * FS, n1, n3, i, k3 = 0, bad = 0, checked = 0, after = 0;
    uint32_t step = (uint32_t)((uint64_t)FS * 60u * 100u / demo_bpm / 4u), lat = step + NPIQ_ENGINE_CHUNK;
    int32_t d20 = npiq_seq_ms10_to_samples(200);
    int32_t *a, *c;
    init_demo(&E1);
    npiq_transport(&E1, 1u);
    (void)log_hits(&E1, 0, P, L1, NULL);
    publish(&E1, drag_all);
    n1 = log_hits(&E1, P, frames, L1, NULL);
    init_demo(&E3);
    npiq_transport(&E3, 1u);
    n3 = log_hits(&E3, 0, P + frames, L2, NULL);
    for (i = 0; i < n1; i++) {
        if (L1[i].at < P + lat)
            continue;
        after++;
        while (k3 < n3 && L2[k3].at + (uint32_t)d20 < L1[i].at)
            k3++;
        if (k3 < n3 && L2[k3].at + (uint32_t)d20 == L1[i].at) {
            checked++;
            if (L1[i].dev != L2[k3].dev + d20)
                bad++;
        } else {
            bad++;
        }
    }
    T_CHECK(checked > 20u && bad == 0u, "%u of %u hits after P + %u samples without the new DRAG", bad, after, lat);
    printf("     DRAG +20 ms published at %u: all %u KIT hits from %u samples later carry it (bound: a step + a "
           "chunk)\n", P, checked, lat);

    /* a KIT setting is read at the hit: before P the sound equals the unedited engine's; the first kick after P
     * sounds different */
    a = malloc(2u * (P + frames) * sizeof *a);
    c = malloc(2u * (P + frames) * sizeof *c);
    if (!a || !c) {
        free(a);
        free(c);
        return;
    }
    init_demo(&E1);
    npiq_transport(&E1, 1u);
    render(&E1, a, P, 256u);
    publish(&E1, tune_kick);
    render(&E1, a + 2u * P, frames, 256u);
    init_demo(&E3);
    npiq_transport(&E3, 1u);
    render(&E3, c, P + frames, 256u);
    i = first_diff(a, c, 2u * (P + frames)) / 2u;
    T_CHECK(i >= P && i < P + step * 4u + lat, "kick tune published at %u first heard at %u", P, i);
    free(a);
    free(c);
}

static void len_shrink(npiq_pattern *p) { p->trk[1].length = 8; }
static void div_slow(npiq_pattern *p) { p->trk[1].div = NPIQ_DIV_8; }
static void div_fast(npiq_pattern *p) { p->trk[0].div = NPIQ_DIV_32; }

static void test_shape_changes(void)
{
    npiq_pattern p;
    uint32_t i, last, seen_wrap = 0, bad = 0, t_prev = 0, nint = 0, ints[64];
    int32_t buf[2];
    uint32_t step16;

    /* TRACK 1: 16 steps, all on; length 16 -> 8 while at step 10 */
    npiq_pattern_init(&p);
    for (i = 0; i < 16; i++)
        p.trk[1].step[i].on = 1;
    npiq_init_instrument(&E1, KIT_SEED, 12000u, &p);
    npiq_transport(&E1, 1u);
    while (E1.playhead[1] != 10u)
        npiq_render(&E1, buf, 1u, NPIQ_MASTER_UNITY);
    publish(&E1, len_shrink);
    last = 10u;
    for (i = 0; i < 3u * FS; i++) {
        npiq_render(&E1, buf, 1u, NPIQ_MASTER_UNITY);
        if (E1.playhead[1] != last) {
            uint32_t ph = E1.playhead[1];
            if (ph == 0u)
                seen_wrap = 1;
            else if (seen_wrap ? ph != last + 1u || ph >= 8u : ph != last + 1u)
                bad++;
            last = ph;
        }
    }
    T_CHECK(seen_wrap && bad == 0u, "length 16 -> 8 at step 10: wrap %u, %u steps out of order", seen_wrap, bad);

    /* TRACK 1 at 1/16 -> 1/8: the step already scheduled keeps its grid, then the new step length */
    npiq_init_instrument(&E1, KIT_SEED, 12000u, &p);
    npiq_transport(&E1, 1u);
    step16 = (uint32_t)((uint64_t)FS * 60u / 120u / 4u);       /* 5514.75 */
    last = E1.playhead[1];
    for (i = 0; i < 6u * FS; i++) {
        if (i == 2u * FS)
            publish(&E1, div_slow);
        npiq_render(&E1, buf, 1u, NPIQ_MASTER_UNITY);
        if (E1.playhead[1] != last) {
            if (t_prev && nint < 64u)
                ints[nint++] = i - t_prev;
            t_prev = i;
            last = E1.playhead[1];
        }
    }
    for (i = 0, bad = 0, seen_wrap = 0; i < nint; i++) {
        int near16 = ints[i] + 2u >= step16 && ints[i] <= step16 + 2u;
        int near8 = ints[i] + 2u >= 2u * step16 && ints[i] <= 2u * step16 + 2u;
        if (near8)
            seen_wrap = 1;
        else if (!near16 || seen_wrap)
            bad++;
    }
    T_CHECK(seen_wrap && bad == 0u, "div 1/16 -> 1/8: %u intervals, %u unexpected", nint, bad);

    /* DRAG re-clamped to the new half step: kick DRAG +40 ms at 1/16 (half 62.5 ms), then 1/32 (half 31.25 ms) */
    npiq_pattern_init(&p);
    for (i = 0; i < 16; i++) {
        p.trk[0].step[i].on = 1;
        p.trk[0].step[i].kit = 1;
    }
    p.kit_drag10[0] = 400;
    npiq_init_instrument(&E1, KIT_SEED, 12000u, &p);
    npiq_transport(&E1, 1u);
    {
        uint32_t n = log_hits(&E1, 0, 2u * FS, L1, NULL), half32, okbefore = 1;
        for (i = 0; i < n; i++)
            if (L1[i].dev != npiq_seq_ms10_to_samples(400))
                okbefore = 0;
        T_CHECK(n > 10u && okbefore, "DRAG 40 ms at 1/16 not applied whole");
        publish(&E1, div_fast);
        n = log_hits(&E1, 2u * FS, 2u * FS, L1, NULL);
        half32 = (step16 / 2u + 1u) / 2u + 1u;                    /* about 1378.7: a bound with one sample spare */
        for (i = 0, bad = 0; i < n; i++)
            if (L1[i].at > 2u * FS + step16 + NPIQ_ENGINE_CHUNK && (uint32_t)L1[i].dev > half32)
                bad++;
        T_CHECK(n > 10u && bad == 0u, "after 1/32: %u of %u hits beyond half a step", bad, n);
    }
}


/* every voice busy, the closed hat choking the open one (steps and bounces), RICOCHET with rise, JITTER: the engine's
 * voice-at-a-time render (each voice cut at its own hits, the open hat also at the chokes) equals the reference's
 * cut-everything-at-every-event render, bit for bit, in every block size */
static void test_dense_kit(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 256u, 1000u, 4096u, 0u };
    static npiq_pattern p;
    npiq_rico r = { 40u, 70u, 6u, 10u, 30, NPIQ_RICO_NORMAL, 0 };
    uint32_t frames = 3u * FS, ev_ref = 0, b, k;
    int32_t *ref = malloc(2u * frames * sizeof *ref), *got = malloc(2u * frames * sizeof *got);
    if (!ref || !got)
        return;
    npiq_pattern_init(&p);
    p.trk[0].div = NPIQ_DIV_32;
    p.trk[0].jitter = 60;
    for (k = 0; k < 16; k++) {
        p.trk[0].step[k].on = 1;
        p.trk[0].step[k].kit = (uint8_t)((k & 1u ? 1u << NPIQ_KIT_OHAT : 1u << NPIQ_KIT_CHAT) |
                                         (1u << (k % 8u)) | (k % 3u == 0u ? 0xF1u : 0u));
        p.trk[0].step[k].flags = (uint8_t)(k % 4u == 1u ? NPIQ_STEP_RICOCHET : 0u);
    }
    p.kit_drag10[NPIQ_KIT_CHAT] = 60;              /* the closed hat late, into the open hat's ring */
    p.kit_drag10[NPIQ_KIT_OHAT] = -40;
    for (k = 0; k < NPIQ_KIT_INSTR; k++)
        (void)npiq_pattern_rico_set(&p, NPIQ_TRACK_KIT, k, &r);
    T_CHECK(reference_of(&p, 17300u, ref, frames, &ev_ref) == 0u, "reference dropped events");
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        uint32_t d;
        npiq_init_instrument(&E1, KIT_SEED, 17300u, &p);
        npiq_transport(&E1, 1u);
        render(&E1, got, frames, blocks[b]);
        d = first_diff(ref, got, 2u * frames);
        T_CHECK(d == 2u * frames, "block %u: differs from the reference at frame %u", blocks[b], d / 2u);
        T_CHECK(E1.events == ev_ref, "block %u: %u events, reference %u", blocks[b], (unsigned)E1.events, ev_ref);
    }
    printf("     dense KIT (8 voices, hat chokes, RICOCHET, JITTER 60 %%, 1/32 at 173 BPM): %u events in 3 s, %u on "
           "the KIT, equal to the reference in 7 block patterns\n", (unsigned)E1.events, (unsigned)E1.kit_hits);
    free(ref);
    free(got);
}

/* ---- the panic (npiq_panic: from the main loop while the render runs) ---- */

static void test_panic(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 256u, 1000u, 0u };
    uint32_t at = 2u * FS + 1234u, b, i, loud, ev, pub;
    int32_t *pre = malloc(2u * at * sizeof *pre), *post = malloc(2u * 4096u * sizeof *post);
    if (!pre || !post)
        return;
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        init_demo(&E1);
        npiq_transport(&E1, 1u);
        render(&E1, pre, at, blocks[b]);
        for (i = 2u * (at - 64u), loud = 0; i < 2u * at; i++)
            loud |= pre[i] != 0;
        T_CHECK(loud, "block %u: nothing sounding when the panic comes (the check would prove nothing)", blocks[b]);
        pub = E1.published;
        npiq_panic(&E1);
        ev = E1.events;
        render(&E1, post, 4096u, blocks[b]);
        for (i = 0, loud = 0; i < 2u * 4096u; i++)
            if (post[i] != 0)
                loud = i / 2u + 1u;
        T_CHECK(loud <= 32u, "block %u: sound %u frames after the panic (fade 32)", blocks[b], loud);
        T_CHECK(E1.events == ev && !E1.playing && E1.play_req == 0u, "block %u: still playing after the panic",
                blocks[b]);
        T_CHECK(E1.published == pub && npiq_live_pattern(&E1)->trk[0].length == D.trk[0].length,
                "block %u: the panic touched the patterns", blocks[b]);
        npiq_transport(&E1, 1u);                 /* and it plays again */
        render(&E1, post, 4096u, blocks[b]);
        T_CHECK(E1.events > ev, "block %u: no events after PLAY following a panic", blocks[b]);
    }
    free(pre);
    free(post);
}

/* ---- the event bound ---- */

static void test_worst_case(void)
{
    npiq_pattern p;
    npiq_rico r = { NPIQ_RICO_GRAV_MAX, NPIQ_RICO_BOUNCE_MAX, NPIQ_RICO_COUNT_MAX, 0u, 0, NPIQ_RICO_NORMAL, 0 };
    uint32_t t, k, frames = 10u * FS, late0;
    int32_t *buf = malloc(2u * 4096u * sizeof *buf);
    if (!buf)
        return;
    npiq_pattern_init(&p);
    for (t = 0; t < NPIQ_TRACKS; t++) {
        p.trk[t].div = NPIQ_DIV_32;
        p.trk[t].jitter = 100;
        p.trk[t].live = 1;
        for (k = 0; k < 16; k++) {
            p.trk[t].step[k].on = 1;
            p.trk[t].step[k].kit = 0xFF;
            p.trk[t].step[k].flags = NPIQ_STEP_RICOCHET;
        }
        (void)npiq_pattern_rico_set(&p, t, 0, &r);
    }
    for (k = 0; k < NPIQ_KIT_INSTR; k++)
        (void)npiq_pattern_rico_set(&p, NPIQ_TRACK_KIT, k, &r);
    npiq_init_instrument(&E1, KIT_SEED, NPIQ_BPM100_MAX, &p);
    npiq_transport(&E1, 1u);
    render(&E1, buf, 256u, 256u);
    late0 = E1.seq.late;
    for (k = 0; k < frames; k += 4096u)
        render(&E1, buf, 4096u, 4096u);
    T_CHECK(E1.seq.dropped == 0u, "worst case: %u events dropped (bound %u per chunk)", (unsigned)E1.seq.dropped,
            NPIQ_ENGINE_EV_MAX);
    T_CHECK(E1.seq.late == late0, "worst case: %u late after the start", (unsigned)(E1.seq.late - late0));
    {   /* the most events any chunk carried: the same pattern on a bare sequencer, chunk by chunk */
        static npiq_seq ws;
        static npiq_event wev[256];
        uint32_t most = 0, most_kit = 0, most_voice = 0, ne, i, nk, per[NPIQ_KIT_INSTR];
        npiq_seq_init(&ws, &p, NPIQ_BPM100_MAX);
        for (k = 0; k < frames; k += NPIQ_ENGINE_CHUNK) {
            if ((ne = npiq_seq_block(&ws, NPIQ_ENGINE_CHUNK, wev, 256u)) > most)
                most = ne;
            for (i = 0; i < NPIQ_KIT_INSTR; i++)
                per[i] = 0;
            for (i = 0, nk = 0; i < ne; i++)
                if (wev[i].track == NPIQ_TRACK_KIT) {
                    nk++;
                    if (++per[wev[i].inst & 7u] > most_voice)
                        most_voice = per[wev[i].inst & 7u];
                }
            if (nk > most_kit)
                most_kit = nk;
        }
        T_CHECK(most <= NPIQ_ENGINE_EV_MAX, "a chunk carried %u events > %u", most, NPIQ_ENGINE_EV_MAX);
        T_CHECK(most_kit <= NPIQ_ENGINE_KIT_EV_MAX, "a chunk carried %u KIT events > %u", most_kit,
                NPIQ_ENGINE_KIT_EV_MAX);
        T_CHECK(most_voice <= NPIQ_ENGINE_VOICE_EV_MAX, "a voice got %u events in a chunk > %u", most_voice,
                NPIQ_ENGINE_VOICE_EV_MAX);
        printf("     worst case (300 BPM, 1/32, 8 instruments + RICOCHET on every step, 4 TRACKS): %u events in 10 s, "
               "0 dropped; at most %u in a %u-frame chunk (bound %u), %u on the KIT (bound %u), %u on one voice (bound %u)\n",
               (unsigned)E1.events, most, NPIQ_ENGINE_CHUNK, NPIQ_ENGINE_EV_MAX, most_kit, NPIQ_ENGINE_KIT_EV_MAX,
               most_voice, NPIQ_ENGINE_VOICE_EV_MAX);
    }
    free(buf);
}

static void test_size(void)
{
    T_CHECK(sizeof(npiq_engine) <= NPIQ_RAM_ENGINE_MAX + T_ENGINE_HOST_SLACK, "sizeof(npiq_engine) %u > %u + host slack",
            (unsigned)sizeof(npiq_engine), NPIQ_RAM_ENGINE_MAX);
    printf("     sizeof: engine %u (pattern %u x 2, seq %u, kit %u, events %u, FM pool %u + its chunk %u), host\n",
           (unsigned)sizeof(npiq_engine), (unsigned)sizeof(npiq_pattern), (unsigned)sizeof(npiq_seq),
           (unsigned)sizeof(npiq_kit), (unsigned)(sizeof(npiq_event) * NPIQ_ENGINE_EV_MAX), (unsigned)sizeof(npiq_fm),
           (unsigned)sizeof(((npiq_engine *)0)->fm_r.out));
}


/* ---- plan 03-05: live notes (AC-1, AC-2) ---- */

static npiq_pattern LP, LQ;
static int32_t LA[2u * 40000u], LB[2u * 40000u];

static int push(npiq_engine *e, uint32_t track, uint32_t inst, uint32_t id)
{
    npiq_note n;
    n.track = (uint8_t)track;
    n.inst = (uint8_t)inst;
    n.note = 60;
    n.vel = 100;
    n.id = id;
    return npiq_note_push(e, &n);
}

/* ---- plan 03-06: per-instrument chance in the engine, inst_hits ---- */

static int32_t CB[2u * 44118u * 4u];

static void test_inst_hits_chance(void)
{
    uint32_t k, sum = 0, live0;
    init_demo(&E1);
    npiq_transport(&E1, 1u);
    render(&E1, CB, 44118u * 4u, 256);
    for (k = 0; k < NPIQ_KIT_INSTR; k++)
        sum += E1.inst_hits[k];
    T_CHECK(sum == E1.kit_hits && E1.inst_hits[0] > 0 && E1.inst_hits[1] > 0, "inst_hits sum %u, kit_hits %u", sum,
            E1.kit_hits);
    /* the demo beat with the snare's chance at 0: no snare hit, the others as before */
    npiq_pattern_copy(&LP, &D);
    LP.kit_drop[NPIQ_KIT_SNARE] = 100;
    npiq_init_instrument(&E2, KIT_SEED, demo_bpm, &LP);
    npiq_transport(&E2, 1u);
    render(&E2, CB, 44118u * 4u, 256);
    T_CHECK(E2.inst_hits[NPIQ_KIT_SNARE] == 0u && E2.inst_hits[0] == E1.inst_hits[0] &&
            E2.inst_hits[2] == E1.inst_hits[2], "snare chance 0: snare %u, kick %u/%u, hat %u/%u",
            E2.inst_hits[NPIQ_KIT_SNARE], E2.inst_hits[0], E1.inst_hits[0], E2.inst_hits[2], E1.inst_hits[2]);
    /* a live note never passes through the chance: a snare key sounds */
    live0 = E2.live_hits;
    T_CHECK(push(&E2, NPIQ_TRACK_KIT, NPIQ_KIT_SNARE, 99u) == 0, "push");
    render(&E2, CB, 256u, 256);
    T_CHECK(E2.live_hits == live0 + 1u, "live snare with chance 0: %u live hits", E2.live_hits - live0);
}

/* rico_k (plan 03-07): NONE at init and at each start; each voice's last sound (0 its hit, k bounce k); a live KIT
 * note sets 0 (it cuts the ball) */
static void test_rico_k(void)
{
    uint32_t v, none = 0, seen_bounce = 0, f;
    npiq_pattern_init(&LP);
    LP.trk[0].step[0].on = 1;
    LP.trk[0].step[0].kit = 1;
    LP.trk[0].step[0].vel = 100;
    LP.trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
    npiq_init_instrument(&E3, KIT_SEED, 12000u, &LP);
    for (v = 0; v < NPIQ_VOICES; v++)
        none += E3.rico_k[v] == NPIQ_RICO_K_NONE;
    T_CHECK(none == NPIQ_VOICES, "rico_k NONE at init: %u of %u", none, NPIQ_VOICES);
    npiq_transport(&E3, 1u);
    render(&E3, CB, 256u, 256);
    T_CHECK(E3.rico_k[0] == 0u, "after the hit: rico_k %u", E3.rico_k[0]);
    for (f = 0; f < 120u; f++) {                    /* default ball: grav 10, bounce 60, 8 bounces within 0.5 s */
        uint32_t before = E3.rico_k[0];
        render(&E3, CB, 256u, 256);
        if (E3.rico_k[0] != before) {
            if (E3.rico_k[0] != before + 1u)
                seen_bounce = 99u;
            else if (seen_bounce != 99u)
                seen_bounce = E3.rico_k[0];
        }
    }
    T_CHECK(seen_bounce == 8u, "rico_k stepped 1..8 in order: last %u", seen_bounce);
    T_CHECK(E3.rico_k[1] == NPIQ_RICO_K_NONE && E3.rico_k[NPIQ_KIT_INSTR] == NPIQ_RICO_K_NONE, "other voices untouched");
    /* a live kick mid-ball: 0 */
    render(&E3, CB, 88236u - 121u * 256u + 15000u, 256);  /* the next bar's ball, after its 2nd bounce (14 117) */
    T_CHECK(E3.rico_k[0] == 2u, "mid-ball: rico_k %u", E3.rico_k[0]);
    T_CHECK(push(&E3, NPIQ_TRACK_KIT, 0u, 7u) == 0, "push");
    render(&E3, CB, 64u, 64);
    T_CHECK(E3.rico_k[0] == 0u, "a live kick sets rico_k 0: %u", E3.rico_k[0]);
    /* stop, start: NONE until the voice sounds again */
    npiq_transport(&E3, 0u);
    render(&E3, CB, 256u, 256);
    T_CHECK(E3.rico_k[0] == 0u, "stopped: unchanged (%u)", E3.rico_k[0]);
    E3.rico_k[3] = 5u;                              /* a stale bounce from the last run on a voice with no step */
    npiq_transport(&E3, 1u);
    render(&E3, CB, 1u, 1);
    T_CHECK(E3.rico_k[3] == NPIQ_RICO_K_NONE, "start clears a stale bounce: %u", E3.rico_k[3]);
    T_CHECK(E3.rico_k[0] == 0u, "start: the kick's hit at sample 0 (%u)", E3.rico_k[0]);
}

/* the sample of step k's grid at a tempo from the start (no DRAG): tick k x tps */
static uint32_t grid_sample(uint32_t k, uint32_t tps, uint32_t bpm100)
{
    uint64_t inc = (uint64_t)bpm100 * NPIQ_CLOCK_K;
    return (uint32_t)(((uint64_t)k * tps * NPIQ_CLOCK_DEN + inc - 1u) / inc);
}

/* a live note sounds as the sequenced hit at the same sample, bit for bit: an open hat on step 0 in both; the closed
 * hat as a step on 1 (LQ) or as a live note pushed for the call that starts on step 1's grid (LP). The closed hat's
 * choke of the open hat comes with it. Every block size before and after. */
static void test_live_equals_step(void)
{
    static const uint32_t blocks[] = { 1u, 7u, 64u, 256u, 1000u, 0u };
    uint32_t bpm = 12000u, g1 = grid_sample(1u, 96u, bpm), frames = 30000u, b;
    npiq_pattern_init(&LP);
    LP.trk[0].step[0].on = 1;
    LP.trk[0].step[0].kit = 1u << NPIQ_KIT_OHAT;
    npiq_pattern_copy(&LQ, &LP);
    LQ.trk[0].step[1].on = 1;
    LQ.trk[0].step[1].kit = 1u << NPIQ_KIT_CHAT;
    for (b = 0; b < sizeof blocks / sizeof blocks[0]; b++) {
        npiq_note_stamp st;
        npiq_init_instrument(&E1, KIT_SEED, bpm, &LP);
        npiq_init_instrument(&E2, KIT_SEED, bpm, &LQ);
        npiq_transport(&E1, 1u);
        npiq_transport(&E2, 1u);
        rng = 5u;
        render(&E1, LA, g1, blocks[b]);
        T_CHECK(push(&E1, 0, NPIQ_KIT_CHAT, 77u) == 0, "push refused");
        render(&E1, LA + 2u * g1, frames - g1, blocks[b]);
        render(&E2, LB, frames, blocks[b]);
        T_CHECK(first_diff(LA, LB, 2u * frames) == 2u * frames && !all_zero(LA + 2u * g1, 2000u),
                "block %u: the live closed hat differs from the step's at sample %u", blocks[b],
                first_diff(LA, LB, 2u * frames) / 2u);
        T_CHECK(npiq_note_taken(&E1, &st) == 1 && st.id == 77u && st.playing && st.pos == 1u && st.dev == 0 &&
                st.len == 16u && st.div == NPIQ_DIV_16 && st.half == (int32_t)npiq_seq_half_step(NPIQ_DIV_16, bpm),
                "block %u: stamp id %u playing %u pos %u dev %d", blocks[b], st.id, st.playing, st.pos, st.dev);
        T_CHECK(E1.live_hits == 1u && npiq_note_taken(&E1, &st) == 0, "block %u: live hits %u", blocks[b],
                (unsigned)E1.live_hits);
    }
}

/* nothing pushed: the engine with the queue is the engine without it (the demo, every block size, vs the reference) */
static void test_live_none(void)
{
    uint32_t ev;
    init_demo(&E1);
    npiq_transport(&E1, 1u);
    render(&E1, LA, 40000u, 0u);
    reference(LB, 40000u, &ev);
    T_CHECK(first_diff(LA, LB, 80000u) == 80000u && E1.live_hits == 0u && E1.stamp_head == 0u,
            "no note: output differs at %u", first_diff(LA, LB, 80000u) / 2u);
}

/* order, the per-voice rule (the first note that waits stops the take), the queue's bound, TRACK 1-3 notes */
static void test_live_order(void)
{
    npiq_note_stamp st;
    uint32_t i, ids[8], n = 0;
    npiq_pattern_init(&LP);
    npiq_init_instrument(&E1, KIT_SEED, 12000u, &LP);
    push(&E1, 0, NPIQ_KIT_KICK, 1u);
    push(&E1, 2, 0, 2u);
    push(&E1, 0, NPIQ_KIT_KICK, 3u);           /* waits: the kick already took a note this call */
    push(&E1, 0, NPIQ_KIT_SNARE, 4u);          /* waits behind it */
    render(&E1, LA, 256u, 256u);
    T_CHECK(E1.live_hits == 1u && E1.note_tail == 2u, "call 1: hits %u tail %u", (unsigned)E1.live_hits,
            (unsigned)E1.note_tail);
    render(&E1, LA, 256u, 256u);
    T_CHECK(E1.live_hits == 3u && E1.note_tail == 4u, "call 2: hits %u tail %u", (unsigned)E1.live_hits,
            (unsigned)E1.note_tail);
    while (npiq_note_taken(&E1, &st) && n < 8u)
        ids[n++] = st.id;
    T_CHECK(n == 4u && ids[0] == 1u && ids[1] == 2u && ids[2] == 3u && ids[3] == 4u, "stamps out of order (%u)", n);
    T_CHECK(st.playing == 0u, "stopped, yet a stamp says playing");
    /* the bound: 16 queued, the 17th refused and counted, nothing overwritten */
    /* (TRACK 3, still silent: the FM and CLOUD TRACKS take at most NPIQ_ENGINE_FM_LIVE_MAX a call since plans 04-03
     * and 04-06, test_engine_fm and test_engine_cloud) */
    for (i = 0; i < NPIQ_NOTE_QUEUE; i++)
        T_CHECK(push(&E1, 3, 0, 100u + i) == 0, "push %u refused", i);
    T_CHECK(push(&E1, 3, 0, 999u) == -1 && E1.note_full == 1u, "the 17th note was taken");
    render(&E1, LA, 256u, 256u);               /* at most NPIQ_NOTE_PER_CALL a call */
    T_CHECK(E1.note_head - E1.note_tail == NPIQ_NOTE_QUEUE - NPIQ_NOTE_PER_CALL, "%u left after one call",
            (unsigned)(E1.note_head - E1.note_tail));
    render(&E1, LA, 256u, 256u);
    for (i = 0, n = 0; npiq_note_taken(&E1, &st); i++)
        n += st.id == 100u + i;
    T_CHECK(n == NPIQ_NOTE_QUEUE && npiq_note_lost(&E1) == 0u, "%u of 16 stamps in order, %u lost", n,
            npiq_note_lost(&E1));
    /* stamps not read: the oldest 16 are kept, the rest counted lost (the notes still taken) */
    for (i = 0; i < 24u; i++) {
        if (push(&E1, 3, 0, 200u + i) != 0)
            render(&E1, LA, 64u, 64u), (void)push(&E1, 3, 0, 200u + i);
    }
    render(&E1, LA, 64u, 64u);
    render(&E1, LA, 64u, 64u);
    render(&E1, LA, 64u, 64u);
    T_CHECK(npiq_note_lost(&E1) == 8u && E1.note_head == E1.note_tail, "lost %u (want 8)", npiq_note_lost(&E1));
    T_CHECK(npiq_note_taken(&E1, &st) && st.id == 200u, "the oldest stamp was not kept (%u)", st.id);
}

/* a note with the transport's start in the same call: step 0, dev 0; with the stop: not playing. A panic drops the
 * notes queued before it. A live hit ends its voice's ball, as a step's hit does. */
static void test_live_transport_panic_ball(void)
{
    npiq_note_stamp st;
    uint32_t ev, ev2;
    npiq_pattern_init(&LP);
    npiq_init_instrument(&E1, KIT_SEED, 9000u, &LP);
    push(&E1, 3, 0, 1u);
    npiq_transport(&E1, 1u);
    render(&E1, LA, 100u, 100u);
    T_CHECK(npiq_note_taken(&E1, &st) && st.playing && st.pos == 0u && st.dev == 0, "start: playing %u pos %u dev %d",
            st.playing, st.pos, st.dev);
    render(&E1, LA, 5000u, 0u);
    push(&E1, 3, 0, 2u);
    npiq_transport(&E1, 0u);
    render(&E1, LA, 100u, 100u);
    T_CHECK(npiq_note_taken(&E1, &st) && !st.playing, "stop: the stamp says playing");
    push(&E1, 0, NPIQ_KIT_KICK, 3u);
    npiq_panic(&E1);
    render(&E1, LA, 2000u, 256u);
    T_CHECK(E1.live_hits == 0u && all_zero(LA, 4000u) && npiq_note_taken(&E1, &st) == 0,
            "a note pushed before a panic sounded");
    /* the ball: a RICOCHET kick on step 0; a live kick between its bounces ends it */
    LP.trk[0].step[0].on = 1;
    LP.trk[0].step[0].kit = 1u << NPIQ_KIT_KICK;
    LP.trk[0].step[0].flags = NPIQ_STEP_RICOCHET;
    LP.trk[0].length = 64;
    LP.trk[0].div = NPIQ_DIV_4;
    npiq_init_instrument(&E1, KIT_SEED, 6000u, &LP);
    npiq_init_instrument(&E2, KIT_SEED, 6000u, &LP);
    npiq_transport(&E1, 1u);
    npiq_transport(&E2, 1u);
    render(&E1, LA, 3000u, 256u);
    render(&E2, LB, 3000u, 256u);
    ev = E1.events;
    push(&E1, 0, NPIQ_KIT_KICK, 4u);
    render(&E1, LA, 30000u, 256u);
    render(&E2, LB, 30000u, 256u);
    ev2 = E2.events;
    T_CHECK(ev >= 1u && ev2 > ev && E1.events == ev, "the live kick did not end the ball: %u events after (ball alone %u)",
            (unsigned)(E1.events - ev), (unsigned)(ev2 - ev));
}

int main(void)
{
    T_RUN(test_unity);
    T_RUN(test_plays_the_pattern);
    T_RUN(test_n_zero);
    T_RUN(test_silence);
    T_RUN(test_start);
    T_RUN(test_stop);
    T_RUN(test_states);
    T_RUN(test_interleaving);
    T_RUN(test_swap_semantics);
    T_RUN(test_shape_changes);
    T_RUN(test_dense_kit);
    T_RUN(test_panic);
    T_RUN(test_worst_case);
    T_RUN(test_size);
    T_RUN(test_live_equals_step);
    T_RUN(test_inst_hits_chance);
    T_RUN(test_rico_k);
    T_RUN(test_live_none);
    T_RUN(test_live_order);
    T_RUN(test_live_transport_panic_ball);
    return T_EXIT();
}
