/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the FX on the send buses (plan 05-03, docs/FX.md, HANDOFF 5.4): the tape echo (echo.h) on the echo send,
 * the reverb (reverb.h) on the reverb send, both at Fs/2 through the half-band converters (halfrate.h). Their returns
 * are summed into the stereo bus after the TRACK mix and before WEAR (the master wears everything).
 *
 * Memory: the delay lines are not in the engine. The caller attaches them once at init (npiq_engine_fx_attach): static
 * int16 buffers of NPIQ_ECHO_LEN and NPIQ_REV_LEN samples, within NPIQ_RAM_ECHO and NPIQ_RAM_REVERB. No buffer (or a
 * short one): that effect stays off and its send is ignored. core/ keeps no writable global.
 *
 * Control runs on a tick of NPIQ_FX_TICK frames aligned to the frame count since init (block independence). The run
 * rule, per effect (plan 05-03 AC-4, audit M3/M4):
 *   - the input is open (the send written into the line) while the return's target or its smoothed value is > 0;
 *   - the effect runs while its input is open or its line still rings (a sample written as non-zero within the last
 *     line length); with the return at 0 and a self-oscillating loop, the loop runs on unheard;
 *   - otherwise it is skipped: nothing read, nothing written, the bus untouched. A zeroed FX block never runs either
 *     effect, whatever the TRACKS' send amounts.
 * Turning on starts from clean lines (a skipped effect's line is all zeros) and cleared filter states.
 *
 * A panic fades both returns out over NPIQ_FX_TICK frames, then clears the lines NPIQ_FX_CLEAR samples a tick (64 B a
 * tick: at most 512 B in a 256-frame call), muted, sends ignored; a return raised meanwhile waits until clean. A stop
 * or a pattern change keeps the tails. */
#ifndef NPIQ_FX_FX_H
#define NPIQ_FX_FX_H

#include <stdint.h>
#include "../util/hot.h"
#include "../seq/pattern.h"
#include "halfrate.h"
#include "echo.h"
#include "reverb.h"

#define NPIQ_FX_TICK 32u                        /* frames */
#define NPIQ_FX_HTICK (NPIQ_FX_TICK / 2u)       /* half-rate samples a tick */
#define NPIQ_FX_SCALE 16384.0f                  /* int16 lines: +-2.0 full range */
#define NPIQ_FX_INV (1.0f / 16384.0f)
#define NPIQ_FX_CLEAR 32u                       /* samples cleared a tick after a panic */
/* the returns' and the feedback's ramp: one pole a tick, 63 % in 8 ticks; snapped within NPIQ_FX_SNAP */
#define NPIQ_FX_RAMP 0.117503097f
#define NPIQ_FX_SNAP 1e-4f
/* the sends at the entry: NaN -> 0, beyond +-NPIQ_FX_BIG clamped (no line or state holds a non-finite value) */
#define NPIQ_FX_BIG 4.0f
/* float states below this are flushed to 0 once a tick (no subnormals) */
#define NPIQ_FX_FLOOR 1e-15f

typedef char npiq_fx_tick_even[(NPIQ_FX_TICK & 1u) == 0u ? 1 : -1];

/* the FX block's sync table: echo_sync 1..NPIQ_FX_SYNC_N picks a note value, in clock ticks (384 a quarter note):
 * 1/32, 1/16T, 1/16, 1/16D, 1/8T, 1/8, 1/8D, 1/4T, 1/4, 1/4D, 1/2, 1 bar */
#define NPIQ_FX_SYNC_N 12u

enum { NPIQ_FX_NORMAL, NPIQ_FX_FADING, NPIQ_FX_CLEARING };

typedef struct npiq_fx {
    uint32_t frame;          /* frames since init (wraps): the tick's and the half-rate pair's phase */
    uint32_t want;           /* 1 while a return's target is not 0 */
    uint32_t on;             /* bit 0 the echo runs, bit 1 the reverb runs (this tick) */
    uint32_t open;           /* bit 0 the echo's input is open, bit 1 the reverb's (this tick) */
    uint32_t state;          /* NPIQ_FX_NORMAL, _FADING (fade frames left in fade), _CLEARING (next sample in clear) */
    uint32_t fade, clear;
    uint32_t tempo;          /* the clock's increment (bpm100 x 17) the synced time was computed for */
    uint32_t tempo_now;      /* set by the engine at each call's start */
    npiq_fx_signal blk;      /* the block last set: applied at the next tick (block independence) */
    uint32_t dirty;          /* 1: blk changed since the last tick; 2: and jump there (the engine's init) */
    volatile uint32_t time_clamps;     /* synced times outside 20 ms .. the line (clamped) */
    volatile uint32_t head_clamps;     /* read delays outside the line's guards (clamped; should stay 0) */
    npiq_echo echo;
    npiq_reverb rev;
    npiq_hb_dec dec_e, dec_r;
    npiq_hb_int up_l, up_r;
} npiq_fx;

/* RAM in the engine (plan 05-03 audit S2): the FX state and the block copy within 360 B, >= 160 B left for PUMP */
typedef char npiq_fx_size[sizeof(npiq_fx) + 8u <= 360u ? 1 : -1];

/* all off, no buffer (the engine's init) */
void npiq_fx_init(npiq_fx *f);

/* the lines, at init (not the audio path: they are zeroed here). NULL or shorter than NPIQ_ECHO_LEN / NPIQ_REV_LEN:
 * that effect stays off. Returns a bit per effect attached (1 echo, 2 reverb). */
uint32_t npiq_fx_attach(npiq_fx *f, int16_t *echo, uint32_t echo_len, int16_t *rev, uint32_t rev_len);

/* the targets from an FX block (the engine's fx_take, at a call's start when the block changed; in force from the next
 * tick). at_once: the returns and feedback jump to their targets (the engine's init) */
void npiq_fx_set(npiq_fx *f, const npiq_fx_signal *b, uint32_t at_once);

/* a panic (the engine's, at a call's start): fade, then clear */
void npiq_fx_panic(npiq_fx *f);

/* m stereo frames: the sends (m mono floats each) through the effects, their returns added into x (2m floats) */
void npiq_fx_run(npiq_fx *f, float *x, const float *send_e, const float *send_r, uint32_t m);

/* the echo's target delay in half-rate samples for a block's time / sync at a tempo (clock increment), before the
 * converters' delay is taken off; *clamped set when outside 20 ms .. the line. Exposed for the tests */
float npiq_fx_echo_target(uint32_t time, uint32_t sync, uint32_t tempo_inc, uint32_t *clamped);

#endif
