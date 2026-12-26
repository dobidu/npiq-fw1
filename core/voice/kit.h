/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the KIT: 8 synthesized mono percussion instruments, no samples (HANDOFF 5.1, docs/KIT.md).
 *
 * Each instrument is one voice: a new hit restarts it (the old sound's last value fades out over 32 samples, so a
 * retrigger never clicks), and the closed hat chokes the open hat the same way. A silent voice costs one check.
 * Float, no libm, no allocation: the caller owns the npiq_kit. */
#ifndef NPIQ_KIT_H
#define NPIQ_KIT_H

#include <stdint.h>
#include "../util/rng.h"

enum npiq_kit_inst {
    NPIQ_KIT_KICK, NPIQ_KIT_SNARE, NPIQ_KIT_CHAT, NPIQ_KIT_OHAT,
    NPIQ_KIT_CLAP, NPIQ_KIT_LTOM, NPIQ_KIT_HTOM, NPIQ_KIT_CLICK, NPIQ_KIT_N
};

/* an instrument's settings; ranges in docs/KIT.md, clamped when set and again at each hit */
typedef struct npiq_kit_set {
    int16_t tune;          /* cents, -1200..+1200 */
    uint16_t decay;        /* ms, per instrument range (kit.c: decay_min/decay_max) */
    uint8_t level;         /* 0..100 % */
    int8_t pan;            /* -100 (left) .. +100 (right) */
    uint8_t color;         /* 0..100: one tone setting per instrument (docs/KIT.md) */
    uint8_t pad;
} npiq_kit_set;

/* a TPT state-variable filter's state and coefficients (Simper 2013; Zavalishin 2.1.0 ch. 4) */
typedef struct npiq_svf {
    float ic1, ic2;        /* state */
    float a1, a2, a3, k;   /* from cutoff and damping, set at a hit */
} npiq_svf;

typedef struct npiq_kit_voice {
    uint8_t on;            /* sounding */
    uint8_t bursts;        /* clap: bursts still to come */
    uint16_t burst_n;      /* clap: samples to the next burst */
    float amp;             /* velocity x level x the instrument's ceiling */
    float gl, gr;          /* pan gains */
    float env, env_k;      /* main amplitude envelope and its per-sample factor */
    float env2, env2_k;    /* second envelope: snare tone, clap tail */
    float penv, penv_k;    /* pitch / FM index envelope */
    float ph, ph2;         /* phases in turns [0, 1) */
    float f0, fd;          /* frequency in turns per sample: f0 + fd x penv */
    float f2;              /* second oscillator (snare tone 2, hat modulator, FM modulator) */
    float index;           /* FM index (turns) */
    float mix;             /* crossfade: the new sound's weight, 1/32 .. 1 */
    float tail;            /* the previous sound's last value, fading out (de-click) */
    float tail_d;          /* the crossfade's step; 0: no crossfade */
    float last;            /* the last value put out (mono, before pan) */
    npiq_svf svf;
    npiq_rng noise;
} npiq_kit_voice;

typedef struct npiq_kit {
    npiq_kit_set set[NPIQ_KIT_N];  /* its own settings, used unless npiq_kit_use points it elsewhere */
    const npiq_kit_set *use;       /* the settings read at each hit: set, or a pattern's (never copied) */
    npiq_kit_voice v[NPIQ_KIT_N];
} npiq_kit;

/* Reseed every voice's noise from seed, as npiq_kit_init does (the transport's start: a fixed seed repeats). A
 * sounding voice goes on with the new noise. Inline: set-up code and the audio path both call it (NPIQ_INLINE). */
NPIQ_INLINE void npiq_kit_reseed(npiq_kit *k, uint32_t seed)
{
    uint32_t i;
    for (i = 0; i < NPIQ_KIT_N; i++)
        npiq_rng_seed(&k->v[i].noise, seed ^ (0x9E3779B9u * (i + 1u)));
}

/* Every instrument's default settings into s[0..NPIQ_KIT_N-1]. */
void npiq_kit_defaults(npiq_kit_set *s);

/* Read the settings from s[0..NPIQ_KIT_N-1] from the next hit on (NULL: the KIT's own). A sounding voice keeps the
 * settings it took at its hit. Called at a block start only (the engine's pattern handover, docs/CORE.md). Inline,
 * as npiq_kit_reseed. */
NPIQ_INLINE void npiq_kit_use(npiq_kit *k, const npiq_kit_set *s)
{
    k->use = s ? s : k->set;
}

/* Defaults for every instrument; noise seeded from seed (same seed, same sound). */
void npiq_kit_init(npiq_kit *k, uint32_t seed);

/* Store an instrument's settings, clamped. Returns 0, or -1 for a bad instrument. From outside the render: between
 * blocks (RT-01). */
int npiq_kit_set_inst(npiq_kit *k, uint32_t inst, const npiq_kit_set *s);

/* An instrument's settings clamped in place to the ranges npiq_kit_set_inst keeps (the pad zeroed). Returns how many
 * fields changed, or -1 for a bad instrument. Not for the audio path (plan 07-02: a loaded pattern's KIT). */
int npiq_kit_set_clamp(uint32_t inst, npiq_kit_set *s);

/* Every sound fades out over 32 samples, as a choked hat (the engine's panic, docs/CORE.md). Audio path. */
void npiq_kit_silence(npiq_kit *k);

/* A hit, at the sample about to be rendered: velocity 1..127, pitch offset in cents (RICOCHET rise; tune + cents is
 * held within +-2400). Out-of-range arguments are clamped; a bad instrument is ignored. A closed hat chokes the open
 * one (npiq_kit_choke, then npiq_kit_hit). */
void npiq_kit_trigger(npiq_kit *k, uint32_t inst, uint32_t vel, int32_t cents);

/* The two halves of npiq_kit_trigger, for a render that takes one voice at a time (the engine): the hit on its own
 * voice only, and the closed hat's choke of the open hat (a 32-sample fade if it sounds), at the open hat's sample. */
void npiq_kit_hit(npiq_kit *k, uint32_t inst, uint32_t vel, int32_t cents);
void npiq_kit_choke(npiq_kit *k);

/* One voice (inst 0..7) over n frames, added to lr. Rendering every voice over the same frames in instrument order
 * is npiq_kit_render_add. The engine calls the voices' own functions instead (no dispatch on the audio path). */
void npiq_kit_render_voice(npiq_kit *k, uint32_t inst, float *lr, uint32_t n);
void npiq_kit_kick(npiq_kit *k, float *lr, uint32_t n);
void npiq_kit_snare(npiq_kit *k, float *lr, uint32_t n);
void npiq_kit_chat(npiq_kit *k, float *lr, uint32_t n);
void npiq_kit_ohat(npiq_kit *k, float *lr, uint32_t n);
void npiq_kit_clap(npiq_kit *k, float *lr, uint32_t n);
void npiq_kit_ltom(npiq_kit *k, float *lr, uint32_t n);
void npiq_kit_htom(npiq_kit *k, float *lr, uint32_t n);
void npiq_kit_click(npiq_kit *k, float *lr, uint32_t n);

/* One stereo frame, added to *l and *r. */
void npiq_kit_tick(npiq_kit *k, float *l, float *r);

/* n frames added to lr (interleaved L R); n = 0 touches nothing. lr must not overlap k (the voices are rendered with
 * restrict pointers). Called from the render only; settings change between blocks (RT-01). */
void npiq_kit_render_add(npiq_kit *k, float *lr, uint32_t n);

/* The most any instrument can put out (its ceiling, at level 100 and velocity 127): their sum, over all 8, is the
 * KIT's peak bound, <= NPIQ_KIT_PEAK. */
float npiq_kit_ceiling(uint32_t inst);
#define NPIQ_KIT_PEAK 0.9f

#endif
