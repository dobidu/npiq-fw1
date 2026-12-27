/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the engine's state. Exposed so the caller can place it in static memory (no allocation
 * anywhere in core/); its fields are core/'s business, not the caller's: the UI goes through npiq.h. */
#ifndef NPIQ_ENGINE_H
#define NPIQ_ENGINE_H

#include <stdint.h>
#include "voice/probe.h"
#include "voice/kit.h"
#include "seq/seq.h"
#include "voice/fm.h"
#include "voice/fm_patches.h"
#include "voice/cloud.h"
#include "voice/cloud_patches.h"
#include "mix/mix.h"
#include "mix/limiter.h"
#include "wear/wear.h"
#include "fx/fx.h"
#include "pump/pump.h"

/* Live notes (docs/CORE.md, "Live notes"): the UI queues them, the render takes them at a call start and plays them at
 * its offset 0, at most NPIQ_NOTE_PER_CALL a call and one per KIT voice (a later one waits for the next call, and so
 * does every note queued after it: take order = push order). Each taken note gets a stamp back. */
#define NPIQ_NOTE_QUEUE    16u
#define NPIQ_NOTE_PER_CALL 8u
typedef char npiq_note_queue_pow2[(NPIQ_NOTE_QUEUE & (NPIQ_NOTE_QUEUE - 1u)) == 0u ? 1 : -1];

#define NPIQ_RICO_K_NONE 0xFFu   /* rico_k: nothing sounded on the voice since the transport started */

typedef struct npiq_note {
    uint8_t track, inst, note, vel;   /* inst: KIT instrument 0..7 (0 on the other TRACKS); vel 1..127 */
    uint32_t id;                      /* the UI's own, given back in the stamp */
} npiq_note;

/* where a taken note fell: the TRACK's nearest step and the DEVIATION from its grid (npiq_seq_where), with what the
 * UI needs to make a lock of it without guessing (the length, divisor and half a step as played) */
typedef struct npiq_note_stamp {
    uint32_t id;
    uint8_t track, inst, note, playing;   /* playing 0: taken while stopped (pos and dev mean nothing) */
    uint8_t pos, len, div, pad;
    int32_t dev;                          /* samples, + late, -half <= dev <= +half */
    int32_t half;
} npiq_note_stamp;

/* the instrument render works in chunks of at most this many frames (any call size is split) */
#define NPIQ_ENGINE_CHUNK 256u

/* The most events one chunk can carry (docs/CORE.md, "Event bound"):
 * - steps: the shortest step (1/32 at 300 BPM, 48 ticks = 1102.9 samples) is longer than a chunk, and a step's
 *   events lie within +-half a step of its grid (DRAG, JITTER and locks are clamped there), so the events of one
 *   TRACK in a chunk come from at most 2 steps: 2 x 8 on the KIT, 2 on each other TRACK;
 * - bounces: a ball's gaps are >= NPIQ_RICO_MIN_GAP samples in Q7, >= NPIQ_RICO_MIN_GAP - 1 once rounded, and a
 *   voice has one ball (a hit ends it): (CHUNK - 1) / (MIN_GAP - 1) + 1 per voice, NPIQ_VOICES voices. */
#define NPIQ_ENGINE_STEPS_PER_CHUNK   2u
#define NPIQ_ENGINE_BOUNCES_PER_CHUNK ((NPIQ_ENGINE_CHUNK - 1u) / (NPIQ_RICO_MIN_GAP - 1u) + 1u)
#define NPIQ_ENGINE_EV_MAX (NPIQ_ENGINE_STEPS_PER_CHUNK * (NPIQ_KIT_INSTR + NPIQ_TRACKS - 1u) + \
                            NPIQ_VOICES * NPIQ_ENGINE_BOUNCES_PER_CHUNK + NPIQ_NOTE_PER_CALL)  /* 22 + 33 + 8 = 63 */
/* of which on the KIT (each a trigger and at most one cut of the KIT's render; make cost's bound): its steps and the
 * balls of its 8 voices */
#define NPIQ_ENGINE_KIT_EV_MAX (NPIQ_ENGINE_STEPS_PER_CHUNK * NPIQ_KIT_INSTR + \
                                NPIQ_KIT_INSTR * NPIQ_ENGINE_BOUNCES_PER_CHUNK + NPIQ_NOTE_PER_CALL)   /* 48 */
/* one KIT voice's events in a chunk: its 2 steps, its ball's 3 bounces and one live note (make cost's bound on each
 * voice's run; the open hat's also holds the closed hat's as chokes: twice this) */
#define NPIQ_ENGINE_VOICE_EV_MAX (NPIQ_ENGINE_STEPS_PER_CHUNK + NPIQ_ENGINE_BOUNCES_PER_CHUNK + 1u)         /* 6 */

/* the shortest step in samples >= a chunk: 48 ticks at NPIQ_BPM100_MAX (Fs x 60 x 100 / (bpm100 x 384) per tick) */
typedef char npiq_engine_step_fits[(48ull * 24000000ull * 6000ull) / (544ull * NPIQ_BPM100_MAX * 384ull)
                                   >= NPIQ_ENGINE_CHUNK ? 1 : -1];

enum npiq_mode { NPIQ_MODE_PROBE, NPIQ_MODE_INSTRUMENT };

/* The FM TRACK (plan 04-03, docs/CORE.md "FM TRACK"). Voices in the pool: 2, provisional until the M0 calibration
 * (Carlos, 2026-12-18; the FM costs more than its line, NPIQ_CYC_FM). */
#define NPIQ_TRACK_FM 1u
#define NPIQ_ENGINE_FM_VOICES 2u
/* The CLOUD TRACK (plan 04-06, docs/CORE.md "CLOUD TRACK"). Voices: V = N = 2, provisional until the M0 calibration
 * (Carlos, 04-04 checkpoint; the CLOUD costs more than its line, NPIQ_CYC_CLOUD). */
#define NPIQ_TRACK_CLOUD 2u
#define NPIQ_ENGINE_CLOUD_VOICES NPIQ_CLOUD_VOICES_MAX

/* Note routing (plan 04-06, docs/CORE.md "Note routing"): the FM and the CLOUD TRACK each have one npiq_route, and
 * one piece of code routes both (the same gate, order, pending offs, ownership). Both pools take npiq_vev events and
 * at most the same number a call: */
#define NPIQ_ENGINE_ROUTE_EV_MAX NPIQ_FM_EV_MAX
typedef char npiq_engine_route_ev_same[NPIQ_FM_EV_MAX == NPIQ_CLOUD_EV_MAX ? 1 : -1];
/* A note's gate off waits in a table of this many (one entry a sounding sequenced note). Proof that 3 suffice: a
 * step's note sounds from at least its grid - half a step to at most its grid + half a step + its gate (one step,
 * rounded up by under 2 samples), so it is pending in a window of about two steps; grid points are about a step
 * apart, so at most 3 steps' notes overlap any instant. One spare; a full table releases the newest note at once
 * (offs_forced). */
#define NPIQ_ENGINE_FM_PENDING 4u
#define NPIQ_ENGINE_CLOUD_PENDING NPIQ_ENGINE_FM_PENDING
/* a TRACK's events a chunk from the sequencer: its 2 steps and its ball's bounces (as NPIQ_ENGINE_VOICE_EV_MAX) */
#define NPIQ_ENGINE_FM_SEQ_MAX (NPIQ_ENGINE_STEPS_PER_CHUNK + NPIQ_ENGINE_BOUNCES_PER_CHUNK)
#define NPIQ_ENGINE_CLOUD_SEQ_MAX NPIQ_ENGINE_FM_SEQ_MAX
/* live notes (on and off) a call: what is left of the pool's event bound after the sequencer's events and the
 * pending offs, so one render call a chunk always holds every event at its own sample (no carry, nothing late); a
 * live note past it waits for the next call, as a KIT note on a busy voice does */
#define NPIQ_ENGINE_FM_LIVE_MAX (NPIQ_FM_EV_MAX - NPIQ_ENGINE_FM_SEQ_MAX - NPIQ_ENGINE_FM_PENDING)
#define NPIQ_ENGINE_CLOUD_LIVE_MAX (NPIQ_CLOUD_EV_MAX - NPIQ_ENGINE_CLOUD_SEQ_MAX - NPIQ_ENGINE_CLOUD_PENDING)
typedef char npiq_engine_fm_live_fits[NPIQ_ENGINE_FM_LIVE_MAX >= 1u &&
                                      NPIQ_ENGINE_FM_LIVE_MAX <= NPIQ_FM_EV_MAX ? 1 : -1];
typedef char npiq_engine_cloud_live_fits[NPIQ_ENGINE_CLOUD_LIVE_MAX >= 1u &&
                                         NPIQ_ENGINE_CLOUD_LIVE_MAX <= NPIQ_CLOUD_EV_MAX ? 1 : -1];
/* the CLOUD's bound by construction: live + sequencer + pending = its pool's NPIQ_CLOUD_EV_MAX (plan 04-06 AC-4) */
typedef char npiq_engine_cloud_ev_bound[NPIQ_ENGINE_CLOUD_LIVE_MAX + NPIQ_ENGINE_CLOUD_SEQ_MAX +
                                        NPIQ_ENGINE_CLOUD_PENDING == NPIQ_CLOUD_EV_MAX ? 1 : -1];
typedef char npiq_engine_route_live_same[NPIQ_ENGINE_FM_LIVE_MAX == NPIQ_ENGINE_CLOUD_LIVE_MAX ? 1 : -1];
typedef char npiq_engine_fm_chunk_fits[NPIQ_ENGINE_CHUNK <= 65535u ? 1 : -1];   /* npiq_vev.offset */

/* One TRACK's routing: its chunk's events, this call's live notes, the sequencer's pending gate offs and the notes
 * a key holds. The render's own (the counters are read by the UI). */
typedef struct npiq_route {
    uint32_t n_off;
    uint32_t off_left[NPIQ_ENGINE_FM_PENDING];   /* samples until each pending gate off (from the chunk's start) */
    uint8_t off_note[NPIQ_ENGINE_FM_PENDING];
    uint32_t live_own[4];                   /* the notes a key holds (bit = note): a key-up releases only these.
                                             * The sequencer holds a note while its gate is pending (off_note) */
    uint32_t nlive;
    uint32_t nev;                           /* the last chunk's count in ev (tests read the list) */
    const npiq_seq *seq;                    /* the gate's source (set at init) */
    uint32_t track;                         /* NPIQ_TRACK_FM or NPIQ_TRACK_CLOUD (set at init) */
    volatile uint32_t notes;                /* note-ons given to the pool since init (sequencer and live) */
    volatile uint32_t offs_forced;          /* gate offs applied at once: the pending table was full (should stay 0) */
    volatile uint32_t dropped;              /* events past the pool's bound in a chunk (only after a tempo jump;
                                             * should stay 0) */
    npiq_vev ev[NPIQ_ENGINE_ROUTE_EV_MAX];  /* a chunk's events, in offset order */
    npiq_vev live[NPIQ_ENGINE_FM_LIVE_MAX]; /* this call's live notes, at the first chunk's offset 0 */
    float out[NPIQ_ENGINE_CHUNK];           /* a chunk of the pool's (mono) sound, added into mix */
} npiq_route;

/* PITCH per TRACK (plan 04-07, docs/CORE.md "PITCH per TRACK"): the pitched TRACKS' index in pitch_in, pitch_word and
 * pitch_drift (0 FM, 1 CLOUD), and the voices a TRACK publishes */
#define NPIQ_PITCHED 2u
#define NPIQ_PW_VOICES 2u
typedef char npiq_pw_fm_fits[NPIQ_ENGINE_FM_VOICES <= NPIQ_PW_VOICES ? 1 : -1];
typedef char npiq_pw_cloud_fits[NPIQ_ENGINE_CLOUD_VOICES <= NPIQ_PW_VOICES ? 1 : -1];

/* the TRACKS on the mix bus (KIT, FM, CLOUD, TAPE: the indices are their TRACK numbers; the TAPE since plan 06-01) */
#define NPIQ_MIX_TRACKS 4u
typedef char npiq_mix_tracks_fit[NPIQ_MIX_TRACKS <= NPIQ_TRACKS && NPIQ_TRACK_TAPE < NPIQ_MIX_TRACKS ? 1 : -1];
/* the TAPE's chunk is the engine's (core/tape/tape.h keeps its own copy of the number) */
typedef char npiq_tape_chunk_same[NPIQ_TAPE_CHUNK == NPIQ_ENGINE_CHUNK ? 1 : -1];

/* the playhead word of a TRACK while stopped (or before its first step) */
#define NPIQ_PLAYHEAD_NONE 0xFFu

/* The SIGNAL screen's scope (plan 05-05, docs/CORE.md "Scope"): the caller's static struct, attached by
 * npiq_engine_scope_attach. While on, the bus is taken as mono int16, clean (after the FX returns, before WEAR) and
 * worn (the limiter's output, before MASTER); each group of NPIQ_SCOPE_DECIM frames gives one entry, clean[i & (LEN-1)]
 * and worn[i & (LEN-1)] from the same frame: the group's frame with the largest |worn - clean|, the earliest on a tie
 * (plan 05-07, D2: the residual's peak, not its first frame). on: written by the UI only (npiq_engine_scope_on, which
 * also drops a group in progress when it turns on). Everything else: written by the render only; n is advanced after
 * both rings' entries of a chunk are written. */
#define NPIQ_SCOPE_LEN   256u
#define NPIQ_SCOPE_DECIM 4u
typedef struct npiq_scope {
    volatile uint32_t on;          /* 1: the render writes the scope */
    volatile uint32_t n;           /* entries written so far (each ring's) */
    uint32_t ph;                   /* the frame offset of the next group's start in the next chunk (0..DECIM-1) */
    uint32_t k;                    /* frames of the group in progress already scanned (0..DECIM-1) */
    int32_t br;                    /* the group in progress: its largest |worn - clean| so far, */
    int16_t bc, bw;                /* and that frame's clean and worn */
    int16_t scratch[NPIQ_ENGINE_CHUNK];   /* a chunk's clean frames, from the clean tap to the worn tap */
    volatile int16_t clean[NPIQ_SCOPE_LEN];
    volatile int16_t worn[NPIQ_SCOPE_LEN];
} npiq_scope;

/* The MIDI tap (plan 07-03, docs/CORE.md "MIDI tap"): the caller's struct and entries, attached by
 * npiq_engine_midi_tap. With a tap the render writes every note on and off it plays, and every clock pulse (24 a beat),
 * each at its frame in the render call: the KIT's hits (note = the instrument; the KIT has no note offs), the TAPE's
 * slice starts (note = the step's note), the FM's and the CLOUD's ons and offs as their pools take them (note = the
 * note, semis = the RICOCHET rise rounded to a semitone), and the live notes. The entries of one call are in frame
 * order. The app takes them after the call and zeroes n and pos before the next (the render is the only writer while
 * it runs; nobody reads during it). Nothing the tap writes changes the sound. */
#define NPIQ_MIDI_TRACK 0x03u    /* kind: the TRACK (0..3) */
#define NPIQ_MIDI_ON    0x04u    /* kind: a note on (else a note off) */
#define NPIQ_MIDI_EXT   0x08u    /* kind: a live note that came in by MIDI (npiq_note.id bit 31) */
#define NPIQ_MIDI_PULSE 0x10u    /* kind: a clock pulse (track, note, vel 0) */
#define NPIQ_MIDI_START 0x20u    /* kind: with PULSE, the pulse of tick 0 (the transport's start) */
#define NPIQ_MIDI_ID_EXT 0x80000000u   /* npiq_note.id: the note came in by MIDI */
#define NPIQ_MIDI_TICKS_PER_PULSE 16u  /* 384 ticks a beat / 24 */
typedef struct npiq_midi_ent {
    uint16_t frame;              /* frames from the call's start (a render call is at most 65 535 frames for the tap:
                                  * the app's are NPIQ_BLOCK_FRAMES; plan 07-03, Carlos (a): 6 B an entry) */
    uint8_t kind, note, vel;
    int8_t semis;
} npiq_midi_ent;                 /* 8 bytes */
typedef struct npiq_midi_tap {
    npiq_midi_ent *e;            /* cap entries, the caller's */
    uint32_t cap;
    uint32_t keep;               /* a note on is refused while fewer than keep + 1 entries are free (room for offs) */
    uint32_t n;                  /* this call's entries */
    uint32_t pos;                /* frames of this call done (the next chunk's start) */
    uint32_t lost_on, lost_off;  /* entries refused: no room (counted, never written over) */
} npiq_midi_tap;

typedef struct npiq_engine {
    npiq_probe probe;
    npiq_seq seq;
    npiq_kit kit;
    npiq_pattern pat[2];           /* pat[live] is the render's; the other is the UI's (docs/CORE.md) */
    npiq_event ev[NPIQ_ENGINE_EV_MAX];
    float mix[2u * NPIQ_ENGINE_CHUNK];   /* a chunk's KIT sound; zeroed as it is put out */
    /* the FM TRACK (plan 04-03): the render's own */
    npiq_fm fm;
    npiq_route fm_r;
    uint32_t fm_patch;                      /* the factory patch chosen (plays while the sound block is own 0) */
    uint32_t mode;                          /* enum npiq_mode, set at init (here: it fills a 64-bit host's
                                             * alignment hole, plan 05-05) */
    /* the CLOUD TRACK (plan 04-06): the render's own */
    npiq_cloud cloud;
    npiq_route cloud_r;
    uint32_t cloud_patch;                   /* the factory patch chosen (plays while own 0) */
    /* PITCH per TRACK (plan 04-07): the blocks last applied, FM and CLOUD (the pools point here); compared with the
     * live pattern's at each call's start, applied only when they differ */
    npiq_track_pitch pitch_in[NPIQ_PITCHED];
    /* the sound blocks last taken (plan 04-08): the engine's own copies, compared with the live pattern's at each
     * call's start; with own 1 the pool plays the copy's patch (never a pattern the UI may edit) */
    npiq_fm_sound fm_sound_in;
    npiq_cloud_sound cloud_sound_in;
    uint32_t seed;                          /* the KIT's noise seed, reapplied at each start (here: it fills a
                                             * 64-bit host's alignment hole, plan 05-05) */
    const npiq_fm_patch *fm_cur;            /* the patch the FM pool plays: a factory patch or &fm_sound_in.patch */
    const npiq_cloud_patch *cloud_cur;      /* likewise for the CLOUD */
    npiq_scope *scope;                      /* the SIGNAL screen's scope (plan 05-05, docs/CORE.md "Scope"): the
                                             * caller's (npiq_engine_scope_attach), or NULL */
    npiq_tape *tape;                        /* the TAPE (plan 06-01, docs/TAPE.md): the caller's state and line
                                             * (npiq_engine_tape_attach), or NULL: TRACK 4 silent */
    npiq_midi_tap *mtap;                    /* the MIDI tap (plan 07-03): the caller's (npiq_engine_midi_tap), or
                                             * NULL: the render writes nothing */
    /* the user TUNING tables 8-15 (plan 04-09): the render's own copy, which both pools read (12-TET from init; a
     * panic, a stop or a patch change keeps it). Replaced whole at a call's start from bank_in (npiq_tuning_publish),
     * so a call never reads a half-written table; a voice hears a new table from its next note */
    npiq_tuning_bank bank;
    /* written by the UI only while bank_req == bank_ack (npiq_tuning_publish), read by the render at a call's start */
    npiq_tuning_bank bank_in;

    /* the mix bus (plan 05-01, docs/MIX.md): the SIGNAL blocks last taken (the engine's own copies, compared with the
     * live pattern's at each call's start), the gains of the TRACKS that sound (KIT, FM, CLOUD; the TAPE's block is
     * stored only), and the two mono send buses: a chunk's send sums, filled while any TRACK sends (sends_on), not
     * heard until plan 05-03; all zeros while nothing sends */
    npiq_track_signal signal_in[NPIQ_TRACKS];
    npiq_mix_ch mixch[NPIQ_MIX_TRACKS];
    uint32_t sends_on;
    float send_echo[NPIQ_ENGINE_CHUNK];
    float send_rev[NPIQ_ENGINE_CHUNK];
    /* the master limiter on the dry bus, before MASTER (plan 05-01): its gain, 1.0f at init */
    npiq_limiter lim;
    /* WEAR on the dry bus, between the mix and the limiter (plan 05-02, docs/WEAR.md): the master block last taken
     * (compared with the live pattern's at each call's start) and the chain's state; init clears it, a panic, a stop
     * or a pattern change keeps it */
    npiq_master_signal wear_in;
    npiq_wear wear;
    /* the echo and the reverb on the sends (plan 05-03, docs/FX.md): the FX block last taken (compared with the live
     * pattern's at each call's start) and the effects' state; the lines are the caller's (npiq_engine_fx_attach) */
    npiq_fx_signal fx_in;
    npiq_fx fx;
    /* PUMP (plan 05-04, docs/PUMP.md): the block last taken (compared with the live pattern's at each call's start) and
     * the envelope; the amounts are the SIGNAL blocks' pump bytes (signal_in). Init clears it; a panic takes env to 0
     * (a 32-sample fall); a stop, a pattern change or a key change keep it */
    npiq_pump_signal pump_in;
    npiq_pump pump;

    /* written by the UI only, read by the render at a block start */
    volatile uint32_t published;   /* publishes so far */
    volatile uint32_t play_req;    /* the wanted transport state: 0 stopped, 1 playing (a level, not an edge) */
    volatile uint32_t panic_req;   /* panics asked for so far (npiq_panic) */
    volatile uint32_t fm_patch_req;   /* the FM TRACK's factory patch (enum npiq_fm_factory), taken at a block start */
    volatile uint32_t cloud_patch_req;   /* the CLOUD TRACK's factory patch (enum npiq_cloud_factory), likewise */
    volatile uint32_t bank_req;    /* tuning banks published so far (npiq_tuning_publish) */
    volatile uint32_t pump_hit_req;   /* manual PUMP hits asked for so far (npiq_engine_pump_hit) */
    /* written by the render only, read by the UI */
    volatile uint32_t ack;         /* the last publish taken */
    volatile uint32_t panic_ack;   /* the last panic taken */
    volatile uint32_t bank_ack;    /* the last tuning bank taken */
    volatile uint32_t bank_takes;  /* tuning banks copied since init (one per publish; plan 04-09) */
    volatile uint32_t live;        /* which pattern the render reads */
    volatile uint32_t playing;
    volatile uint32_t playhead[NPIQ_TRACKS];   /* the step each TRACK last played, or NPIQ_PLAYHEAD_NONE */
    volatile uint32_t events;      /* events emitted since init (every TRACK, bounces included) */
    volatile uint32_t kit_hits;    /* KIT hits (steps and bounces) since init */
    volatile uint32_t inst_hits[NPIQ_KIT_INSTR];   /* the same, per instrument (plan 03-06) */
    volatile int32_t kit_dev;      /* the last KIT hit's DEVIATION, samples (+ late) */
    volatile int32_t inst_dev[NPIQ_KIT_INSTR];   /* each KIT instrument's last DEVIATION, samples */
    volatile uint32_t pitch_applies;   /* PITCH blocks applied since init (a changed block; plan 04-07) */
    volatile uint32_t sound_applies;   /* sound blocks taken since init (a changed block; plan 04-08) */
    volatile uint32_t signal_applies;  /* calls that took a changed SIGNAL block since init (plan 05-01) */
    volatile uint32_t wear_applies;    /* calls that took a changed master block since init (plan 05-02) */
    volatile uint32_t fx_applies;      /* calls that took a changed FX block since init (plan 05-03) */
    volatile uint32_t pump_applies;    /* calls that took a changed PUMP block or amount since init (plan 05-04) */
    volatile uint32_t pump_hit_ack;    /* the last manual hit request taken */
    volatile uint32_t pump_hits;       /* calls that took manual hits since init (each fires once); the requests merged
                                        * into one (several between two calls) are pump_hit_ack - pump_hits */
    volatile uint32_t pump_word;       /* depth x env, 0..255, at the last call's end (the SIGNAL screen's curve) */
    /* the PITCH screen's words, written once a call (at its end): per pitched TRACK and voice, the note, sounding,
     * and the whole DEVIATION from 12-TET (core/voice/vpitch.h npiq_vpitch_word); and DRIFT alone in tenths of a
     * cent (the FM: the voice's walk at its next tick boundary; the CLOUD: its oscillators' mean). Each a single
     * aligned word: a reader never sees half of one; the two of a voice may be one call apart (one frame at most). */
    volatile uint32_t pitch_word[NPIQ_PITCHED][NPIQ_PW_VOICES];
    volatile int32_t pitch_drift[NPIQ_PITCHED][NPIQ_PW_VOICES];
    volatile uint8_t rico_k[NPIQ_VOICES + 1u];  /* each voice's last sound: 0 its hit, k its RICOCHET bounce k;
                                              NPIQ_RICO_K_NONE since init or the transport's start (plan 03-07). The
                                              extra byte (in what was padding) takes the masked index's one value
                                              past the voices, so a corrupt track can never write outside */
    /* the UI's own */
    uint32_t edit_pending;         /* published, and not yet brought up to date by npiq_edit_sync */
    uint32_t note_full;            /* pushes refused: the queue was full */

    /* live notes: two single-producer single-consumer rings (indices wrap freely; entry before index, NPIQ_BARRIER) */
    npiq_note note_q[NPIQ_NOTE_QUEUE];
    volatile uint32_t note_head;   /* written by the UI only */
    volatile uint32_t note_tail;   /* written by the render only */
    npiq_note_stamp stamp_q[NPIQ_NOTE_QUEUE];
    volatile uint32_t stamp_head;  /* written by the render only */
    volatile uint32_t stamp_tail;  /* written by the UI only */
    volatile uint32_t stamp_lost;  /* stamps the render could not hand back (the ring full): their notes still sound */
    volatile uint32_t live_hits;   /* live KIT notes played since init */
    /* the render's own: how many live KIT hits this call's first chunk carries (in ev[0..nlive), before the
     * sequencer's events) */
    uint32_t nlive;
    /* the render's context only (npiq_render_start_at, plan 07-04): the tick the next start begins at (0: step 0) */
    uint32_t start_tick;
} npiq_engine;

#endif
