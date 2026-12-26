/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the sequencer's data: steps, TRACK settings, param-locks (docs/SEQ.md). */
#ifndef NPIQ_PATTERN_H
#define NPIQ_PATTERN_H

#include <stdint.h>
#include "../voice/kit.h"
#include "../voice/fm_patch.h"
#include "../voice/cloud_patch.h"
#include "../tape/tape.h"

#define NPIQ_TRACKS      4u
#define NPIQ_TRACK_KIT   0u
#define NPIQ_STEPS_MAX   64u
#define NPIQ_KIT_INSTR   8u
#define NPIQ_LOCKS_MAX   16u      /* per TRACK pattern (HANDOFF 5.2: up to 16 param-locks; revisit with real RAM) */

/* step flags */
#define NPIQ_STEP_FILL      0x01u /* plays only while fill is on */
#define NPIQ_STEP_RICOCHET  0x02u /* the hit starts a ball: its voice's RICOCHET settings (npiq_rico) */

/* divisors: ticks per step (384 per beat) */
enum npiq_div { NPIQ_DIV_32, NPIQ_DIV_16T, NPIQ_DIV_16, NPIQ_DIV_8T, NPIQ_DIV_8, NPIQ_DIV_4, NPIQ_DIVS };

/* lockable parameters */
enum npiq_lock_param { NPIQ_LOCK_TIME, NPIQ_LOCK_VEL, NPIQ_LOCK_PARAMS };

typedef struct npiq_step {
    uint8_t on;
    uint8_t kit;           /* KIT: the instruments it plays, bit i = instrument i (several at once); others: unused */
    uint8_t note;          /* MIDI note */
    uint8_t vel;           /* 1..127 */
    uint8_t prob;          /* 0..100 % */
    uint8_t cond_a, cond_b;/* plays on loop A of every B (1..B); B = 0: always */
    uint8_t flags;
} npiq_step;

typedef struct npiq_lock {
    uint8_t step, param;
    int16_t value;         /* NPIQ_LOCK_TIME: tenths of ms; NPIQ_LOCK_VEL: 1..127 */
} npiq_lock;

/* RICOCHET: a bouncing body (HANDOFF 5.2, docs/SEQ.md "RICOCHET"). Ranges, clamped on write and on read: */
#define NPIQ_RICO_GRAV_MIN     1u    /* gravity, about m/s^2: the first gap is 2000 / grav ms (grav 10: 200 ms) */
#define NPIQ_RICO_GRAV_MAX   100u
#define NPIQ_RICO_BOUNCE_MIN   1u    /* restitution, %: each gap is the previous one times r = round(2.56 x bounce)/256 */
#define NPIQ_RICO_BOUNCE_MAX  95u
#define NPIQ_RICO_COUNT_MAX   16u    /* bounces after the hit, 1..16 */
#define NPIQ_RICO_DECAY_MAX  100u    /* velocity lost per bounce, % */
#define NPIQ_RICO_RISE_MAX  1200     /* pitch change per bounce, cents, +-1200 */

enum npiq_rico_dir { NPIQ_RICO_NORMAL, NPIQ_RICO_INVERTED };   /* normal: gaps shrink (accelerates); inverted: grow */

typedef struct npiq_rico {
    uint8_t grav, bounce, count, decay;
    int16_t rise;          /* cents per bounce */
    uint8_t dir;           /* enum npiq_rico_dir */
    uint8_t pad;
} npiq_rico;

/* PITCH DEVIATION of a pitched TRACK (FM, CLOUD; plan 04-07, docs/PITCH.md "PITCH per TRACK"). own = 0 (the default:
 * a zeroed pattern): the TRACK plays its patch's own TUNING and pitch modulation. own = 1: these settings replace the
 * patch's (its pmod seed is kept). The KIT's and TAPE's blocks are unused. Ranges (clamped where the UI writes,
 * npiq_pattern_pitch_set): those of core/pitch (04-01, approved by Carlos). */
#define NPIQ_PITCH_SPREAD_MAX 100u   /* = NPIQ_CLOUD_SPREAD_MAX (checked in cloud.c) */

typedef struct npiq_track_pitch {
    uint8_t own;           /* 0: the patch's pitch; 1: this block's */
    uint8_t table;         /* TUNING 0..15 */
    uint8_t ref;           /* TUNING reference pitch class 0..11 */
    uint8_t drift_depth;   /* cents, 0..100 */
    uint8_t vib_depth;     /* cents, 0..100 */
    uint8_t spread;        /* CLOUD unison spread, cents 0..100 (ignored on the FM) */
    int8_t cents;          /* the PITCH DEVIATION (plan 07-01, PRESETS): -50..50 cents on every note of the TRACK,
                            * sounding ones from the next control tick; acts whatever own is (0: the old sound) */
    uint8_t pad;
    uint16_t drift_rate;   /* hundredths of a Hz, 5..1000 */
    uint16_t glide_ms;     /* 0..10 000 */
    uint16_t vib_rate;     /* hundredths of a Hz, 10..1200 */
    uint16_t vib_delay_ms; /* 0..5 000 */
} npiq_track_pitch;        /* 16 bytes */

typedef char npiq_track_pitch_size[sizeof(npiq_track_pitch) == 16u ? 1 : -1];
typedef char npiq_tape_slot_size[sizeof(npiq_tape_cfg) == sizeof(npiq_track_pitch) ? 1 : -1];   /* plan 06-01 */

typedef struct npiq_track_cfg {
    npiq_step step[NPIQ_STEPS_MAX];
    npiq_lock lock[NPIQ_LOCKS_MAX];
    uint8_t nlocks;
    uint8_t length;        /* 1..64 */
    uint8_t div;           /* enum npiq_div */
    uint8_t jitter;        /* 0..100 % of half a step */
    uint8_t live;          /* 0: JITTER seed fixed (repeats every loop); 1: live */
    uint8_t drop;          /* FM / CLOUD / TAPE: 100 - the TRACK's chance, % (0: every note plays). The KIT uses
                            * kit_drop per instrument. Stored inverted so a zeroed pattern plays everything (plan
                            * 03-06); it sits in what was padding: the struct's size is unchanged */
    int16_t drag10;        /* DRAG, tenths of ms (+ late) */
    uint32_t seed;
    npiq_rico rico;        /* non-KIT TRACKS (the KIT has one per instrument: npiq_pattern.kit_rico) */
    union {                /* 16 bytes: the PITCH block of FM and CLOUD (plan 04-07); the TAPE's settings on TRACK 4
                            * (plan 06-01, core/tape/tape.h: a zeroed block is 100 %, forward, dub 0, input 100 %) */
        npiq_track_pitch pitch;
        npiq_tape_cfg tape;
    } slot;
} npiq_track_cfg;

/* The sound of a pitched TRACK (plan 04-08, docs/CORE.md "Sound per TRACK"): own 0 plays the factory patch chosen
 * (the engine's request, as before 04-08; factory records which, so a stored pattern says it), own 1 plays this
 * patch. The engine keeps its own copy of what it applied and compares it with the live pattern's at each call's
 * start; a change acts from each voice's next note (the voices copy the prepared patch at note-on). */
typedef struct npiq_fm_sound {
    uint8_t own;           /* 0: the factory patch; 1: patch */
    uint8_t factory;       /* enum npiq_fm_factory: the one own 0 means */
    uint8_t pad[2];
    npiq_fm_patch patch;
} npiq_fm_sound;           /* 76 bytes */

typedef struct npiq_cloud_sound {
    uint8_t own;
    uint8_t factory;       /* enum npiq_cloud_factory */
    uint8_t pad[2];
    npiq_cloud_patch patch;
} npiq_cloud_sound;        /* 52 bytes */

typedef char npiq_fm_sound_size[sizeof(npiq_fm_sound) == 76u ? 1 : -1];
typedef char npiq_cloud_sound_size[sizeof(npiq_cloud_sound) == 52u ? 1 : -1];

/* The SIGNAL block of a TRACK (plan 05-01, docs/MIX.md): its level, pan and sends on the mix bus. A zeroed block is
 * 0 dB, centre, no sends: the sound before 05-01, bit for bit. Ranges (clamped by npiq_pattern_signal_set): */
#define NPIQ_SIGNAL_GAIN2_OFF  (-128)  /* gain2: exact silence (the sends too) */
#define NPIQ_SIGNAL_GAIN2_MIN  (-127)  /* half-dB steps: -127 = -63.5 dB .. +12 = +6 dB */
#define NPIQ_SIGNAL_GAIN2_MAX    12
#define NPIQ_SIGNAL_PAN_MIN    (-64)   /* hard left */
#define NPIQ_SIGNAL_PAN_MAX      63    /* hard right; 0 = centre */
#define NPIQ_SIGNAL_SEND_MAX    100u   /* echo, reverb: % of the TRACK's level (post-level, pre-pan) */
#define NPIQ_SIGNAL_PUMP_MAX    100u   /* PUMP amount, % (plan 05-04): how far the key pulls this TRACK down */

typedef struct npiq_track_signal {
    int8_t gain2;          /* level, half-dB; NPIQ_SIGNAL_GAIN2_OFF = off */
    int8_t pan;            /* -64 .. +63 */
    uint8_t echo;          /* echo send, 0..100 % */
    uint8_t reverb;        /* reverb send, 0..100 % */
    uint8_t pump;          /* PUMP amount, 0..100 % (plan 05-04, docs/PUMP.md); the key's own TRACK ignores it */
    uint8_t mute;          /* 1: the TRACK's dry and sends go to 0 over the mix ramp (plan 07-01); it keeps sequencing,
                            * keying the PUMP and (the TAPE) recording. 0: the old sound */
    uint8_t pad[2];
} npiq_track_signal;       /* 8 bytes: two words, compared a word at a time by the render */

typedef char npiq_track_signal_size[sizeof(npiq_track_signal) == 8u ? 1 : -1];

/* The master block (plan 05-02, docs/WEAR.md): WEAR on the master bus. wear is the macro, 0..100 %, walking the six
 * stages in order (core/wear/wear.h); stage[k] sets stage k on its own (0..100 %), or follows the macro
 * (NPIQ_WEAR_FOLLOW). npiq_pattern_init sets macro 0 with every stage following it: WEAR off. A zeroed block is WEAR
 * off too (macro 0, every stage held at 0). Either way the sound before 05-02, bit for bit. Clamped by
 * npiq_pattern_master_set. */
#define NPIQ_WEAR_MAX     100u
#define NPIQ_WEAR_FOLLOW  0xFFu
#define NPIQ_WEAR_STAGES  6u

typedef struct npiq_master_signal {
    uint8_t wear;                          /* the WEAR macro, 0..100 % */
    uint8_t stage[NPIQ_WEAR_STAGES];       /* per stage: 0..100 %, or NPIQ_WEAR_FOLLOW */
    uint8_t pad;
} npiq_master_signal;                      /* 8 bytes: two words, compared a word at a time by the render */

typedef char npiq_master_signal_size[sizeof(npiq_master_signal) == 8u ? 1 : -1];

/* The FX block (plan 05-03, docs/FX.md): the echo and the reverb on the two send buses. A zeroed block is both returns
 * at 0: neither effect runs, whatever the TRACKS' sends (the sound before 05-03, bit for bit). Ranges (clamped by
 * npiq_pattern_fx_set): */
#define NPIQ_FX_SYNC_MAX   12u     /* echo_sync: 0 = echo_time in ms; 1..12 = a note value (core/fx/fx.h) */
#define NPIQ_FX_FB_MAX    120u     /* echo_fb, %: over 100 the loop self-oscillates (bounded by its soft clip) */
#define NPIQ_FX_PCT_MAX   100u     /* tone, returns, decay, damp: 0..100 */

typedef struct npiq_fx_signal {
    uint8_t echo_time;     /* 0..255: 20 ms -> 1 000 ms, exponential (used while echo_sync is 0) */
    uint8_t echo_sync;     /* 0, or 1..12 */
    uint8_t echo_fb;       /* feedback, 0..120 % */
    uint8_t echo_tone;     /* 0 = open, 1..100: the loop's lowpass 8 kHz -> 1.5 kHz */
    uint8_t echo_ret;      /* the echo's return, 0..100 % */
    uint8_t rev_decay;     /* 0..100: T60 0.3 s -> 8 s, exponential */
    uint8_t rev_damp;      /* 0 = open, 1..100: each line's lowpass 8 kHz -> 2 kHz */
    uint8_t rev_ret;       /* the reverb's return, 0..100 % */
} npiq_fx_signal;          /* 8 bytes: two words, compared a word at a time by the render */

typedef char npiq_fx_signal_size[sizeof(npiq_fx_signal) == 8u ? 1 : -1];

/* The PUMP block (plan 05-04, docs/PUMP.md): a key fires a ducking envelope that pulls the other TRACKS down, each by
 * its signal[].pump amount. depth 0 is off: a zeroed block is the sound before 05-04, bit for bit. Ranges (clamped by
 * npiq_pattern_pump_set): */
#define NPIQ_PUMP_KEY_FM     8u    /* key: 0..7 a KIT instrument, 8 the FM TRACK, 9 the CLOUD TRACK */
#define NPIQ_PUMP_KEY_CLOUD  9u
#define NPIQ_PUMP_KEY_MAX    9u
#define NPIQ_PUMP_PCT_MAX  100u    /* depth (%), attack, hold, release (0..100 each, mapped in core/pump/pump.h) */

typedef struct npiq_pump_signal {
    uint8_t key;           /* what fires the envelope (0: the kick) */
    uint8_t depth;         /* 0..100 %: 0 = PUMP off */
    uint8_t attack;        /* 0..100: 0.5 ms -> 50 ms, exponential */
    uint8_t hold;          /* 0..100: 0 -> 200 ms, linear */
    uint8_t release;       /* 0..100: 20 ms -> 2 s to 1/e, exponential */
    uint8_t pad[3];
} npiq_pump_signal;        /* 8 bytes: two words, compared a word at a time by the render */

typedef char npiq_pump_signal_size[sizeof(npiq_pump_signal) == 8u ? 1 : -1];

/* Everything the UI edits that the render reads: the four TRACKS, the KIT's per-instrument DRAG and RICOCHET, and
 * its instruments' sound settings. The sequencer and the KIT read it through a pointer (never a copy); the engine
 * holds two and hands the edited one to the render at a block start (docs/CORE.md, "Pattern handover"). */
typedef struct npiq_pattern {
    npiq_track_cfg trk[NPIQ_TRACKS];
    int16_t kit_drag10[NPIQ_KIT_INSTR];   /* DRAG per KIT instrument, added to the KIT TRACK's */
    npiq_rico kit_rico[NPIQ_KIT_INSTR];   /* RICOCHET per KIT instrument */
    uint8_t kit_jitter[NPIQ_KIT_INSTR];   /* JITTER per KIT instrument, % of half a step, added to the KIT TRACK's
                                           * (the sum held at 100) */
    uint8_t kit_drop[NPIQ_KIT_INSTR];     /* 100 - the instrument's chance, % (0: plays whenever its step plays) */
    npiq_kit_set kit[NPIQ_KIT_INSTR];     /* the KIT's sound settings, read at each hit */
    npiq_fm_sound fm_sound;               /* the FM TRACK's sound (plan 04-08) */
    npiq_cloud_sound cloud_sound;         /* the CLOUD TRACK's sound (plan 04-08) */
    npiq_track_signal signal[NPIQ_TRACKS];/* each TRACK's level, pan and sends (plan 05-01; the TAPE's stored only) */
    npiq_master_signal master;            /* the master bus: WEAR (plan 05-02) */
    npiq_fx_signal fx;                    /* the echo and the reverb on the sends (plan 05-03) */
    npiq_pump_signal pump;                /* PUMP (plan 05-04) */
} npiq_pattern;

/* Defaults: every TRACK 16 steps at 1/16, all steps off, velocity 100, probability 100 %; default RICOCHET and
 * KIT settings. Not for the audio path (it writes the whole pattern). */
/* the TRACK's drop sits in former padding (plan 03-06); the PITCH block adds 16 bytes (plan 04-07): 596 -> 612 */
typedef char npiq_track_cfg_size[sizeof(npiq_track_cfg) == 612u ? 1 : -1];

void npiq_pattern_init(npiq_pattern *p);

/* dst = src, byte by byte (core/ links no memcpy). Not for the audio path. */
void npiq_pattern_copy(npiq_pattern *dst, const npiq_pattern *src);

/* Store a param-lock; returns 0, or -1 if the TRACK already has NPIQ_LOCKS_MAX (nothing is overwritten). A lock
 * on the same step and parameter is replaced. */
int npiq_pattern_lock_set(npiq_pattern *p, uint32_t track, uint32_t step, uint32_t param, int32_t value);
void npiq_pattern_lock_clear(npiq_pattern *p, uint32_t track, uint32_t step, uint32_t param);

/* RICOCHET settings for a voice (TRACK, and the instrument on the KIT), clamped to their ranges. Returns 0, or -1
 * for a bad TRACK or instrument. */
int npiq_pattern_rico_set(npiq_pattern *p, uint32_t track, uint32_t inst, const npiq_rico *r);

/* The PITCH DEVIATION of a pitched TRACK (plan 07-01): cents clamped to -50..50. Returns 1 if clamped, 0, or -1 for the
 * KIT and the TAPE (their PRESETS does nothing). Not for the audio path. */
#define NPIQ_PITCH_CENTS_MAX 50
int npiq_pattern_cents_set(npiq_pattern *p, uint32_t track, int32_t cents);

/* PITCH block of a TRACK, clamped to its ranges (own to 0/1). Returns how many fields were clamped, or -1 for a bad
 * TRACK and for TRACK 4 (its slot holds the TAPE's settings, plan 06-01). Not for the audio path. */
int npiq_pattern_pitch_set(npiq_pattern *p, uint32_t track, const npiq_track_pitch *b);

/* Sound blocks (plan 04-08): copied and clamped (own to 0/1, factory to the factory count, the patch by
 * npiq_fm_patch_clamp / npiq_cloud_patch_clamp). Return how many fields were clamped. Not for the audio path. */
int npiq_pattern_fm_sound_set(npiq_pattern *p, const npiq_fm_sound *b);
int npiq_pattern_cloud_sound_set(npiq_pattern *p, const npiq_cloud_sound *b);

/* SIGNAL block of a TRACK (plan 05-01), clamped to its ranges (the pad zeroed). Returns how many fields were clamped,
 * or -1 for a bad TRACK. Not for the audio path. */
int npiq_pattern_signal_set(npiq_pattern *p, uint32_t track, const npiq_track_signal *b);

/* The master block (plan 05-02): wear clamped to 0..100, each stage to 0..100 or NPIQ_WEAR_FOLLOW kept (any value
 * above 100 other than NPIQ_WEAR_FOLLOW is clamped to 100), the pad zeroed. Returns how many fields were clamped.
 * Not for the audio path. */
int npiq_pattern_master_set(npiq_pattern *p, const npiq_master_signal *b);

/* The FX block (plan 05-03): echo_sync to 0..12, echo_fb to 0..120, tone, returns, decay and damp to 0..100 (echo_time
 * takes any byte). Returns how many fields were clamped. Not for the audio path. */
int npiq_pattern_fx_set(npiq_pattern *p, const npiq_fx_signal *b);

/* The PUMP block (plan 05-04): key to 0..9, depth, attack, hold and release to 0..100, the pad zeroed. Returns how many
 * fields were clamped. Not for the audio path. */
int npiq_pattern_pump_set(npiq_pattern *p, const npiq_pump_signal *b);

/* The TAPE's settings (plan 06-01, TRACK 4's slot): speed to 25..200 % (stored - 100), rev to 0/1, dub to 0..100,
 * input to 0..100 (stored as 100 - input), the pad zeroed. Returns how many fields were clamped. Not for the audio
 * path. */
#define NPIQ_TRACK_TAPE 3u
int npiq_pattern_tape_set(npiq_pattern *p, uint32_t speed, uint32_t rev, uint32_t dub, uint32_t input);

/* 1 if two PITCH blocks are equal, field by field (the render's per-call compare: 12 loads, no loop) */
int npiq_track_pitch_same(const npiq_track_pitch *a, const npiq_track_pitch *b);

#endif
