/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the MIDI clock in (plan 07-04, docs/MIDI.md "Clock in"): an outside sequencer's F8 / FA / FB / FC / SPP
 * drive the tempo and the phase. No plat.h: every time is given by the caller on the 24 MHz clock (plat_ticks24's),
 * so tests/test_clockin.c drives it with a simulated sample clock.
 *
 * Tempo. A straight line fitted by least squares to the last 48 F8 stamps (2 beats) against their numbers: its slope
 * is the period P, its value at an F8's number that F8's filtered time. With +-0.5 ms of stamp jitter the slope's
 * error is about 0.015 % at 120 BPM, and 2 beats after a step the window holds only the new tempo. A missing F8 is
 * numbered past (an interval from the last F8 over 1.5 periods); a doubled one (under half a period) is dropped. A pulse 0 or a relock 2 ms off the line
 * (the sender restarted its grid) restarts the window, the period kept. The measured tempo is
 * bpm100 = 1 500 000 000 / (P >> 2): 60 x 24e6 x 100 / 24, quartered so it fits 32 bits (no 64-bit division).
 * (A delay-locked loop, Adriaensen LAC 2005, was tried first: at the bandwidth that settles in 2 beats its period
 * moved 0.1-0.2 % with +-0.5 ms of jitter; EVIDENCE.)
 *
 * The audio side's line. Each render call's start (plat_ticks24 at app_render's entry) is taken as frames x 544 on a
 * line of its own (clockin_call): the anchor follows the calls' mean, 1/16 of each call's offset (a call more than
 * 2 ms off moves it there, counted), so a call's start jitter does not reach the starts nor the phase (07-03's MIDI
 * line, which never moves under 2 ms, is left as it is).
 *
 * Phase. Pulse 0 is the first F8 after Start (MIDI 1.0) and is the sequencer's start: its target is that F8's
 * stamp + D, a frame of a render (clockin_start_at). The render's own pulses (the MIDI tap, 07-03) come back with
 * their times on the line (clockin_pulse, the audio context, through a small ring). The phase error of internal pulse k is
 * e = its time - (external pulse k's filtered time + D). The tempo written is the measured one x (1 + e / (CI_KP x P), CI_KP 16),
 * clamped: +-4 % while acquiring (the first CI_ACQ pulses after a start or a relock), +-0.5 % once locked, with no
 * correction inside a deadband of 0.25 ms. Proportional only: the measured period is the loop's integrator. A write
 * happens only when bpm100 changes by 0.05 % or more, except while acquiring (then any change). Locked, an error over 2 ms (a step of the sender's tempo) acquires again.
 *
 * Lost. No F8 for 3 periods: lost, the tempo held (the sequencer keeps playing, decision 3). The next F8 relocks
 * without a jump: it is numbered as the internal pulse nearest its stamp + D. The first port that sends F8 rules
 * until it is lost; another port's F8 are counted and dropped. */
#ifndef NPIQ_APP_CLOCKIN_H
#define NPIQ_APP_CLOCKIN_H

#include <stdint.h>

#define CI_TPF        544u                 /* 24 MHz ticks a frame */
#define CI_D          (3u * 256u * CI_TPF) /* the start's delay after pulse 0: 3 blocks, 17.4 ms ([M0] sets it) */
#define CI_ACQ        48u                  /* pulses acquiring after a start or a relock: 2 beats */
#define CI_DEADBAND   6000u                /* 0.25 ms */
#define CI_REACQ      48000u               /* 2 ms off once locked: acquiring again */
#define CI_ACQ_MAX    0.04f
#define CI_LOCK_MAX   0.005f
#define CI_KP         16.0f                /* a phase error is taken out over 16 pulses */
#define CI_LOST       3u                   /* periods without F8: lost */
#define CI_WIN        48u                  /* F8s in the tempo's window: 2 beats */
#define CI_HYST(b)    ((b) / 2000u + 1u)   /* but acquiring: a tempo change written from 0.05 % */
#define CI_RING       64u                  /* external pulses' filtered times kept (power of two) */
#define CI_PRING      8u                   /* internal pulses in flight from the audio context (power of two) */
#define CI_P_MIN      200000u              /* the period at 300 BPM: 24e6 x 60 / 300 / 24 */
#define CI_P_MAX      3000000u             /* at 20 BPM */
#define CI_NONE       0xFFFFFFFFu

/* which clock rules (the status band) and how it stands */
enum { CI_SRC_INT, CI_SRC_USB, CI_SRC_TRS };
enum { CI_ST_IDLE, CI_ST_ACQ, CI_ST_LOCK, CI_ST_LOST, CI_ST_IGNORED };
/* what the app is told to do (clockin_take) */
enum { CI_DO_NONE, CI_DO_STOP, CI_DO_START };

typedef struct clockin {
    /* the external clock */
    uint32_t port;                         /* the ruling port, CI_SRC_USB or CI_SRC_TRS (0: none) */
    uint32_t state;                        /* CI_ST_* */
    uint32_t last;                         /* the last F8's stamp */
    uint32_t seen;                         /* 0 none, 1 one F8 (no period yet), 2 a period */
    uint32_t ext_n;                        /* the next external pulse's number since the start */
    uint32_t n8;                           /* the last F8's number in the window's count (gaps counted) */
    uint32_t wt[CI_WIN], wnum[CI_WIN];     /* the window: the last CI_WIN F8s' stamps and numbers */
    uint32_t wn, wh;                       /* how many, where the next goes */
    uint32_t ct, cn;                       /* the fitted line's centre: time, number (integer parts) */
    float ctf, cnf, p;                     /* their fractions; the period, ticks an F8 (the line's slope) */
    uint32_t ft[CI_RING];                  /* external pulse k's filtered time, at [k & (CI_RING - 1)] */
    uint32_t fk[CI_RING];                  /* the pulse number held there */
    uint32_t running;                      /* the sender's transport: 0 stopped, 1 playing */
    uint32_t start_wait;                   /* FA / FB taken: the next F8 is pulse 0 */
    uint32_t start_tick;                   /* that start's tick (0: FA; SPP x 96: FB) */
    uint32_t spp;                          /* the last SPP (sixteenths), or CI_NONE */
    uint32_t ignored;                      /* the panel's STOP: the clock ignored until FA / FB */
    /* the sequencer's side */
    uint32_t acq_left;                     /* pulses still acquiring */
    uint32_t bpm_written;                  /* the last bpm100 written (0: none) */
    uint32_t bpm_meas;                     /* the measured bpm100 */
    uint32_t k_seen;                       /* the last internal pulse the phase used (CI_NONE: none since start) */
    uint32_t k_last, t_last;               /* the last internal pulse read, whatever the state (a relock's base) */
    int32_t err;                           /* the last phase error, ticks (+ late) */
    /* the audio context's ring of internal pulses: pk / pt written there, pw published after them */
    uint32_t pk[CI_PRING], pt[CI_PRING];
    volatile uint32_t pw;
    uint32_t pr;                           /* the main loop's read index */
    uint32_t pn;                           /* the audio context's own: pulses since the start */
    /* the start for app_render: target, tick, then req + 1 (main loop); cancel = req when a stop takes it back */
    volatile uint32_t start_target, start_tick_req, start_req, start_cancel;
    /* the audio context's own: the line (anchor time and frame, frames so far), the start request taken */
    uint32_t a_t, a_f, frames, anchored, start_seen;
    uint32_t line_relocks, start_late;     /* (the audio context's counters) */
    uint32_t todo;                         /* CI_DO_* for the main loop (clockin_take) */
    /* counters (expects) */
    uint32_t f8, other_port, clamped, losts, relocks, starts, late, spp_ignored, fb_ignored, fc_ignored,
             play_ignored, writes, gaps_dropped, no_ref, gone, reacq, restarts;
    /* no_ref: internal pulses whose F8 had not come in (or had left the ring): placed by the line */
} clockin;

void clockin_init(clockin *c);

/* the main loop: a real-time message (0xF8, 0xFA, 0xFB, 0xFC) or SPP (0xF2, value in sixteenths) at stamp t24, from
 * port (CI_SRC_USB or CI_SRC_TRS) */
void clockin_rt(clockin *c, uint32_t st, uint32_t t24, uint32_t port);
void clockin_spp(clockin *c, uint32_t sixteenths, uint32_t port);

/* the main loop, once a pass: lost detection and the phase lock. now: plat_ticks24. playing: the engine's transport.
 * Returns the bpm100 to write (npiq_set_bpm), or 0 for none */
uint32_t clockin_frame(clockin *c, uint32_t now, int playing);

/* the main loop: what to do now (CI_DO_STOP: stop the transport; CI_DO_START: a start request was published for
 * app_render); read once, cleared */
uint32_t clockin_take(clockin *c);

/* the panel (main loop): STOP pressed (the clock ignored until FA / FB); PLAY pressed: 1 if it may start the
 * internal clock, 0 if an external clock runs (counted) */
void clockin_panel_stop(clockin *c);
int clockin_panel_play(clockin *c, uint32_t now);

/* the audio context, at a render call's entry (t24: plat_ticks24 there): the line's time of the call's frame 0 */
uint32_t clockin_call(clockin *c, uint32_t t24);
/* the audio context, before the render: 1 if a start falls in this call of n frames whose frame 0 is at t0, with its
 * frame (*f < n) and tick; a start whose time has passed comes at frame 0 (counted). 0: none, or not yet */
int clockin_start_at(clockin *c, uint32_t t0, uint32_t n, uint32_t *f, uint32_t *tick);
/* the audio context, after a render call: an internal clock pulse at frame `frame` of the call (t0: clockin_call's),
 * start 1 on the transport's first pulse; then clockin_call_end once with the call's frames */
void clockin_pulse(clockin *c, uint32_t t, int start);
void clockin_call_end(clockin *c, uint32_t n);

/* which clock rules and its state (the status band) */
uint32_t clockin_source(const clockin *c);
uint32_t clockin_state(const clockin *c);

#endif
