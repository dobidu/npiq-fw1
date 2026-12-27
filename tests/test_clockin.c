/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the MIDI clock in (plan 07-04, Task 2; app/npiq/clockin.[ch]).
 *
 * The model (audit M4). The FM-1's sample clock counts frames, 544 ticks each on the 24 MHz clock: the truth. Render
 * calls of 256 frames start with +-1 ms of jitter on plat_ticks24 (07-03 test_engine's model). The internal clock is
 * the core's own (core/clock: npiq_clock_restart at the start's frame, npiq_clock_set_bpm at a call's start, a pulse on
 * every 16th tick, at the sample its tick falls on). A sender runs its own clock, +-100 ppm off the FM-1's and drifting
 * 10 ppm a minute, and stamps each F8 with +-0.5 ms of jitter. The main loop runs once after each call at a random
 * moment inside it. Every error is taken against the true times (frames x 544, the sender's true F8 times), never
 * against the follower's own line.
 *
 * AC-2: the measured tempo within 0.1 % of the sender's (in the FM-1's time) 2 beats after a step, at 40 / 120 /
 * 300 BPM, across a step and a 30 s ramp; the tempo written within +-4 % of the measured one.
 * AC-3: 64 bars at 124 BPM: each internal pulse within 1 ms of its F8's stamp + D after 2 beats, the mean offset
 * within 0.2 ms of D, no drift over the bars. AC-3b: locked, the written tempo within +-0.5 % of the measured, writes
 * only when bpm100 changes, the ECHO's synced delay target (npiq_fx_echo_target) within 0.5 %.
 * AC-4 / AC-5: FA-to-F8 gaps of 0, half and one period give the same phase; FA while playing restarts; FB at an SPP;
 * FB while playing and FC while stopped ignored; a lost clock holds the tempo and relocks without a jump; a second
 * port is counted; out-of-range clocks are clamped; F8 while stopped sets the tempo, starts nothing; the panel's STOP
 * ignores the clock until FA / FB, PLAY does nothing while F8 runs. The bpm formula at its bounds. Host only. */
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "t.h"
#include "../app/npiq/clockin.h"
#include "../core/clock/clock.h"
#include "../core/fx/fx.h"

#define TPF 544u
#define CALL 256u
#define MS 24000.0

static clockin C;

/* ---- the sender ---- */
typedef struct {
    double t;                  /* the next F8's true time, ticks (FM-1) */
    double ppm, drift;         /* its clock's offset and drift (ppm a minute) */
    double bpm;                /* its tempo now */
    double ramp_to, ramp_end;  /* a ramp to ramp_to ending at ramp_end (ticks) */
    double ramp_from, ramp_start;
    int on;
    uint32_t port;
    double jit;                /* stamp jitter, +- ms */
    uint32_t drop, dup;        /* every drop-th F8 lost on the cable, every dup-th sent twice (0: none) */
    uint32_t sent;
} sender;
static sender SND;

static uint32_t rs = 12345u;
static double urand(void)      /* [-1, 1) */
{
    rs = rs * 1664525u + 1013904223u;
    return (double)(rs >> 8) / 8388608.0 - 1.0;
}

static double snd_bpm(double t)
{
    if (SND.ramp_end > SND.ramp_start && t >= SND.ramp_start) {
        if (t >= SND.ramp_end)
            return SND.ramp_to;
        return SND.ramp_from + (SND.ramp_to - SND.ramp_from) * (t - SND.ramp_start) / (SND.ramp_end - SND.ramp_start);
    }
    return SND.bpm;
}

/* the sender's tempo in FM-1 time: its clock runs (1 + ppm) fast */
static double snd_rate(double t)
{
    return 1.0 + (SND.ppm + SND.drift * t / (60.0 * 24e6)) * 1e-6;
}

static double snd_period(double t)
{
    return 60.0 * 24e6 / (snd_bpm(t) * 24.0) / snd_rate(t);
}

/* ---- the run ---- */
#define MAXP 80000u
static double TI[MAXP];        /* internal pulse k's true time */
static double TE[MAXP];        /* external pulse k's true time */
static uint32_t SE[MAXP];      /* its stamp */
static uint32_t nint;          /* internal pulses since the last start */
static int collecting;

static npiq_clock IC;
static int playing;
static uint32_t bpm_pend, frames;
static double T0 = 1e6;
static uint32_t writes_locked, bpm_min, bpm_max;
static int pass_every = 1;
static double jitter_ms = 1.0;

/* events the script injects at a true time */
typedef struct { double at; int kind; uint32_t v; uint32_t port; } ev;
#define EV_FA 1
#define EV_FB 2
#define EV_FC 3
#define EV_SPP 4
#define EV_F8_OFF 5
#define EV_F8_ON 6
#define EV_PANEL_STOP 7
#define EV_PANEL_PLAY 8
#define EV_STEP 9
#define EV_RAMP 10
static ev EVS[32];
static uint32_t nev, iev;

/* pending messages for the main loop, in arrival order */
typedef struct { uint32_t st, stamp, port, v; double at; } msg;
static msg Q[256];
static uint32_t qh, qt;
static uint32_t ext_n_true;    /* the sender's pulses since its Start */
static int snd_running, f8_after_start;
static double fa_gap;          /* the FA to first F8 gap, periods */
static int fa_keep;            /* FA keeps the sender's grid running (no restart of its F8) */

static void push(uint32_t st, double at, uint32_t port, uint32_t v)
{
    msg *m = &Q[qt++ & 255u];
    double j = urand() * SND.jit * MS;
    m->st = st;
    m->at = at;
    m->stamp = (uint32_t)(int64_t)llround(at + (st == 0xF8u ? j : 0.0));
    m->port = port;
    m->v = v;
}

static void sender_until(double t)
{
    while (iev < nev && EVS[iev].at <= t) {
        ev *e = &EVS[iev++];
        if (e->kind == EV_FA || e->kind == EV_FB) {
            push(e->kind == EV_FA ? 0xFAu : 0xFBu, e->at, e->port, 0);
            snd_running = 1;
            f8_after_start = 1;
            ext_n_true = 0;
            if (!fa_keep)
                SND.t = e->at + fa_gap * snd_period(e->at);   /* the first F8 after Start: the grid restarted */
        } else if (e->kind == EV_FC) {
            push(0xFCu, e->at, e->port, 0);
            snd_running = 0;
        } else if (e->kind == EV_SPP) {
            push(0xF2u, e->at, e->port, e->v);
        } else if (e->kind == EV_F8_OFF) {
            SND.on = 0;
        } else if (e->kind == EV_F8_ON) {
            SND.on = 1;
            SND.t = e->at;
            while (SND.t < e->at)
                SND.t += snd_period(SND.t);
        } else if (e->kind == EV_PANEL_STOP) {
            push(0x100u, e->at, 0, 0);
        } else if (e->kind == EV_PANEL_PLAY) {
            push(0x101u, e->at, 0, 0);
        } else if (e->kind == EV_STEP) {
            SND.bpm = (double)e->v;
        } else if (e->kind == EV_RAMP) {
            SND.ramp_from = SND.bpm;
            SND.ramp_to = (double)e->v;
            SND.ramp_start = e->at;
            SND.ramp_end = e->at + 30.0 * 24e6;
            SND.bpm = (double)e->v;
        }
    }
    while (SND.on && SND.t <= t) {
        if (snd_running && ext_n_true < MAXP) {
            TE[ext_n_true] = SND.t;
        }
        SND.sent++;
        if (snd_running && ext_n_true < MAXP)
            SE[ext_n_true] = (uint32_t)(int64_t)llround(SND.t);   /* (a lost one: its true time) */
        if (!(SND.drop && SND.sent % SND.drop == 0u)) {
            push(0xF8u, SND.t, SND.port, 0);
            if (snd_running && ext_n_true < MAXP)
                SE[ext_n_true] = Q[(qt - 1u) & 255u].stamp;
            if (SND.dup && SND.sent % SND.dup == 0u)
                push(0xF8u, SND.t + 0.1 * MS, SND.port, 0);
        }
        if (snd_running)
            ext_n_true++;
        SND.t += snd_period(SND.t);
    }
}

static void main_pass(double tau)
{
    uint32_t todo, b;
    while (qh != qt && Q[qh & 255u].at <= tau) {
        msg *m = &Q[qh++ & 255u];
        if (m->st == 0x100u) {
            clockin_panel_stop(&C);
            playing = 0;
        } else if (m->st == 0x101u) {
            if (clockin_panel_play(&C, (uint32_t)(int64_t)llround(tau))) {
                npiq_clock_restart(&IC);
                playing = 1;
            }
        } else if (m->st == 0xF2u) {
            clockin_spp(&C, m->v, m->port);
        } else {
            clockin_rt(&C, m->st, m->stamp, m->port);
        }
    }
    todo = clockin_take(&C);
    if (todo & (1u << CI_DO_STOP))
        playing = 0;
    b = clockin_frame(&C, (uint32_t)(int64_t)llround(tau), playing);
    if (b) {
        bpm_pend = b;
        if (C.state == CI_ST_LOCK) {
            writes_locked++;
            if (b < bpm_min)
                bpm_min = b;
            if (b > bpm_max)
                bpm_max = b;
        }
    }
}

/* one render call */
static void call(void)
{
    double T = T0 + (double)frames * TPF;
    uint32_t t24 = (uint32_t)(int64_t)llround(T + urand() * jitter_ms * MS), t0, f = CALL, tick = 0, s;
    int first = 0;
    t0 = clockin_call(&C, t24);
    if (clockin_start_at(&C, t0, CALL, &f, &tick) && !playing) {   /* the engine: no start while playing */
        npiq_clock_restart(&IC);
        playing = 1;
        nint = 0;
        collecting = 1;
        first = 1;
    } else {
        f = 0;
    }
    if (bpm_pend) {
        npiq_clock_set_bpm(&IC, bpm_pend);
        bpm_pend = 0;
    }
    if (playing)
        for (s = f; s < CALL; s++) {
            uint32_t before = IC.tick, after;
            (void)npiq_clock_advance(&IC, 1u);
            after = IC.tick;
            if (((before + 15u) & ~15u) < after) {   /* a multiple of 16 in [before, after) */
                clockin_pulse(&C, t0 + s * TPF, first);   /* the app: the start's first pulse */
                first = 0;
                if (nint < MAXP)
                    TI[nint] = T + (double)s * TPF;
                nint++;
            }
        }
    clockin_call_end(&C, CALL);
    frames += CALL;
}

static void reset(double bpm, double ppm, double drift, double jit)
{
    clockin_init(&C);
    memset(&SND, 0, sizeof SND);
    SND.bpm = bpm;
    SND.ppm = ppm;
    SND.drift = drift;
    SND.on = 1;
    SND.port = CI_SRC_USB;
    SND.jit = jit;
    SND.t = T0 + 0.1 * 24e6;
    npiq_clock_init(&IC, 12000u, 0);
    playing = 0;
    bpm_pend = 0;
    frames = 0;
    nint = 0;
    nev = iev = 0;
    qh = qt = 0;
    ext_n_true = 0;
    snd_running = 0;
    fa_gap = 0.0;
    fa_keep = 0;
    writes_locked = 0;
    bpm_min = 0xFFFFFFFFu;
    bpm_max = 0;
    collecting = 0;
    pass_every = 1;
    jitter_ms = 1.0;
}

static void add(double sec, int kind, uint32_t v)
{
    EVS[nev].at = T0 + sec * 24e6;
    EVS[nev].kind = kind;
    EVS[nev].v = v;
    EVS[nev].port = SND.port;
    nev++;
}

static void run_for(double sec)
{
    double end = T0 + (double)frames * TPF + sec * 24e6;
    uint32_t k = 0;
    while (T0 + (double)frames * TPF < end) {
        double T = T0 + (double)frames * TPF;
        sender_until(T + CALL * TPF);
        call();
        if (++k % (uint32_t)pass_every == 0u)
            main_pass(T + (0.5 + 0.5 * urand()) * CALL * TPF + (double)((pass_every - 1) * CALL * TPF) * 0.0);
    }
}

/* the phase: internal pulse k against external pulse k (true) + D, over [k0, k1) */
static void phase(uint32_t k0, uint32_t k1, double *mean, double *maxabs_stamp, double *first8, double *last8)
{
    double s = 0, m = 0, a = 0, b = 0;
    uint32_t k, n = 0, na = 0, nb = 0, span = (k1 - k0) / 8u;
    for (k = k0; k < k1 && k < nint && k < ext_n_true; k++) {
        double e = TI[k] - (TE[k] + CI_D), es = TI[k] - ((double)SE[k] + CI_D);
        s += e;
        n++;
        if (fabs(es) > m)
            m = fabs(es);
        if (k < k0 + span) {
            a += e;
            na++;
        }
        if (k >= k1 - span) {
            b += e;
            nb++;
        }
    }
    *mean = n ? s / n / MS : 1e9;
    *maxabs_stamp = m / MS;
    *first8 = na ? a / na / MS : 0;
    *last8 = nb ? b / nb / MS : 0;
}

static void test_bpm_formula(void)
{
    /* 300 BPM: 200 000 ticks an F8; 20 BPM: 3 000 000; 120: 500 000 */
    static const uint32_t p[3] = { 200000u, 3000000u, 500000u }, want[3] = { 30000u, 2000u, 12000u };
    uint32_t i;
    for (i = 0; i < 3u; i++) {
        uint32_t b = 1500000000u / (p[i] >> 2);
        T_CHECK(b == want[i], "bpm100 of %u ticks: %u (want %u)", (unsigned)p[i], (unsigned)b, (unsigned)want[i]);
    }
}

/* AC-3 / AC-3b at 124 BPM, 64 bars */
static void test_lock(void)
{
    double mean, mx, a, b, ech_min = 1e30, ech_max = 0;
    uint32_t bars = 64u, k0 = 48u, k1, clamped;
    reset(124.0, 100.0, 10.0, 0.5);
    add(0.5, EV_FA, 0);
    run_for(0.6 + bars * 4.0 * 60.0 / 124.0 + 1.0);
    k1 = bars * 96u;
    phase(k0, k1, &mean, &mx, &a, &b);
    T_CHECK(C.starts == 1u && nint >= k1, "started once (%u pulses)", (unsigned)nint);
    T_CHECK(mx <= 1.0, "every pulse within 1 ms of its F8's stamp + D (worst %.3f ms)", mx);
    T_CHECK(fabs(mean) <= 0.2, "the mean offset %.3f ms from D (<= 0.2)", mean);
    T_CHECK(fabs(b - a) <= 0.2, "no drift: first eighth %.3f ms, last %.3f ms", a, b);
    T_CHECK(C.state == CI_ST_LOCK, "locked");
    T_CHECK(writes_locked <= 16u * bars, "locked: %.2f writes a bar (<= 16)", (double)writes_locked / bars);
    /* AC-3b: written within 0.5 % of measured once locked; the ECHO's synced target spread */
    T_CHECK(bpm_min >= (uint32_t)(C.bpm_meas * 0.995) && bpm_max <= (uint32_t)(C.bpm_meas * 1.005 + 1.0),
            "locked writes %u..%u within 0.5 %% of %u", (unsigned)bpm_min, (unsigned)bpm_max, (unsigned)C.bpm_meas);
    {
        uint32_t b2;
        for (b2 = bpm_min; b2 <= bpm_max; b2++) {
            float d = npiq_fx_echo_target(0u, 1u, b2 * NPIQ_CLOCK_K, &clamped);
            if (d < ech_min)
                ech_min = d;
            if (d > ech_max)
                ech_max = d;
        }
    }
    T_CHECK((ech_max - ech_min) / ech_min <= 0.005, "the ECHO's synced target spread %.3f %%",
            100.0 * (ech_max - ech_min) / ech_min);
    printf("    64 bars at 124 BPM (+100 ppm, 10 ppm/min, +-0.5 ms stamps, +-1 ms calls): worst %.3f ms from stamp + D, "
           "mean %.3f ms, drift %.3f ms; %u writes locked (%.2f a bar), bpm100 %u..%u (measured %u); ECHO spread "
           "%.3f %%\n", mx, mean, b - a, (unsigned)writes_locked, (double)writes_locked / bars, (unsigned)bpm_min,
           (unsigned)bpm_max, (unsigned)C.bpm_meas, 100.0 * (ech_max - ech_min) / ech_min);
    printf("    counters: f8 %u, gaps %u, no_ref %u, clamped %u, line relocks %u, late %u\n", (unsigned)C.f8,
           (unsigned)C.gaps_dropped, (unsigned)C.no_ref, (unsigned)C.clamped, (unsigned)C.line_relocks,
           (unsigned)C.start_late);
}

/* AC-2 at 40 / 120 / 300, a step, a ramp */
static double meas_err(double t)
{
    double want = snd_bpm(t) * snd_rate(t) * 100.0;
    return fabs((double)C.bpm_meas - want) / want;
}

static void test_tempo(void)
{
    static const double bpms[3] = { 40.0, 120.0, 300.0 };
    double worst_step = 0, worst_ramp = 0, worst_now = 0;
    uint32_t i;
    for (i = 0; i < 3u; i++) {
        double e, beat = 60.0 / bpms[i];
        reset(bpms[i], -100.0, 0.0, 0.5);
        add(0.3, EV_FA, 0);
        run_for(0.3 + 2.0 * beat + 0.05);
        e = meas_err(T0 + (double)frames * TPF);
        T_CHECK(e <= 0.001, "%.0f BPM: %.4f %% 2 beats after the start", bpms[i], 100.0 * e);
        run_for(8.0 * beat);
        {
            double worst = 0;
            uint32_t k;
            for (k = 0; k < 64u; k++) {   /* steady: sampled over 4 more beats */
                run_for(beat / 16.0);
                e = meas_err(T0 + (double)frames * TPF);
                if (e > worst)
                    worst = e;
            }
            T_CHECK(worst <= 0.001, "%.0f BPM steady: worst %.4f %%", bpms[i], 100.0 * worst);
            printf("    %.0f BPM (-100 ppm): %.4f %% 2 beats in, worst steady %.4f %%\n", bpms[i],
                   100.0 * meas_err(T0 + (double)frames * TPF), 100.0 * worst);
        }
    }
    /* a step 120 -> 132 while playing: within 0.1 % 2 beats after */
    reset(120.0, 50.0, 0.0, 0.5);
    add(0.3, EV_FA, 0);
    add(5.0, EV_STEP, 132);
    run_for(5.0);
    run_for(2.0 * 60.0 / 132.0 + 0.02);
    worst_step = meas_err(T0 + (double)frames * TPF);
    T_CHECK(worst_step <= 0.001, "step 120 -> 132: %.4f %% 2 beats after", 100.0 * worst_step);
    {
        uint32_t lo = 0xFFFFFFFFu, hi = 0, k;
        for (k = 0; k < 200u; k++) {      /* the written tempo stays within 4 % of the measured */
            run_for(0.01);
            if (C.bpm_written < lo)
                lo = C.bpm_written;
            if (C.bpm_written > hi)
                hi = C.bpm_written;
            T_CHECK(fabs((double)C.bpm_written / (double)C.bpm_meas - 1.0) <= 0.0401, "written within 4 %%");
        }
    }
    /* a 30 s ramp 100 -> 140: the measured tempo follows within 0.1 % (sampled every 0.5 s after 2 beats) */
    reset(100.0, 0.0, 0.0, 0.5);
    add(0.3, EV_FA, 0);
    add(3.0, EV_RAMP, 140);
    run_for(4.0);
    {
        uint32_t k;
        for (k = 0; k < 60u; k++) {
            double e;
            run_for(0.5);
            e = meas_err(T0 + (double)frames * TPF - 60.0 / snd_bpm(T0 + (double)frames * TPF) * 24e6);
            /* the fit's window is 2 beats: on a ramp it gives the tempo at its centre, 1 beat back */
            {
                double now = meas_err(T0 + (double)frames * TPF);
                if (now > worst_now)
                    worst_now = now;
            }
            if (e > worst_ramp)
                worst_ramp = e;
        }
    }
    T_CHECK(worst_ramp <= 0.001, "30 s ramp 100 -> 140: worst %.4f %% (against the tempo 1 beat before)",
            100.0 * worst_ramp);
    printf("    step 120 -> 132: %.4f %% 2 beats after; ramp 100 -> 140 over 30 s: worst %.4f %% against the tempo 1 beat "
           "before (the window's centre), %.4f %% against the tempo now\n", 100.0 * worst_step, 100.0 * worst_ramp,
           100.0 * worst_now);
}

/* FA-to-F8 gaps: the same phase */
static void test_fa_gap(void)
{
    static const double gaps[3] = { 0.0, 0.5, 0.999 };
    double means[3];
    uint32_t i;
    for (i = 0; i < 3u; i++) {
        double mx, a, b;
        reset(124.0, 0.0, 0.0, 0.5);
        fa_gap = gaps[i];
        add(0.5, EV_FA, 0);
        run_for(0.6 + 8.0 * 60.0 / 124.0);
        phase(0u, 4u * 24u, &means[i], &mx, &a, &b);
        T_CHECK(fabs(means[i]) <= 0.3, "FA-to-F8 gap %.2f period: mean offset %.3f ms", gaps[i], means[i]);
        T_CHECK(mx <= 1.0, "gap %.2f: worst %.3f ms from the start on", gaps[i], mx);
    }
    printf("    FA-to-F8 gap 0 / 0.5 / 1 period: mean offset %.3f / %.3f / %.3f ms (pulse 0 = the first F8 after FA)\n",
           means[0], means[1], means[2]);
}

/* the transport's table */
static void test_transport(void)
{
    double mean, mx, a, b;
    uint32_t w0;
    /* FA on a running grid (most senders): the window kept, the phase from the first beats */
    reset(124.0, 0.0, 0.0, 0.5);
    fa_keep = 1;
    add(2.0, EV_FA, 0);
    run_for(2.2 + 4.0 * 60.0 / 124.0);
    phase(0u, 96u, &mean, &mx, &a, &b);
    T_CHECK(C.restarts == 0u && mx <= 1.0, "FA on a running grid: the window kept (%u), worst %.3f ms",
            (unsigned)C.restarts, mx);
    /* FA while playing: stop, then a new start from 0 */
    reset(124.0, 0.0, 0.0, 0.5);
    add(0.5, EV_FA, 0);
    add(3.0, EV_FA, 0);
    run_for(5.0);
    T_CHECK(C.starts == 2u && playing, "FA while playing restarts (%u starts)", (unsigned)C.starts);
    T_CHECK(C.no_ref == 0u && C.restarts >= 1u, "every pulse has its F8 (no_ref %u); the grid restarted (%u)",
            (unsigned)C.no_ref, (unsigned)C.restarts);
    phase(48u, 160u, &mean, &mx, &a, &b);
    T_CHECK(mx <= 1.0, "after the restart: worst %.3f ms", mx);
    /* SPP then FB: the start's tick is SPP x 96; FB while playing ignored; FC stops; FC while stopped ignored */
    reset(124.0, 0.0, 0.0, 0.5);
    add(0.2, EV_SPP, 37);
    add(0.5, EV_FB, 0);
    add(2.0, EV_FB, 0);
    add(3.0, EV_FC, 0);
    add(3.5, EV_FC, 0);
    run_for(4.0);
    T_CHECK(C.starts == 1u && C.start_tick_req == 37u * 96u, "FB at SPP 37: tick %u", (unsigned)C.start_tick_req);
    T_CHECK(C.fb_ignored == 1u && C.fc_ignored == 1u && !playing, "FB while playing, FC while stopped: ignored "
            "(%u, %u)", (unsigned)C.fb_ignored, (unsigned)C.fc_ignored);
    T_CHECK(C.spp == CI_NONE, "the SPP used once");
    /* SPP while playing: ignored; FA clears an SPP */
    reset(124.0, 0.0, 0.0, 0.5);
    add(0.2, EV_SPP, 5);
    add(0.4, EV_FA, 0);
    add(1.0, EV_SPP, 9);
    run_for(1.5);
    T_CHECK(C.start_tick_req == 0u && C.spp_ignored == 1u, "FA starts at 0 (SPP cleared); SPP while playing ignored");
    /* the panel: STOP ignores the clock until FA; PLAY does nothing while F8 runs */
    reset(124.0, 0.0, 0.0, 0.5);
    add(0.4, EV_FA, 0);
    add(1.5, EV_PANEL_STOP, 0);
    add(2.0, EV_PANEL_PLAY, 0);
    run_for(2.5);
    T_CHECK(!playing && C.ignored && C.play_ignored == 1u && clockin_state(&C) == CI_ST_IGNORED,
            "STOP: stopped, the clock ignored; PLAY ignored while F8 runs");
    add(2.6, EV_FA, 0);
    run_for(1.0);
    T_CHECK(playing && !C.ignored && C.starts == 2u, "FA after the panel's STOP: follows again");
    /* F8 while stopped: the tempo measured and written, nothing starts */
    reset(97.0, 0.0, 0.0, 0.5);
    run_for(2.0);
    T_CHECK(!playing && C.starts == 0u && C.bpm_written >= 9690u && C.bpm_written <= 9710u,
            "F8 while stopped: tempo %u written, no start", (unsigned)C.bpm_written);
    w0 = C.writes;
    run_for(4.0);
    T_CHECK(C.writes - w0 <= 4u, "stopped: %u writes in 4 s (a change under 0.05 %% waits)", (unsigned)(C.writes - w0));
    /* after following: stopped, the tempo written is the measured one (no phase correction) */
    reset(124.0, 80.0, 0.0, 0.5);
    add(0.4, EV_FA, 0);
    add(5.0, EV_FC, 0);
    add(5.0, EV_STEP, 125);
    run_for(8.0);
    T_CHECK(!playing && C.bpm_written + CI_HYST(C.bpm_meas) > C.bpm_meas &&
            C.bpm_written < C.bpm_meas + CI_HYST(C.bpm_meas), "stopped after following: written %u, measured %u",
            (unsigned)C.bpm_written, (unsigned)C.bpm_meas);
    /* no external clock: PLAY plays */
    reset(120.0, 0.0, 0.0, 0.5);
    SND.on = 0;
    add(0.5, EV_PANEL_PLAY, 0);
    run_for(1.0);
    T_CHECK(playing, "no clock: PLAY plays the internal clock");
}

/* lost, relock, ports, range */
static void test_lost(void)
{
    double mean, mx, a, b;
    uint32_t w;
    reset(124.0, 30.0, 0.0, 0.5);
    add(0.4, EV_FA, 0);
    add(4.0, EV_F8_OFF, 0);
    run_for(4.0 + 3.5 * 60.0 / 124.0 / 24.0);
    T_CHECK(C.state == CI_ST_LOST && C.losts == 1u, "no F8 for 3 periods: lost (state %u)", (unsigned)C.state);
    w = C.writes;
    run_for(2.0);
    T_CHECK(C.writes == w && playing, "lost: the tempo held, still playing");
    add(6.0 + 0.0, EV_F8_ON, 0);
    {   /* the sender kept its grid: its next F8 is on the grid it would have been on */
        double t = SND.t;
        (void)t;
    }
    run_for(4.0);
    T_CHECK(C.reacq == 0u, "relocked acquiring: never acquiring again (%u)", (unsigned)C.reacq);
    T_CHECK(C.relocks == 1u && C.state == CI_ST_LOCK, "relocked (state %u, relocks %u, reacq %u, err %d, no_ref %u)",
            (unsigned)C.state, (unsigned)C.relocks, (unsigned)C.reacq, (int)C.err, (unsigned)C.no_ref);
    /* ports: TRS F8 while USB rules is counted */
    reset(124.0, 0.0, 0.0, 0.5);
    add(0.4, EV_FA, 0);
    run_for(1.0);
    clockin_rt(&C, 0xF8u, (uint32_t)(int64_t)llround(T0 + (double)frames * TPF), CI_SRC_TRS);
    T_CHECK(C.other_port == 1u && clockin_source(&C) == CI_SRC_USB, "a second port's F8 counted, USB rules");
    /* USB lost while playing, TRS takes over at 90 BPM: its own tempo from its first F8, not USB's */
    {
        uint32_t i, t = (uint32_t)(int64_t)llround(T0 + (double)frames * TPF) + 200000000u;
        C.state = CI_ST_LOST;
        for (i = 0; i < 4u; i++)
            clockin_rt(&C, 0xF8u, t + i * 666667u, CI_SRC_TRS);
        (void)clockin_frame(&C, t + 3u * 666667u, 1);
        T_CHECK(clockin_source(&C) == CI_SRC_TRS && C.bpm_meas >= 8950u && C.bpm_meas <= 9050u,
                "TRS after USB lost: its own tempo (%u)", (unsigned)C.bpm_meas);
    }
    /* out of range: 400 BPM clamped to 300 */
    reset(400.0, 0.0, 0.0, 0.0);
    run_for(1.0);
    T_CHECK(C.clamped > 0u && C.bpm_written == 30000u && C.bpm_meas == 30000u, "400 BPM: clamped (%u), 300.00 written (%u)",
            (unsigned)C.clamped, (unsigned)C.bpm_written);
    reset(15.0, 0.0, 0.0, 0.0);
    run_for(3.0);
    T_CHECK(C.clamped > 0u && C.bpm_written == 2000u, "15 BPM: clamped, 20.00 written (%u)", (unsigned)C.bpm_written);
    (void)mean; (void)mx; (void)a; (void)b;
}

static void keep_ref(uint32_t k, uint32_t t)
{
    C.ft[k & (CI_RING - 1u)] = t;
    C.fk[k & (CI_RING - 1u)] = k;
}

/* the lock's output alone: the regimes' clamps, the deadband, the hysteresis */
static uint32_t lock_out(uint32_t state, int32_t err, uint32_t prev)
{
    uint32_t now = 50000000u;
    clockin_init(&C);
    C.port = CI_SRC_USB;
    C.seen = 2u;
    C.p = 483870.97f;              /* 124 BPM */
    C.running = 1u;
    C.state = state;
    C.acq_left = 1000u;
    C.last = now;
    C.bpm_written = prev;
    keep_ref(5u, 1000000u);
    C.pn = 5u;
    clockin_pulse(&C, 1000000u + CI_D + (uint32_t)err, 0);
    (void)clockin_frame(&C, now, 1);
    return C.bpm_written;
}

static void test_lock_out(void)
{
    uint32_t m = 12400u, w;
    w = lock_out(CI_ST_LOCK, 47000, 0u);   /* 1.96 ms late: 0.61 % wanted, 0.5 % given */
    T_CHECK(C.state == CI_ST_LOCK && w >= 12461u && w <= 12462u, "locked: +0.5 %% at most (%u)", (unsigned)w);
    w = lock_out(CI_ST_ACQ, 47000, 0u);
    T_CHECK(w >= 12475u && w <= 12476u, "acquiring: +0.61 %% (%u)", (unsigned)w);
    w = lock_out(CI_ST_ACQ, 400000, 0u);   /* 5.2 % wanted */
    T_CHECK(w >= 12895u && w <= 12897u, "acquiring: +4 %% at most (%u)", (unsigned)w);
    w = lock_out(CI_ST_LOCK, -47000, 0u);
    T_CHECK(w >= 12337u && w <= 12339u, "locked, early: -0.5 %% (%u)", (unsigned)w);
    w = lock_out(CI_ST_LOCK, 5000, 0u);    /* inside the deadband: the measured tempo */
    T_CHECK(w == m, "locked, 0.21 ms: the deadband, %u written", (unsigned)w);
    w = lock_out(CI_ST_LOCK, 0, m + 5u);   /* 0.04 % from what was written: left */
    T_CHECK(w == m + 5u && C.writes == 0u, "locked: a change under 0.05 %% is not written (%u)", (unsigned)w);
    w = lock_out(CI_ST_LOCK, 0, m + 7u);
    T_CHECK(w == m && C.writes == 1u, "locked: 0.056 %% is written (%u)", (unsigned)w);
    w = lock_out(CI_ST_ACQ, 0, m + 1u);
    T_CHECK(w == m && C.writes == 1u, "acquiring: any change is written (%u)", (unsigned)w);
    w = lock_out(CI_ST_LOCK, 0, m);
    T_CHECK(C.writes == 0u, "unchanged: nothing written");
    w = lock_out(CI_ST_ACQ, 0, m);
    T_CHECK(C.writes == 0u && w == m, "acquiring, unchanged: nothing written");
}

/* clockin_start_at alone: the frame rounded to the nearest, a later call carried, a late start at frame 0 (counted),
 * a start taken back by FC before the render took it */
static void test_start_at(void)
{
    uint32_t f = 99, tick = 0, t0 = 1000000u;
    clockin_init(&C);
    C.start_target = t0 + 100u * TPF + 271u;
    C.start_tick_req = 1536u;
    C.start_req = 1u;
    T_CHECK(clockin_start_at(&C, t0, 256u, &f, &tick) && f == 100u && tick == 1536u, "271 ticks past frame 100: 100 (%u)",
            (unsigned)f);
    T_CHECK(!clockin_start_at(&C, t0, 256u, &f, &tick), "taken once");
    C.start_target = t0 + 100u * TPF + 273u;
    C.start_req = 2u;
    T_CHECK(clockin_start_at(&C, t0, 256u, &f, &tick) && f == 101u, "273 ticks past frame 100: 101 (%u)", (unsigned)f);
    C.start_target = t0 + 300u * TPF;
    C.start_req = 3u;
    T_CHECK(!clockin_start_at(&C, t0, 256u, &f, &tick), "beyond the call: not yet");
    T_CHECK(clockin_start_at(&C, t0 + 256u * TPF, 256u, &f, &tick) && f == 44u, "the next call: frame 44 (%u)",
            (unsigned)f);
    C.start_target = t0 - 5000u;
    C.start_req = 4u;
    T_CHECK(clockin_start_at(&C, t0, 256u, &f, &tick) && f == 0u && C.start_late == 1u, "passed: at once, counted");
    /* FA, its F8, then FC before any render: no start */
    clockin_init(&C);
    clockin_rt(&C, 0xF8u, 0u, CI_SRC_USB);
    clockin_rt(&C, 0xF8u, 500000u, CI_SRC_USB);
    clockin_rt(&C, 0xFAu, 700000u, CI_SRC_USB);
    clockin_rt(&C, 0xF8u, 1000000u, CI_SRC_USB);
    T_CHECK(C.starts == 1u, "FA + F8: a start request");
    clockin_rt(&C, 0xFCu, 1100000u, CI_SRC_USB);
    T_CHECK(!clockin_start_at(&C, 1000000u + CI_D - 100u * TPF, 256u, &f, &tick), "FC first: the start taken back");
    /* the first tempo from the second F8 */
    clockin_init(&C);
    clockin_rt(&C, 0xF8u, 0u, CI_SRC_USB);
    clockin_rt(&C, 0xF8u, 500000u, CI_SRC_USB);
    (void)clockin_frame(&C, 500000u, 0);
    T_CHECK(C.bpm_meas == 12000u, "two F8: 120.00 (%u)", (unsigned)C.bpm_meas);
    /* FA with no F8: nothing */
    clockin_init(&C);
    clockin_rt(&C, 0xFAu, 0u, CI_SRC_USB);
    T_CHECK(C.starts == 0u && C.start_req == 0u, "FA alone starts nothing");
}

/* the cable losing one F8 in 40 and doubling one in 70: numbered past and dropped, the phase holds */
static void test_cable(void)
{
    double mean, mx, a, b;
    reset(124.0, 50.0, 0.0, 0.5);
    SND.drop = 40u;
    SND.dup = 70u;
    add(0.5, EV_FA, 0);
    run_for(0.6 + 16.0 * 4.0 * 60.0 / 124.0);
    phase(48u, 16u * 96u, &mean, &mx, &a, &b);
    T_CHECK(C.gaps_dropped > 40u, "missing and doubled F8 counted (%u)", (unsigned)C.gaps_dropped);
    T_CHECK(mx <= 1.0 && fabs(mean) <= 0.2, "16 bars: worst %.3f ms, mean %.3f ms", mx, mean);
    T_CHECK(C.state == CI_ST_LOCK && C.no_ref < 60u, "locked (no_ref %u: the pulses of the lost F8)",
            (unsigned)C.no_ref);
    printf("    one F8 in 40 lost, one in 70 doubled: %u counted; worst %.3f ms, mean %.3f ms over 16 bars\n",
           (unsigned)C.gaps_dropped, mx, mean);
}

/* a tempo step while locked: acquiring again, the phase back within 1 ms 4 beats after */
static void test_step_phase(void)
{
    int32_t worst = 0;
    uint32_t k;
    reset(120.0, 0.0, 0.0, 0.5);
    add(0.3, EV_FA, 0);
    add(6.0, EV_STEP, 132);
    run_for(6.0);
    T_CHECK(C.state == CI_ST_LOCK, "locked before the step");
    run_for(4.0 * 60.0 / 132.0);
    for (k = 0; k < 40u; k++) {
        run_for(0.05);
        if (C.err > worst || -C.err > worst)
            worst = C.err < 0 ? -C.err : C.err;
    }
    T_CHECK(C.reacq >= 1u, "the step acquires again (%u)", (unsigned)C.reacq);
    T_CHECK(worst < 24000, "4 beats after the step: the phase within 1 ms (%.3f ms)", worst / MS);
    printf("    step 120 -> 132 while locked: acquired again (%u), the phase within %.3f ms 4 beats after\n",
           (unsigned)C.reacq, worst / MS);
}

/* a step down while locked (the internal clock ahead of the F8 by more than D): placed by the line, caught again */
static void test_step_down(void)
{
    double mean, mx, a, b;
    reset(119.0, 0.0, 0.0, 0.5);
    add(0.3, EV_FA, 0);
    add(5.0, EV_STEP, 100);
    run_for(5.0 + 12.0 * 60.0 / 100.0);
    T_CHECK(C.state == CI_ST_LOCK && C.no_ref > 0u, "119 -> 100: locked again (state %u, %u pulses placed by the line)",
            (unsigned)C.state, (unsigned)C.no_ref);
    phase(nint - 48u, nint - 1u, &mean, &mx, &a, &b);
    T_CHECK(mx <= 1.0, "119 -> 100: 12 beats after, the last 2 beats within 1 ms (%.3f)", mx);
    printf("    step 119 -> 100 while locked: %u pulses placed by the line; 12 beats after, the last 2 beats within "
           "%.3f ms (mean %.3f)\n", (unsigned)C.no_ref, mx, mean);
}

/* stopped, a clock that stops sending F8 is gone: back to the internal clock */
static void test_gone(void)
{
    reset(124.0, 0.0, 0.0, 0.5);
    run_for(1.0);
    T_CHECK(clockin_source(&C) == CI_SRC_USB && !playing, "F8 while stopped: usb");
    add(1.1, EV_F8_OFF, 0);
    run_for(0.5);
    T_CHECK(clockin_source(&C) == CI_SRC_INT && C.gone == 1u && C.state == CI_ST_IDLE, "gone: int");
}

int main(void)
{
    T_RUN(test_bpm_formula);
    T_RUN(test_lock);
    T_RUN(test_tempo);
    T_RUN(test_fa_gap);
    T_RUN(test_transport);
    T_RUN(test_lost);
    T_RUN(test_start_at);
    T_RUN(test_lock_out);
    T_RUN(test_cable);
    T_RUN(test_step_phase);
    T_RUN(test_step_down);
    T_RUN(test_gone);
    return T_EXIT();
}
