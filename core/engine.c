/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the engine. Probe mode: probe -> output stage (plan 02-01). Instrument mode: sequencer -> KIT ->
 * output stage, the pattern handed over at a block start (docs/CORE.md). npiq_render runs in the audio interrupt
 * on the target; the npiq_edit_* and transport calls run in the main loop. */
#include "npiq.h"
#include "mix/out.h"

typedef char npiq_engine_ev_fits[NPIQ_ENGINE_EV_MAX <= 64u ? 1 : -1];   /* an event index fits in 7 bits */
typedef char npiq_engine_idx_fits[2u * NPIQ_ENGINE_EV_MAX <= 255u ? 1 : -1];   /* the runs' starts fit uint8 */

static void zero(void *p, uint32_t n)
{
    volatile uint8_t *b = (volatile uint8_t *)p;   /* no memset: core/ links no libc (init only) */
    uint32_t i;
    for (i = 0; i < n; i++)
        b[i] = 0;
}

/* ---- the mix bus (plan 05-01, docs/MIX.md) ---- */

/* a word of a block, read through a type that may alias any object (gcc and clang: may_alias), so a block is
 * compared and copied a word at a time (plan 04-08) */
typedef uint32_t npiq_word __attribute__((__may_alias__));
#define SIGNAL_WORDS ((uint32_t)(sizeof e->signal_in / 4u))
typedef char npiq_signal_words[sizeof(npiq_track_signal) * NPIQ_TRACKS % 4u == 0u ? 1 : -1];

/* the send buses to zero (volatile stores: not a memset call); once, when the last send goes off */
static NPIQ_HOT NPIQ_NOINLINE void sends_clear(npiq_engine *e)
{
    volatile float *a = e->send_echo, *b = e->send_rev;
    uint32_t i;
    for (i = 0; i < NPIQ_ENGINE_CHUNK; i++)
        a[i] = b[i] = 0.0f;
}

/* whether any TRACK sends (now or where it is heading); the buses zeroed when that ends */
NPIQ_INLINE void sends_update(npiq_engine *e)
{
    uint32_t t, on = 0;
    for (t = 0; t < NPIQ_MIX_TRACKS; t++)
        on |= npiq_mix_sends(&e->mixch[t]);
    if (e->sends_on && !on)
        sends_clear(e);
    e->sends_on = on;
}

/* the live pattern's SIGNAL blocks against the engine's copies: a fixed compare of every word (no early exit); when
 * they differ the copies take them and each sounding TRACK heads for its new gains (npiq_mix_set: a ramp of
 * NPIQ_MIX_RAMP samples, only for a gain that changed) */
static NPIQ_HOT NPIQ_NOINLINE void signal_take(npiq_engine *e)
{
    volatile npiq_word *in = (volatile npiq_word *)e->signal_in;
    const npiq_word *src = (const npiq_word *)e->pat[e->live & 1u].signal;
    uint32_t i, d = 0, t;
    for (i = 0; i < SIGNAL_WORDS; i++)
        d |= in[i] ^ src[i];
    if (d != 0u) {
        for (i = 0; i < SIGNAL_WORDS; i++)
            in[i] = src[i];
        for (t = 0; t < NPIQ_MIX_TRACKS; t++)
            npiq_mix_set(&e->mixch[t], &e->signal_in[t], 0u);
        e->signal_applies = e->signal_applies + 1u;
    }
    sends_update(e);
}

/* the master block (plan 05-02): compared a word at a time with the live pattern's; a change is copied and turned into
 * WEAR's targets (in force from the next tick) */
#define WEAR_WORDS ((uint32_t)(sizeof e->wear_in / 4u))
/* both copies are read a word at a time: word aligned (the block itself is all bytes) */
typedef char npiq_wear_in_aligned[(__builtin_offsetof(npiq_engine, wear_in) & 3u) == 0u ? 1 : -1];
typedef char npiq_master_aligned[(__builtin_offsetof(npiq_pattern, master) & 3u) == 0u ? 1 : -1];
static NPIQ_HOT NPIQ_NOINLINE void wear_take(npiq_engine *e)
{
    volatile npiq_word *in = (volatile npiq_word *)&e->wear_in;
    const npiq_word *src = (const npiq_word *)&e->pat[e->live & 1u].master;
    uint32_t i, d = 0;
    for (i = 0; i < WEAR_WORDS; i++)
        d |= in[i] ^ src[i];
    if (d != 0u) {
        for (i = 0; i < WEAR_WORDS; i++)
            in[i] = src[i];
        npiq_wear_set(&e->wear, &e->wear_in);
        e->wear_applies = e->wear_applies + 1u;
    }
}

/* the FX block (plan 05-03): as the master block, compared a word at a time; a change is copied and given to the FX (in
 * force from the next tick). The clock's increment goes along every call (a synced echo time follows the tempo) */
#define FX_WORDS ((uint32_t)(sizeof e->fx_in / 4u))
typedef char npiq_fx_in_aligned[(__builtin_offsetof(npiq_engine, fx_in) & 3u) == 0u ? 1 : -1];
typedef char npiq_fx_blk_aligned[(__builtin_offsetof(npiq_pattern, fx) & 3u) == 0u ? 1 : -1];
static NPIQ_HOT NPIQ_NOINLINE void fx_take(npiq_engine *e)
{
    volatile npiq_word *in = (volatile npiq_word *)&e->fx_in;
    const npiq_word *src = (const npiq_word *)&e->pat[e->live & 1u].fx;
    uint32_t i, d = 0;
    for (i = 0; i < FX_WORDS; i++)
        d |= in[i] ^ src[i];
    if (d != 0u) {
        for (i = 0; i < FX_WORDS; i++)
            in[i] = src[i];
        npiq_fx_set(&e->fx, &e->fx_in, 0u);
        e->fx_applies = e->fx_applies + 1u;
    }
    e->fx.tempo_now = e->seq.clock.inc;
}

/* PUMP (plan 05-04): the block compared a word at a time with the live pattern's (a change is copied and gives the new
 * coefficients and key), then the targets (depth, and the amounts from the SIGNAL blocks just taken), then a manual
 * hit asked for (requests since the last call are one hit) */
#define PUMP_WORDS ((uint32_t)(sizeof e->pump_in / 4u))
typedef char npiq_pump_in_aligned[(__builtin_offsetof(npiq_engine, pump_in) & 3u) == 0u ? 1 : -1];
typedef char npiq_pump_blk_aligned[(__builtin_offsetof(npiq_pattern, pump) & 3u) == 0u ? 1 : -1];
NPIQ_INLINE void pump_amounts(const npiq_engine *e, uint8_t a[NPIQ_PUMP_TRACKS])
{
    a[0] = e->signal_in[NPIQ_TRACK_KIT].pump;
    a[1] = e->signal_in[NPIQ_TRACK_FM].pump;
    a[2] = e->signal_in[NPIQ_TRACK_CLOUD].pump;
    a[3] = e->signal_in[NPIQ_TRACK_TAPE].pump;   /* plan 06-01 */
}
typedef char npiq_pump_tracks_4[NPIQ_PUMP_TRACKS == 4u && NPIQ_PUMP_TRACKS == NPIQ_MIX_TRACKS ? 1 : -1];

/* once a call, from the render through NPIQ_FAR: XIP on the FM-1 with the block's functions it calls (the 05-04
 * checkpoint: RAM code over its line; app/npiq/fm1.toml ram_code_allow npiq_render) */
static NPIQ_NOINLINE void pump_take(npiq_engine *e)
{
    volatile npiq_word *in = (volatile npiq_word *)&e->pump_in;
    const npiq_word *src = (const npiq_word *)&e->pat[e->live & 1u].pump;
    uint32_t i, d = 0, q = e->pump_hit_req, ack = e->pump_hit_ack;
    uint8_t a[NPIQ_PUMP_TRACKS];
    for (i = 0; i < PUMP_WORDS; i++)
        d |= in[i] ^ src[i];
    if (d != 0u) {
        for (i = 0; i < PUMP_WORDS; i++)
            in[i] = src[i];
        npiq_pump_set(&e->pump, &e->pump_in);
    }
    pump_amounts(e, a);
    if ((npiq_pump_targets(&e->pump, e->pump_in.depth, a) | d) != 0u)
        e->pump_applies = e->pump_applies + 1u;
    if (q != ack) {                        /* manual hits since the last call: one hit (merged: ack - hits) */
        e->pump_hits = e->pump_hits + 1u;
        e->pump_hit_ack = q;
        npiq_pump_hit(&e->pump);
    }
}

/* at init: the pattern's blocks in force at once (no ramp); the buses are zeros (the engine was zeroed). Not the
 * audio path: the mix's RAM code is called through NPIQ_FAR, as the pools' set-up is */
static void signal_init(npiq_engine *e)
{
    volatile npiq_word *in = (volatile npiq_word *)e->signal_in;
    const npiq_word *src = (const npiq_word *)e->pat[0].signal;
    uint32_t i, t, on = 0;
    for (i = 0; i < SIGNAL_WORDS; i++)
        in[i] = src[i];
    for (t = 0; t < NPIQ_MIX_TRACKS; t++) {
        NPIQ_FAR(npiq_mix_set)(&e->mixch[t], &e->signal_in[t], 1u);
        on |= NPIQ_FAR(npiq_mix_sends)(&e->mixch[t]);
    }
    e->sends_on = on;
}

void npiq_init(npiq_engine *e, uint32_t seed)
{
    e->mode = NPIQ_MODE_PROBE;
    npiq_probe_init(&e->probe, seed);
}

void npiq_init_instrument(npiq_engine *e, uint32_t seed, uint32_t bpm100, const npiq_pattern *p)
{
    uint32_t t;
    zero(e, (uint32_t)sizeof *e);
    e->mode = NPIQ_MODE_INSTRUMENT;
    e->seed = seed;
    npiq_probe_init(&e->probe, seed);
    if (p) {
        npiq_pattern_copy(&e->pat[0], p);
        npiq_pattern_copy(&e->pat[1], p);
    } else {
        npiq_pattern_init(&e->pat[0]);
        npiq_pattern_init(&e->pat[1]);
    }
    npiq_seq_init(&e->seq, &e->pat[0], bpm100);
    npiq_kit_init(&e->kit, seed);
    npiq_kit_use(&e->kit, e->pat[0].kit);
    /* the pool is RAM code on the FM-1 (its set-up with it: it shares the audio path's helpers) */
    npiq_tuning_bank_init(&e->bank);       /* the user tables at 12-TET (plan 04-09; tables 0-7 never read it) */
    npiq_tuning_bank_init(&e->bank_in);
    NPIQ_FAR(npiq_fm_init)(&e->fm, NPIQ_ENGINE_FM_VOICES, &npiq_fm_factory[NPIQ_FM_P_OFF], &e->bank, seed);
    /* the CLOUD pool, seeded once from the engine's seed (its phases and DRIFT walks run on across stops and starts,
     * as the FM's: plan 04-06, docs/CORE.md "CLOUD TRACK"); the engine's tuning bank, as the FM's */
    NPIQ_FAR(npiq_cloud_init)(&e->cloud, NPIQ_ENGINE_CLOUD_VOICES, &npiq_cloud_factory[NPIQ_CLOUD_P_OFF], &e->bank,
                              seed);
    /* the pools read the PITCH blocks the engine last applied (zero: own 0, the patch's pitch) */
    NPIQ_FAR(npiq_fm_set_pitch)(&e->fm, &e->pitch_in[0]);
    NPIQ_FAR(npiq_cloud_set_pitch)(&e->cloud, &e->pitch_in[1]);
    e->fm_cur = &npiq_fm_factory[NPIQ_FM_P_OFF];       /* the sound blocks in force: own 0 (zeroed above) */
    e->cloud_cur = &npiq_cloud_factory[NPIQ_CLOUD_P_OFF];
    e->fm_r.seq = &e->seq;
    e->fm_r.track = NPIQ_TRACK_FM;
    e->cloud_r.seq = &e->seq;
    e->cloud_r.track = NPIQ_TRACK_CLOUD;
    for (t = 0; t < NPIQ_TRACKS; t++)
        e->playhead[t] = NPIQ_PLAYHEAD_NONE;
    for (t = 0; t < NPIQ_VOICES; t++)
        e->rico_k[t] = NPIQ_RICO_K_NONE;
    signal_init(e);
    npiq_limit_init(&e->lim);
    /* WEAR cleared, then the pattern's master block (in force from the first tick, frame 0) */
    npiq_wear_init(&e->wear);
    {
        volatile npiq_word *in = (volatile npiq_word *)&e->wear_in;
        const npiq_word *src = (const npiq_word *)&e->pat[0].master;
        uint32_t i;
        for (i = 0; i < (uint32_t)(sizeof e->wear_in / 4u); i++)
            in[i] = src[i];
    }
    NPIQ_FAR(npiq_wear_set)(&e->wear, &e->wear_in);
    /* the FX off, no lines (npiq_engine_fx_attach), then the pattern's FX block (in force at once from frame 0) */
    npiq_fx_init(&e->fx);
    {
        volatile npiq_word *in = (volatile npiq_word *)&e->fx_in;
        const npiq_word *src = (const npiq_word *)&e->pat[0].fx;
        uint32_t i;
        for (i = 0; i < (uint32_t)(sizeof e->fx_in / 4u); i++)
            in[i] = src[i];
    }
    NPIQ_FAR(npiq_fx_set)(&e->fx, &e->fx_in, 1u);
    e->fx.tempo_now = e->seq.clock.inc;
    /* PUMP idle, then the pattern's block and amounts in force at once */
    npiq_pump_init(&e->pump);
    {
        volatile npiq_word *in = (volatile npiq_word *)&e->pump_in;
        const npiq_word *src = (const npiq_word *)&e->pat[0].pump;
        uint8_t a[NPIQ_PUMP_TRACKS];
        uint32_t i;
        for (i = 0; i < (uint32_t)(sizeof e->pump_in / 4u); i++)
            in[i] = src[i];
        npiq_pump_set(&e->pump, &e->pump_in);
        pump_amounts(e, a);
        npiq_pump_targets_now(&e->pump, e->pump_in.depth, a);
    }
}

uint32_t npiq_engine_tape_attach(npiq_engine *e, npiq_tape *t, int16_t *line, uint32_t n)
{
    uint32_t got = t ? npiq_tape_attach(t, line, n) : 0u;
    e->tape = got ? t : 0;
    return got;
}

uint32_t npiq_engine_fx_attach(npiq_engine *e, int16_t *echo, uint32_t echo_len, int16_t *rev, uint32_t rev_len)
{
    uint32_t got = npiq_fx_attach(&e->fx, echo, echo_len, rev, rev_len);
    NPIQ_FAR(npiq_fx_set)(&e->fx, &e->fx_in, 1u);   /* the block again: which returns can sound depends on the lines */
    return got;
}

/* ---- the render's side ---- */

/* a published pattern becomes the live one: a pointer swap, then the acknowledgement (one word) */
NPIQ_INLINE void take_pattern(npiq_engine *e)
{
    uint32_t pub = e->published;
    if (pub != e->ack) {
        uint32_t l = e->live ^ 1u;
        NPIQ_BARRIER();
        e->seq.pat = &e->pat[l];
        npiq_kit_use(&e->kit, e->pat[l].kit);
        e->live = l;
        NPIQ_BARRIER();
        e->ack = pub;
    }
}

/* ---- note routing: the FM TRACK (plan 04-03) and the CLOUD TRACK (plan 04-06); docs/CORE.md, "Note routing" ---- */

NPIQ_INLINE uint32_t own_get(const uint32_t *m, uint32_t n) { return (m[(n >> 5) & 3u] >> (n & 31u)) & 1u; }
NPIQ_INLINE void own_set(uint32_t *m, uint32_t n) { m[(n >> 5) & 3u] |= 1u << (n & 31u); }
NPIQ_INLINE void own_clr(uint32_t *m, uint32_t n) { m[(n >> 5) & 3u] &= ~(1u << (n & 31u)); }

/* The routing is out of line, each loop in its own small function, so tools/cost/render_cost.py estimates every
 * part alone with its own bound and composes them (docs/BUDGETS.md, "FM in the render", "CLOUD in the render"). One
 * copy serves both TRACKS: each passes its own npiq_route. */

/* the pending gate off of note n: its index, or NPIQ_ENGINE_FM_PENDING */
static NPIQ_HOT NPIQ_NOINLINE uint32_t off_find(const npiq_route *r, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < r->n_off; i++)
        if (r->off_note[i] == n)
            break;
    return i;
}

static NPIQ_HOT NPIQ_NOINLINE void off_drop(npiq_route *r, uint32_t i)
{
    uint32_t k;
    for (k = i + 1u; k < r->n_off; k++) {   /* keeps the order (offs due at one sample stay in insertion order) */
        r->off_left[k - 1u] = r->off_left[k];
        r->off_note[k - 1u] = r->off_note[k];
    }
    r->n_off--;
}

/* the owners and the pending gates forgotten (no loop: a loop of zero stores may become a memset call, and core/
 * links no libc) */
NPIQ_INLINE void route_forget(npiq_route *r)
{
    r->n_off = 0;
    r->live_own[0] = r->live_own[1] = r->live_own[2] = r->live_own[3] = 0;
}

/* a stop: the sequencer's notes get their gate offs at the first chunk's sample 0 (released, as a gate ends); live
 * ones sound on until their key-up (entries past n_off are unused: all 4 zeroed, no loop) */
typedef char npiq_engine_pending_4[NPIQ_ENGINE_FM_PENDING == 4u ? 1 : -1];
NPIQ_INLINE void route_stop(npiq_route *r)
{
    r->off_left[0] = r->off_left[1] = r->off_left[2] = r->off_left[3] = 0;
}

/* The FM TRACK at a call's start, after the transport and a panic. A stop: route_stop. A panic: the pool fades out
 * over 32 samples, with the KIT. Then a factory patch asked for by the UI (RT-01, RT-02: at most once a call); a
 * change of play mode stops every voice (npiq_fm_set_patch), so the owners and gates go with them. */
/* the live pattern's PITCH block for a pitched TRACK against the one last applied (plan 04-07): when it differs, it
 * is copied over (field by field: no memcpy) and 1 is returned. A fixed compare, no pass over the pattern. */
static NPIQ_HOT NPIQ_NOINLINE uint32_t pitch_take(npiq_engine *e, uint32_t track, npiq_track_pitch *in)
{
    const npiq_track_pitch *tp = &e->pat[e->live & 1u].trk[track].slot.pitch;
    if (npiq_track_pitch_same(tp, in))
        return 0;
    in->own = tp->own;
    in->table = tp->table;
    in->ref = tp->ref;
    in->drift_depth = tp->drift_depth;
    in->vib_depth = tp->vib_depth;
    in->spread = tp->spread;
    in->cents = tp->cents;
    in->drift_rate = tp->drift_rate;
    in->glide_ms = tp->glide_ms;
    in->vib_rate = tp->vib_rate;
    in->vib_delay_ms = tp->vib_delay_ms;
    e->pitch_applies = e->pitch_applies + 1u;
    return 1;
}

#define FM_SOUND_WORDS ((uint32_t)(sizeof(npiq_fm_sound) / 4u))
#define CLOUD_SOUND_WORDS ((uint32_t)(sizeof(npiq_cloud_sound) / 4u))
typedef char npiq_sound_words[sizeof(npiq_fm_sound) % 4u == 0u && sizeof(npiq_cloud_sound) % 4u == 0u ? 1 : -1];

/* the live pattern's sound block against the engine's copy (plan 04-08): a fixed compare of every word (no early
 * exit: the same cost each call); when they differ the copy takes it (volatile stores: not a memcpy call) and 1 is
 * returned */
static NPIQ_HOT NPIQ_NOINLINE uint32_t sound_take(npiq_engine *e, volatile npiq_word *in, const npiq_word *src,
                                                  uint32_t words)
{
    uint32_t i, d = 0;
    for (i = 0; i < words; i++)
        d |= in[i] ^ src[i];
    if (d == 0u)
        return 0;
    for (i = 0; i < words; i++)
        in[i] = src[i];
    e->sound_applies = e->sound_applies + 1u;
    return 1;
}

/* the user TUNING tables (plan 04-09): a published bank is copied whole into the render's, a word at a time (volatile
 * stores: not a memcpy call), then acknowledged. One compare a call when nothing changed; 48 words at most. Before the
 * pools run, so a note in this call hears it */
#define BANK_WORDS ((uint32_t)(sizeof(npiq_tuning_bank) / 4u))
typedef char npiq_bank_words[sizeof(npiq_tuning_bank) % 4u == 0u ? 1 : -1];

static NPIQ_HOT NPIQ_NOINLINE void bank_take(npiq_engine *e)
{
    uint32_t q = e->bank_req, i;
    const volatile npiq_word *src;
    volatile npiq_word *dst;
    if (q == e->bank_ack)
        return;
    NPIQ_BARRIER();                        /* the request read before the bank it publishes */
    src = (const volatile npiq_word *)&e->bank_in;
    dst = (volatile npiq_word *)&e->bank;
    for (i = 0; i < BANK_WORDS; i++)
        dst[i] = src[i];
    e->bank_takes = e->bank_takes + 1u;
    NPIQ_BARRIER();                        /* the copy done before bank_in is handed back */
    e->bank_ack = q;
}

/* Then the TRACK's sound and PITCH blocks, when the live pattern's differ from those in force (at most once a call:
 * plans 04-07, 04-08). The patch in force: the sound block's own patch with own 1 (it wins over a factory request,
 * which is remembered for own 0), else the factory patch chosen. A new patch, or an edit of the own patch, is one
 * set_patch (it re-applies the PITCH block over it); else a PITCH change alone is one set_pitch. A change of play
 * mode stops the voices (npiq_fm_set_patch), so the owners and gates go with them. */
static NPIQ_HOT NPIQ_NOINLINE void fm_begin(npiq_engine *e, uint32_t stopped, uint32_t panicked)
{
    uint32_t want = e->fm_patch_req, pc, sc;
    const npiq_fm_patch *np;
    if (panicked) {
        npiq_fm_all_off(&e->fm);
        route_forget(&e->fm_r);
    } else if (stopped) {
        route_stop(&e->fm_r);
    }
    pc = pitch_take(e, NPIQ_TRACK_FM, &e->pitch_in[0]);
    sc = sound_take(e, (volatile npiq_word *)&e->fm_sound_in, (const npiq_word *)&e->pat[e->live & 1u].fm_sound,
                    FM_SOUND_WORDS);
    if (want < NPIQ_FM_FACTORY)
        e->fm_patch = want;
    np = e->fm_sound_in.own ? &e->fm_sound_in.patch : &npiq_fm_factory[e->fm_patch];
    if (np != e->fm_cur || (sc && e->fm_sound_in.own)) {
        if (np->mode != e->fm.mode)
            route_forget(&e->fm_r);
        npiq_fm_set_patch(&e->fm, np);
        e->fm_cur = np;
    } else if (pc) {
        npiq_fm_set_pitch(&e->fm, &e->pitch_in[0]);
    }
}

/* The CLOUD TRACK at a call's start, as the FM's: a stop releases the sequencer's notes, a panic fades the pool out.
 * Then the sound and PITCH blocks and a factory patch asked for, as the FM's (at most once a call, only when it
 * changed: RT-02 of 04-04): voices take a new patch at their next note, so a change never cuts a sounding note
 * (npiq_cloud_set_patch). */
static NPIQ_HOT NPIQ_NOINLINE void cloud_begin(npiq_engine *e, uint32_t stopped, uint32_t panicked)
{
    uint32_t want = e->cloud_patch_req, pc, sc;
    const npiq_cloud_patch *np;
    if (panicked) {
        NPIQ_CLOUD_FAR(npiq_cloud_all_off)(&e->cloud);
        route_forget(&e->cloud_r);
    } else if (stopped) {
        route_stop(&e->cloud_r);
    }
    pc = pitch_take(e, NPIQ_TRACK_CLOUD, &e->pitch_in[1]);   /* the PITCH block, as the FM's */
    sc = sound_take(e, (volatile npiq_word *)&e->cloud_sound_in, (const npiq_word *)&e->pat[e->live & 1u].cloud_sound,
                    CLOUD_SOUND_WORDS);
    if (want < NPIQ_CLOUD_FACTORY)
        e->cloud_patch = want;
    np = e->cloud_sound_in.own ? &e->cloud_sound_in.patch : &npiq_cloud_factory[e->cloud_patch];
    if (np != e->cloud_cur || (sc && e->cloud_sound_in.own)) {
        NPIQ_CLOUD_FAR(npiq_cloud_set_patch)(&e->cloud, np);
        e->cloud_cur = np;
    } else if (pc) {
        NPIQ_CLOUD_FAR(npiq_cloud_set_pitch)(&e->cloud, &e->pitch_in[1]);
    }
}

/* both pools at a call's start (one call from the render, as pools_chunk) */
static NPIQ_HOT NPIQ_NOINLINE void pools_begin(npiq_engine *e, uint32_t stopped, uint32_t panicked)
{
    fm_begin(e, stopped, panicked);
    cloud_begin(e, stopped, panicked);
}

/* returns 1 at a stop */
NPIQ_INLINE uint32_t take_transport(npiq_engine *e)
{
    uint32_t want = e->play_req != 0u, t;
    if (want == e->playing) {
        e->start_tick = 0;                 /* a start at a tick while playing: nothing to start (plan 07-04) */
        return 0;
    }
    if (want) {
        if (e->start_tick)                 /* a start at a tick (plan 07-04, an SPP): XIP, once a start */
            NPIQ_FAR(npiq_seq_restart_at)(&e->seq, e->start_tick);
        else
            npiq_seq_restart(&e->seq);
        e->start_tick = 0;
        npiq_kit_reseed(&e->kit, e->seed);
        for (t = 0; t < NPIQ_VOICES; t++)
            e->rico_k[t] = NPIQ_RICO_K_NONE;
    } else {
        NPIQ_FAR(npiq_seq_stop)(&e->seq);      /* XIP: once per stop */
        for (t = 0; t < NPIQ_TRACKS; t++)
            e->playhead[t] = NPIQ_PLAYHEAD_NONE;
    }
    e->playing = want;
    return !want;
}

/* a panic (after take_transport, which has stopped the sequencer: npiq_panic lowers play_req first): every KIT
 * sound fades out over 32 samples (the FM and CLOUD pools' in fm_begin and cloud_begin); returns 1 at a panic */
NPIQ_INLINE uint32_t take_panic(npiq_engine *e)
{
    uint32_t p = e->panic_req;
    if (p == e->panic_ack)
        return 0;
    NPIQ_FAR(npiq_kit_silence)(&e->kit);   /* XIP: once per panic */
    npiq_fx_panic(&e->fx);                 /* the returns fade, then the lines clear (plan 05-03) */
    NPIQ_FAR(npiq_pump_panic)(&e->pump);   /* XIP; the envelope falls to 0 over 32 samples (plan 05-04) */
    e->note_tail = e->note_head;           /* notes pushed before the panic never sound */
    e->panic_ack = p;
    return 1;
}

/* the TRACK's PITCH DEVIATION (plan 07-01), cents: from the live pattern the sequencer reads (the same one pitch_take
 * compared at the call's start, so a note's pitch and its pool's npiq_pmod offset agree) */
NPIQ_INLINE int32_t route_cents(const npiq_route *r)
{
    int32_t c = r->seq->pat->trk[r->track].slot.pitch.cents;
    /* clamped as the npiq_pmod's copy is (npiq_pmod_cfg_clamp), whatever wrote the pattern */
    return c < -NPIQ_PITCH_CENTS_MAX ? -NPIQ_PITCH_CENTS_MAX : (c > NPIQ_PITCH_CENTS_MAX ? NPIQ_PITCH_CENTS_MAX : c);
}

/* a note from the keys on the FM or CLOUD TRACK: a note-on, or with velocity 0 a key-up, at offset 0 of the first
 * chunk (plans 04-03, 04-06); 0 if NPIQ_ENGINE_FM_LIVE_MAX are taken already (it waits for the next call) */
static NPIQ_HOT NPIQ_NOINLINE uint32_t route_live(npiq_route *r, const npiq_note *q)
{
    npiq_vev *f;
    if (r->nlive >= NPIQ_ENGINE_FM_LIVE_MAX)
        return 0;
    f = &r->live[r->nlive];
    f->offset = 0;
    f->type = (uint8_t)(q->vel == 0u ? NPIQ_VEV_OFF : NPIQ_VEV_ON);
    f->note = (uint8_t)(q->note & 127u);
    f->vel = (uint8_t)(q->vel > 127u ? 127u : q->vel);
    f->pad = (uint8_t)(q->id >> 31);       /* the MIDI-in mark (plan 07-03), for the MIDI tap only */
    f->cents = 0;                          /* a live note has no rise (the TRACK's cents: route_put, plan 07-01) */
    r->nlive++;
    return 1;
}

/* a key's note on TRACK t (1..3) to its pool's route: 0 if it must wait (that route's live notes are full); TRACK 4
 * has no pool (1: taken, silent here: its slice is the push's key word, plan 06-02). One call from the render: what the CLOUD adds is counted as the CLOUD's own
 * code (make cost) */
static NPIQ_HOT NPIQ_NOINLINE uint32_t pools_live(npiq_engine *e, const npiq_note *q, uint32_t t)
{
    if (t == NPIQ_TRACK_FM)
        return route_live(&e->fm_r, q);
    if (t == NPIQ_TRACK_CLOUD)
        return route_live(&e->cloud_r, q);
    return 1;
}

/* the live notes, at a call start (after the pattern, the transport and a panic): in push order, at most
 * NPIQ_NOTE_PER_CALL notes (any TRACK) and one per KIT voice; the first that must wait stops the take (later ones wait too). A KIT note
 * becomes a hit at offset 0 of the first chunk and ends its voice's ball, as a step's hit does. Each taken note's stamp
 * goes back; with the stamp ring full it is counted lost. Bounded by the queue's size, whatever the UI wrote. */
NPIQ_INLINE void take_notes(npiq_engine *e)
{
    uint32_t head = e->note_head, tail = e->note_tail, used = 0, k, taken = 0;
    e->nlive = 0;                          /* (each route's nlive is 0 here: route_chunk empties it every chunk) */
    if (head == tail)
        return;
    NPIQ_BARRIER();                        /* the entries before the index that published them */
    for (k = 0; k < NPIQ_NOTE_QUEUE && tail != head && taken < NPIQ_NOTE_PER_CALL; k++) {
        const npiq_note *q = &e->note_q[tail & (NPIQ_NOTE_QUEUE - 1u)];
        uint32_t t = q->track & 3u, inst = q->inst & (NPIQ_KIT_INSTR - 1u), sh = e->stamp_head;
        if (t == NPIQ_TRACK_KIT) {
            npiq_event *ev = &e->ev[e->nlive];   /* ev is free until the first chunk */
            if (used & (1u << inst))
                break;
            used |= 1u << inst;
            ev->offset = 0;
            ev->track = (uint8_t)t;
            ev->inst = (uint8_t)inst;
            ev->note = q->note;
            ev->vel = (uint8_t)(q->vel < 1u ? 1u : (q->vel > 127u ? 127u : q->vel));
            ev->step = (uint8_t)(0xFFu - (q->id >> 31));   /* 0xFF; 0xFE: it came in by MIDI (plan 07-03) */
            ev->bounce = 0;
            ev->cents = 0;
            ev->dev = 0;
            e->nlive++;
            npiq_seq_cut_ball(&e->seq, inst);
            e->rico_k[inst] = 0;           /* the voice's last sound is this hit (its ball is cut) */
        } else {
            if (!pools_live(e, q, t))
                break;
            if (q->vel == 0u)              /* a key-up (TRACKS 1-3) records nothing: no stamp */
                goto next;
        }
        if (sh - e->stamp_tail >= NPIQ_NOTE_QUEUE) {
            e->stamp_lost = e->stamp_lost + 1u;
        } else {
            npiq_note_stamp *st = &e->stamp_q[sh & (NPIQ_NOTE_QUEUE - 1u)];
            st->id = q->id;
            st->track = (uint8_t)t;
            st->inst = (uint8_t)inst;
            st->note = q->note;
            st->playing = (uint8_t)(e->playing != 0u);
            if (e->playing) {
                npiq_where w;
                npiq_seq_where(&e->seq, t, &w);
                st->pos = w.pos;
                st->len = w.len;
                st->div = w.div;
                st->dev = w.dev;
                st->half = w.half;
            } else {
                st->pos = 0;
                st->len = 0;
                st->div = 0;
                st->dev = 0;
                st->half = 0;
            }
            st->pad = 0;
            NPIQ_BARRIER();                /* the stamp before the index that publishes it */
            e->stamp_head = sh + 1u;
        }
    next:
        tail++;
        taken++;
    }
    NPIQ_BARRIER();                        /* done reading the entries before handing them back */
    e->note_tail = tail;
}

/* put one event into the chunk's list (at most NPIQ_ENGINE_ROUTE_EV_MAX: the bound holds by construction,
 * NPIQ_ENGINE_FM_LIVE_MAX; past it only after a tempo jump, counted). A note-on carries the TRACK's cents (plan
 * 07-01) on top of its rise */
NPIQ_INLINE uint32_t route_put(npiq_route *r, uint32_t nf, uint32_t off, uint32_t type, uint32_t note, uint32_t vel,
                               int32_t cents)
{
    npiq_vev *f;
    if (nf >= NPIQ_ENGINE_ROUTE_EV_MAX) {
        r->dropped = r->dropped + 1u;
        return nf;
    }
    f = &r->ev[nf];
    f->offset = (uint16_t)off;
    f->type = (uint8_t)type;
    f->note = (uint8_t)note;
    f->vel = (uint8_t)vel;
    f->pad = 0;
    f->cents = (int16_t)cents;
    if (type == NPIQ_VEV_ON) {
        f->cents = (int16_t)(cents + route_cents(r));
        r->notes = r->notes + 1u;
    }
    return nf + 1u;
}

/* the gate offs due before sample `before` of this chunk (all of them: before = m), in time order (ties: the order
 * they were set). A pending gate is the sequencer's hold on its note: a key-down on the note drops it (the note is the
 * key's from then on), so every gate off here releases a note the sequencer still holds */
static NPIQ_HOT NPIQ_NOINLINE uint32_t route_offs_until(npiq_route *r, uint32_t nf, uint32_t before)
{
    for (;;) {
        uint32_t i, best = NPIQ_ENGINE_FM_PENDING, n;
        for (i = 0; i < r->n_off; i++)
            if (r->off_left[i] < before && (best == NPIQ_ENGINE_FM_PENDING || r->off_left[i] < r->off_left[best]))
                best = i;
        if (best == NPIQ_ENGINE_FM_PENDING)
            return nf;
        n = r->off_note[best];
        nf = route_put(r, nf, r->off_left[best], NPIQ_VEV_OFF, n, 0, 0);
        off_drop(r, best);
    }
}

/* one of the sequencer's note-ons on the TRACK (at most NPIQ_ENGINE_FM_SEQ_MAX a chunk): the gate offs strictly
 * before it, the note, its own gate (*gate: fetched once a chunk) */
static NPIQ_HOT NPIQ_NOINLINE uint32_t route_seq_note(npiq_route *r, uint32_t nf, const npiq_event *ev, uint32_t *gate)
{
    uint32_t n = ev->note & 127u, i;
    nf = route_offs_until(r, nf, ev->offset);   /* offs strictly before the note (a tie: the note first)... */
    if (own_get(r->live_own, n))           /* a live note held there: retrigger it, it stays live */
        return route_put(r, nf, ev->offset, NPIQ_VEV_ON, n, ev->vel, ev->cents);
    if (*gate == 0u)
        *gate = npiq_seq_gate(r->seq, r->track);
    i = off_find(r, n);                    /* a retrigger: its old gate goes, the new one counts from here */
    if (i < r->n_off)
        off_drop(r, i);
    nf = route_put(r, nf, ev->offset, NPIQ_VEV_ON, n, ev->vel, ev->cents);   /* rise: the sequencer's k x rise */
    if (r->n_off < NPIQ_ENGINE_FM_PENDING) {
        r->off_left[r->n_off] = ev->offset + *gate;
        r->off_note[r->n_off] = (uint8_t)n;
        r->n_off++;
    } else {                               /* no room: released at once (counted; the proof says it cannot happen) */
        nf = route_put(r, nf, ev->offset, NPIQ_VEV_OFF, n, 0, 0);
        r->offs_forced = r->offs_forced + 1u;
    }
    return nf;
}

/* a TRACK's chunk: its events in time order into r->ev, for one call of its pool's render; returns their count.
 * Order at one sample: a note-on before a gate off (a mono patch glides across back-to-back steps; plan 04-03). The
 * live notes (first chunk only) come at offset 0, before the sequencer's. */
static NPIQ_HOT NPIQ_NOINLINE uint32_t route_chunk(npiq_route *r, const npiq_event *evs, uint32_t m, uint32_t ne,
                                                   uint32_t t)
{
    uint32_t nf = 0, k, i, gate = 0;

    for (k = 0; k < r->nlive; k++) {       /* live notes: ownership moves to live; a key-up releases only its own */
        const npiq_vev *l = &r->live[k];
        uint32_t n = l->note, was = nf;
        if (l->type == NPIQ_VEV_ON) {
            i = off_find(r, n);
            if (i < r->n_off)
                off_drop(r, i);
            own_set(r->live_own, n);
            nf = route_put(r, nf, 0, NPIQ_VEV_ON, n, l->vel, 0);
        } else if (own_get(r->live_own, n)) {
            own_clr(r->live_own, n);
            nf = route_put(r, nf, 0, NPIQ_VEV_OFF, n, 0, 0);
        }
        if (nf != was)                     /* the MIDI-in mark (plan 07-03), for the MIDI tap only */
            r->ev[was].pad = l->pad;
    }
    r->nlive = 0;
    for (k = 0; k < ne; k++)               /* the sequencer's events on this TRACK, in order (offsets non-decreasing) */
        if (evs[k].track == t)
            nf = route_seq_note(r, nf, &evs[k], &gate);
    nf = route_offs_until(r, nf, m);       /* ...and the rest of this chunk's */
    for (i = 0; i < r->n_off; i++)         /* the gates still pending count down a chunk */
        r->off_left[i] -= m;
    r->nev = nf;
    return nf;
}

/* the FM TRACK's chunk (plan 04-03): its events, one npiq_fm_render call, its sound into the bus after the KIT's
 * (its gains and sends: plan 05-01; o is all zeros when the pool renders: init, then zeroed by npiq_mix_mono) */
static NPIQ_HOT NPIQ_NOINLINE void fm_chunk(npiq_engine *e, float *mix, uint32_t m, uint32_t ne, uint32_t duck,
                                         const npiq_pump_mask pm)
{
    uint32_t nf = route_chunk(&e->fm_r, e->ev, m, ne, NPIQ_TRACK_FM);
    npiq_fm_render(&e->fm, e->fm_r.ev, nf, m, e->fm_r.out);
    if (duck & (1u << NPIQ_TRACK_FM))      /* PUMP before the mix: the sends are ducked with it (plan 05-04) */
        npiq_pump_duck(&e->pump, pm, e->fm_r.out, m, 0u, NPIQ_TRACK_FM);
    npiq_mix_mono(&e->mixch[NPIQ_TRACK_FM], e->fm_r.out, mix, m, e->sends_on, e->send_echo, e->send_rev);
}

/* the CLOUD TRACK's chunk (plan 04-06): the same, after the FM's */
static NPIQ_HOT NPIQ_NOINLINE void cloud_chunk(npiq_engine *e, float *mix, uint32_t m, uint32_t ne, uint32_t duck,
                                            const npiq_pump_mask pm)
{
    uint32_t nf = route_chunk(&e->cloud_r, e->ev, m, ne, NPIQ_TRACK_CLOUD);
    NPIQ_CLOUD_FAR(npiq_cloud_render)(&e->cloud, e->cloud_r.ev, nf, m, e->cloud_r.out);
    if (duck & (1u << NPIQ_TRACK_CLOUD))
        npiq_pump_duck(&e->pump, pm, e->cloud_r.out, m, 0u, NPIQ_TRACK_CLOUD);
    npiq_mix_mono(&e->mixch[NPIQ_TRACK_CLOUD], e->cloud_r.out, mix, m, e->sends_on, e->send_echo, e->send_rev);
}

/* both pools' chunks, FM then CLOUD (one call from the render: what the CLOUD adds to the call is counted in the
 * CLOUD's own code, make cost) */
static NPIQ_HOT NPIQ_NOINLINE void pools_chunk(npiq_engine *e, float *mix, uint32_t m, uint32_t ne, uint32_t duck,
                                            const npiq_pump_mask pm)
{
    fm_chunk(e, mix, m, ne, duck, pm);
    cloud_chunk(e, mix, m, ne, duck, pm);
}

/* PUMP's key events at a chunk's sample 0 that are not in ev: the FM or CLOUD key's live note-ons (first chunk only:
 * the route empties its live notes there) */
static NPIQ_HOT NPIQ_NOINLINE uint32_t pump_live0(const npiq_engine *e)
{
    const npiq_route *r = e->pump.key == NPIQ_PUMP_KEY_FM ? &e->fm_r
                        : (e->pump.key == NPIQ_PUMP_KEY_CLOUD ? &e->cloud_r : 0);
    uint32_t k, on = 0;
    if (r)
        for (k = 0; k < r->nlive; k++)
            on |= r->live[k].type == NPIQ_VEV_ON;
    return on;
}

/* the bus after the KIT's voices (plan 05-01): the KIT's level, pan and sends (first on the bus, so it sets the send
 * buses), the pools added, the FX returns (plan 05-03), WEAR (plan 05-02), then the master limiter on the dry bus. One call from the chunk, so the render's own loop
 * keeps its registers (make cost counts this function's own code in the MIX line) */
/* the SIGNAL screen's scope (plan 05-05, docs/CORE.md "Scope"): the chunk's frames scope_ph, scope_ph + DECIM, ...
 * as saturated int16 mono, into the clean half (which 0, before WEAR) or the worn half (which 1, after the limiter).
 * Both calls of a chunk take the same frames; the worn call then advances the index and carries the phase to the next
 * chunk, so the frames taken are the same under any block split. XIP (not NPIQ_HOT): bus_chunk reaches it only
 * through NPIQ_FAR, and only while the scope is on (app/npiq/fm1.toml ram_code_allow bus_chunk). */
typedef char npiq_scope_pow2[(NPIQ_SCOPE_LEN & (NPIQ_SCOPE_LEN - 1u)) == 0u &&
                             (NPIQ_SCOPE_DECIM & (NPIQ_SCOPE_DECIM - 1u)) == 0u ? 1 : -1];

/* a frame of the bus as mono int16: (L + R) / 2 at full scale 32768, saturated as the echo's line, NaN as 0 */
NPIQ_INLINE int16_t scope_q(const float *mix, uint32_t f)
{
    float s = (mix[2u * f] + mix[2u * f + 1u]) * 16384.0f;
    if (!(s == s))                       /* NaN: 0 (the cast would be undefined) */
        s = 0.0f;
    else if (s > 32767.0f)
        s = 32767.0f;
    else if (s < -32767.0f)
        s = -32767.0f;
    return (int16_t)(int32_t)s;
}

/* which 0 (before WEAR): the chunk's clean frames into the scratch. which 1 (after the limiter): each frame's
 * |worn - clean| against the group's best so far; a group's DECIM-th frame writes its best frame's pair. A group runs
 * across chunks (k, br, bc, bw carried), so the entries are the same at any chunk split (plan 05-07, D2) */
static NPIQ_NOINLINE void scope_tap(npiq_scope *sc, const float *mix, uint32_t m, uint32_t which)
{
    uint32_t n, k, f, w = 0;
    int32_t br;
    int16_t bc, bw;
    if (!which) {
        for (f = 0; f < m; f++)
            sc->scratch[f] = scope_q(mix, f);
        return;
    }
    n = sc->n;
    k = sc->k;
    br = sc->br;
    bc = sc->bc;
    bw = sc->bw;
    for (f = 0; f < m; f++) {
        int16_t c = sc->scratch[f], v = scope_q(mix, f);
        int32_t r = (int32_t)v - (int32_t)c;
        r = r < 0 ? -r : r;
        if (k == 0u || r > br) {         /* strictly larger: the earliest on a tie */
            br = r;
            bc = c;
            bw = v;
        }
        if (++k == NPIQ_SCOPE_DECIM) {
            sc->clean[(n + w) & (NPIQ_SCOPE_LEN - 1u)] = bc;
            sc->worn[(n + w) & (NPIQ_SCOPE_LEN - 1u)] = bw;
            w++;
            k = 0;
        }
    }
    sc->k = k;
    sc->br = br;
    sc->bc = bc;
    sc->bw = bw;
    sc->ph = (NPIQ_SCOPE_DECIM - k) & (NPIQ_SCOPE_DECIM - 1u);
    sc->n = n + w;                       /* last: the index after the entries (the UI's torn-safe copy) */
}

/* loop: the frame of TRACK 4's loop start in the chunk (npiq_seq.tape_loop), or NPIQ_SEQ_NO_LOOP. The TAPE (plan
 * 06-01, docs/TAPE.md): its play pass after the pools (its chunk computed from the line before this chunk's record),
 * ducked and added as TRACK 4; its record pass on WEAR's output, before the limiter. XIP, through NPIQ_FAR */
static NPIQ_HOT NPIQ_NOINLINE void bus_chunk(npiq_engine *e, float *mix, uint32_t m, uint32_t ne, uint32_t loop)
{
    /* PUMP (plan 05-04): the chunk's key events, then each TRACK it ducks just before its mix call; the envelope
     * committed after the last */
    npiq_pump_mask pm;                     /* the chunk's key events: 32 B on the stack (the engine has no room) */
    uint32_t duck = npiq_pump_begin(&e->pump, pm, e->ev, ne, pump_live0(e), m);
    if (duck & (1u << NPIQ_TRACK_KIT))
        npiq_pump_duck(&e->pump, pm, mix, m, 1u, NPIQ_TRACK_KIT);
    /* the USB input (plan 07-04): weighted into the record's input (its crossfade) this chunk; TRACK 4's monitor
     * whenever a block is given (the platform plays the computer after the app only in a render without one) */
    uint32_t src = e->tape && (e->tape->src_a != 0.0f || e->tape->src_left), on;
    npiq_mix_stereo(&e->mixch[NPIQ_TRACK_KIT], mix, m, e->sends_on, e->send_echo, e->send_rev);
    pools_chunk(e, mix, m, ne, duck, pm);
    on = e->tape && NPIQ_FAR(npiq_tape_play)(e->tape, m, loop, e->ev, ne);   /* TRACK 4's events: slices (06-02) */
    if (e->tape && e->tape->ext)           /* the input added before TRACK 4's PUMP and strip */
        on = NPIQ_FAR(npiq_tape_monitor)(e->tape, m, on);
    if (on) {
        if (duck & (1u << NPIQ_TRACK_TAPE))
            npiq_pump_duck(&e->pump, pm, e->tape->out, m, 0u, NPIQ_TRACK_TAPE);
        npiq_mix_mono(&e->mixch[NPIQ_TRACK_TAPE], e->tape->out, mix, m, e->sends_on, e->send_echo, e->send_rev);
    } else {
        npiq_mix_skip(&e->mixch[NPIQ_TRACK_TAPE], m);   /* silent: nothing added (the bus bit for bit) */
    }
    npiq_pump_end(&e->pump, pm, m);
    npiq_fx_run(&e->fx, mix, e->send_echo, e->send_rev, m);
    if (e->scope && e->scope->on)        /* the SIGNAL screen's scope (plan 05-05): XIP, off unless shown */
        NPIQ_FAR(scope_tap)(e->scope, mix, m, 0u);
    npiq_wear_run(&e->wear, mix, m);
    if (src)
        NPIQ_FAR(npiq_tape_rec_src)(e->tape, mix, m);
    else if (e->tape)
        NPIQ_FAR(npiq_tape_rec)(e->tape, mix, m);
    if (e->tape && e->tape->ext)           /* the next chunk's frames of the outside block */
        e->tape->ext += 2u * m;
    npiq_limit(&e->lim, mix, m);
    if (e->scope && e->scope->on)
        NPIQ_FAR(scope_tap)(e->scope, mix, m, 1u);
}

/* the PITCH screen's words (plan 04-07): the FM's voices, once a call. A voice's DEVIATION = the pitch its next sample
 * takes minus the note's 12-TET pitch (TUNING offset + DRIFT + glide + vibrato + rise) */
static NPIQ_HOT NPIQ_NOINLINE void fm_words(npiq_engine *e)
{
    uint32_t i;
    for (i = 0; i < NPIQ_ENGINE_FM_VOICES; i++) {
        const npiq_fm_voice *v = &e->fm.v[i];
        float dev = npiq_vpitch_now(&v->pm) - 100.0f * ((float)v->note - 69.0f);
        e->pitch_word[0][i] = npiq_vpitch_word(v->note, v->on, npiq_vpitch_tenths(dev));
        e->pitch_drift[0][i] = npiq_vpitch_tenths(v->pm.drift_b);
    }
}

/* the CLOUD's: the note's pitch (its pmod has no DRIFT) plus its oscillators' mean DRIFT (the spread is symmetric
 * about 0 and the patch's tune is the sound's, so neither counts) */
typedef char npiq_cloud_words_osc2[NPIQ_CLOUD_OSC_MAX == 2u ? 1 : -1];   /* cloud_words' mean */

static NPIQ_HOT NPIQ_NOINLINE void cloud_words(npiq_engine *e)
{
    uint32_t i, k;
    for (i = 0; i < NPIQ_ENGINE_CLOUD_VOICES; i++) {
        const npiq_cloud_voice *v = &e->cloud.v[i];
        uint32_t n = v->n < 1u ? 1u : (v->n > NPIQ_CLOUD_OSC_MAX ? NPIQ_CLOUD_OSC_MAX : v->n);
        float d = 0.0f, dev;
        for (k = 0; k < n; k++)
            d += v->o[k].d;
        if (n == 2u)       /* the mean (NPIQ_CLOUD_OSC_MAX is 2: no table, no divide) */
            d *= 0.5f;
        dev = npiq_vpitch_now(&v->pm) + d - 100.0f * ((float)v->note - 69.0f);
        e->pitch_word[1][i] = npiq_vpitch_word(v->note, v->on, npiq_vpitch_tenths(dev));
        e->pitch_drift[1][i] = npiq_vpitch_tenths(d);
    }
}

/* both, at a call's end (one call from the render) */
static NPIQ_HOT NPIQ_NOINLINE void pools_words(npiq_engine *e)
{
    fm_words(e);
    cloud_words(e);
}

/* ---- the MIDI tap (plan 07-03, docs/CORE.md "MIDI tap") ----
 * XIP (not NPIQ_HOT): the render reaches it only through NPIQ_FAR, and only with a tap (app/npiq/fm1.toml
 * ram_code_allow npiq_render). It reads what the chunk already computed and writes only the tap. */

typedef char npiq_midi_ent_six[sizeof(npiq_midi_ent) == 6u ? 1 : -1];   /* plan 07-03 (a): 6 B an entry */
typedef char npiq_midi_pulse_pow2[(NPIQ_MIDI_TICKS_PER_PULSE & (NPIQ_MIDI_TICKS_PER_PULSE - 1u)) == 0u &&
                                  NPIQ_MIDI_TICKS_PER_PULSE * 24u == NPIQ_TICKS_PER_BEAT ? 1 : -1];

/* one entry, if there is room (a note on keeps keep entries free for the offs) */
static void tap_put(npiq_midi_tap *t, uint32_t frame, uint32_t kind, uint32_t note, uint32_t vel, int32_t semis)
{
    npiq_midi_ent *x;
    if (t->n >= t->cap || ((kind & NPIQ_MIDI_ON) && t->cap - t->n <= t->keep)) {
        if (kind & NPIQ_MIDI_ON)
            t->lost_on++;
        else
            t->lost_off++;
        return;
    }
    x = &t->e[t->n++];
    x->frame = (uint16_t)frame;
    x->kind = (uint8_t)kind;
    x->note = (uint8_t)note;
    x->vel = (uint8_t)vel;
    x->semis = (int8_t)semis;
}

/* the RICOCHET rise of a pool's note on, rounded to a semitone (half away from zero), within +-48 */
static int32_t tap_semis(int32_t cents)
{
    int32_t s = cents >= 0 ? (cents + 50) / 100 : -((50 - cents) / 100);
    return s > 48 ? 48 : (s < -48 ? -48 : s);
}

/* a pool's chunk events (r->ev[0..r->nev)) at offset at, from index *i (called only when there is one) */
static NPIQ_NOINLINE void tap_pool(npiq_midi_tap *t, const npiq_route *r, uint32_t track, uint32_t *i, uint32_t at,
                                   uint32_t base, int32_t tc)
{
    for (; *i < r->nev && r->ev[*i].offset == at; (*i)++) {
        const npiq_vev *f = &r->ev[*i];
        uint32_t kind = track | (f->pad ? NPIQ_MIDI_EXT : 0u);
        if (f->type == NPIQ_VEV_ON)
            tap_put(t, base + f->offset, kind | NPIQ_MIDI_ON, f->note, f->vel, tap_semis(f->cents - tc));
        else
            tap_put(t, base + f->offset, kind, f->note, 0, 0);
    }
}

/* the chunk's entries in frame order: at each frame the clock pulse first, then the KIT's and the TAPE's events (the
 * sequencer's order), the FM's, the CLOUD's. tick0: the clock's next tick before the chunk (the ticks fallen in it
 * are tick0 .. clock.tick - 1, at the chunk's own tempo) */
static NPIQ_NOINLINE void midi_tap_chunk(npiq_engine *e, uint32_t m, uint32_t ne, uint32_t tick0)
{
    npiq_midi_tap *t = e->mtap;
    const npiq_clock *c = &e->seq.clock;
    uint32_t base = t->pos, k = 0, fi = 0, ci = 0, nfm = e->fm_r.nev, ncl = e->cloud_r.nev;
    uint32_t pt = (tick0 + NPIQ_MIDI_TICKS_PER_PULSE - 1u) & ~(NPIQ_MIDI_TICKS_PER_PULSE - 1u);   /* next pulse tick */
    uint32_t po = m;                       /* its frame in the chunk (m: none in it) */
    int32_t tcf = route_cents(&e->fm_r), tcc = route_cents(&e->cloud_r);
    if (e->playing && (int32_t)(pt - c->tick) < 0)
        po = m - NPIQ_FAR(npiq_clock_samples_since)(c, c->tick - pt);
    for (;;) {
        uint32_t at = po;                  /* the next frame with something on it */
        if (k < ne && e->ev[k].offset < at)
            at = e->ev[k].offset;
        if (fi < nfm && e->fm_r.ev[fi].offset < at)
            at = e->fm_r.ev[fi].offset;
        if (ci < ncl && e->cloud_r.ev[ci].offset < at)
            at = e->cloud_r.ev[ci].offset;
        if (at >= m)
            break;
        if (po == at) {
            tap_put(t, base + at, NPIQ_MIDI_PULSE | (pt == 0u ? NPIQ_MIDI_START : 0u), 0, 0, 0);
            pt += NPIQ_MIDI_TICKS_PER_PULSE;
            po = m;
            if ((int32_t)(pt - c->tick) < 0)
                po = m - NPIQ_FAR(npiq_clock_samples_since)(c, c->tick - pt);
        }
        for (; k < ne && e->ev[k].offset == at; k++) {
            const npiq_event *v = &e->ev[k];
            uint32_t tr = v->track & NPIQ_MIDI_TRACK;
            if (tr != NPIQ_TRACK_KIT && tr != NPIQ_TRACK_TAPE)
                continue;                  /* the FM's and the CLOUD's come from their pools */
            tap_put(t, base + at, tr | NPIQ_MIDI_ON | (v->step == 0xFEu ? NPIQ_MIDI_EXT : 0u),
                    tr == NPIQ_TRACK_KIT ? v->inst : v->note, v->vel, 0);
        }
        if (fi < nfm && e->fm_r.ev[fi].offset == at)
            tap_pool(t, &e->fm_r, NPIQ_TRACK_FM, &fi, at, base, tcf);
        if (ci < ncl && e->cloud_r.ev[ci].offset == at)
            tap_pool(t, &e->cloud_r, NPIQ_TRACK_CLOUD, &ci, at, base, tcc);
    }
    t->pos = base + m;
}

/* one chunk (m <= NPIQ_ENGINE_CHUNK) of the instrument: the events, the KIT cut at each one, the output stage */
NPIQ_INLINE void instrument_chunk(npiq_engine *e, int32_t *lr, uint32_t m, float gain)
{
    float *mix = e->mix;
    uint32_t ne = e->nlive, nl = e->nlive, k, v;   /* this call's live hits are ev[0..nl) (first chunk only) */
    uint32_t loop = NPIQ_SEQ_NO_LOOP, tick0 = e->seq.clock.tick;   /* (the MIDI tap's pulses, plan 07-03) */

    e->nlive = 0;
    e->live_hits += nl;
    if (e->playing) {
        ne += npiq_seq_block(&e->seq, m, &e->ev[nl], NPIQ_ENGINE_EV_MAX - nl);
        loop = e->seq.tape_loop;
    }
    for (k = nl; k < ne; k++) {                /* the words the UI reads (the sequencer's events) */
        const npiq_event *ev = &e->ev[k];
        if (ev->bounce == 0u)
            e->playhead[ev->track] = ev->step;
        e->rico_k[ev->track == NPIQ_TRACK_KIT ? (ev->inst & (NPIQ_KIT_INSTR - 1u)) : NPIQ_KIT_INSTR + ((ev->track - 1u) & 3u)]
            = ev->bounce;
        if (ev->track == NPIQ_TRACK_KIT) {
            e->kit_dev = ev->dev;
            e->inst_dev[ev->inst & (NPIQ_KIT_INSTR - 1u)] = ev->dev;
            e->kit_hits = e->kit_hits + 1u;
            e->inst_hits[ev->inst & (NPIQ_KIT_INSTR - 1u)] = e->inst_hits[ev->inst & (NPIQ_KIT_INSTR - 1u)] + 1u;
        }
    }
    e->events += ne - nl;
    /* the KIT one voice at a time, in instrument order (each frame gets its voices added in the same order as one
     * frame at a time: the same result, bit for bit), each cut only at its own hits, and the open hat also where a
     * closed hat chokes it. The KIT's events are first sorted by voice (a stable counting sort, so same-sample ties
     * keep the sequencer's order): each voice then reads only its own */
    {
        uint8_t idx[2u * NPIQ_ENGINE_EV_MAX], first[NPIQ_KIT_INSTR + 1u];   /* each event at most twice: no overflow
                                                                             * whatever the events (a tempo jump) */
        uint32_t i;
        for (v = 0; v <= NPIQ_KIT_INSTR; v++)
            first[v] = 0;
        for (k = 0; k < ne; k++) {            /* how many each voice gets: first[v + 1] */
            const npiq_event *ev = &e->ev[k];
            if (ev->track != NPIQ_TRACK_KIT)
                continue;
            first[(ev->inst & 7u) + 1u]++;
            if (ev->inst == NPIQ_KIT_CHAT)
                first[NPIQ_KIT_OHAT + 1u]++;
        }
        for (v = 0; v < NPIQ_KIT_INSTR; v++)  /* where each voice's run starts */
            first[v + 1u] = (uint8_t)(first[v + 1u] + first[v]);
        {
            uint8_t at[NPIQ_KIT_INSTR];
            for (v = 0; v < NPIQ_KIT_INSTR; v++)
                at[v] = first[v];
            for (k = 0; k < ne; k++) {        /* each event into its voice's run; a closed hat's also as a choke */
                const npiq_event *ev = &e->ev[k];
                uint32_t w = ev->inst & 7u;
                if (ev->track != NPIQ_TRACK_KIT)
                    continue;
                if (w == NPIQ_KIT_CHAT || w == NPIQ_KIT_OHAT) {   /* the open hat's run keeps hits and chokes in order */
                    if (w == NPIQ_KIT_CHAT)
                        idx[at[NPIQ_KIT_CHAT]++] = (uint8_t)k;
                    idx[at[NPIQ_KIT_OHAT]++] = (uint8_t)(k | (w == NPIQ_KIT_CHAT ? 0x80u : 0u));
                    continue;
                }
                idx[at[w]++] = (uint8_t)k;
            }
        }
        /* one run a voice, in instrument order, each calling its voice's own function (no dispatch: a chain of 8
         * compiles to a jump table make cost cannot follow) */
#define VOICE_RUN(inst, render)                                                    \
        {                                                                          \
            uint32_t pos = 0;                                                      \
            for (i = first[inst]; i < first[(inst) + 1u]; i++) {                   \
                const npiq_event *ev = &e->ev[idx[i] & 0x7Fu];                     \
                if (ev->offset > pos) {                                            \
                    render(&e->kit, &mix[2u * pos], ev->offset - pos);             \
                    pos = ev->offset;                                              \
                }                                                                  \
                if (idx[i] & 0x80u)                                                \
                    npiq_kit_choke(&e->kit);                                       \
                else                                                               \
                    npiq_kit_hit(&e->kit, inst, ev->vel, ev->cents);               \
            }                                                                      \
            if (m > pos)                                                           \
                render(&e->kit, &mix[2u * pos], m - pos);                          \
        }
        VOICE_RUN(NPIQ_KIT_KICK, npiq_kit_kick)
        VOICE_RUN(NPIQ_KIT_SNARE, npiq_kit_snare)
        VOICE_RUN(NPIQ_KIT_CHAT, npiq_kit_chat)
        VOICE_RUN(NPIQ_KIT_OHAT, npiq_kit_ohat)
        VOICE_RUN(NPIQ_KIT_CLAP, npiq_kit_clap)
        VOICE_RUN(NPIQ_KIT_LTOM, npiq_kit_ltom)
        VOICE_RUN(NPIQ_KIT_HTOM, npiq_kit_htom)
        VOICE_RUN(NPIQ_KIT_CLICK, npiq_kit_click)
#undef VOICE_RUN
    }
    bus_chunk(e, mix, m, ne, loop);
    if (e->mtap)                           /* the MIDI tap (plan 07-03): XIP, only with a tap */
        NPIQ_FAR(midi_tap_chunk)(e, m, ne, tick0);
    /* MASTER and the output stage's clamp, after the limiter (HANDOFF 5.5.5) */
    npiq_out_block(mix, lr, 2u * m, gain);
}

NPIQ_HOT void npiq_render(npiq_engine *e, int32_t *lr, uint32_t n, uint32_t master_q12)
{
    float gain = npiq_out_gain(master_q12);   /* once per call, like fm1-base's template */
    uint32_t i;

    if (e->mode == NPIQ_MODE_INSTRUMENT) {
        if (n == 0u) {
            if (e->tape)
                e->tape->ext = 0;          /* the outside block lives one render (plan 07-04) */
            return;
        }
        take_pattern(e);
        bank_take(e);
        signal_take(e);
        wear_take(e);
        fx_take(e);
        NPIQ_FAR(pump_take)(e);            /* after signal_take: the amounts are its pump bytes; XIP */
        {
            uint32_t stopped = take_transport(e), panicked = take_panic(e);
            pools_begin(e, stopped, panicked);
            if (e->tape)                   /* the TAPE's requests and settings (plan 06-01): XIP */
                NPIQ_FAR(npiq_tape_begin)(e->tape, e->playing, panicked,
                                          &e->pat[e->live & 1u].trk[NPIQ_TRACK_TAPE].slot.tape);
        }
        take_notes(e);
        while (n > 0u) {
            uint32_t m = n < NPIQ_ENGINE_CHUNK ? n : NPIQ_ENGINE_CHUNK;
            instrument_chunk(e, lr, m, gain);
            lr += 2u * m;
            n -= m;
        }
        pools_words(e);
        e->pump_word = npiq_pump_word(&e->pump);
        if (e->tape)
            e->tape->ext = 0;              /* the outside block lives one render (plan 07-04) */
        return;
    }
    for (i = 0u; i < n; i++) {
        float l, r;
        npiq_probe_tick(&e->probe, &l, &r);
        lr[2u * i]      = npiq_out_sample(l, gain);
        lr[2u * i + 1u] = npiq_out_sample(r, gain);
    }
}

/* ---- the UI's side ---- */

int npiq_note_push(npiq_engine *e, const npiq_note *n)
{
    uint32_t h = e->note_head;
    npiq_note *q;
    if (h - e->note_tail >= NPIQ_NOTE_QUEUE) {
        e->note_full++;
        return -1;
    }
    q = &e->note_q[h & (NPIQ_NOTE_QUEUE - 1u)];
    q->track = n->track;
    q->inst = n->inst;
    q->note = n->note;
    q->vel = n->vel;
    q->id = n->id;
    NPIQ_BARRIER();                        /* the note before the index that publishes it */
    e->note_head = h + 1u;
    if (n->track == NPIQ_TRACK_TAPE && n->vel != 0u && e->tape) {   /* a slice: one word, taken at the next call */
        uint32_t k = e->tape->key_req;
        e->tape->key_req = (((k >> 16) + 1u) << 16) | (uint32_t)(n->vel > 127u ? 127u : n->vel) << 8 |
                           (uint32_t)(n->note & (NPIQ_TAPE_SLICES - 1u));
    }
    return 0;
}

void npiq_glitch_push(npiq_engine *e, uint32_t word)
{
    if (e->tape)                           /* one word, taken at the next call's start (plan 06-03) */
        e->tape->glitch_req = word;
}

int npiq_note_taken(npiq_engine *e, npiq_note_stamp *out)
{
    uint32_t t = e->stamp_tail;
    const npiq_note_stamp *s;
    if (t == e->stamp_head)
        return 0;
    NPIQ_BARRIER();
    s = &e->stamp_q[t & (NPIQ_NOTE_QUEUE - 1u)];
    out->id = s->id;
    out->track = s->track;
    out->inst = s->inst;
    out->note = s->note;
    out->playing = s->playing;
    out->pos = s->pos;
    out->len = s->len;
    out->div = s->div;
    out->pad = 0;
    out->dev = s->dev;
    out->half = s->half;
    NPIQ_BARRIER();                        /* read before the slot is handed back */
    e->stamp_tail = t + 1u;
    return 1;
}

uint32_t npiq_note_lost(const npiq_engine *e)
{
    return e->stamp_lost;
}

uint32_t npiq_edit_state(const npiq_engine *e)
{
    if (!e->edit_pending)
        return NPIQ_EDIT_EDITABLE;
    return e->ack == e->published ? (uint32_t)NPIQ_EDIT_STALE : (uint32_t)NPIQ_EDIT_PENDING;
}

npiq_pattern *npiq_edit_begin(npiq_engine *e)
{
    if (e->edit_pending)
        return 0;
    return &e->pat[e->live ^ 1u];
}

int npiq_edit_publish(npiq_engine *e)
{
    if (e->edit_pending)
        return -1;
    e->edit_pending = 1u;
    NPIQ_BARRIER();                        /* every store into the pattern before the word that publishes it */
    e->published = e->published + 1u;
    return 0;
}

int npiq_edit_sync(npiq_engine *e)
{
    uint32_t l;
    if (!e->edit_pending)
        return 0;
    if (e->ack != e->published)
        return -1;
    NPIQ_BARRIER();
    l = e->live;
    npiq_pattern_copy(&e->pat[l ^ 1u], &e->pat[l]);
    e->edit_pending = 0u;
    return 0;
}

const npiq_pattern *npiq_edit_view(const npiq_engine *e)
{
    uint32_t a, l;
    if (!e->edit_pending)
        return &e->pat[e->live ^ 1u];      /* no publish in flight: live does not move */
    do {                                   /* the render may swap between the reads: read until ack is steady */
        a = e->ack;
        l = e->live;
    } while (a != e->ack);
    /* taken (ack = published): the published buffer is now live; otherwise it is still the other one */
    return a == e->published ? &e->pat[l] : &e->pat[l ^ 1u];
}

const npiq_pattern *npiq_live_pattern(const npiq_engine *e)
{
    return &e->pat[e->live];
}

void npiq_transport(npiq_engine *e, uint32_t play)
{
    e->play_req = play != 0u;
}

/* plan 07-04 (docs/CORE.md "Start at a frame"): from the render's own context, in place of npiq_render. Two calls
 * split at f (the output is that of any block split: npiq_render's rule), the start taken at the second's start.
 * XIP: once a start, through PLAT_FAR / NPIQ_FAR from the caller */
uint32_t npiq_render_start_at(npiq_engine *e, int32_t *lr, uint32_t n, uint32_t master_q12, uint32_t f, uint32_t tick)
{
    const int32_t *x = e->tape ? e->tape->ext : 0;
    if (f >= n) {                          /* not in this call: the caller asks again in the next, at f - n */
        NPIQ_FAR(npiq_render)(e, lr, n, master_q12);   /* (XIP here, the render RAM code on the FM-1) */
        return 0;
    }
    NPIQ_FAR(npiq_render)(e, lr, f, master_q12);   /* stopped (or as it was) up to f */
    if (e->tape && x)
        e->tape->ext = x + 2u * f;         /* npiq_render cleared it: the second call's frames */
    e->start_tick = tick;
    e->play_req = 1u;
    NPIQ_FAR(npiq_render)(e, lr + 2u * f, n - f, master_q12);
    return 1u;
}

void npiq_engine_tape_input(npiq_engine *e, const int32_t *lr)
{
    if (e->tape)
        e->tape->ext = lr;
}

void npiq_engine_tape_source(npiq_engine *e, uint32_t usb)
{
    if (e->tape)
        e->tape->src_req = usb ? NPIQ_TAPE_SRC_USB : NPIQ_TAPE_SRC_BUS;
}

void npiq_panic(npiq_engine *e)
{
    e->play_req = 0u;
    if (e->tape)
        e->tape->rec_req = 0u;             /* a panic disarms the TAPE (it keeps the tape) */
    NPIQ_BARRIER();                        /* stopped before the panic is seen: no new hit after the fade */
    e->panic_req = e->panic_req + 1u;
}

int npiq_tuning_publish(npiq_engine *e, const npiq_tuning_bank *b)
{
    uint32_t q = e->bank_req, i;
    const npiq_word *src = (const npiq_word *)b;
    volatile npiq_word *dst = (volatile npiq_word *)&e->bank_in;
    if (q != e->bank_ack)
        return -1;                         /* the render still owns bank_in */
    NPIQ_BARRIER();                        /* the acknowledgement read before bank_in is written */
    for (i = 0; i < BANK_WORDS; i++)
        dst[i] = src[i];
    NPIQ_BARRIER();                        /* the whole bank before the request that publishes it */
    e->bank_req = q + 1u;
    return 0;
}

uint32_t npiq_tuning_pending(const npiq_engine *e)
{
    return e->bank_req != e->bank_ack;
}

void npiq_engine_pump_hit(npiq_engine *e)
{
    e->pump_hit_req = e->pump_hit_req + 1u;
}

uint32_t npiq_engine_pump_word(const npiq_engine *e)
{
    return e->pump_word;
}

uint32_t npiq_engine_scope_attach(npiq_engine *e, npiq_scope *s)
{
    uint32_t i;
    e->scope = 0;
    if (!s)
        return 1u;
    s->on = 0;
    s->n = 0;
    s->ph = 0;
    s->k = 0;
    s->br = 0;
    s->bc = s->bw = 0;
    for (i = 0; i < NPIQ_SCOPE_LEN; i++) {   /* volatile: no memset from the compiler (core/ has no libc) */
        s->clean[i] = 0;
        s->worn[i] = 0;
    }
    e->scope = s;
    return 0;
}

void npiq_engine_scope_on(npiq_engine *e, uint32_t on)
{
    if (!e->scope)
        return;
    if (on && !e->scope->on) {           /* a group left over from before the scope was off is dropped: the render
                                          * does not run the tap while off, so these writes race nothing */
        e->scope->k = 0;
        e->scope->ph = 0;
    }
    e->scope->on = on ? 1u : 0u;
}

void npiq_engine_midi_tap(npiq_engine *e, npiq_midi_tap *t)
{
    e->mtap = 0;
    if (!t)
        return;
    t->n = 0;
    t->pos = 0;
    t->lost_on = t->lost_off = 0;
    NPIQ_BARRIER();                      /* the tap's state before the pointer the render reads */
    e->mtap = t;
}

uint32_t npiq_engine_scope_index(const npiq_engine *e)
{
    return e->scope ? e->scope->n : 0u;
}

void npiq_set_bpm(npiq_engine *e, uint32_t bpm100)
{
    npiq_seq_set_bpm(&e->seq, bpm100);
}

void npiq_fm_patch_select(npiq_engine *e, uint32_t patch)
{
    e->fm_patch_req = patch;
}

void npiq_cloud_patch_select(npiq_engine *e, uint32_t patch)
{
    e->cloud_patch_req = patch;
}

/* ---- the TAPE (plan 06-01, docs/TAPE.md): the UI's side ---- */

void npiq_engine_tape_arm(npiq_engine *e, uint32_t on)
{
    if (e->tape)
        e->tape->rec_req = on != 0u;
}

void npiq_engine_tape_erase(npiq_engine *e)
{
    if (e->tape)
        e->tape->erase_req = e->tape->erase_req + 1u;
}
