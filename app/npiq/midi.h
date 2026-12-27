/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - MIDI (plan 07-03, docs/MIDI.md): what goes out and when, what comes in. No plat.h: the host tests drive
 * it with their own clock (tests/test_midi.c).
 *
 * Out. The render's MIDI tap (core/engine.h npiq_midi_tap) gives each note on / off and clock pulse at its frame in a
 * render call. midi_take (the audio context, right after the call) turns each into a USB-MIDI packet with a due time
 * on the 24 MHz clock: one linear time line, anchor tick + (frame - anchor frame) x 544 (Fs = 24 MHz / 544 exactly)
 * + MIDI_L, so the render call's own start jitter never reaches a note (audit M1). The line is anchored at the first
 * call and at each transport start, and moves only when a call starts more than MIDI_RELOCK off it (counted). The
 * packets wait in a ring, due order, single producer (midi_take) and single consumer (the 10 kHz tick: midi_peek /
 * midi_pop), the index published after the entries (audit M2). Per channel and note: a note on while the note is
 * still owed sends its note off first, at the same time; a note off for a note not owed is dropped (counted); the
 * ring keeps room for every note off owed, so a full ring refuses note ons and clock pulses only (audit M3, M4). The
 * KIT and the TAPE have no note offs in the render: midi_take writes each one MIDI_SHORT after its note on, in due
 * order with the rest (it is written about MIDI_L before it is due). Notes that came in by MIDI (the tap's EXT mark)
 * are never sent back. The transport's stop: a note off for every note owed, then Stop (FC); its start: Start (FA)
 * before the first clock pulse. */
#ifndef NPIQ_APP_MIDI_H
#define NPIQ_APP_MIDI_H

#include <stdint.h>

#include "../../core/npiq.h"

#define MIDI_TICKS_PER_FRAME 544u                     /* 24 MHz / Fs */
#define MIDI_TICKS_PER_MS    24000u
#define MIDI_L        (2u * 256u * MIDI_TICKS_PER_FRAME) /* the fixed latency: 2 blocks (11.6 ms) until M0 */
#define MIDI_RELOCK   (2u * MIDI_TICKS_PER_MS)        /* a call this far off the line moves it */
#define MIDI_SHORT    (10u * MIDI_TICKS_PER_MS)       /* a KIT or TAPE note's length */
#define MIDI_RING     64u                             /* the packets waiting (power of two) */
#define MIDI_ASSOC    16u                             /* the FM's / CLOUD's notes held, per TRACK */
#define MIDI_SFIFO    16u                             /* the KIT's and the TAPE's offs waiting (power of two) */
#define MIDI_TAP_CAP  24u                             /* the render's entries a call */
#define MIDI_TAP_KEEP 8u                              /* of which kept for note offs */

/* USB-MIDI event packets (plat.h: byte 0 = cable 0 / CIN, then status, data 1, data 2) */
#define MIDI_PKT(cin, st, d1, d2) ((uint32_t)(cin) | (uint32_t)(st) << 8 | (uint32_t)(d1) << 16 | (uint32_t)(d2) << 24)
#define MIDI_RT(st) MIDI_PKT(0x0Fu, (st), 0u, 0u)

/* the KIT's notes, by instrument (kick, snare, closed hat, open hat, clap, low tom, high tom, click) */
extern const uint8_t midi_kit_note[NPIQ_KIT_INSTR];
#define MIDI_TAPE_NOTE0 36u                           /* TAPE slice k = note 36 + k */

typedef struct { uint32_t due, pkt; } midi_slot;

typedef struct midi_out {
    midi_slot ring[MIDI_RING];
    volatile uint32_t w, r;              /* w: midi_take only, after the entries; r: the tick only (midi_pop) */
    /* the producer's own state (midi_take, the audio context) */
    uint32_t anchor_t, anchor_f, frames;
    uint8_t anchored, playing;
    uint8_t held_raw[2][MIDI_ASSOC], held_sent[2][MIDI_ASSOC], nheld[2];   /* FM, CLOUD: the render's note -> the
                                                                             * note sent, for each note owed */
    /* KIT, TAPE: the offs to write, in on order (= due order: all MIDI_SHORT long); an entry is live while its note
     * is owed and its gen is the note's (a retrigger or an all-off leaves it dead, skipped) */
    struct { uint32_t until; uint8_t tk, gen; } sfifo[MIDI_SFIFO];
    uint32_t sh, st;
    uint8_t short_gen[2][8];
    uint8_t short_on[2];                 /* bit k: note k (KIT instrument, TAPE slice) owed */
    uint8_t nshort;                      /* the bits set in short_on */
    volatile uint32_t all_off_req;       /* written by the main loop (+1 a request) */
    uint32_t all_off_seen;
    volatile uint32_t forget_req;        /* written by the main loop (+1 a request) */
    uint32_t forget_seen;
    /* counters (expects). sent_pkts: the tick's (midi_pop); the rest midi_take's */
    uint32_t relocks, lost_on, lost_off, orphans, retrigs, sent_pkts, overheld;
} midi_out;

/* all zero, nothing owed, no line yet. Before the tap is attached and the tick reads it (app_init) */
void midi_out_init(midi_out *o);

/* after a render call of n frames that started at tick t24 (plat_ticks24 at the call's entry), with the tap's
 * entries; playing: the engine's transport after the call. The audio context only. */
void midi_take(midi_out *o, const npiq_midi_tap *tap, uint32_t t24, uint32_t n, int playing);

/* the tick: the next packet due at now (0: none yet). Then midi_pop once it went (or was discarded) */
int midi_peek(midi_out *o, uint32_t now, uint32_t *pkt);
void midi_pop(midi_out *o);

/* a note off for every note owed, at the next midi_take (STOP / panic / a slot load / a new USB link; main loop) */
void midi_all_off(midi_out *o);

/* nothing owed any more, no note off sent, at the next midi_take (a listener back: its ons were never sent; main
 * loop) */
void midi_forget(midi_out *o);

/* the notes owed (tests, expects) */
uint32_t midi_owed(const midi_out *o);

/* ---- in ---- */
enum { MIDI_IN_NONE, MIDI_IN_ON, MIDI_IN_OFF, MIDI_IN_CC, MIDI_IN_PC, MIDI_IN_RT, MIDI_IN_OTHER, MIDI_IN_SPP };
/* ch 0..15; a: note / CC / program / RT status / SPP's low 7 bits; b: vel / value / SPP's high 7 bits (plan 07-04) */
typedef struct { uint8_t kind, ch, a, b; } midi_in_msg;
/* one USB-MIDI packet into a message (note on with velocity 0 = off; a bad packet = OTHER) */
midi_in_msg midi_parse(uint32_t pkt);
/* the KIT instrument of a note (midi_kit_note), or -1 */
int midi_kit_inst(uint32_t note);

/* ---- the CC map (decision 7) ---- */
enum { MIDI_CC_NONE, MIDI_CC_DRAG, MIDI_CC_JITTER, MIDI_CC_CENTS, MIDI_CC_MUTE, MIDI_CC_IDRAG, MIDI_CC_IJITTER,
       MIDI_CC_WEAR, MIDI_CC_MORPH, MIDI_CC_ALLOFF };
typedef struct { uint8_t kind, track, inst; } midi_cc_target;
/* what a CC on channel ch (0..15) reaches (kind NONE: not in the map) */
midi_cc_target midi_cc_of(uint32_t ch, uint32_t cc);
/* the CC number and channel of a target (the inverse of midi_cc_of) */
void midi_cc_number(const midi_cc_target *t, uint32_t *ch, uint32_t *cc);
/* centred values (DRAG, cents): v 0..127, 64 = 0, over +-reach (reach > 0); out is the inverse, nearest */
int32_t midi_centre_in(uint32_t v, int32_t reach);
uint32_t midi_centre_out(int32_t x, int32_t reach);
/* 0..max values (JITTER, WEAR, morph) */
uint32_t midi_span_in(uint32_t v, uint32_t max);
uint32_t midi_span_out(uint32_t x, uint32_t max);

#endif
