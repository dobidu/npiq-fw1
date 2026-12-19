/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the FM TRACK's voice: 4 sine operators, 8 algorithms, feedback on operator 4, an envelope per operator
 * on the 32-sample control tick, one npiq_pmod per voice for its pitch (HANDOFF 5.1 and 5.3, docs/FM.md).
 *
 * Settings live in an npiq_fm_patch the caller owns. The pool works it out once (npiq_fm_prepare, at init and
 * npiq_fm_set_patch); a voice copies what it needs at a note and keeps it until its next note, as a KIT voice does;
 * only the pitch modulation settings act at once (npiq_fm_set_patch calls npiq_pmod_set). Whoever writes a patch the render reads must follow the KIT's
 * handover rule (docs/CORE.md): the UI writes a copy, the render takes it at a block start.
 *
 * Audio path (no allocation, lock, I/O, libm): npiq_fm_render, npiq_fm_voice_note, npiq_fm_voice_release,
 * npiq_fm_voice_run, npiq_fm_set_patch, npiq_fm_all_off. npiq_fm_patch_clamp and npiq_fm_init are for set-up and
 * the UI side. */
#ifndef NPIQ_FM_H
#define NPIQ_FM_H

#include <stdint.h>
#include "vev.h"
#include "vpitch.h"
#include "../pitch/pmod.h"
#include "../pitch/tuning.h"

#define NPIQ_FM_OPS         4u
#define NPIQ_FM_ALGS        8u
#define NPIQ_FM_VOICES_MAX  6u      /* HANDOFF 5.1: 4-6; the count in use is set at init (plan 04-02 checkpoint) */
#define NPIQ_FM_FB_MAX      7u
#define NPIQ_FM_LEVEL_MAX  99u
#define NPIQ_FM_COARSE_MAX 31u      /* 0 = x0.5, n = xn */
#define NPIQ_FM_FINE_MAX   99u      /* + fine % of the coarse ratio */
#define NPIQ_FM_DETUNE_MAX 50       /* cents, either way */
#define NPIQ_FM_VEL_MAX     7u
#define NPIQ_FM_TIME_MAX 10000u     /* ms, attack / decay / release */
#define NPIQ_FM_MONO_STACK  8u      /* held notes remembered in mono-legato (last-note priority) */
#define NPIQ_FM_XFADE      32u      /* samples: a retriggered or stolen voice's old sound fades over this */

/* A modulator at full level (99, envelope 1, velocity full) moves its target's phase by this many turns: 2 turns =
 * 12.6 rad, about the deepest index of classic 4-op FM, far into the metallic range. Larger only adds aliasing. */
#define NPIQ_FM_INDEX_MAX 2.0f

/* Feedback k (1..7) on operator 4: its phase moves by NPIQ_FM_FB_TURNS x 2^(k - 7) times the mean of its last two
 * outputs (the mean is the usual cure for feedback "hunting"); k = 0 is off. Measured (plan 04-02, test_feedback):
 * with the mean, the tone stays a clean saw-like spectrum up to 0.3 turn (1.9 rad) and turns to noise from 0.35;
 * without it, from 0.2. So k = 7 is 0.3 turn. */
#define NPIQ_FM_FB_TURNS 0.3f

/* Events in one npiq_fm_render call, at most: the sequencer's 2 steps a chunk on the FM TRACK twice over (steps and
 * the RICOCHET bounces that fall in a chunk) and the 8 live notes a call (core/engine.h NPIQ_NOTE_PER_CALL). make cost
 * counts the render at this bound. */
#define NPIQ_FM_EV_MAX 12u
#define NPIQ_FM_BAND_STEPS 16u   /* the band cap's resolution (patch.bandlimit) */

/* The voice's sine: a table of NPIQ_FM_SINE_N + 1 points of sin(2 pi i / N), read with linear interpolation (const:
 * rodata, read from XIP flash on the device; cache misses are not in the cost model, so the M0 calibration checks it).
 * npiq_fm_sin(x) = the voice's sin(2 pi x), for x > -8 (tests). */
#define NPIQ_FM_SINE_N 1024u
extern const float npiq_fm_sine[NPIQ_FM_SINE_N + 1u];
float npiq_fm_sin(float x);

/* Velocity: npiq_fm_vel[v] = the gain at sensitivity 1 (10^(-(1/7) 40 (127 - v) / 126 / 20)); at sensitivity s a note
 * takes npiq_fm_vel[v]^s, by multiplies (generated with the sine, tools/tables/gen_fm_sine.py). */
extern const float npiq_fm_vel[128];

enum npiq_fm_mode { NPIQ_FM_POLY, NPIQ_FM_MONO };

typedef struct npiq_fm_op_set {
    uint8_t coarse;        /* 0..31 */
    uint8_t fine;          /* 0..99 */
    int8_t detune;         /* cents, -50..+50 */
    uint8_t level;         /* 0..99: amplitude 2^((level - 99) / 8), 0 = off */
    uint8_t vel_sens;      /* 0..7: gain_dB = -(s / 7) x 40 x (127 - vel) / 126 */
    uint8_t sustain;       /* 0..99, same curve as level; 0: the decay falls to silence */
    uint16_t attack;       /* ms, 0..10 000: linear in amplitude, 0 = full at the note's own sample */
    uint16_t decay;        /* ms, 0..10 000: full level to sustain, exponential (a straight line in dB) */
    uint16_t release;      /* ms, 0..10 000: time to fall 60 dB, exponential */
} npiq_fm_op_set;

typedef struct npiq_fm_patch {
    npiq_fm_op_set op[NPIQ_FM_OPS];   /* op[0] = operator 1 .. op[3] = operator 4 (feedback) */
    uint8_t alg;           /* 0..7 (docs/FM.md) */
    uint8_t fb;            /* 0..7 */
    uint8_t mode;          /* enum npiq_fm_mode */
    uint8_t level;         /* 0..99: the voice's output, same curve */
    uint8_t table;         /* TUNING 0..15 */
    uint8_t ref;           /* TUNING reference pitch class 0..11 */
    uint8_t bandlimit;     /* 0/1: cap the modulation index at each note so the spectrum stays under 0.45 Fs
                            * (Carson's rule; docs/FM.md "Aliasing"); 1 in npiq_fm_patch_init */
    uint8_t pad;
    npiq_pmod_cfg pmod;    /* DRIFT, glide, vibrato; each voice seeds its DRIFT with seed ^ (0x9E3779B9 (voice + 1)) */
} npiq_fm_patch;

/* one bit a stage (0 = off): the voice tests them with a mask, which the compiler keeps as tests (equal compares on one
 * value become a jump table, and make cost then counts every stage's code where one runs) */
enum npiq_fm_stage { NPIQ_FM_ENV_OFF = 0, NPIQ_FM_ENV_ATT = 1, NPIQ_FM_ENV_DEC = 2, NPIQ_FM_ENV_SUS = 4,
                     NPIQ_FM_ENV_REL = 8 };

typedef struct npiq_fm_opv {
    float p;               /* phase, table units (NPIQ_FM_SINE_N a turn; wrapped into [0, N) once a tick) */
    float r;               /* frequency ratio to the voice's pitch (coarse, fine, detune) */
    float c;               /* phase step a sample for the current tick, table units (NPIQ_FM_SINE_N a turn) */
    float g;               /* gain: amplitude x velocity x role (carrier: voice level / carriers; modulator:
                            * NPIQ_FM_INDEX_MAX x NPIQ_FM_SINE_N, its output in table units; operator 4 leaves its
                            * role to role4) */
    float e0, de, eb;      /* envelope: at the ramp's start, its per-sample step, at the next tick boundary. Now it
                            * is e0 + (samples since the ramp's start) x de (npiq_fm_env_now): a formula, so it does
                            * not depend on how the render is split */
    float m, d;            /* the operator's multiplier g x envelope, carried sample by sample, and its step */
    float att;             /* attack: rise a sample */
    float kd, fd;          /* decay: log2 slope a sample, factor a tick */
    float kr, fr;          /* release: the same */
    float sus, sfl;        /* sustain amplitude; the decay's floor (sus, or -60 dB when sus is 0) */
    uint32_t st;           /* enum npiq_fm_stage */
} npiq_fm_opv;

typedef struct npiq_fm_voice {
    npiq_fm_opv op[NPIQ_FM_OPS];
    npiq_pmod pm;
    float f1, f2;          /* operator 4's last two outputs, before its role */
    float fbc;             /* feedback: table units of phase per unit of (f1 + f2) */
    float role4;           /* operator 4's role gain */
    float last;            /* the last value this voice put out */
    float tail, mix;       /* crossfade: the old sound's last value, the new sound's weight */
    uint32_t xn;           /* crossfade samples left (0: none) */
    uint32_t alg, car;     /* algorithm; carrier mask (bit k = operator k + 1) */
    uint32_t on;           /* sounding (a fading tail alone does not count) */
    uint32_t gate;         /* the note is held */
    uint32_t note;
    uint32_t start;        /* the pool's note counter at this voice's note (oldest-note stealing) */
    uint32_t j0;           /* the tick phase (pm.j) where the envelopes' current ramp started */
    uint32_t fresh;        /* a note since the last segment: take the phase steps from its first sample */
} npiq_fm_voice;

/* a patch worked out for notes (npiq_fm_prepare) */
typedef struct npiq_fm_prep_op {
    float r;               /* frequency ratio */
    float amp;             /* level x role (as npiq_fm_opv.g, before velocity) */
    uint32_t vs;           /* velocity sensitivity 0..7: the gain is npiq_fm_vel[vel]^vs */
    float att, sus, sfl, kd, fd, kr, fr;   /* the envelope's, as in npiq_fm_opv */
    uint32_t att0;         /* attack 0: full at the note's own sample */
} npiq_fm_prep_op;

typedef struct npiq_fm_prep {
    npiq_fm_prep_op op[NPIQ_FM_OPS];
    float role4, fbc;
    uint32_t alg, car;
    uint32_t bandlimit;
    float band[NPIQ_FM_BAND_STEPS + 1u];   /* bandlimit: the band at a frequency of 1, index scaled by i / STEPS */
} npiq_fm_prep;

/* scratch for one voice's tick segment: two modulator buffers and, under a crossfade, the voice's output (shared by a
 * pool's voices, which render one at a time) */
typedef struct npiq_fm_scratch {
    float a[NPIQ_PMOD_TICK];
    float b[NPIQ_PMOD_TICK];
    float y[NPIQ_PMOD_TICK];
} npiq_fm_scratch;

enum npiq_fm_ev_type { NPIQ_FM_EV_ON = NPIQ_VEV_ON, NPIQ_FM_EV_OFF = NPIQ_VEV_OFF, NPIQ_FM_EV_ALL_OFF = NPIQ_VEV_ALL_OFF };

typedef npiq_vev npiq_fm_event;   /* core/voice/vev.h: one event type for both pools (plan 04-06) */

typedef struct npiq_fm {
    npiq_fm_voice v[NPIQ_FM_VOICES_MAX];
    npiq_fm_scratch s;
    const npiq_fm_patch *patch;
    npiq_fm_prep prep;     /* the patch, worked out (at init and set_patch) */
    const npiq_tuning_bank *bank;   /* user tables; NULL: factory tables only */
    const npiq_track_pitch *tp;     /* the TRACK's PITCH block (plan 04-07), or NULL: the patch's pitch */
    uint32_t table, ref;   /* the TUNING in force (the patch's, or the block's when it owns the pitch) */
    uint32_t nv;           /* voices in use, 1..NPIQ_FM_VOICES_MAX */
    uint32_t mode;         /* the mode the voices were started in */
    uint32_t count;        /* notes started (stealing order) */
    uint8_t held[NPIQ_FM_MONO_STACK];   /* mono: held notes, oldest first */
    uint32_t nheld;
    /* counted, never silent (plan 04-02 AC-5, AC-6) */
    uint32_t refused;      /* note > 127, velocity 0 or > 127, offset >= n, unknown type, more than EV_MAX */
    uint32_t stray;        /* note-offs for a note not held */
    uint32_t late;         /* events out of order, applied at the current position */
    uint32_t dropped;      /* mono: held notes pushed out of the stack */
} npiq_fm;

/* The default patch: every operator silent (level 0, ratio 1), algorithm 0, no feedback, poly, voice level 99, 12-TET
 * on C, the band cap ON (Carlos, 2026-12-18), pitch modulation off. A sound starts from here. */
void npiq_fm_patch_init(npiq_fm_patch *p);

/* Clamp every setting to its range; returns how many were changed. */
int npiq_fm_patch_clamp(npiq_fm_patch *p);

/* The patch's per-note values, once (set-up, or npiq_fm_set_patch: a few thousand cycles). */
void npiq_fm_prepare(npiq_fm_prep *d, const npiq_fm_patch *p);

/* One voice at rest (pitch from the patch's pmod settings, DRIFT seeded from seed). */
void npiq_fm_voice_init(npiq_fm_voice *v, const npiq_fm_patch *p, uint32_t seed);

/* A note at `cents` (npiq_pitch_cents), velocity 1..127, before the voice's next sample. legato != 0 and the voice
 * sounding: only the pitch moves (a glide), envelopes and phases go on. Otherwise the voice restarts: phases at 0,
 * envelopes from the attack; if it was sounding, its old sound fades over NPIQ_FM_XFADE samples. */
void npiq_fm_voice_note(npiq_fm_voice *v, const npiq_fm_prep *d, uint32_t note, float cents, uint32_t vel,
                        int legato);

/* The note's release, from the voice's next sample. */
void npiq_fm_voice_release(npiq_fm_voice *v);

/* Stop at once: the last value fades over NPIQ_FM_XFADE samples. */
void npiq_fm_voice_kill(npiq_fm_voice *v);

/* Operator k's envelope now (0..1), from the ramp's formula (tests, the screen). */
float npiq_fm_env_now(const npiq_fm_voice *v, uint32_t k);

/* n samples of the voice added into out (never overwritten). A silent voice costs one check. */
void npiq_fm_voice_run(npiq_fm_voice *v, npiq_fm_scratch *s, uint32_t n, float *out);

/* A pool of nv voices (1..NPIQ_FM_VOICES_MAX) playing patch p (which must outlive it), tunings from bank. */
void npiq_fm_init(npiq_fm *fm, uint32_t nv, const npiq_fm_patch *p, const npiq_tuning_bank *bank, uint32_t seed);

/* A new patch: voices take it at their next note, pitch modulation at once. A change of mode stops every voice
 * (each fades over NPIQ_FM_XFADE samples). Render context only, between renders, like the events (RT-01): it
 * rewrites the pool's prepared patch, which a note reads; the UI edits its own copy and hands it over. It costs
 * npiq_fm_prepare (a few thousand cycles; RT-02: the engine bounds how often). */
void npiq_fm_set_patch(npiq_fm *fm, const npiq_fm_patch *p);

/* The TRACK's PITCH block (plan 04-07): tp (which must outlive the pool, or NULL) replaces the patch's TUNING and pitch
 * modulation while tp->own is 1, now and over every later patch (npiq_fm_set_patch reads it). The TUNING acts from
 * each voice's next note, the pitch modulation at once (npiq_pmod_set). Render context only, as npiq_fm_set_patch;
 * the engine calls it only when the block changed. */
void npiq_fm_set_pitch(npiq_fm *fm, const npiq_track_pitch *tp);

/* Every voice stops (fading over NPIQ_FM_XFADE samples); mono's held notes are forgotten. */
void npiq_fm_all_off(npiq_fm *fm);

/* n samples (any n) added into out, with nev events (at most NPIQ_FM_EV_MAX, offsets in order, < n) applied at their
 * sample. A note-on sounds at its TUNING pitch plus the event's cents (RICOCHET rise), held within MIDI 0..127. out must not point into the pool (its scratch): the operators write through restrict pointers (RT-03). */
void npiq_fm_render(npiq_fm *fm, const npiq_fm_event *ev, uint32_t nev, uint32_t n, float *out);

#endif
