/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the CLOUD TRACK's voice: N band-limited oscillators (saw or pulse) in unison, spread in cents around the
 * note, each with its own DRIFT; their sum through one resonant low-pass (a TPT state-variable filter); an amplitude
 * and a filter envelope on the 32-sample control tick; one npiq_pmod a voice for the note's pitch (TUNING, glide,
 * vibrato). HANDOFF 5.1 ("detuned oscillators in unison with DRIFT per voice + filter; long attack and release") and
 * 5.3 ("detuned unison on CLOUD, spread in cents"); docs/CLOUD.md.
 *
 * Settings live in an npiq_cloud_patch the caller owns. The pool works it out once (npiq_cloud_prepare, at init and
 * npiq_cloud_set_patch); a voice copies what it needs at a note and keeps it until its next note, as the FM voice
 * does; only the pitch modulation settings act at once. Whoever writes a patch the render reads follows the KIT's
 * handover rule (docs/CORE.md).
 *
 * Audio path (no allocation, lock, I/O, libm): npiq_cloud_render and what it reaches, npiq_cloud_set_patch,
 * npiq_cloud_all_off, npiq_cloud_svf_set, npiq_cloud_svf_run. npiq_cloud_patch_clamp, npiq_cloud_patch_init and
 * npiq_cloud_init are for set-up and the UI side. */
#ifndef NPIQ_CLOUD_H
#define NPIQ_CLOUD_H

#include <stdint.h>
#include "vev.h"
#include "vpitch.h"
#include "../pitch/pmod.h"
#include "../pitch/tuning.h"

#define NPIQ_CLOUD_OSC_MAX     2u      /* oscillators a voice (the patch's osc, 1..2): Carlos, 04-04 checkpoint,
                                        * provisional until the M0 calibration (docs/BUDGETS.md) */
#define NPIQ_CLOUD_VOICES_MAX  2u      /* HANDOFF 5.1 asks 4; 2 by cost (Carlos, 04-04 checkpoint, provisional until the
                                        * M0 calibration); the count in use is set at init */
#define NPIQ_CLOUD_SPREAD_MAX  100u    /* cents, the whole spread (oscillators from -S/2 to +S/2) */
#define NPIQ_CLOUD_TUNE_MAX    1200    /* cents, either way */
#define NPIQ_CLOUD_WIDTH_MIN   5u      /* pulse width, % */
#define NPIQ_CLOUD_WIDTH_MAX   95u
#define NPIQ_CLOUD_RESO_MAX    99u
#define NPIQ_CLOUD_FENV_MAX    96      /* semitones, either way */
#define NPIQ_CLOUD_KEY_MAX     100u    /* keytrack, % */
#define NPIQ_CLOUD_LEVEL_MAX   99u
#define NPIQ_CLOUD_VEL_MAX     7u
#define NPIQ_CLOUD_TIME_MAX    10000u  /* ms, attack / decay / release */
#define NPIQ_CLOUD_XFADE       32u     /* samples: a retriggered or stolen voice's old sound fades over this */

/* The filter's resonance: k = 1 / Q goes from 2 (reso 0, Q = 0.5: no peak) down to NPIQ_CLOUD_K_MIN (reso 99, Q = 20:
 * +26 dB at the cutoff). The filter never self-oscillates: k > 0 keeps it stable at every cutoff. */
#define NPIQ_CLOUD_K_MIN 0.05f

/* The cutoff is clamped to [NPIQ_CLOUD_FC_MIN_HZ, 0.45 Fs] (19.85 kHz: NPIQ_PITCH_INC_MAX, as every pitch in core/;
 * the prewarp tan(pi fc / Fs) stays finite and the TPT filter stays well conditioned below Nyquist). */
#define NPIQ_CLOUD_FC_MIN_HZ 20.0f

/* Events in one npiq_cloud_render call, at most: the sequencer's 2 steps a chunk on the CLOUD TRACK twice over (steps
 * and the RICOCHET bounces that fall in a chunk) and the 8 live notes a call (core/engine.h NPIQ_NOTE_PER_CALL), the
 * FM's bound (NPIQ_FM_EV_MAX). make cost counts the render at this bound. */
#define NPIQ_CLOUD_EV_MAX 12u

/* The band-limited saw by table (the "mip-map" method, chosen at the 04-04 checkpoint over PolyBLEP): NPIQ_CLOUD_TABLES tables, one an octave of
 * phase step. Table t holds the saw's first npiq_cloud_saw_k[t] harmonics and serves steps in [2^-(t+2), 2^-(t+1));
 * the last table also serves every lower step. Each has npiq_cloud_saw_len[t] + 1 points (the last repeats the first),
 * read with linear interpolation. Const: rodata, read from XIP flash on the device (cache misses are not in the cost
 * model; the M0 calibration checks them). Written by tools/tables/gen_cloud_saw.py. */
#define NPIQ_CLOUD_TABLES 9u
#define NPIQ_CLOUD_SAW_FLOATS 13257u   /* all tables' points (53 028 B) */
extern const float npiq_cloud_saw_data[NPIQ_CLOUD_SAW_FLOATS];   /* table t from npiq_cloud_saw_off[t] */
extern const uint16_t npiq_cloud_saw_off[NPIQ_CLOUD_TABLES];
extern const uint16_t npiq_cloud_saw_len[NPIQ_CLOUD_TABLES];
extern const uint16_t npiq_cloud_saw_k[NPIQ_CLOUD_TABLES];

enum npiq_cloud_wave { NPIQ_CLOUD_SAW, NPIQ_CLOUD_PULSE };

typedef struct npiq_cloud_env_set {
    uint16_t attack;       /* ms, 0..10 000: linear; 0 = full at the note's own sample */
    uint16_t decay;        /* ms, 0..10 000: full to sustain, exponential */
    uint16_t release;      /* ms, 0..10 000: time to fall 60 dB, exponential */
    uint8_t sustain;       /* 0..99: 2^((s - 99) / 8), 0 = the decay falls to silence */
    uint8_t pad;
} npiq_cloud_env_set;

typedef struct npiq_cloud_patch {
    npiq_cloud_env_set amp;    /* the amplitude envelope */
    npiq_cloud_env_set flt;    /* the filter envelope (0..1, times fenv) */
    int16_t tune;          /* cents, -1200..+1200, on every oscillator */
    uint8_t wave;          /* enum npiq_cloud_wave */
    uint8_t width;         /* pulse width, 5..95 % */
    uint8_t osc;           /* oscillators, 1..NPIQ_CLOUD_OSC_MAX */
    uint8_t spread;        /* cents, 0..100: the oscillators sit in equal steps from -spread/2 to +spread/2 */
    uint8_t cutoff;        /* 0..127, as a MIDI note's pitch (69 = 440 Hz) */
    uint8_t reso;          /* 0..99 */
    int8_t fenv;           /* semitones, -96..+96: the filter envelope's reach */
    uint8_t key;           /* 0..100 %: how far the cutoff follows the note (100: one semitone a semitone) */
    uint8_t level;         /* 0..99: 2^((level - 99) / 8), 0 = off */
    uint8_t vel_sens;      /* 0..7: gain in dB = -(s / 7) x 40 x (127 - vel) / 126, npiq_fm_vel's curve */
    uint8_t table;         /* TUNING 0..15 */
    uint8_t ref;           /* TUNING reference pitch class 0..11 */
    uint8_t phase_reset;   /* 0/1: every oscillator's phase to 0 at a note (default 0: phases run free; docs/CLOUD.md) */
    uint8_t pad;
    npiq_pmod_cfg pmod;    /* glide, vibrato on the note; DRIFT depth and rate on every oscillator, each its own walk */
} npiq_cloud_patch;

/* one bit a stage (0 = off), as the FM's */
enum npiq_cloud_stage { NPIQ_CLOUD_ENV_OFF = 0, NPIQ_CLOUD_ENV_ATT = 1, NPIQ_CLOUD_ENV_DEC = 2,
                        NPIQ_CLOUD_ENV_SUS = 4, NPIQ_CLOUD_ENV_REL = 8 };

/* an envelope: settings copied at a note, and the ramp to the next tick boundary. Now it is e0 + (samples since the
 * ramp's start) x de: a formula, so it does not depend on how the render is split (the FM's, plan 04-02 D2) */
typedef struct npiq_cloud_env {
    float e0, de, eb;      /* at the ramp's start, its per-sample step, at the next tick boundary */
    float att;             /* attack: rise a sample */
    float kd, fd;          /* decay: log2 slope a sample, factor a tick */
    float kr, fr;          /* release: the same */
    float sus, sfl;        /* sustain; the decay's floor (sus, or -60 dB when sus is 0) */
    uint32_t st;           /* enum npiq_cloud_stage */
} npiq_cloud_env;

/* The TPT state-variable low-pass (Zavalishin, "The Art of VA Filter Design", rev. 2.1.0, ch. 4; in A. Simper's
 * "SvfLinearTrapOptimised2" form, Cytomic 2013): g = tan(pi fc / Fs), k = 1 / Q,
 *   a1 = 1 / (1 + g (g + k)), a2 = g a1, a3 = g a2
 *   v3 = x - ic2; v1 = a1 ic1 + a2 v3; v2 = ic2 + a2 ic1 + a3 v3; ic1 = 2 v1 - ic1; ic2 = 2 v2 - ic2; y = v2 */
typedef struct npiq_cloud_svf {
    float ic1, ic2;        /* state */
    float a1, a2, a3;      /* coefficients */
} npiq_cloud_svf;

typedef struct npiq_cloud_osc {
    float p;               /* phase, turns in [0, 1) */
    float c;               /* phase step a sample for the current tick, turns */
    float sc;              /* the oscillator's place in the spread, plus the patch's tune: cents */
    float d;               /* its DRIFT now, cents (|d| <= depth) */
    float y1, y2;          /* its DRIFT walk's two lowpasses (npiq_pmod's walk, docs/PITCH.md) */
    float r;               /* 2^((sc + d) / 1200): its step over the voice's, for the tick */
    float lf;              /* the table's length, as a float */
    const float *t;        /* the table for the tick */
    npiq_rng rng;          /* its DRIFT walk's noise */
} npiq_cloud_osc;

typedef struct npiq_cloud_voice {
    npiq_cloud_osc o[NPIQ_CLOUD_OSC_MAX];
    npiq_cloud_env ea, ef; /* amplitude, filter */
    npiq_cloud_svf f;
    npiq_pmod pm;          /* the note's pitch: TUNING, glide, vibrato (its own DRIFT depth 0: the oscillators drift) */
    float g;               /* amplitude: level x velocity x 1 / sqrt(osc) */
    float m, dm;           /* the amplitude multiplier g x envelope, carried sample by sample, and its step */
    float fc;              /* the cutoff before the filter envelope, cents (patch cutoff + keytrack at the note) */
    float fe;              /* the filter envelope's reach, cents */
    float k;               /* 1 / Q */
    float w;               /* pulse width, turns */
    float last;            /* the last value this voice put out */
    float tail, mix;       /* crossfade: the old sound's last value, the new sound's weight */
    uint32_t xn;           /* crossfade samples left (0: none) */
    uint32_t n;            /* oscillators sounding, 1..NPIQ_CLOUD_OSC_MAX */
    uint32_t kind;         /* bit 0: pulse */
    uint32_t on;           /* sounding (a fading tail alone does not count) */
    uint32_t gate;         /* the note is held */
    uint32_t played;       /* has had a note (a later note glides from its pitch) */
    uint32_t note;
    uint32_t start;        /* the pool's note counter at this voice's note */
    uint32_t j0;           /* the tick phase (pm.j) where the envelopes' current ramp started */
    uint32_t fresh;        /* a note since the last segment: take the steps and the filter from its first sample */
    float depth;           /* DRIFT depth, cents */
} npiq_cloud_voice;

/* a patch worked out for notes (npiq_cloud_prepare) */
typedef struct npiq_cloud_prep_env {
    float att, sus, sfl, kd, fd, kr, fr;
    uint32_t att0;         /* attack 0: full at the note's own sample */
} npiq_cloud_prep_env;

typedef struct npiq_cloud_prep {
    npiq_cloud_prep_env ea, ef;
    float sc[NPIQ_CLOUD_OSC_MAX];   /* each oscillator's spread + tune, cents */
    float amp;             /* level x 1 / sqrt(osc), before velocity */
    float fc, key, fe, k, w, depth;
    uint32_t n, wave, vs, phase_reset;
} npiq_cloud_prep;

/* scratch for one voice's tick segment: the oscillators' sum, and under a crossfade the voice's output (shared by a
 * pool's voices, which render one at a time) */
typedef struct npiq_cloud_scratch {
    float y[NPIQ_PMOD_TICK];
    float z[NPIQ_PMOD_TICK];
} npiq_cloud_scratch;

enum npiq_cloud_ev_type { NPIQ_CLOUD_EV_ON = NPIQ_VEV_ON, NPIQ_CLOUD_EV_OFF = NPIQ_VEV_OFF, NPIQ_CLOUD_EV_ALL_OFF = NPIQ_VEV_ALL_OFF };

typedef npiq_vev npiq_cloud_event;   /* core/voice/vev.h: one event type for both pools (plan 04-06) */

typedef struct npiq_cloud {
    npiq_cloud_voice v[NPIQ_CLOUD_VOICES_MAX];
    npiq_cloud_scratch s;
    const npiq_cloud_patch *patch;
    npiq_cloud_prep prep;
    const npiq_tuning_bank *bank;   /* user tables; NULL: factory tables only */
    const npiq_track_pitch *tp;     /* the TRACK's PITCH block (plan 04-07), or NULL: the patch's pitch */
    uint32_t table, ref;   /* the TUNING in force (the patch's, or the block's when it owns the pitch) */
    uint32_t nv;           /* voices in use, 1..NPIQ_CLOUD_VOICES_MAX */
    uint32_t count;        /* notes started (stealing order) */
    /* counted, never silent */
    uint32_t refused;      /* note > 127, velocity 0 or > 127, offset >= n, unknown type, more than EV_MAX */
    uint32_t stray;        /* note-offs for a note not held */
    uint32_t late;         /* events out of order, applied at the current position */
    uint32_t stolen;       /* note-ons that took a sounding voice */
} npiq_cloud;

/* The default patch: one saw, no spread, filter open (cutoff 127, reso 0, no envelope), amplitude envelope full with
 * release 300 ms, level 99, 12-TET on C, phases free, pitch modulation off. */
void npiq_cloud_patch_init(npiq_cloud_patch *p);

/* Clamp every setting to its range; returns how many were changed. */
int npiq_cloud_patch_clamp(npiq_cloud_patch *p);

/* Oscillator i (0..n-1) of n: its place in a spread of s cents, -s/2 + s i / (n - 1); 0 for n <= 1. The voice takes
 * its offsets from here (one source for the voice and the tests). */
float npiq_cloud_spread(uint32_t n, uint32_t i, float s);

/* The patch's per-note values, once (set-up, or npiq_cloud_set_patch). */
void npiq_cloud_prepare(npiq_cloud_prep *d, const npiq_cloud_patch *p);

/* The filter's coefficients for a cutoff of x = fc / Fs (clamped to [NPIQ_CLOUD_FC_MIN_HZ / Fs, 0.45]) and k = 1 / Q;
 * its state's words below 1e-20 in size go to 0 (no subnormal state: the voice calls this once a tick, and FTZ on the
 * pi32v2 is unverified). */
void npiq_cloud_svf_set(npiq_cloud_svf *f, float x, float k);

/* n samples of the low-pass of in, times an amplitude ramp (*m, then *m + dm, ...; *m is left at the next sample's
 * value), added into out (never overwritten); returns the last value added. The voice's own filter (one source for the
 * voice and the tests). */
float npiq_cloud_svf_run(npiq_cloud_svf *f, const float *restrict in, uint32_t n, float *m, float dm,
                         float *restrict out);

/* Envelope now (0..1) from the ramp's formula: e = 0 amplitude, 1 filter (tests, the screen). */
float npiq_cloud_env_now(const npiq_cloud_voice *v, uint32_t e);

/* A pool of nv voices (1..NPIQ_CLOUD_VOICES_MAX) playing patch p (which must outlive it), tunings from bank. Every
 * oscillator's phase starts at a value drawn from seed, and its DRIFT walk is seeded from seed, the voice and the
 * oscillator: a fixed seed renders the same output, bit for bit. */
void npiq_cloud_init(npiq_cloud *cl, uint32_t nv, const npiq_cloud_patch *p, const npiq_tuning_bank *bank,
                     uint32_t seed);

/* A new patch: voices take it at their next note, pitch modulation at once. Render context only, between renders. It
 * costs npiq_cloud_prepare (a few hundred cycles, not in make cost's worst case: the engine bounds how often, RT-02). */
void npiq_cloud_set_patch(npiq_cloud *cl, const npiq_cloud_patch *p);

/* The TRACK's PITCH block (plan 04-07): tp (which must outlive the pool, or NULL) replaces the patch's TUNING, pitch
 * modulation and unison spread while tp->own is 1, now and over every later patch (npiq_cloud_set_patch reads it).
 * The TUNING and the spread act from each voice's next note, the pitch modulation and DRIFT at once. Render context
 * only, as npiq_cloud_set_patch; the engine calls it only when the block changed. */
void npiq_cloud_set_pitch(npiq_cloud *cl, const npiq_track_pitch *tp);

/* Every voice stops, fading over NPIQ_CLOUD_XFADE samples. */
void npiq_cloud_all_off(npiq_cloud *cl);

/* n samples (any n) added into out, with nev events (at most NPIQ_CLOUD_EV_MAX, offsets in order, < n) applied at
 * their sample. out must not point into the pool (its scratch): the kernels write through restrict pointers. */
void npiq_cloud_render(npiq_cloud *cl, const npiq_cloud_event *ev, uint32_t nev, uint32_t n, float *out);

#endif
