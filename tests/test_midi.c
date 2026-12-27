/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - app/npiq/midi.[ch] (plan 07-03 AC-2, AC-2b, AC-2c, AC-3, AC-5, AC-7) with an injected clock: the time
 * line (due = anchor + frames x 544 + L; call-start jitter within MIDI_RELOCK moves nothing, more re-locks, counted);
 * the ring's due order and SPSC handover; note off before note on for a note still owed; orphan offs dropped; a full
 * ring refuses ons only; KIT / TAPE note offs MIDI_SHORT later, in order; Start before the first pulse, every note off
 * then Stop at the transport's stop; the all-off request; no echo of MIDI-in notes; the in parser; the CC map and its
 * value scales; end to end with the engine (every note sent ends off, the ring's due order, the latency fixed). */
#include <stdint.h>
#include <string.h>

#include "t.h"
#include "../app/npiq/midi.h"
#include "../core/seq/demo.h"

static midi_out O;
static npiq_midi_ent ENT[64];
static npiq_midi_tap TAP;

static void tap_clear(void)
{
    TAP.e = ENT;
    TAP.cap = 64u;
    TAP.keep = 8u;
    TAP.n = 0;
    TAP.pos = 0;
}

static void ent(uint32_t frame, uint32_t kind, uint32_t note, uint32_t vel, int32_t semis)
{
    npiq_midi_ent *x = &ENT[TAP.n++];
    x->frame = frame;
    x->kind = (uint8_t)kind;
    x->note = (uint8_t)note;
    x->vel = (uint8_t)vel;
    x->semis = (int8_t)semis;
}

typedef struct { uint32_t due, pkt; } got;
static got G[4096];
static uint32_t ng;

/* everything in the ring, ignoring due (its due kept) */
static void drain(void)
{
    while (O.r != O.w && ng < 4096u) {
        G[ng].due = O.ring[O.r & (MIDI_RING - 1u)].due;
        G[ng].pkt = O.ring[O.r & (MIDI_RING - 1u)].pkt;
        ng++;
        midi_pop(&O);
    }
}

static uint32_t st(uint32_t pkt) { return (pkt >> 8) & 0xFFu; }
static uint32_t d1(uint32_t pkt) { return (pkt >> 16) & 0xFFu; }

static void test_line(void)
{
    uint32_t t0 = 0xFFFF0000u, f, pkt;   /* near the clock's wrap */
    midi_out_init(&O);
    tap_clear();
    ent(0, NPIQ_TRACK_FM | NPIQ_MIDI_ON, 60, 100, 0);
    ent(100, NPIQ_TRACK_FM, 60, 0, 0);
    ng = 0;
    midi_take(&O, &TAP, t0, 256u, 1);
    drain();
    T_CHECK(ng == 2u && G[0].due == t0 + MIDI_L && G[1].due == t0 + MIDI_L + 100u * 544u,
            "due = start + frame x 544 + L (%u)", (unsigned)ng);
    T_CHECK(st(G[0].pkt) == 0x91u && d1(G[0].pkt) == 60u && (G[0].pkt >> 24) == 100u && (G[0].pkt & 0xFu) == 9u,
            "FM on: channel 2, note, velocity, CIN 9");
    T_CHECK(st(G[1].pkt) == 0x81u && d1(G[1].pkt) == 60u, "FM off");
    /* later calls: their start jitter within 2 ms moves nothing */
    for (f = 1; f < 200u; f++) {
        int32_t jit = (int32_t)((f * 7919u) % 95000u) - 47500;   /* +-1.98 ms */
        tap_clear();
        ent(5, NPIQ_TRACK_CLOUD | NPIQ_MIDI_ON, 40, 90, 0);
        ent(6, NPIQ_TRACK_CLOUD, 40, 0, 0);
        ng = 0;
        midi_take(&O, &TAP, t0 + f * 256u * 544u + (uint32_t)jit, 256u, 1);
        drain();
        T_CHECK(ng == 2u && G[0].due == t0 + (f * 256u + 5u) * 544u + MIDI_L, "call %u: on the line", (unsigned)f);
    }
    T_CHECK(O.relocks == 0u, "no re-lock under 2 ms of jitter");
    /* 3 ms off: re-locked, counted */
    tap_clear();
    ent(0, NPIQ_TRACK_CLOUD | NPIQ_MIDI_ON, 41, 90, 0);
    ng = 0;
    midi_take(&O, &TAP, t0 + 200u * 256u * 544u + 3u * MIDI_TICKS_PER_MS, 256u, 1);
    drain();
    T_CHECK(O.relocks == 1u && G[0].due == t0 + 200u * 256u * 544u + 3u * MIDI_TICKS_PER_MS + MIDI_L,
            "3 ms off: the line moves to the call (re-locks %u)", (unsigned)O.relocks);
    /* peek: due in the future = nothing; at due = the packet */
    tap_clear();
    ent(10, NPIQ_TRACK_CLOUD, 41, 0, 0);
    midi_take(&O, &TAP, t0 + 201u * 256u * 544u + 3u * MIDI_TICKS_PER_MS, 256u, 1);
    {
        uint32_t due = O.ring[O.r & (MIDI_RING - 1u)].due;
        T_CHECK(!midi_peek(&O, due - 1u, &pkt), "not before its due");
        T_CHECK(midi_peek(&O, due, &pkt) && st(pkt) == 0x82u, "at its due");
        midi_pop(&O);
        T_CHECK(!midi_peek(&O, due + 100000u, &pkt), "empty");
    }
}

static void test_owed(void)
{
    uint32_t i;
    midi_out_init(&O);
    tap_clear();
    ent(0, NPIQ_TRACK_FM | NPIQ_MIDI_ON, 60, 100, 2);    /* sent 62 */
    ent(10, NPIQ_TRACK_FM | NPIQ_MIDI_ON, 60, 100, 0);   /* the same raw note again: 62 off, then 60 on */
    ent(20, NPIQ_TRACK_FM | NPIQ_MIDI_ON, 59, 100, 1);   /* sent 60, owed by raw 60: 60 off, then 60 on */
    ent(30, NPIQ_TRACK_FM, 60, 0, 0);                    /* raw 60 no longer owed: orphan, dropped */
    ent(40, NPIQ_TRACK_FM, 59, 0, 0);                    /* raw 59's off: sent 60 */
    ent(50, NPIQ_TRACK_FM, 59, 0, 0);                    /* again: orphan */
    ent(60, NPIQ_TRACK_FM | NPIQ_MIDI_ON | NPIQ_MIDI_EXT, 70, 100, 0);   /* MIDI-in: not echoed */
    ent(61, NPIQ_TRACK_FM | NPIQ_MIDI_EXT, 70, 0, 0);
    ent(62, NPIQ_TRACK_FM | NPIQ_MIDI_ON, 127, 100, 5);  /* clamped at 127 */
    ent(63, NPIQ_TRACK_FM, 127, 0, 0);
    ng = 0;
    midi_take(&O, &TAP, 1000u, 256u, 1);
    drain();
    {
        static const uint32_t want[][2] = { { 0x91u, 62 }, { 0x81u, 62 }, { 0x91u, 60 }, { 0x81u, 60 }, { 0x91u, 60 },
                                            { 0x81u, 60 }, { 0x91u, 127 }, { 0x81u, 127 } };
        int ok = ng == 8u;
        for (i = 0; ok && i < 8u; i++)
            ok = st(G[i].pkt) == want[i][0] && d1(G[i].pkt) == want[i][1];
        T_CHECK(ok, "off before on, the raw -> sent map, no echo, clamp (%u packets)", (unsigned)ng);
        T_CHECK(G[1].due == G[2].due && G[3].due == G[4].due, "the off at the on's own time");
    }
    T_CHECK(O.orphans == 2u && O.retrigs == 2u && midi_owed(&O) == 0u, "orphans %u, retrigs %u", (unsigned)O.orphans,
            (unsigned)O.retrigs);
    /* KIT / TAPE: offs MIDI_SHORT later, merged in due order; a retrigger sends its off first */
    midi_out_init(&O);
    tap_clear();
    ent(0, NPIQ_TRACK_KIT | NPIQ_MIDI_ON, 0, 100, 0);    /* kick */
    ent(100, NPIQ_TRACK_TAPE | NPIQ_MIDI_ON, 50, 80, 0); /* slice 2: note 38 on channel 4 */
    ng = 0;
    midi_take(&O, &TAP, 0u, 256u, 1);
    for (i = 1; i < 4u; i++) {
        tap_clear();
        if (i == 1u)
            ent(10, NPIQ_TRACK_KIT | NPIQ_MIDI_ON, 0, 100, 0);   /* at 256 + 10 frames: kick still owed */
        midi_take(&O, &TAP, i * 256u * 544u, 256u, 1);
    }
    drain();
    {
        uint32_t k0 = MIDI_L, k1 = MIDI_L + 266u * 544u, t = MIDI_L + 100u * 544u;
        int ok = ng == 6u && st(G[0].pkt) == 0x90u && d1(G[0].pkt) == 36u && G[0].due == k0 &&
                 st(G[1].pkt) == 0x93u && d1(G[1].pkt) == 38u && G[1].due == t &&
                 st(G[2].pkt) == 0x80u && G[2].due == k1 && st(G[3].pkt) == 0x90u && G[3].due == k1 &&
                 st(G[4].pkt) == 0x83u && G[4].due == t + MIDI_SHORT &&
                 st(G[5].pkt) == 0x80u && G[5].due == k1 + MIDI_SHORT;
        T_CHECK(ok, "KIT / TAPE: ons, the retrigger's off first, offs %u ms later in due order (%u)",
                (unsigned)(MIDI_SHORT / MIDI_TICKS_PER_MS), (unsigned)ng);
        for (i = 1; i < ng; i++)
            T_CHECK((int32_t)(G[i].due - G[i - 1u].due) >= 0, "due order at %u", (unsigned)i);
    }
}

/* 40 retriggers of one KIT note inside MIDI_SHORT: dead FIFO entries, the full FIFO's oldest out early; on / off
 * pairs stay in order */
static void test_retrig(void)
{
    uint32_t i, depth = 0, bad = 0, ons = 0;
    midi_out_init(&O);
    tap_clear();
    for (i = 0; i < 40u; i++)
        ent(i, NPIQ_TRACK_KIT | NPIQ_MIDI_ON, 2, 100, 0);
    ng = 0;
    midi_take(&O, &TAP, 0u, 256u, 1);
    for (i = 1; i < 6u; i++) {
        tap_clear();
        midi_take(&O, &TAP, i * 256u * 544u, 256u, 1);
    }
    drain();
    for (i = 0; i < ng; i++) {
        if (st(G[i].pkt) == 0x90u) {
            depth++;
            ons++;
        } else if (st(G[i].pkt) == 0x80u)
            depth--;
        if (depth > 1u || d1(G[i].pkt) != 42u)
            bad++;
        if (i && (int32_t)(G[i].due - G[i - 1u].due) < 0)
            bad++;
    }
    T_CHECK(bad == 0u && ons > 20u && ons + O.lost_on == 40u && depth == 0u && midi_owed(&O) == 0u &&
            O.retrigs >= ons - 1u && O.retrigs <= ons, "retriggers: off before each on, one off at the end; the ring full, ons refused "
            "(%u bad, %u ons, %u refused)", (unsigned)bad, (unsigned)ons, (unsigned)O.lost_on);
}

/* the FIFO full of dead entries while an old note is still owed: the oldest goes out early, never lost */
static void test_fifo_full(void)
{
    uint32_t i, c, a_on = 0, a_off = 0;
    midi_out_init(&O);
    ng = 0;
    tap_clear();
    ent(0, NPIQ_TRACK_KIT | NPIQ_MIDI_ON, 0, 100, 0);    /* A: the kick, owed */
    for (i = 1; i <= 20u; i++)
        ent(i, NPIQ_TRACK_KIT | NPIQ_MIDI_ON, 1, 100, 0);   /* B: the snare, 20 retriggers */
    midi_take(&O, &TAP, 0u, 256u, 1);
    drain();
    tap_clear();
    for (i = 0; i < 16u; i++)
        ent(i, NPIQ_TRACK_KIT | NPIQ_MIDI_ON, 1, 100, 0);   /* 16 more: 37 pushed in 10 ms */
    midi_take(&O, &TAP, 256u * 544u, 256u, 1);
    drain();
    for (c = 2; c < 8u; c++) {
        tap_clear();
        midi_take(&O, &TAP, c * 256u * 544u, 256u, 1);
        drain();
    }
    for (i = 0; i < ng; i++)
        if (d1(G[i].pkt) == 36u) {
            a_on += st(G[i].pkt) == 0x90u;
            a_off += st(G[i].pkt) == 0x80u;
        }
    T_CHECK(a_on == 1u && a_off == 1u && midi_owed(&O) == 0u && O.lost_on == 0u,
            "the owed kick's off is sent (%u on, %u off, %u owed)", (unsigned)a_on, (unsigned)a_off,
            (unsigned)midi_owed(&O));
}

static void test_room(void)
{
    uint32_t i, ons = 0, offs = 0;
    midi_out_init(&O);
    /* 15 FM + 15 CLOUD notes owed, nobody draining (30 sent, 30 offs and a Stop kept): then a flood of ons */
    tap_clear();
    for (i = 0; i < 15u; i++) {
        ent(i, NPIQ_TRACK_FM | NPIQ_MIDI_ON, 40u + i, 100, 0);
        ent(i, NPIQ_TRACK_CLOUD | NPIQ_MIDI_ON, 40u + i, 100, 0);
    }
    midi_take(&O, &TAP, 0u, 256u, 1);
    T_CHECK(midi_owed(&O) == 30u && O.lost_on == 0u, "30 owed");
    tap_clear();
    ent(0, NPIQ_TRACK_FM | NPIQ_MIDI_ON, 100, 100, 0);   /* the 16th FM note: taken */
    ent(0, NPIQ_TRACK_FM | NPIQ_MIDI_ON, 101, 100, 0);   /* the 17th: refused (map full) */
    for (i = 0; i < 40u; i++)
        ent(i + 1u, ((i & 1u) ? NPIQ_TRACK_TAPE : NPIQ_TRACK_KIT) | NPIQ_MIDI_ON, (i & 1u) ? 48u + (i >> 1) : (i >> 1),
            100, 0);
    midi_take(&O, &TAP, 256u * 544u, 256u, 1);
    T_CHECK(O.w - O.r <= MIDI_RING && O.lost_on > 0u && O.overheld == 1u, "full: ons refused (%u), cap kept",
            (unsigned)O.lost_on);
    T_CHECK(MIDI_RING - (O.w - O.r) >= midi_owed(&O), "room left for every off owed (%u free, %u owed)",
            (unsigned)(MIDI_RING - (O.w - O.r)), (unsigned)midi_owed(&O));
    /* the stop: every note off, then FC, nothing lost */
    tap_clear();
    midi_take(&O, &TAP, 2u * 256u * 544u, 256u, 0);
    T_CHECK(O.lost_off == 0u && midi_owed(&O) == 0u, "every off written (lost %u)", (unsigned)O.lost_off);
    ng = 0;
    drain();
    for (i = 0; i < ng; i++) {
        if ((st(G[i].pkt) & 0xF0u) == 0x90u)
            ons++;
        if ((st(G[i].pkt) & 0xF0u) == 0x80u)
            offs++;
    }
    T_CHECK(ons == offs && st(G[ng - 1u].pkt) == 0xFCu, "as many offs as ons (%u, %u), Stop last", (unsigned)ons,
            (unsigned)offs);
}

static void test_clock(void)
{
    uint32_t i, pulses = 0;
    midi_out_init(&O);
    tap_clear();
    ent(0, NPIQ_MIDI_PULSE | NPIQ_MIDI_START, 0, 0, 0);
    ent(0, NPIQ_TRACK_KIT | NPIQ_MIDI_ON, 1, 100, 0);
    ent(200, NPIQ_MIDI_PULSE, 0, 0, 0);
    ng = 0;
    midi_take(&O, &TAP, 5u, 256u, 1);
    tap_clear();
    ent(3, NPIQ_MIDI_PULSE, 0, 0, 0);
    midi_take(&O, &TAP, 5u + 256u * 544u, 256u, 0);    /* stopped in this call */
    drain();
    T_CHECK(ng >= 7u && G[0].pkt == MIDI_RT(0xFAu) && G[1].pkt == MIDI_RT(0xF8u) && G[0].due == G[1].due &&
            st(G[2].pkt) == 0x90u && d1(G[2].pkt) == 38u, "FA, F8, then the frame's note");
    for (i = 0; i < ng; i++)
        pulses += G[i].pkt == MIDI_RT(0xF8u);
    T_CHECK(pulses == 3u && G[ng - 1u].pkt == MIDI_RT(0xFCu) && st(G[ng - 2u].pkt) == 0x80u,
            "3 pulses, the snare's off, then FC");
    /* the all-off request */
    midi_out_init(&O);
    tap_clear();
    ent(0, NPIQ_TRACK_CLOUD | NPIQ_MIDI_ON, 50, 100, 0);
    midi_take(&O, &TAP, 0u, 256u, 1);
    midi_all_off(&O);
    tap_clear();
    ent(0, NPIQ_TRACK_CLOUD, 50, 0, 0);                  /* its off after: an orphan */
    ng = 0;
    midi_take(&O, &TAP, 256u * 544u, 256u, 1);
    drain();
    T_CHECK(ng == 2u && st(G[1].pkt) == 0x82u && G[1].due == 256u * 544u + MIDI_L && O.orphans == 1u,
            "all-off: the note off at the next call's start");
    /* forget: nothing owed, no off sent; the render's off then an orphan */
    midi_out_init(&O);
    tap_clear();
    ent(0, NPIQ_TRACK_FM | NPIQ_MIDI_ON, 50, 100, 0);
    ent(1, NPIQ_TRACK_KIT | NPIQ_MIDI_ON, 3, 100, 0);
    midi_take(&O, &TAP, 0u, 256u, 1);
    midi_forget(&O);
    tap_clear();
    ent(0, NPIQ_TRACK_FM, 50, 0, 0);
    ng = 0;
    midi_take(&O, &TAP, 256u * 544u, 256u, 1);
    tap_clear();
    midi_take(&O, &TAP, 2u * 256u * 544u, 256u, 1);
    drain();
    T_CHECK(ng == 2u && st(G[0].pkt) == 0x91u && st(G[1].pkt) == 0x90u && midi_owed(&O) == 0u && O.orphans == 1u,
            "forget: no off sent, nothing owed (%u, %02X %02X, owed %u, orphans %u)", (unsigned)ng, st(G[0].pkt), st(G[1].pkt), (unsigned)midi_owed(&O), (unsigned)O.orphans);
}

static void test_parse(void)
{
    midi_in_msg m;
    m = midi_parse(MIDI_PKT(9u, 0x93u, 60u, 100u));
    T_CHECK(m.kind == MIDI_IN_ON && m.ch == 3u && m.a == 60u && m.b == 100u, "on");
    m = midi_parse(MIDI_PKT(9u, 0x90u, 60u, 0u));
    T_CHECK(m.kind == MIDI_IN_OFF, "on with velocity 0 = off");
    m = midi_parse(MIDI_PKT(8u, 0x81u, 61u, 30u));
    T_CHECK(m.kind == MIDI_IN_OFF && m.ch == 1u && m.a == 61u, "off");
    m = midi_parse(MIDI_PKT(0xBu, 0xB2u, 22u, 127u));
    T_CHECK(m.kind == MIDI_IN_CC && m.ch == 2u && m.a == 22u && m.b == 127u, "CC");
    m = midi_parse(MIDI_PKT(0xCu, 0xC0u, 7u, 0u));
    T_CHECK(m.kind == MIDI_IN_PC && m.a == 7u, "PC");
    m = midi_parse(MIDI_PKT(0xFu, 0xF8u, 0u, 0u));
    T_CHECK(m.kind == MIDI_IN_RT && m.a == 0xF8u, "clock");
    m = midi_parse(MIDI_PKT(3u, 0xF2u, 0x10u, 0x01u));   /* plan 07-04: SPP, a three-byte system common (CIN 3) */
    T_CHECK(m.kind == MIDI_IN_SPP && (m.a | (uint32_t)m.b << 7) == 144u, "SPP: sixteenths a | b << 7");
    T_CHECK(midi_parse(MIDI_PKT(0xFu, 0xF2u, 0x10u, 0u)).kind == MIDI_IN_OTHER, "SPP as CIN 15: not an SPP");
    T_CHECK(midi_parse(MIDI_PKT(3u, 0xF2u, 0x80u, 0u)).kind == MIDI_IN_OTHER, "SPP: bad data byte");
    T_CHECK(midi_parse(MIDI_PKT(9u, 0x83u, 60u, 1u)).kind == MIDI_IN_OTHER, "CIN / status mismatch");
    T_CHECK(midi_parse(MIDI_PKT(9u, 0x93u, 0x80u, 1u)).kind == MIDI_IN_OTHER, "bad data byte");
    T_CHECK(midi_parse(MIDI_PKT(4u, 0xF0u, 1u, 2u)).kind == MIDI_IN_OTHER, "SysEx: not here");
    T_CHECK(midi_kit_inst(36u) == 0 && midi_kit_inst(37u) == 7 && midi_kit_inst(40u) == -1, "KIT notes");
}

static void test_cc(void)
{
    uint32_t ch, cc, v, bad = 0;
    int32_t x;
    for (ch = 0; ch < 16u; ch++)
        for (cc = 0; cc < 128u; cc++) {
            midi_cc_target t = midi_cc_of(ch, cc);
            uint32_t c2, n2;
            if (t.kind == MIDI_CC_NONE)
                continue;
            midi_cc_number(&t, &c2, &n2);
            if (n2 != cc || (t.kind != MIDI_CC_WEAR && t.kind != MIDI_CC_MORPH && c2 != ch))
                bad++;
            if (ch >= 4u && t.kind != MIDI_CC_WEAR && t.kind != MIDI_CC_MORPH)
                bad++;
        }
    T_CHECK(bad == 0u, "the map and its inverse agree (%u)", (unsigned)bad);
    T_CHECK(midi_cc_of(0, 22).kind == MIDI_CC_NONE && midi_cc_of(1, 22).kind == MIDI_CC_CENTS &&
            midi_cc_of(3, 22).kind == MIDI_CC_NONE, "cents only on FM, CLOUD");
    T_CHECK(midi_cc_of(0, 105).kind == MIDI_CC_IDRAG && midi_cc_of(0, 105).inst == 3u &&
            midi_cc_of(0, 117).kind == MIDI_CC_IJITTER && midi_cc_of(0, 117).inst == 7u &&
            midi_cc_of(1, 105).kind == MIDI_CC_NONE, "KIT instruments on channel 1 only");
    T_CHECK(midi_cc_of(9, 14).kind == MIDI_CC_WEAR && midi_cc_of(15, 15).kind == MIDI_CC_MORPH, "global CCs");
    T_CHECK(midi_centre_in(64, 500) == 0 && midi_centre_in(127, 500) == 500 && midi_centre_in(0, 500) == -500,
            "centre: 64 = 0, ends = reach");
    for (x = -500; x <= 500; x++) {
        int32_t y = midi_centre_in(midi_centre_out(x, 500), 500);
        if (y - x > 5 || x - y > 5)
            bad++;
    }
    for (v = 0; v < 128u; v++)
        if (midi_centre_out(midi_centre_in(v, 500), 500) != v || midi_span_out(midi_span_in(v, 127u), 127u) != v)
            bad++;
    T_CHECK(bad == 0u, "the scales round trip (%u)", (unsigned)bad);
    T_CHECK(midi_span_in(0, 100) == 0u && midi_span_in(127, 100) == 100u && midi_span_out(100, 100) == 127u,
            "span ends");
    T_CHECK(midi_span_in(1, 100) == 1u && midi_span_in(126, 100) == 99u && midi_span_out(1, 100) == 1u &&
            midi_span_out(99, 100) == 126u, "span rounds to the nearest");
}

/* end to end: the SCENE demo through the tap and the ring, a 10 kHz consumer between calls; 64 bars at 124 BPM,
 * each call's start +-1 ms off (AC-2: every packet within one tick of its due time, the line never moved) */
#define CALLS 21900u
static npiq_engine E;
static npiq_pattern P;
static npiq_scene SA, SB;
static int16_t fe[NPIQ_ECHO_LEN], fr_[NPIQ_REV_LEN];
static int32_t buf[2u * 256u];
static npiq_midi_ent BIG[MIDI_TAP_CAP];

static void test_engine(void)
{
    static int32_t on[16][128];
    uint32_t c, now = 0x12345678u, last = 0, order_bad = 0, late = 0, sent = 0, starts = 0, stops = 0, f8 = 0;
    uint32_t pkt, i, guard = 0, late_max = 0;
    int bad = 0;
    memset(on, 0, sizeof on);
    npiq_init_instrument(&E, 99u, npiq_pattern_scene_demo(&P, &SA, &SB), &P);
    (void)npiq_engine_fx_attach(&E, fe, NPIQ_ECHO_LEN, fr_, NPIQ_REV_LEN);
    midi_out_init(&O);
    TAP.e = BIG;
    TAP.cap = MIDI_TAP_CAP;
    TAP.keep = MIDI_TAP_KEEP;
    npiq_engine_midi_tap(&E, &TAP);
    npiq_transport(&E, 1u);
    for (c = 0; c < CALLS; c++) {
        uint32_t t;
        int32_t jit = (int32_t)((c * 2654435761u) >> 16 & 0xFFFFu) % 48000 - 24000;   /* the call starts +-1 ms */
        if (c == CALLS - 500u)
            npiq_transport(&E, 0u);
        TAP.n = 0;
        TAP.pos = 0;
        npiq_render(&E, buf, 256u, NPIQ_MASTER_UNITY);
        midi_take(&O, &TAP, now + (uint32_t)jit, 256u, (int)E.playing);
        for (t = 0; t < 256u * 544u; t += 2400u) {   /* the 10 kHz tick */
            while (midi_peek(&O, now + t, &pkt) && guard++ < 1000000u) {
                uint32_t due = O.ring[O.r & (MIDI_RING - 1u)].due, s = st(pkt);
                if (sent && (int32_t)(due - last) < 0)
                    order_bad++;
                if ((int32_t)(now + t - due) > 2400)
                    late++;
                if ((int32_t)(now + t - due) > (int32_t)late_max)
                    late_max = (uint32_t)(now + t - due);
                last = due;
                sent++;
                if ((s & 0xF0u) == 0x90u)
                    on[s & 0xFu][d1(pkt)] = 1;
                else if ((s & 0xF0u) == 0x80u) {
                    if (!on[s & 0xFu][d1(pkt)])
                        bad++;           /* an off with no on */
                    on[s & 0xFu][d1(pkt)] = 0;
                }
                starts += pkt == MIDI_RT(0xFAu);
                stops += pkt == MIDI_RT(0xFCu);
                f8 += pkt == MIDI_RT(0xF8u);
                midi_pop(&O);
            }
        }
        now += 256u * 544u;
    }
    for (i = 0; i < 16u * 128u; i++)
        if (on[i >> 7][i & 127u])
            bad++;
    T_CHECK(bad == 0 && sent > 500u, "every note sent ends off, no off without its on (%d; %u sent)", bad,
            (unsigned)sent);
    T_CHECK(order_bad == 0u && late == 0u, "due order (%u out), none late past a tick (%u)", (unsigned)order_bad,
            (unsigned)late);
    printf("  64 bars: %u packets, out - due at most %u ticks (%.3f ms), call jitter +-1 ms, %u re-locks\n",
           (unsigned)sent, (unsigned)late_max, late_max / 24000.0, (unsigned)O.relocks);
    T_CHECK(starts == 1u && stops == 1u && f8 > 100u, "one Start, one Stop, %u pulses", (unsigned)f8);
    T_CHECK(guard < 1000000u, "the ring empties");
    T_CHECK(O.relocks == 0u && O.lost_on == 0u && O.lost_off == 0u && TAP.lost_on == 0u && TAP.lost_off == 0u,
            "nothing lost, no re-lock");
}

int main(void)
{
    T_RUN(test_line);
    T_RUN(test_owed);
    T_RUN(test_retrig);
    T_RUN(test_fifo_full);
    T_RUN(test_room);
    T_RUN(test_clock);
    T_RUN(test_parse);
    T_RUN(test_cc);
    T_RUN(test_engine);
    return T_EXIT();
}
