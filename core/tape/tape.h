/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the TAPE (plan 06-01, docs/TAPE.md, HANDOFF 5.1 and 5.4): TRACK 4, a mono int16 line at Fs/2 that
 * re-records the master after WEAR (the TAPE's own playback included, Carlos's decision (a), 2026-12-23) with an
 * overdub amount, and plays it back with varispeed (25..200 %, the pitch moves with it) and reverse.
 *
 * Both the line and this state are the app's memory (npiq_engine_tape_attach): the engine keeps one pointer.
 *
 * Time. Everything runs on half-rate samples: one at each even frame of the frame count since attach (the
 * halfrate.h converters' phase rule). A chunk is two passes:
 * - npiq_tape_play, before the mix: the heads. The loop clock, the write head's plan for the chunk (which position
 *   each half-rate sample will write, wplan) and the read head's output, through the halfrate.h interpolator to Fs.
 * - npiq_tape_rec, after WEAR and before the limiter: the master's mono (L + R) / 2 through the halfrate.h
 *   decimator, written where wplan says: s = in x input + old x dub, truncated and clamped to int16 (clamps counted).
 * The read of half-rate sample n never depends on which chunk a write fell in: a tap on a position written within the
 * last NPIQ_TAPE_G half-rate samples (the zone) gives exactly 0, and a positional window fades the read before it
 * gets there (the head gap). A tap ahead of the write head reads what the line held before this pass.
 *
 * The loop. Both heads restart at the loop start of TRACK 4 (the sequencer's npiq_seq.tape_loop). The write head
 * writes at 1x from 0; the read head starts NPIQ_TAPE_HEAD ahead of it (forward): an integer, so at 100 % every read
 * lands on a sample (no interpolation loss); the read-to-tap round trip is NPIQ_TAPE_D, so what is played from p is
 * recorded back at p - (NPIQ_TAPE_HEAD - NPIQ_TAPE_D): a re-recorded layer moves 0.482 half-rate samples (22 us)
 * earlier a pass.
 * - An arm while the tape is empty waits for the next loop start; that pass is the first pass: it writes with dub
 *   forced to 0 and the playback silent, and it ends at the next loop start (len = the samples written) or at the
 *   line's end. A first pass cut short (disarm, stop, panic) keeps what it wrote (len = written; shorter than
 *   NPIQ_TAPE_MIN_LEN: empty). Nothing beyond len is ever read.
 * - After it, len is fixed. A loop longer than len: the write head stops at len and the playback fades out after
 *   NPIQ_TAPE_XF samples, until the restart. Shorter: the restart comes early.
 * - Every jump of the read head (a restart elsewhere than where it is) is a crossfade of NPIQ_TAPE_XF samples between
 *   the old head and the new. The seam at len -> 0 keeps a weight (seam, 0..1): the share of a step there may hold.
 *   1 when its two sides were not written one after the other; each pass that writes through the loop start
 *   continuously scales it by its dub (what is left of the old step under the new material). A positional window
 *   fades the read toward 1 - seam at the seam.
 *
 * Slices (plan 06-02). TRACK 4's events (its steps, RICOCHET bounces, live keys) chop the loop: event note n plays
 * slice k = n mod 8 of 8 equal slices, the head jumping (crossfaded) to the slice's start, (k x len) >> 3 forward
 * (fraction 0) or the slice's last sample reversed, and playing on from there at the TAPE's speed; the playback gain
 * goes to vel / 127 in NPIQ_TAPE_XF samples (the loop start brings it back to 1). The rules (06-02-AUDIT.md):
 * - an event lands on the first half-rate sample at or after its frame (one on a chunk's odd last frame: the next
 *   chunk's first); several on one sample: the last wins; on the loop start's own sample it wins over it (one jump);
 * - one landing while a crossfade runs is held (the newest held wins) and taken when it ends (slice_late);
 * - while the write head writes, a forward start under it (inside the zone and the window behind it, or less than
 *   NPIQ_TAPE_HEAD ahead) becomes NPIQ_TAPE_HEAD ahead of it, as at the loop start (slice_near): at 100 % the two
 *   heads move together and the slice would be silent to its end;
 * - the TAPE empty, in its first pass, stopped or erasing: skipped and counted (slice_skips), on every path.
 *
 * Glitch (plan 06-03). A gesture held in the UI (ARP's LAYER: freeze, repeat 1/4..1/64, reverse, half speed) is one
 * word, glitch_req, taken once a call like key_req. While a gesture sounds, the read head rd is the glitch head and
 * fl is the flow head: fl moves on at the TAPE's speed without a read, and loop starts and slices move fl only (no
 * crossfade, no hold: 06-03-AUDIT G2). The glitch head runs at the TAPE's speed x gk (gk: +-1, or +-(1 - p/254) at
 * half speed), each sample (G5). Freeze and repeat hold it in a window of n positions taken from fl, extending in the
 * direction it plays: at the window's end it jumps back by n, crossfaded. The playback gain sg is the sounding head's:
 * the gesture's level p/127 while one sounds; the flow's slice gain waits in sg_flow (G1). Entering, re-taking and
 * releasing crossfade (the old head moving at its own factor ok); a request while a crossfade runs waits for it
 * (glitch_late). Release crossfades back to fl, which kept time. A stop, an erase or a panic ends a gesture, and the
 * same press is not taken again (G4). With no gesture ever, every path is 06-02's.
 *
 * Erase is O(1): len = 0 (the line keeps its stale samples; nothing reads past len). A playing tape fades out first.
 *
 * No libm, no division per sample, no struct copies. */
#ifndef NPIQ_TAPE_H
#define NPIQ_TAPE_H

#include <stdint.h>
#include "../util/hot.h"
#include "../fx/halfrate.h"

struct npiq_event;                 /* core/seq/seq.h (it includes this header through pattern.h) */

#define NPIQ_TAPE_LEN     126976u   /* half-rate samples: 5.76 s; x 2 B = NPIQ_RAM_TAPE (checked in core/budget.h). 248 KiB
                                     * since plan 07-04 (decision 7: 8 KiB freed for the USB audio route) */
#define NPIQ_TAPE_CHUNK   256u      /* frames in a chunk at most (NPIQ_ENGINE_CHUNK, checked in core/engine.c) */
#define NPIQ_TAPE_HCHUNK  (NPIQ_TAPE_CHUNK / 2u)   /* half-rate samples in a chunk at most */
#define NPIQ_TAPE_SCALE   16384.0f  /* the line's scale: +-2.0 full range (NPIQ_FX_SCALE) */
#define NPIQ_TAPE_INV     (1.0f / 16384.0f)
#define NPIQ_TAPE_BIG     4.0f      /* the tap's input held within +-BIG (the decimator's state stays finite) */

/* the read-to-tap round trip in half-rate samples, read head ahead of the write head (forward, 100 %): the halfrate.h
 * interpolator then decimator at DC; the mix and WEAR (wow/flutter off) add none. tests/test_tape.c measures it */
#define NPIQ_TAPE_D       2.518f
/* where the forward read head starts, half-rate samples ahead of the write head: the integer at or above D, so the read
 * at 100 % is flat (at D's fraction 0.518 the 4-point Hermite is a low-pass: -13 dB at 10 kHz; docs/ALIASING.md T1) */
#define NPIQ_TAPE_HEAD    3u
/* crossfades, fades and the gain's slew: half-rate samples (1.45 ms) */
#define NPIQ_TAPE_XF      32u
#define NPIQ_TAPE_XF_INV  (1.0f / 32.0f)
/* the zone: positions written within the last G half-rate samples (a chunk's worth, the taps' span and D) */
#define NPIQ_TAPE_G       (NPIQ_TAPE_HCHUNK + 4u + 3u)
/* the head gap's window outside the zone, positions: the gain's slew reaches 0 before a tap gets in at the fastest
 * closing speed (reverse at 200 % against the write head: 3 positions a sample) */
#define NPIQ_TAPE_GAP_W   (3u * NPIQ_TAPE_XF)
/* the seam's window, positions (the read at 200 %: 2 positions a sample) */
#define NPIQ_TAPE_SEAM_W  (2u * NPIQ_TAPE_XF)
/* a loop shorter than this is no loop: a first pass cut sooner leaves the tape empty */
#define NPIQ_TAPE_MIN_LEN 512u
/* speed and dub/input glide: half-rate samples. Speed 20 ms; dub and input NPIQ_MIX_RAMP frames (32) */
#define NPIQ_TAPE_GLIDE   441u
#define NPIQ_TAPE_GLIDE_INV (1.0f / 441.0f)
#define NPIQ_TAPE_RAMP    32u
#define NPIQ_TAPE_RAMP_INV (1.0f / 32.0f)

/* a forward slice start at most this far behind the write head lands NPIQ_TAPE_HEAD ahead of it: the zone (G), the
 * window behind it (GAP_W) and the taps (3) */
#define NPIQ_TAPE_UNDER   (NPIQ_TAPE_G + NPIQ_TAPE_GAP_W + 3u)
/* slices: 8 equal ones (Carlos, 2026-12-24); the start of slice k is (k x len) >> 3 */
#define NPIQ_TAPE_SLICES  8u
/* the held event: none */
#define NPIQ_TAPE_NO_EV   0xFFFFFFFFu

/* glitch_req (plan 06-03), one word written by the UI (npiq_glitch_push), a level:
 * bits 0..16 the repeat window in half-rate samples (the UI saturates it at 131 071; the core clamps it to
 * [2 x NPIQ_TAPE_XF, len]); 17..23 the intensity p (pressure, 0..127); 24..25 the mode; 26 reverse; 27 half speed;
 * 28..31 the press count (+1 a key press: a fresh press re-takes the window). The UI changes the word at most once a
 * main-loop frame and the render takes it once a call (<= 5.8 ms): 16 presses between two takes cannot happen, so the
 * 4-bit count never wraps to the value last taken unseen. Mode 0 with neither reverse nor half is "none" (G6) */
#define NPIQ_GLITCH_WIN(w)   ((w) & 0x1FFFFu)
#define NPIQ_GLITCH_P(w)     (((w) >> 17) & 0x7Fu)
#define NPIQ_GLITCH_MODE(w)  (((w) >> 24) & 3u)
#define NPIQ_GLITCH_REV      (1u << 26)
#define NPIQ_GLITCH_HALF     (1u << 27)
#define NPIQ_GLITCH_COUNT(w) ((w) >> 28)
#define NPIQ_GLITCH_WORD(win, p, mode, rev, half, count)                                                       \
    (((uint32_t)(win) > 0x1FFFFu ? 0x1FFFFu : (uint32_t)(win)) | ((uint32_t)(p) & 0x7Fu) << 17 |                 \
     ((uint32_t)(mode) & 3u) << 24 | ((rev) ? NPIQ_GLITCH_REV : 0u) | ((half) ? NPIQ_GLITCH_HALF : 0u) |         \
     ((uint32_t)(count) & 15u) << 28)
enum npiq_glitch_mode { NPIQ_GLITCH_NONE, NPIQ_GLITCH_FREEZE, NPIQ_GLITCH_REPEAT };
#define NPIQ_TAPE_FREEZE  1024u     /* freeze's window, half-rate samples (46 ms) */
#define NPIQ_GLITCH_MIN   (2u * NPIQ_TAPE_XF)   /* the shortest window */

/* the glitch word's 17-bit window holds any loop (plan 07-04: the length is no longer 2^17) */
typedef char npiq_tape_glitch_win_fits[NPIQ_TAPE_LEN <= 0x1FFFFu ? 1 : -1];

/* the outside source (plan 07-04, docs/TAPE.md "Source"): bus (the master after WEAR, as since 06-01) or the USB input
 * (the computer's audio, fm1-base APP_USB_ROUTE), switched by a linear crossfade of NPIQ_TAPE_SRC_XF frames (1.45 ms,
 * the input ramp's NPIQ_TAPE_RAMP half-rate samples) on both the record input and TRACK 4's input monitor */
enum npiq_tape_src { NPIQ_TAPE_SRC_BUS, NPIQ_TAPE_SRC_USB };
#define NPIQ_TAPE_SRC_XF   (2u * NPIQ_TAPE_RAMP)
#define NPIQ_TAPE_SRC_XF_INV (1.0f / 64.0f)
#define NPIQ_TAPE_EXT_SCALE (1.0f / 16777216.0f)   /* (L + R) x 2^-24: the mean of two 24-bit samples at full scale 1.0
                                                   * (core/mix/out.h: 1.0 is 8 388 607) */

typedef char npiq_tape_min_len[NPIQ_TAPE_MIN_LEN >= 2u * (NPIQ_TAPE_G + NPIQ_TAPE_GAP_W) &&
                               NPIQ_TAPE_MIN_LEN >= 2u * NPIQ_TAPE_SEAM_W ? 1 : -1];

/* the TAPE's settings in the pattern (TRACK 4's 16-byte pitch slot, core/seq/pattern.h): a zeroed block is 100 %,
 * forward, dub 0, input 100 % */
#define NPIQ_TAPE_SPEED_MIN 25u
#define NPIQ_TAPE_SPEED_MAX 200u
typedef struct npiq_tape_cfg {
    int8_t speed;          /* speed - 100: -75 .. +100 (25 .. 200 %) */
    uint8_t rev;           /* 0 forward, 1 reverse */
    uint8_t dub;           /* overdub, 0..100 % of the old sample kept */
    uint8_t input_off;     /* 100 - input: 0..100 (input 100..0 %) */
    uint8_t pad[12];
} npiq_tape_cfg;           /* 16 bytes, the size of npiq_track_pitch */
typedef char npiq_tape_cfg_size[sizeof(npiq_tape_cfg) == 16u ? 1 : -1];

/* the write head's states */
enum npiq_tape_rec { NPIQ_TAPE_IDLE, NPIQ_TAPE_WAIT, NPIQ_TAPE_FIRST, NPIQ_TAPE_DUB };

/* wplan entries: a position, NPIQ_TAPE_NOW (no write), with NPIQ_TAPE_W1 on a first-pass write (dub forced 0) */
#define NPIQ_TAPE_NOW 0xFFFFFFFFu
#define NPIQ_TAPE_W1  0x80000000u

/* A run of writes: n positions ending at last, written at consecutive half-rate samples, the newest age samples ago.
 * Its positions written within the last NPIQ_TAPE_G samples: min(n, G - age). A write that does not continue the newest
 * run (another position, or after a pause) starts a new run, and the older is dropped: it ended at a call's start (a
 * disarm) or at least a loop (>= NPIQ_TAPE_MIN_LEN > G samples) before, so none of it is in the zone any more */
typedef struct npiq_tape_seg {
    uint32_t last, n, age;
} npiq_tape_seg;

/* a read head: position i + f, 0 <= i < len, 0 <= f < 1 */
typedef struct npiq_tape_head {
    uint32_t i;
    float f;
} npiq_tape_head;

typedef struct npiq_tape {
    int16_t *line;               /* NPIQ_TAPE_LEN samples, or NULL: the TAPE is off */
    uint32_t len;                /* the loop, half-rate samples; 0: empty */
    uint32_t frame;              /* frames since attach (the half-rate phase) */
    uint32_t w;                  /* the write head: the position the next half-rate sample writes (<= len) */
    uint32_t over;               /* half-rate samples the write head has stood at len (capped) */
    uint32_t rec;                /* enum npiq_tape_rec */
    uint32_t armed, playing;     /* taken at a call's start */
    uint32_t erase;              /* an erase waits for the gain to reach 0 */
    float seam;                  /* the seam's step weight: 1 not written through; x dub each pass written through */
    npiq_tape_seg z[2];          /* the zone: the newest run of writes and the one before it */
    uint32_t wprev;              /* the position the last half-rate sample wrote, or NPIQ_TAPE_NOW */
    uint32_t quiet;              /* 1: the interpolator's state is zeros and the output is 0 */
    uint32_t zq;                 /* zeros in a row at the interpolator's input (to TAPE_ZQ) */
    uint32_t lpend;              /* a loop start fell after the chunk's last half-rate sample: at the next one */
    npiq_tape_head rd, old;      /* the read head; the old head of a crossfade */
    uint32_t xf;                 /* crossfade samples left (old fading out) */
    float g;                     /* the gain (gate x windows), slewed 1/XF a sample */
    float sg, sg_tgt, sg_step;   /* the slice gain (vel / 127, 1 at a loop start), its target and step (plan 06-02) */
    uint32_t sg_left;            /* slice gain samples left (it lands on sg_tgt exactly) */
    uint32_t held;               /* an event waiting for a sample: slice | vel << 8, or NPIQ_TAPE_NO_EV */
    uint32_t key_ack;            /* live keys taken (key_req >> 16 seen) */
    /* the glitch (plan 06-03) */
    npiq_tape_head fl;           /* the flow head while a gesture sounds (rd is then the glitch head) */
    uint32_t gon;                /* 1: a gesture sounds */
    uint32_t gpend;              /* a word waiting for its first sample (no crossfade running), or NPIQ_TAPE_NO_EV */
    uint32_t gack;               /* the last word taken (or skipped) */
    uint32_t gcur;               /* the word that sounds (or NPIQ_TAPE_NO_EV) */
    uint32_t gdead;              /* 1: a gesture ended by a stop, an erase or a panic: wait for a new press (G4) */
    uint32_t gws, gn;            /* the window: its lowest position and length; gn 0: no window */
    float gk, ok;                /* the glitch head's and the old head's speed factors (1: the TAPE's speed) */
    float sg_flow;               /* the flow's slice gain target while a gesture sounds (G1) */
    float s, s_tgt, s_step;      /* the signed speed, its target and step */
    uint32_t s_left;
    float dub, dub_tgt, dub_step;      /* the record gains, ramped over NPIQ_TAPE_RAMP */
    float inp, inp_tgt, inp_step;
    uint32_t r_left;             /* dub and input ramp samples left */
    /* the punch (plan 06-06, R4): the write's weight pw = pw_tgt - pw_step x pw_left (pw_left 0: pw_tgt). 0 -> 1 over
     * NPIQ_TAPE_RAMP at an arm mid-loop; 1 -> 0 at a disarm, the write head writing NPIQ_TAPE_RAMP more samples (the
     * tail, rec already IDLE). npiq_tape_begin starts them; npiq_tape_play counts them down a half-rate sample at a
     * time while playing; npiq_tape_rec takes pw from pw_l0, pw_left at the chunk's start, over the same samples */
    float pw_tgt, pw_step;
    uint32_t pw_left, pw_l0;
    uint32_t tail;               /* the tail's samples left (play plans their writes) */
    npiq_hb_dec dec;
    npiq_hb_int up;
    /* the outside source (plan 07-04): the weight a of the USB input (0 bus .. 1 USB), its target and step, frames
     * left; ext: the caller's block for the render running now (npiq_engine_tape_input), advanced a chunk at a time and
     * cleared at the render's end, never read after it */
    float src_a, src_tgt, src_step;
    uint32_t src_left;
    const int32_t *ext;
    uint32_t nh;                 /* this chunk's half-rate count (play -> rec) */
    uint32_t wplan[NPIQ_TAPE_HCHUNK];   /* this chunk's writes, one entry a half-rate sample */
    float out[NPIQ_TAPE_CHUNK];  /* this chunk's playback at Fs (mono), into the mix bus */
    /* written by the UI only */
    volatile uint32_t rec_req;   /* 1: armed (a level) */
    volatile uint32_t erase_req; /* erases asked for so far */
    volatile uint32_t key_req;   /* the last live key (plan 06-02): keys so far << 16 | vel << 8 | slice */
    volatile uint32_t glitch_req;   /* the gesture held (plan 06-03): NPIQ_GLITCH_WORD */
    volatile uint32_t src_req;   /* enum npiq_tape_src (plan 07-04), a level taken at a call's start */
    /* written by the render only */
    volatile uint32_t erase_ack;
    volatile uint32_t clamps;    /* samples clamped to int16 at the record tap since attach */
    volatile uint32_t passes;    /* loop starts with the tape not empty, since attach */
    volatile uint32_t firsts;    /* first passes ended (len set) since attach */
    volatile uint32_t slices;    /* slice jumps since attach (plan 06-02) */
    volatile uint32_t slice_last;   /* the last slice played (0..7) */
    volatile uint32_t slice_skips;  /* TRACK 4 events skipped: empty, first pass, stopped or erasing */
    volatile uint32_t slice_late;   /* events held while a crossfade ran */
    volatile uint32_t slice_near;   /* slice starts moved ahead of the write head */
    volatile uint32_t glitches;     /* gestures taken (entered or re-taken) since attach (plan 06-03) */
    volatile uint32_t glitch_skips; /* presses that could not play: empty, first pass, stopped or erasing */
    volatile uint32_t glitch_late;  /* words held while a crossfade ran */
    volatile uint32_t glitch_wraps; /* window wraps */
    volatile uint32_t glitch_mode;  /* what sounds: 0 the flow, else 1 + mode | 4 reverse | 8 half (06-04's screens) */
    volatile uint32_t src_switches; /* source changes taken (plan 07-04) */
    volatile uint32_t ext_missing;  /* calls with the USB input weighted in but no block given: silence taken */
} npiq_tape;

/* Attach a line of n samples (n >= NPIQ_TAPE_LEN; only NPIQ_TAPE_LEN are used): zeroes t and the line (not the audio
 * path), empty. A NULL line or state, or a short line: the TAPE stays off (t's line NULL when t is given). Returns 1
 * when attached. */
uint32_t npiq_tape_attach(npiq_tape *t, int16_t *line, uint32_t n);

/* a call's start (the render): the transport (playing), a panic, the arm level, an erase asked for, and the settings
 * (speed, reverse, dub, input; a change glides) */
void npiq_tape_begin(npiq_tape *t, uint32_t playing, uint32_t panicked, const npiq_tape_cfg *c);

/* the play pass of a chunk of m frames (1..NPIQ_TAPE_CHUNK); loop: the frame of TRACK 4's loop start in the chunk,
 * or >= m (none); ev: the chunk's events (ne, offsets non-decreasing, < m), of which the TAPE reads TRACK 4's
 * (NPIQ_TRACK_TAPE) as slices. Returns 1 if t->out holds sound to mix (0: silence, out untouched) */
uint32_t npiq_tape_play(npiq_tape *t, uint32_t m, uint32_t loop, const struct npiq_event *ev, uint32_t ne);

/* the record pass of the same chunk: mix (2m floats, the master after WEAR). Moves the frame count on */
void npiq_tape_rec(npiq_tape *t, const float *mix, uint32_t m);

/* The outside source (plan 07-04), a chunk at a time. npiq_tape_monitor, whenever a block is given (t->ext not NULL),
 * after npiq_tape_play: adds (L + R) x 2^-24 to t->out (written over it when play gave silence, play_on 0) and
 * returns 1. npiq_tape_rec_src, while the input is weighted in (src_a or src_left nonzero), in place of
 * npiq_tape_rec: records (1 - a) x the bus + a x the input (NULL: silence) and moves the crossfade on. Without a block
 * and on the bus, neither is called */
uint32_t npiq_tape_monitor(npiq_tape *t, uint32_t m, uint32_t play_on);
void npiq_tape_rec_src(npiq_tape *t, const float *mix, uint32_t m);
/* the source request at a call's start (called by npiq_tape_begin, before its "off" check) */
void npiq_tape_src_take(npiq_tape *t);

/* 4-point, 3rd-order Hermite (x-form): Niemitalo, "Polynomial Interpolators for High-Quality Resampling of
 * Oversampled Audio" (2001), section 6.2.2 (as code there). x at -1, 0, 1, 2; f in [0, 1) */
NPIQ_INLINE float npiq_tape_hermite(float xm1, float x0, float x1, float x2, float f)
{
    float c1 = 0.5f * (x1 - xm1);
    float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * f + c2) * f + c1) * f + x0;
}

#endif
