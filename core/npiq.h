/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - core/'s public interface.
 *
 * core/ is pure C99: no SDK, no platform header, no allocation, no I/O, no locks, no libm, no mutable
 * globals. Everything lives in an npiq_engine the caller owns. See docs/CORE.md. */
#ifndef NPIQ_H
#define NPIQ_H

#include <stdint.h>
#include "engine.h"

/* The FM-1's sample rate: 24 MHz / 544 = 44117.647... Hz (HANDOFF section 3). */
#define NPIQ_FS_NUM      24000000u
#define NPIQ_FS_DEN      544u
#define NPIQ_FS_NOMINAL  44118u          /* the integer rate written in WAV headers */

/* master_q12 at unity (fm1-base plat_master: 0..4096). */
#define NPIQ_MASTER_UNITY 4096u

/* Set up an engine in probe mode from a seed (the test signal of plan 02-01; golden d065e8d6). Same seed, same
 * output, bit for bit, on the same binary. */
void npiq_init(npiq_engine *e, uint32_t seed);

/* Set up an engine in instrument mode: the sequencer plays the pattern (both buffers start as a copy of p, or of
 * npiq_pattern_init's defaults if p is NULL) at bpm100, the KIT sounds TRACK 0 (its noise seeded from seed);
 * TRACKS 1-3 are sequenced but have no voices yet. Stopped. Not for the audio path. */
void npiq_init_instrument(npiq_engine *e, uint32_t seed, uint32_t bpm100, const npiq_pattern *p);

/* The FX's delay lines (plan 05-03, docs/FX.md): the caller's static int16 buffers, attached once after
 * npiq_init_instrument (not the audio path: they are zeroed here). echo needs NPIQ_ECHO_LEN samples, rev NPIQ_REV_LEN;
 * NULL or shorter: that effect stays off. Returns a bit per effect attached (1 echo, 2 reverb). */
uint32_t npiq_engine_fx_attach(npiq_engine *e, int16_t *echo, uint32_t echo_len, int16_t *rev, uint32_t rev_len);

/* The TAPE (plan 06-01, docs/TAPE.md): the caller's static state and line of n >= NPIQ_TAPE_LEN int16 samples
 * (NPIQ_RAM_TAPE), attached once after npiq_init_instrument (it zeroes both, outside the audio path). A NULL state or
 * line, or a short line: TRACK 4 stays silent and never records (0 returned). Returns 1 when attached. */
uint32_t npiq_engine_tape_attach(npiq_engine *e, npiq_tape *t, int16_t *line, uint32_t n);

/* Render n stereo frames, interleaved L R, 24-bit in int32 (+-8388607): the same shape as fm1-base's
 * app_render (plat.h), which calls it from the audio interrupt. master_q12: 0..4096 (4096 = unity,
 * higher values count as 4096), read once per call. Any n, including 0 (writes nothing); the output
 * does not depend on how a render is split into calls, except that the transport and a published pattern are
 * taken at the start of a call. lr must hold 2 * n samples (the caller checks it: nothing is checked here, in
 * the audio interrupt). */
void npiq_render(npiq_engine *e, int32_t *lr, uint32_t n, uint32_t master_q12);

/* ---- the UI's side (main loop; never from the audio interrupt). docs/CORE.md, "Pattern handover". ----
 *
 * EDITABLE: npiq_edit_begin gives the pattern the UI may write (the render never reads it).
 * PENDING:  after npiq_edit_publish, until the render takes it at its next block start.
 * STALE:    taken: the UI's buffer is now the old pattern. npiq_edit_sync copies the live one into it -> EDITABLE.
 * While PENDING or STALE, npiq_edit_begin returns NULL and npiq_edit_publish returns -1 (busy). */
enum npiq_edit_state { NPIQ_EDIT_EDITABLE, NPIQ_EDIT_PENDING, NPIQ_EDIT_STALE };

uint32_t npiq_edit_state(const npiq_engine *e);
npiq_pattern *npiq_edit_begin(npiq_engine *e);
int npiq_edit_publish(npiq_engine *e);
/* STALE -> EDITABLE (0); EDITABLE: nothing to do (0); PENDING: -1 (busy). */
int npiq_edit_sync(npiq_engine *e);
/* The newest pattern the UI wrote, for reading only (what the STAGE should show): its own buffer while EDITABLE,
 * the published one while PENDING or STALE. Safe against the render's swap happening during the call. */
const npiq_pattern *npiq_edit_view(const npiq_engine *e);

/* The pattern the render plays, for reading only (it may be read while the render reads it). */
const npiq_pattern *npiq_live_pattern(const npiq_engine *e);

/* The transport: 1 play, 0 stop (one word; taken at the next block start). Start: every TRACK at step 0, loop 0.
 * Stop: nothing more is emitted, sounding voices ring out; the FM and CLOUD TRACKS' sequenced notes are released (live
 * ones sound until their key-up). */
void npiq_transport(npiq_engine *e, uint32_t play);

/* A start at an exact frame (plan 07-04, docs/CORE.md "Start at a frame"): called in place of npiq_render, from the
 * render's own context (fm1-base's app_render), never from the main loop. f < n: frames 0..f-1 render as before
 * (stopped, or playing on), and the transport starts at frame f, at tick `tick` (0: step 0; else as
 * npiq_seq_restart_at); returns 1. f >= n: the whole call renders as npiq_render and nothing starts; returns 0 (the
 * caller asks again in the next call, at f - n). The output is npiq_render's
 * at a block split at f, with the start taken there. An outside TAPE block (npiq_engine_tape_input) is carried
 * across the split */
uint32_t npiq_render_start_at(npiq_engine *e, int32_t *lr, uint32_t n, uint32_t master_q12, uint32_t f, uint32_t tick);

/* Silence now, from the main loop while the render may run (the platform's app_panic): the transport stops and every
 * KIT, FM and CLOUD sound fades out over 32 samples, from the next block start. Nothing else changes (the patterns, the handover);
 * safe at any time, unlike npiq_init_instrument, which must not run while the render can. */
void npiq_panic(npiq_engine *e);

/* Hand the user TUNING tables (8-15) to the render (plan 04-09: MTS SysEx, docs/MIDI.md). The whole bank is copied
 * into the engine's bank_in and taken, whole, at the next render call's start; a voice hears it from its next note.
 * Returns 0, or -1 while the previous publish has not been taken yet (nothing written: try again later, with the
 * newest bank). UI side only. */
int npiq_tuning_publish(npiq_engine *e, const npiq_tuning_bank *b);

/* 1 while a published bank waits for the render. */
uint32_t npiq_tuning_pending(const npiq_engine *e);

/* ---- live notes (main loop): docs/CORE.md, "Live notes" ----
 * npiq_note_push: 0, or -1 when the queue is full (counted in note_full; nothing overwritten). The note plays at the
 * next render call's start: a KIT note as its instrument's hit (velocity 1..127; 0 plays at 1); an FM (TRACK 1) note
 * on the FM pool, velocity 0 = its key-up (it releases only a note a live note-on started; plan 04-03); a CLOUD
 * (TRACK 2) note likewise on the CLOUD pool (plan 04-06); a TRACK 3 note plays slice note & 7 of the TAPE (plan
 * 06-02) at the next call's start, whatever the queue holds before it (its stamp follows the queue), its key-up
 * nothing. A key-up gets no
 * stamp. At most NPIQ_ENGINE_FM_LIVE_MAX FM and as many CLOUD notes a call: more wait for the next call, and so does
 * every note pushed after them (take order = push order). npiq_note_taken: 1 and the oldest stamp not yet read, or 0. npiq_note_lost: stamps dropped (the UI did not read
 * them in time). */
int npiq_note_push(npiq_engine *e, const npiq_note *n);
int npiq_note_taken(npiq_engine *e, npiq_note_stamp *out);

/* The glitch gesture held on the TAPE (plan 06-03, docs/TAPE.md "Glitch"): one word, NPIQ_GLITCH_WORD (core/tape/
 * tape.h: window, intensity, mode, reverse, half, press count), a level taken at the next call's start; none releases.
 * No effect with the TAPE off. Main loop only */
void npiq_glitch_push(npiq_engine *e, uint32_t word);
uint32_t npiq_note_lost(const npiq_engine *e);

/* The FM TRACK's factory patch (enum npiq_fm_factory; one word, taken at the next block start; an unknown index is
 * ignored). Voices take it at their next note; a change between poly and mono stops them (32-sample fade). */
void npiq_fm_patch_select(npiq_engine *e, uint32_t patch);

/* The CLOUD TRACK's factory patch (enum npiq_cloud_factory; one word, taken at the next block start; an unknown index
 * is ignored). Voices take it at their next note: a change never cuts a sounding note (plan 04-06). */
void npiq_cloud_patch_select(npiq_engine *e, uint32_t patch);

/* PUMP (plan 05-04, docs/PUMP.md). A manual hit: the envelope fires at the next render call's first sample, as a key
 * event (hits asked for between two calls are one hit; ignored while PUMP is off). One word, UI side only. */
void npiq_engine_pump_hit(npiq_engine *e);

/* depth x the envelope, 0..255, at the last render call's end (one aligned word written by the render only) */
uint32_t npiq_engine_pump_word(const npiq_engine *e);

/* The SIGNAL screen's scope (plan 05-05, docs/CORE.md "Scope"; npiq_scope in engine.h): the caller's static struct,
 * attached once after npiq_init_instrument (not the audio path: it is zeroed here, off). Returns 0, or 1 for NULL
 * (detached). The scope never changes the sound. */
uint32_t npiq_engine_scope_attach(npiq_engine *e, npiq_scope *s);

/* The MIDI tap (plan 07-03; npiq_midi_tap in engine.h): set once after npiq_init_instrument, or NULL (none). Not the
 * audio path. Its n, pos and counters are zeroed here. */
void npiq_engine_midi_tap(npiq_engine *e, npiq_midi_tap *t);

/* 1 while the UI shows the scope, 0 otherwise: taken at the next chunk (one word, UI side only). Off, the render
 * makes no scope call and the ring and the index stay as they are. */
void npiq_engine_scope_on(npiq_engine *e, uint32_t on);

/* The scope's entries written so far (one aligned word written by the render only, after both rings' entries of a
 * chunk): entry i (i < this) is at clean[i & (LEN-1)] and worn[i & (LEN-1)] until entry i + LEN overwrites it; 0 when
 * none is attached. */
uint32_t npiq_engine_scope_index(const npiq_engine *e);

/* The TAPE's arm (a level, taken at the next call) and erase (O(1), taken at the next call: a playing tape fades out
 * over NPIQ_TAPE_XF half-rate samples first). npiq_panic disarms it. Nothing without a TAPE attached. */
void npiq_engine_tape_arm(npiq_engine *e, uint32_t on);
void npiq_engine_tape_erase(npiq_engine *e);

/* The TAPE's source (plan 07-04, docs/TAPE.md "Source"): 0 the bus (the default), 1 the USB input; a level taken at the
 * next call, switched by a crossfade of NPIQ_TAPE_SRC_XF frames on the record input and TRACK 4's input monitor.
 * UI side. Nothing without a TAPE attached */
void npiq_engine_tape_source(npiq_engine *e, uint32_t usb);
/* The USB input for the next npiq_render (or npiq_render_start_at) only, from the render's own context just before
 * it: lr is the call's n frames, stereo interleaved, 24-bit (+-8388607), or NULL (silence). The render reads it only
 * while the source is USB or crossfading, and forgets it at its end (never read after the call returns) */
void npiq_engine_tape_input(npiq_engine *e, const int32_t *lr);

/* Tempo, BPM x 100 (one word; taken at the next block while playing, or at the next start). */
void npiq_set_bpm(npiq_engine *e, uint32_t bpm100);

#endif
