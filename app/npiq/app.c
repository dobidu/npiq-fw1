/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the app on fm1-base (docs/APP.md). Part of fm1-base's unity build (device/unity.c, host/plat_host.c),
 * after the platform: lcd_blit and the canvas cv_px are in scope.
 *
 *   audio   app_render -> npiq_render (core/, RAM code on the FM-1) in instrument mode: the sequencer plays the
 *           pattern, the KIT sounds TRACK 0; nothing else touches the samples
 *   screen  app_frame  -> the STAGE (ui/), drawn from the pattern and the render's playheads (live.c), at most two
 *           240 x 40 bands a frame, into fm1-base's canvas
 *   input   the controls edit the pattern through core/'s handover (npiq_edit_*): the app writes only the buffer the
 *           render does not read, publishes it with one word, and the render takes it at its next block start;
 *           PLAY writes the transport word (docs/CONTROLS.md). In STEPS the keyboard writes the steps (steps.c): its
 *           edits wait in a queue applied at the same handover. In KEYS the keyboard plays the focus TRACK through
 *           core/'s live-note queue (keys.c); armed, the stamps the render hands back become steps edits (recording)
 *
 * The render and the UI share only those words and the two patterns (docs/CORE.md, "Pattern handover"). */
#include "../../core/npiq.h"
#include "../../core/budget.h"
#include "../../core/seq/demo.h"
#include "../../core/pitch/mts.h"
#include "../../ui/draw.h"
#include "../../ui/palette.h"
#include "../../ui/stage.h"
#include "../../ui/strings.h"
#include "../../ui/wear.h"
#include "../../ui/opening.h"
#include "live.h"
#include "steps.h"
#include "keys.h"
#include "strobe.h"
#include "project.h"
#include "midi.h"
#include "clockin.h"
#include "layers.h"

#define KIT_SEED 0x6B697431u             /* the KIT golden's seed (tests/golden/kit_beat.sha256): the simulator plays it */
#define EDIT_HOLD_MS 1500u               /* a knob column shows its value this long after the last turn (HANDOFF 5.5.3, 0.9.1:
                                          * 800 ms could not be read on the panel, M0-UI-01, plan 07-08) */
#define SAY_MS 2000u                     /* a said word stays this long (M0-UI-01) */
#define JITTER_MAX 100                   /* % of half a step */
#define LENGTH_MAX 64

/* KNOB 4 shows the divisor as the note value: 1/32, 1/16T, 1/16, 1/8T, 1/8, 1/4 (enum npiq_div's order) */
static const int16_t div_shown[NPIQ_DIVS] = { 32, 24, 16, 12, 8, 4 };

/* ------------------------------------------------------------------ audio --- */
static npiq_engine eng;
/* the pattern the app boots with (npiq_init_instrument copies it); after that the undo's snapshot (plan 07-02:
 * one buffer, so the undo costs no pattern of RAM of its own) */
static npiq_pattern boot_pat;
static uint32_t bpm100;

#ifdef PLAT_HOST
/* host checks (plan 03-07, expect gaparm / bounce_gap1): the first bounce gap of KIT instrument inst as played, to the
 * sample. Armed, the render goes one sample a call (the output does not depend on the split: the goldens prove every
 * block size, 1 included) and notes the sample where the instrument's hit count steps with rico_k 0 (its hit), then 1
 * (its first bounce). The device never arms it */
static struct {
    int armed, inst, have0;
    uint32_t at, s0;
    int32_t gap;
} gm = { 0, 0, 0, 0u, 0u, -1 };
/* host checks (expect render_hold): held, the render takes nothing (silence, no block start), so a publish stays
 * PENDING for as long as a script needs it to */
static int render_hold;
#endif

/* MIDI (plan 07-03): the state here, the code below with the rest of MIDI */
#define MIDI_IN_MAX   32u                /* messages taken a frame */
#define MIDI_TICK_MAX 4u                 /* packets a 10 kHz tick (plat_midi_rt holds 8) */
#define MIDI_CC_N     32u                /* the mapped values (midi_cc_index) */
#define MIDI_CC_ROOM  8u                 /* CC out leaves this much of the USB queue free */

static midi_out mo;
static npiq_midi_ent mtap_e[MIDI_TAP_CAP];
static volatile uint32_t midi_listen;    /* the main loop's: someone listens on USB (plat_midi_out_room) */
static volatile uint8_t midi_off_rt;     /* the main loop's: SETUP's midi off (plan 07-06), read by the render */
static volatile uint32_t midi_tape_req;  /* the main loop's: a panel TAPE key, (count << 16 | vel << 8 | slice) */
static uint32_t midi_tape_seen;          /* the render's */
static uint32_t midi_tick_dropped, midi_rt_full;   /* the tick's */
#ifdef PLAT_HOST
static uint8_t midi_deaf, midi_qblock;   /* (the script's "midi_deaf 1", "midi_qblock 1": the live queue refuses,
                                          * MIDI in's and the panel's pushes alike: plan 07-07 audit M1) */
#define LIVE_PUSH(n) (midi_qblock ? -1 : npiq_note_push(&eng, (n)))
#else
#define LIVE_PUSH(n) npiq_note_push(&eng, (n))
#endif
static struct {
    uint32_t link;
    uint8_t listen, resync;
    uint8_t cc_sent[MIDI_CC_N];          /* the value last sent or taken in, per mapped value */
    uint32_t held[2][4];                 /* FM, CLOUD: the notes MIDI in holds (bit = note) */
    uint32_t off_wait[2][4];             /* their note offs the live queue refused: again each frame */
    uint8_t pend[MIDI_CC_N];             /* this frame's CCs in: the last value of each mapped value (S4) */
    uint32_t pend_mask;
    uint32_t notes, ignored, ble, cc, cc_unmapped, pc, pc_ignored, rt, other, refused, cc_out;
} mid;

static npiq_midi_tap mtap;
static uint32_t midi_now(void);
static void midi_after_render(uint32_t t24, uint32_t n);
static void midi_init(void);

/* the MIDI clock in (plan 07-04, clockin.h): the main loop's (MIDI in, tempo) and the render's (its line, starts,
 * the internal pulses) */
static clockin cin;
/* the TAPE's source (plan 07-04): the main loop's request (1 usb), the route's state and the render's monitor; the
 * route goes off in two steps (audit M6): the core's source to bus first, the route off once the ramp has run */
static volatile uint32_t usb_src_want, usb_route_on;
static uint32_t usb_off_at, usb_off_pend;
static uint32_t usb_in_null;             /* renders that wanted the USB input and had none (plat_usb_audio_in 0) */

/* the render's start (from the follower), its USB input, then the pulses back to the follower */
static void clock_after_render(uint32_t t0, uint32_t n, int started, uint32_t f)
{
    uint32_t i, first = started;
    for (i = 0; i < mtap.n; i++) {
        const npiq_midi_ent *x = &mtap_e[i];
        int s;
        if (!(x->kind & NPIQ_MIDI_PULSE))
            continue;
        s = (x->kind & NPIQ_MIDI_START) != 0u || (first && x->frame >= f);   /* a start at a tick: its first pulse */
        if (s)
            first = 0;
        clockin_pulse(&cin, t0 + x->frame * CI_TPF, s);
    }
    clockin_call_end(&cin, n);
}

static uint32_t render_start(int32_t *lr, uint32_t n, uint32_t master_q12, uint32_t t0, uint32_t *f)
{
    uint32_t tick = 0;
    if (usb_route_on) {
        const int32_t *x = plat_usb_audio_in();
        if (!x)
            usb_in_null++;
        npiq_engine_tape_input(&eng, x);
    }
    if (clockin_start_at(&cin, t0, n, f, &tick))
        return PLAT_FAR(npiq_render_start_at)(&eng, lr, n, master_q12, *f, tick);
    PLAT_FAR(npiq_render)(&eng, lr, n, master_q12);
    return 0;
}

/* ------------------------------------------------------- measuring (plan 08-01) --- */
/* The render's time, measured on the device (docs/APP.md "Measuring build", docs/BUDGETS.md "Measuring on the FM-1").
 * Each render call is timed with the 24 MHz TIMER4 the MIDI path already reads (midi_now: 15 CPU cycles a tick at
 * 360 MHz), not with the core's cycle counter: fm1_perf.h says starting that counter (DBG_CON) may also arm fault
 * exceptions, which is not known to be safe while the app runs. The block's time is kept in sixteenths of a tick a
 * frame (tpf16 = ticks >> 4 for 256 frames): the main loop turns it into cycles a frame for the readout. The audio
 * side alone writes perf (between two increments of seq); the main loop alone asks for a reset (perf_reset_req) and
 * reads a snapshot (perf_snap). The host's clock stands still inside a render: its numbers are zeros, the logic is
 * tested with "perf_feed". */
#define PERF_BINS      8u
#define PERF_TPF16_MAX 0x3FFFFFu         /* the clamp before the bin's multiply (8704 is the budget) */
#define PERF_SUM_MAX   0x7FFFFFFFu       /* the window's sum stops here: "sat" (audit S1) */
typedef struct {
    volatile uint32_t seq;               /* odd while the audio side writes */
    uint32_t blocks, sum, max, odd, sat; /* blocks timed; their tpf16 summed; the most; calls not of APP_BLOCK frames */
    uint32_t bins[PERF_BINS];            /* tpf16 in 7 equal bins up to the budget (8 160 cycles a frame, 8 704
                                          * sixteenths of a tick), bin 7 over it */
} perf_t;
static perf_t perf;
static volatile uint32_t perf_reset_req; /* the main loop's: counted, the audio side zeroes at its next call */
static uint32_t perf_reset_done;         /* the audio side's */
static volatile uint32_t perf_nested;    /* the 10 kHz ticks taken inside a render (the tick's; reset with perf) */
static volatile uint8_t perf_in_render;  /* the render's: 1 while it runs */
/* the measuring states (NP SysEx or the simulator's "perf"): set in RAM only, never saved (audit S4) */
enum { PERF_USER, PERF_W1, PERF_W2, PERF_W3, PERF_W4, PERF_DEMO, PERF_MIDI };
static uint8_t perf_state;               /* PERF_USER or the measuring state in force (W1..W4, MIDI); D ends it */
static uint8_t perf_req;                 /* a state asked for, taken at the next handover */
static uint8_t perf_play;                /* after its publish: start the transport (and W4's screen and TAPE) */
static uint32_t perf_np_taken, perf_np_refused;
static uint32_t perf_bands_over;         /* UI frames that sent more than two bands (AC-16: never) */
static uint32_t perf_pass_max;           /* the longest main-loop pass since the reset, 24 MHz ticks */
static volatile uint32_t perf_midi_late; /* MIDI out packets sent more than 1 ms after their time (the tick's) */
static uint32_t perf_reset_seen;         /* the main loop's copy of perf_reset_req, for its own counters */
#ifdef PLAT_HOST
static int perf_mlog;                    /* the simulator's "perf mlog 1": each MIDI out packet with its due time */
#endif

static void perf_block(uint32_t dt, uint32_t n)
{
    uint32_t t, b, i;
    perf.seq = perf.seq + 1u;
    NPIQ_BARRIER();                      /* (review RT-01) the fields after seq turns odd, before it turns even */
    if (perf_reset_req != perf_reset_done) {
        perf_reset_done = perf_reset_req;
        perf.blocks = perf.sum = perf.max = perf.odd = perf.sat = 0;
        for (i = 0; i < PERF_BINS; i++)
            perf.bins[i] = 0;
        perf_nested = 0;
    }
    if (n != APP_BLOCK)
        perf.odd++;
    else if (!perf.sat) {
        t = dt >> 4;                     /* 256 frames: ticks x 16 / 256 */
        if (t > PERF_TPF16_MAX)
            t = PERF_TPF16_MAX;
        if (perf.sum > PERF_SUM_MAX - t)
            perf.sat = 1;
        else {
            perf.sum += t;
            perf.blocks++;
            if (t > perf.max)
                perf.max = t;
            b = (t * 843u) >> 20;        /* 2^20 / (8704 / 7): bin 6 ends at the budget */
            perf.bins[b < PERF_BINS - 1u ? b : PERF_BINS - 1u]++;
        }
    }
    NPIQ_BARRIER();
    perf.seq = perf.seq + 1u;
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t t24 = midi_now(), t0 = clockin_call(&cin, t24), f = 0, started;
    perf_in_render = 1;
    mtap.n = 0;
    mtap.pos = 0;
#ifdef PLAT_HOST
    if (render_hold) {
        uint32_t i;
        for (i = 0; i < 2u * n; i++)
            lr[i] = 0;
        clockin_call_end(&cin, n);
        midi_after_render(t24, n);
        return;
    }
    if (gm.armed) {
        uint32_t i;
        for (i = 0; i < n; i++, gm.at++) {
            uint32_t h = eng.inst_hits[gm.inst];
            npiq_render(&eng, lr + 2u * i, 1u, master_q12);
            if (eng.inst_hits[gm.inst] == h)
                continue;
            if (eng.rico_k[gm.inst] == 0u) {
                gm.s0 = gm.at;
                gm.have0 = 1;
            } else if (eng.rico_k[gm.inst] == 1u && gm.have0) {
                gm.gap = (int32_t)(gm.at - gm.s0);
                gm.armed = 0;
            }
        }
        clockin_call_end(&cin, n);
        midi_after_render(t24, n);
        return;
    }
    gm.at += n;
#endif
    started = render_start(lr, n, master_q12, t0, &f);
    clock_after_render(t0, n, (int)started, f);
    midi_after_render(t24, n);
    perf_in_render = 0;
    perf_block(midi_now() - t24, n);     /* plan 08-01: the call's time, the MIDI work after it included */
}

/* ------------------------------------------------------------------ state --- */
/* what the controls asked for that the handover has not taken yet: applied at the next npiq_edit_begin, so no detent
 * is lost while a publish is pending (AC-4) */
static struct {
    /* DRAG and JITTER (TRACKS and KIT instruments) and WEAR are the SCENES' since plan 07-01 (scn below) */
    int length[UI_TRACKS];
    int div[UI_TRACKS];
    /* TIME (plan 03-06): keyed by the instrument (TRACK) each was turned for, never by "the focus": a focus change while
     * a publish is PENDING keeps every delta on its own instrument */
    int ichance[NPIQ_KIT_INSTR];         /* KIT instrument chance, % (stored as drop = 100 - chance) */
    int irico[NPIQ_KIT_INSTR];           /* KIT instrument RICOCHET bounce count */
    int tchance[UI_TRACKS];              /* FM / CLOUD / TAPE chance, % */
    int trico[UI_TRACKS];                /* FM / CLOUD / TAPE RICOCHET bounce count */
    /* TIME page 2 (plan 03-07): the RICOCHET ball's grav, bounce (%) and decay (%), keyed the same way; the count is
     * irico / trico, shared with page 1 */
    int igrav[NPIQ_KIT_INSTR], ibounce[NPIQ_KIT_INSTR], idecay[NPIQ_KIT_INSTR];
    int tgrav[UI_TRACKS], tbounce[UI_TRACKS], tdecay[UI_TRACKS];
    /* PITCH (plan 04-07): the FM's (0) and the CLOUD's (1) PITCH block as the knobs left it, whole (not a delta: the
     * first turn copies the patch's values and sets own = 1, SEL + LFO sets own = 0); pset: waiting for the handover */
    npiq_track_pitch pblk[NPIQ_PITCHED];
    uint8_t pset[NPIQ_PITCHED];
    /* SOUND (plan 04-08): the FM's and the CLOUD's sound block as the knobs left it, whole (the first turn copies the
     * factory patch in force and sets own = 1; SEL + EDIT and SEL + ALGORITHM set own = 0); sset: waiting */
    npiq_fm_sound fsnd;
    npiq_cloud_sound csnd;
    uint8_t sset[NPIQ_PITCHED];
    /* SIGNAL (plan 05-05): the blocks as the knobs left them, whole (each clamped by core/'s setter at the handover):
     * each TRACK's SIGNAL block (gset: a bit per TRACK waiting), the master block (WEAR), the FX block, the PUMP
     * block */
    npiq_track_signal gsig[UI_TRACKS];
    npiq_master_signal mst;
    npiq_fx_signal fx;
    npiq_pump_signal pump;
    uint8_t gset, mset, fxset, pumpset;
    /* the TAPE (plan 06-01): its settings as the knobs left them, whole (clamped by core/'s setter at the handover) */
    npiq_tape_cfg tcfg;
    uint8_t tset;
    int any;
} want;

/* STEPS mode (steps.c): the keyboard's edits wait in its queue until the handover takes them; meanwhile the LEDs and the
 * LANES show the pattern with them applied (shown) */
static steps_state st;
static npiq_pattern shown_pat;           /* view() + the queued edits, rebuilt when either changes (docs/APP.md: RAM) */
static uint8_t shown_ok;
static uint32_t full_seen, full_until;   /* a refused 17th lock: "full" in KNOB 1's column for EDIT_HOLD_MS */

/* KEYS mode (keys.c, plan 03-05): the notes go to core/'s live-note queue; armed, their stamps come back as edits */
static keys_state ks;
/* the FM patch names in ui/strings.h follow enum npiq_fm_factory */
typedef char fm_patch_names_fit[(UI_S_FMP_KEYS - UI_S_FMP_OFF + 1 == NPIQ_FM_FACTORY) ? 1 : -1];
/* the CLOUD patch names follow enum npiq_cloud_factory (plan 04-06) */
typedef char cloud_patch_names_fit[(UI_S_CLP_BREATH - UI_S_CLP_OFF + 1 == NPIQ_CLOUD_FACTORY) ? 1 : -1];
static uint32_t notes_full;              /* pushes refused: core/'s queue was full (a note-on is dropped; a key-up waits) */
/* RT-03 (07-02), fixed in 07-07: the KEYS key-ups core/'s full queue refused, FM and CLOUD, one bit per note. Each is
 * pushed again every frame until taken (core/ releases a live note by its note, so a fresh id is fine) */
static uint32_t up_wait[2][4];

/* a KEYS note into the live queue: a refused key-up waits in up_wait, a taken note-on clears its note's wait (the
 * retrigger's, as for MIDI in); 0 if taken */
static int keys_push(const npiq_note *n)
{
    uint32_t k = (uint32_t)n->track - 1u, w = n->note >> 5, bit = 1u << (n->note & 31u);
    int rc = LIVE_PUSH(n);
    if (rc != 0)
        notes_full++;
    if (k >= 2u)                         /* the KIT and the TAPE: no key-up kept (audit S1) */
        return rc;
    if (n->vel == 0u && rc != 0)
        up_wait[k][w] |= bit;
    else if (rc == 0)
        up_wait[k][w] &= ~bit;
    return rc;
}

/* once a frame, before the keys: the waiting key-ups again, in note order, until the queue refuses one */
static void keys_up_retry(void)
{
    uint32_t k, i;
    for (k = 0; k < 2u; k++)
        for (i = 0; i < 128u; i++)
            if (up_wait[k][i >> 5] >> (i & 31u) & 1u) {
                npiq_note n;
                n.track = (uint8_t)(k + 1u);
                n.inst = 0;
                n.note = (uint8_t)i;
                n.vel = 0;
                n.id = keys_id(&ks);     /* a panel id (bit 31 clear): MIDI OUT sends its note off */
                if (keys_push(&n) != 0)
                    return;
            }
}
static npiq_note_stamp rec_last;         /* the last stamp recorded (host checks: rec_*) */

/* the FX's delay lines (plan 05-03): attached once at init; within their RAM lines (core/budget.h) */
static int16_t fx_echo_line[NPIQ_ECHO_LEN];
static int16_t fx_rev_line[NPIQ_REV_LEN];
typedef char fx_echo_line_fits[sizeof fx_echo_line <= NPIQ_RAM_ECHO ? 1 : -1];
typedef char fx_rev_line_fits[sizeof fx_rev_line <= NPIQ_RAM_REVERB ? 1 : -1];
/* the TAPE (plan 06-01, docs/TAPE.md): its line and its state, attached once at init; within its RAM line */
static int16_t tape_line[NPIQ_TAPE_LEN];
static npiq_tape tape;
typedef char tape_line_fits[sizeof tape_line <= NPIQ_RAM_TAPE ? 1 : -1];
static uint32_t tape_erases;             /* SEL + EDIT on SOUND with focus TAPE (host checks) */

/* the SCENES (plan 07-01, docs/SEQ.md "SCENES"): A and B and the morph 0..100. They are the source of truth for DRAG
 * and JITTER (each TRACK's and each KIT instrument's), the PITCH DEVIATION's cents (FM, CLOUD), WEAR and the mutes: a
 * control writes the nearest SCENE (morph < 50: A), and the handover applies the morph to the pattern
 * (npiq_scene_apply), then holds each DRAG within half a step of its TRACK's div. Boot: A = B = the pattern, morph 0 */
static npiq_scene scn[2];
static uint8_t morph;
static uint8_t scn_dirty;                /* a SCENE or the morph changed: the handover applies them */
/* the SIGNAL screen's scope (plan 05-05): attached once at init, on while SIGNAL page 1 is shown */
static npiq_scope scope;
#define FX_HOLD_MS KEYS_REC_TAP_MS       /* FX held this long (or with a key) is its LAYER, as REC */
#define NAV_TAP_MS 600u                  /* HOME or FX let go sooner, nothing used: their screen (plan 07-08, M0-UI-02: a
                                          * press of 300-600 ms on the panel went nowhere); held longer: a peek at the
                                          * legend or the help, the screen kept (07-05) */
static const uint8_t fx_white[STEPS_PAGE] = STEPS_WHITE_KEYS;
#define FX_HIT_KEY (1u << fx_white[0])   /* FX's LAYER: white key 1 fires a PUMP hit (AC-12) */
/* ARP's LAYER (plan 06-03): white keys 1-8 are the TAPE's glitch: 1 freeze, 2-6 repeat 1/4 .. 1/64, 7 reverse, 8 half */
#define ARP_KEYS 8u
#define ARP_MODES 6u                     /* keys 1-6: freeze and the repeats; the last pressed still held wins */
#define ARP_REV 6u
#define ARP_HALF 7u
#define ARP_NONE 0xFFu                   /* no mode key held */
#define APP_GLITCH_PRESSURE 127u         /* the intensity; at M0 the key's pressure (touch_pressure) replaces it */
#define SIG_RES_MS 125u                  /* the residual redraws at most 8 times a second */
#define WEAR_TICK_MS 250u                /* the wear visual's animation step (plan 05-06), at WEAR >= UI_WEAR_HOT */
#define STROBE_HOLD_MS 1000u             /* the guard holds an animated band at most this long */
#define TAPE_FIG_MS 100u                 /* the TAPE's reels and wave (SOUND) redraw at most 10 times a second (06-04) */
#define TAPE_LANE_MS 125u                /* LANE 4's wave and head marker at most 8 times a second */

static struct {
    ui_stage m;                          /* the STAGE's view model */
    uint8_t dirty;                       /* bands to redraw, bit per band */
    uint8_t seen_ph[UI_TRACKS];          /* the playheads the LANES show */
    uint8_t seen_play;
    uint32_t edit_at;                    /* when a knob was last turned */
    uint32_t btn;
    char say[24];
    uint32_t say_until;
    int bands_max;                       /* the most bands drawn in one frame (host checks: expect bands_max) */
    uint32_t led_bright, led_mid, led_dim;   /* the key lights last set (host checks) */
    int frames;
    uint32_t publishes;                  /* host checks */
    uint32_t deferred;                   /* handovers that found STEPS' edits waiting and the publish PENDING */
    uint32_t want_waits;                 /* handovers that found knob deltas waiting and the publish PENDING (03-06) */
    uint8_t stpage;                      /* the STAGE's page: 1 the knobs, 2 the morph (plan 07-01) */
    uint32_t scn_applies;                /* handovers that applied the SCENES (host checks) */
    uint8_t tpage;                       /* TIME's page: 1 the LANES, 2 the RICOCHET figure (plan 03-07) */
    int8_t mark;                         /* page 2: the focus voice's last bounce, read once a frame; -1 none */
    uint32_t mark_moves;                 /* the marker's redraws (host checks: expect marksince) */
    uint8_t ppage;                       /* PITCH's page: 1 the pitch classes, 2 the DRIFT figure (plan 04-07) */
    uint32_t pw_seen[NPIQ_PW_VOICES];    /* PITCH: the focus TRACK's pitch words last drawn */
    int32_t pd_seen[NPIQ_PW_VOICES];
    uint8_t spage;                       /* SOUND's page: 1 the algorithm / filter, 2 the envelopes (plan 04-08) */
    uint8_t sop;                         /* SOUND: the FM's focus operator 0..3 */
    uint8_t ssel;                        /* SOUND: SEL as the knob row last showed it */
    uint32_t lit;                        /* the buttons last lit (host checks: lit_env, lit_lfo) */
    uint32_t mts_taken;                  /* MTS frames written into the app's bank (plan 04-09) */
    uint32_t mts_refused[NPIQ_MTS_REFUSALS];   /* MTS frames refused, by reason (enum npiq_mts_refusal) */
    uint32_t mts_clamped, mts_mismatch;  /* values clamped to +-200 cents; bulk octaves off C4's by more than 1 cent */
    uint32_t bank_publishes;             /* the app's bank handed to the render */
    uint32_t bank_waits;                 /* frames whose bank waited on a PENDING publish (coalesced, nothing lost) */
    /* SIGNAL (plan 05-05) */
    uint8_t gpage;                       /* SIGNAL's page: 1 the residual, 2 the PUMP figure */
    uint8_t gsel;                        /* SIGNAL: SEL as the knob row last showed it */
    uint8_t gtick;                       /* SIGNAL: the live bands' turn (residual, then curve) */
    uint8_t fx_down, fx_used;            /* FX held; its LAYER used (a key, a button, or a turn): no screen at release */
    uint32_t fx_b0;                      /* the buttons down when FX went down */
    uint32_t fx_t0, fx_keys;             /* when FX went down; the keys as FX's LAYER last saw them */
    uint32_t res_at;                     /* when the residual was last taken */
    uint32_t lens_since;                 /* when the LENS last changed */
    uint32_t scope_torn, scope_kept;     /* scope copies dropped (the render wrote over the window) and kept */
    uint32_t hits_asked;                 /* PUMP hits asked for from FX's LAYER */
    /* ARP's LAYER (plan 06-03); one LAYER at a time: a button pressed while another holds its LAYER is ignored until
     * it is released (its tap does nothing either) */
    uint8_t arp_down, arp_ign, fx_ign, rec_ign;
    uint8_t arp_win;                     /* the mode key that wins (0..5), ARP_NONE */
    uint8_t gcount;                      /* the press count, 4 bits */
    uint32_t arp_keys, arp_on;           /* the keys last seen; the 8 keys pressed in the LAYER, still held */
    uint32_t arp_seq[ARP_MODES], arp_clock;   /* the mode keys' press order */
    uint32_t gword;                      /* the glitch word last pushed */
    uint32_t glitch_win;                 /* its repeat window (host checks), half-rate samples; 0 none */
    int res_moves;                       /* residual redraws (host checks) */
    /* the wear visual and the strobe guard (plan 05-06, docs/APP.md) */
    uint8_t anim;                        /* dirty bands whose redraw comes only from animation (the guard may hold) */
    uint8_t clean;                       /* CLEAN SCREEN: never worn (host: "clean 1"; the SETUP item is phase 7's) */
    uint8_t wear_tick;                   /* the animation's counter */
    uint32_t wear_at;                    /* when it last stepped */
    uint32_t held_since[UI_BANDS];       /* when the guard first held each band (0: not held) */
    strobe sb;                           /* the meter (AC-19) */
    uint32_t strobe_held, strobe_forced; /* animated redraws held (once per hold); drawn at STROBE_HOLD_MS anyway */
    uint32_t wear_skipped;               /* bands left unworn: more text boxes than UI_WEAR_RECTS */
    /* the TAPE on the screens (plan 06-04) */
    live_tscan tscan;                    /* the peak scan's state */
    uint8_t tape_pend;                   /* the TAPE's picture changed and waits for its redraw turn */
    uint32_t tape_at;                    /* when its bands were last marked */
    uint32_t tape_moves;                 /* its redraws (host checks) */
    /* the legends and the help (plan 07-05, docs/APP.md "Legends and help") */
    uint8_t lay_btn;                     /* 1 + the button whose LAYER holds (B_ARP, B_SAVE, B_FX, B_REC, B_SEL); 0 none */
    uint8_t lay_state;                   /* enum layer_state while it holds */
    uint8_t lay_used;                    /* a key pressed while it holds: REC's and SEL's lights follow its table */
    uint8_t lay_turned;                  /* a knob or an encoder turned while it holds: no legend until let go (the
                                          * knob edits what bands 1-4 show: SEL's rows on SOUND, PITCH, SIGNAL) */
    uint8_t home;                        /* HOME_UP, HOME_HELD (a tap or the help), HOME_IGN (pressed under a LAYER) */
    uint8_t home_turned;                 /* a knob or encoder turned while HOME held: no STAGE at the release (07-08) */
    uint32_t lay_t0, home_t0;            /* when each went down */
    uint32_t home_b0, home_k0;           /* the buttons and keys already down when HOME went down */
    uint32_t mask_b, mask_k;             /* pressed while HOME is held: ignored until let go */
    uint32_t keys;                       /* the keys input() last saw (the masked ones out) */
    uint32_t dim_ns;                     /* the breath's pulse last set (plat_dim_ns only when it changes: audit S1) */
    /* SETUP (plan 07-06) */
    uint8_t su_row, su_top;              /* the cursor's row (0..SU_ROWS - 1); the row band 1 shows */
    uint8_t su_from;                     /* the screen SETUP was opened from; bit 4: it was on its page 2 */
    uint8_t su_flags;                    /* SU_CHANGED, SU_FAILED */
    /* the opening (plan 07-06) */
    uint8_t open_state, open_band;       /* OPEN_TODO (0: as a boot finds it), OPEN_RUN, OPEN_DONE; the pass's next band */
    uint16_t open_t;                     /* the time the current screen pass draws, ms (< ui_opening_len: audit M4) */
    uint32_t open_t0;                    /* the first frame's time */
} ui;
enum { OPEN_TODO, OPEN_RUN, OPEN_DONE };
static void setup_bits_apply(void);
static void opening_input(void);
#ifdef PLAT_HOST
static uint32_t su_ro, tempo_refused, clk_int_drops, open_skips, msent_snap, ccout_snap;   /* host checks (expects) */
static uint32_t save_idle, canvas_raced;   /* plan 07-08: SAVE let go between the limits; a blit without lcd_sync */
static uint8_t canvas_ok;                /* canvas_take since the last blit (host check of M0-UI-05) */
static uint8_t open_host;                /* "opening 1": the simulator runs the opening (kept by reboot; docs/APP.md) */
#define HOST_COUNT(x) ((x)++)
#else
#define HOST_COUNT(x) ((void)0)
#endif
#define LAY_NONE 0u
#define HOLD_MS KEYS_REC_TAP_MS          /* a LAYER button or HOME held this long shows its legend or the help */
enum { HOME_UP, HOME_HELD, HOME_IGN };
#ifdef PLAT_HOST
static int led_ev, led_log;              /* ledlog 1: a line a frame (tests/check_leds.py, plan 07-05 AC-5) */
#endif

/* the user TUNING tables (plan 04-09): the app's bank is the source of truth. MTS writes it in the main loop
 * (app_sysex); the handover publishes it whole when it changed and no publish is pending, so a burst of frames
 * becomes one publish and none is lost. The render keeps its own copy (core/'s npiq_tuning_publish) */
static struct {                          /* plan 07-02: as OBJ_TUNING keeps it (the record is the bank, no second copy) */
    uint32_t magic;
    uint16_t version, bytes;
    npiq_tuning_bank bank;
} tobj;
#define tbank tobj.bank
static int tbank_dirty;

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* the SCENE the controls edit: the nearest (plan 07-01, audit M3) */
static npiq_scene *scn_near(void)
{
    return &scn[npiq_scene_near_b(morph) ? 1 : 0];
}

/* a SCENE value at the morph, as npiq_scene_apply rounds it (half away from zero): what the screen shows before the
 * handover */
static int scn_mix(int a, int b)
{
    int d = (b - a) * (int)morph;
    return a + (d >= 0 ? (d + 50) / 100 : -((-d + 50) / 100));
}

/* the mutes in force: the nearest SCENE's (they switch at 50 %) */
static uint32_t scn_mutes(void)
{
    return scn_near()->mutes & ((1u << UI_TRACKS) - 1u);
}

static void scn_changed(void)
{
    scn_dirty = 1;
    want.any = 1;
}

/* the newest pattern the UI wrote (core/'s npiq_edit_view: its own buffer, or the one it published) */
static const npiq_pattern *view(void)
{
    return npiq_edit_view(&eng);
}

/* what the LEDs and the LANES show: the newest pattern, with STEPS' queued edits applied */
static const npiq_pattern *shown(void)
{
    if (!st.count)
        return view();
    if (!shown_ok) {
        steps_preview(&st, view(), &shown_pat, bpm100);
        shown_ok = 1;
    }
    return &shown_pat;
}

static void lanes_all(void)
{
    ui.dirty |= 0x1Eu;
}

/* STEPS changed something the focus LANE or the lights show (on TIME every band is the focus TRACK) */
static void steps_changed(void)
{
    shown_ok = 0;
    if (ui.m.screen == UI_SCREEN_TIME)
        lanes_all();
    else
        ui.dirty |= (uint8_t)(1u << (ui.m.focus + 1u));
}

static void lane_build(int t)
{
    const npiq_pattern *p = shown();
    if (ui.m.screen == UI_SCREEN_PITCH || ui.m.screen == UI_SCREEN_SOUND ||
        ui.m.screen == UI_SCREEN_SIGNAL)  /* built whole once a frame */
        return;
    if (ui.m.screen == UI_SCREEN_TIME) {   /* TIME: the four bands are the focus TRACK opened (live_time) */
        uint32_t f = ui.m.focus, sp = st.mode == STEPS_MODE_STEPS ? st.page : LIVE_NO_PAGE;
        if (ui.tpage == 2u)              /* page 2: the focus voice's ball, its LANE, its velocity (live_rico) */
            live_rico(p, f, st.inst, ui.seen_ph[f], sp, bpm100, ui_lens_tenths(&ui.m), ui.mark, &ui.m);
        else
            live_time(p, f, st.inst, ui.seen_ph[f], sp, bpm100, ui_lens_tenths(&ui.m), &ui.m);
    } else {
        ui_lane *l = &ui.m.lane[t];
        uint32_t k;
        if (st.mode == STEPS_MODE_STEPS && t == ui.m.focus)   /* the page being edited */
            live_lane_page(p, (uint32_t)t, ui.seen_ph[t], st.page, bpm100, ui_lens_tenths(&ui.m), l);
        else
            live_lane(p, (uint32_t)t, ui.seen_ph[t], bpm100, ui_lens_tenths(&ui.m), l);
        if (scn_mutes() >> t & 1u)       /* a muted TRACK: its points the dotted ring (plan 07-01, audit S2) */
            for (k = 0; k < l->n && k < UI_NOTES_MAX; k++)
                l->note[k].state = UI_DOT_MUTE;
    }
}

static void show_edit(int knob, int value, int unit)
{
    ui.m.edit = (int8_t)knob;
    ui.m.edit_value = (int16_t)value;
    ui.m.edit_unit = (uint8_t)unit;
    ui.edit_at = plat_ms();
    ui.dirty |= 1u;
}

/* DRAG is held within half a step by the sequencer: the knob stops there (tenths of ms) */
static int drag_reach10(const npiq_pattern *p, int t, int div)
{
    (void)p;
    (void)t;
    return (int)live_ms10((int32_t)npiq_seq_half_step((uint32_t)div, bpm100));
}

/* the knob values of TRACK t once the pending deltas are in */
static int cur_div(int t)    { return clampi(view()->trk[t].div + want.div[t], 0, NPIQ_DIVS - 1); }
/* DRAG and JITTER as the knobs show them: the nearest SCENE's own (plan 07-01, audit M3), DRAG held within half a
 * step at the TRACK's div */
static int cur_drag10(int t)
{
    int r = drag_reach10(view(), t, cur_div(t));
    return clampi(scn_near()->drag10[t], -r, r);
}
static int cur_jitter(int t) { return clampi(scn_near()->jitter[t], 0, JITTER_MAX); }
static int cur_length(int t) { return clampi(view()->trk[t].length + want.length[t], 1, LENGTH_MAX); }

/* TIME's values once the pending deltas are in (plan 03-06). A KIT instrument's DRAG is held so the KIT TRACK's DRAG +
 * its own stays within half a step (the sequencer's reach, as STEPS' lock reach) */
static int chance_of(uint32_t drop) { return drop >= 100u ? 0 : 100 - (int)drop; }
static int rico_count(int c) { return clampi(c, 1, (int)NPIQ_RICO_COUNT_MAX); }
static void idrag_range(const npiq_pattern *p, int track_drag10, int *lo, int *hi)
{
    int r = drag_reach10(p, NPIQ_TRACK_KIT, clampi(p->trk[NPIQ_TRACK_KIT].div, 0, NPIQ_DIVS - 1));
    *lo = -r - track_drag10;
    *hi = r - track_drag10;
}
static int cur_idrag10(int i)
{
    int lo, hi;
    idrag_range(view(), cur_drag10(NPIQ_TRACK_KIT), &lo, &hi);
    return clampi(scn_near()->kit_drag10[i], lo, hi);
}
static int cur_ijitter(int i) { return clampi(scn_near()->kit_jitter[i], 0, JITTER_MAX); }
static int cur_ichance(int i) { return clampi(chance_of(view()->kit_drop[i]) + want.ichance[i], 0, 100); }
static int cur_irico(int i) { return rico_count(view()->kit_rico[i].count + want.irico[i]); }
static int cur_tchance(int t) { return clampi(chance_of(view()->trk[t].drop) + want.tchance[t], 0, 100); }
static int cur_trico(int t) { return rico_count(view()->trk[t].rico.count + want.trico[t]); }

/* TIME page 2 (plan 03-07): the focus voice's ball once the pending deltas are in, in npiq_pattern_rico_set's ranges */
static int rico_grav(int v) { return clampi(v, (int)NPIQ_RICO_GRAV_MIN, (int)NPIQ_RICO_GRAV_MAX); }
static int rico_bounce(int v) { return clampi(v, (int)NPIQ_RICO_BOUNCE_MIN, (int)NPIQ_RICO_BOUNCE_MAX); }
static int rico_decay(int v) { return clampi(v, 0, (int)NPIQ_RICO_DECAY_MAX); }
static int cur_igrav(int i) { return rico_grav(view()->kit_rico[i].grav + want.igrav[i]); }
static int cur_ibounce(int i) { return rico_bounce(view()->kit_rico[i].bounce + want.ibounce[i]); }
static int cur_idecay(int i) { return rico_decay(view()->kit_rico[i].decay + want.idecay[i]); }
static int cur_tgrav(int t) { return rico_grav(view()->trk[t].rico.grav + want.tgrav[t]); }
static int cur_tbounce(int t) { return rico_bounce(view()->trk[t].rico.bounce + want.tbounce[t]); }
static int cur_tdecay(int t) { return rico_decay(view()->trk[t].rico.decay + want.tdecay[t]); }

/* apply one voice's pending ball deltas to r (the handover) */
static void rico_take(npiq_rico *r, int *grav, int *bounce, int *decay)
{
    if (*grav)
        r->grav = (uint8_t)rico_grav(r->grav + *grav);
    if (*bounce)
        r->bounce = (uint8_t)rico_bounce(r->bounce + *bounce);
    if (*decay)
        r->decay = (uint8_t)rico_decay(r->decay + *decay);
    *grav = *bounce = *decay = 0;
}

/* PITCH (plan 04-07): the pitched TRACK's slot (FM 0, CLOUD 1), or -1 */
static int pslot(int t)
{
    return t == (int)NPIQ_TRACK_FM ? 0 : t == (int)NPIQ_TRACK_CLOUD ? 1 : -1;
}

/* SOUND (plan 04-08): the sound blocks as the knobs show them: what waits for the handover, else the pattern's */
static const npiq_fm_sound *cur_fm_sound(void)
{
    return want.sset[0] ? &want.fsnd : &view()->fm_sound;
}
static const npiq_cloud_sound *cur_cloud_sound(void)
{
    return want.sset[1] ? &want.csnd : &view()->cloud_sound;
}
/* the TAPE's settings (plan 06-01) as the knobs show them */
static const npiq_tape_cfg *cur_tape(void)
{
    return want.tset ? &want.tcfg : &view()->trk[NPIQ_TRACK_TAPE].slot.tape;
}

/* the patch in force as the UI shows it: the block's own patch (own 1), else the factory patch requested */
static const npiq_fm_patch *fm_in_force(void)
{
    const npiq_fm_sound *b = cur_fm_sound();
    return b->own ? &b->patch : &npiq_fm_factory[eng.fm_patch_req < NPIQ_FM_FACTORY ? eng.fm_patch_req : 0u];
}
static const npiq_cloud_patch *cloud_in_force(void)
{
    const npiq_cloud_sound *b = cur_cloud_sound();
    return b->own ? &b->patch : &npiq_cloud_factory[eng.cloud_patch_req < NPIQ_CLOUD_FACTORY ? eng.cloud_patch_req : 0u];
}

/* the PITCH settings of pitched TRACK t as the knobs show them: what waits for the handover, else the pattern's block
 * when it owns the pitch, else the values of the patch in force (own = 0) */
static void cur_pitch(int t, npiq_track_pitch *out)
{
    int s = pslot(t);
    if (want.pset[s]) {
        *out = want.pblk[s];
        return;
    }
    *out = view()->trk[t].slot.pitch;
    if (!out->own)
        live_pitch_patch((uint32_t)t, fm_in_force(), cloud_in_force(), out);
}

static int step_of(int v, int lo_step, int mid, int mid_step, int hi, int hi_step)
{
    return v < mid ? lo_step : v < hi ? mid_step : hi_step;
}

/* one knob turned e detents on PITCH for pitched TRACK t (sel: SEL held). Page 1: TUNING table (SEL: its reference),
 * DRIFT depth (1 ct), glide (5 / 20 / 100 ms), unison (the CLOUD's spread, 1 ct; nothing on FM); page 2: DRIFT rate
 * (0.05 / 0.1 / 0.5 Hz), vibrato depth (1 ct), vibrato rate (0.1 / 0.5 Hz), vibrato delay (10 / 50 ms). The first turn
 * copies the patch's values (own = 1); the block waits for the handover like the STAGE's deltas (knob()) */
static void pitch_knob(int k, int t, int sel, int e)
{
    npiq_track_pitch b;
    int s = pslot(t), v = 0, unit = UI_KNOB_BLANK;
    if (s < 0 || (k == 3 && ui.ppage == 1u && t != (int)NPIQ_TRACK_CLOUD))
        return;
    cur_pitch(t, &b);
    b.own = 1;
    if (ui.ppage == 2u) {
        if (k == 0) {
            int st_ = step_of(b.drift_rate, 5, 100, 10, 500, 50);
            v = b.drift_rate = (uint16_t)clampi(b.drift_rate + st_ * e, (int)NPIQ_PMOD_DRIFT_RATE_MIN,
                                                (int)NPIQ_PMOD_DRIFT_RATE_MAX);
        } else if (k == 1) {
            v = b.vib_depth = (uint8_t)clampi(b.vib_depth + e, 0, (int)NPIQ_PMOD_VIB_DEPTH_MAX);
            unit = UI_S_CT;
        } else if (k == 2) {
            int st_ = step_of(b.vib_rate, 10, 300, 10, 300, 50);
            v = b.vib_rate = (uint16_t)clampi(b.vib_rate + st_ * e, (int)NPIQ_PMOD_VIB_RATE_MIN,
                                              (int)NPIQ_PMOD_VIB_RATE_MAX);
        } else {
            int st_ = step_of(b.vib_delay_ms, 10, 500, 50, 500, 50);
            v = b.vib_delay_ms = (uint16_t)clampi(b.vib_delay_ms + st_ * e, 0, (int)NPIQ_PMOD_VIB_DELAY_MAX);
            unit = UI_S_MS;
        }
    } else if (k == 0 && sel) {
        v = b.ref = (uint8_t)(((int)b.ref + e % 12 + 12) % 12);
        unit = UI_S_REF;
    } else if (k == 0) {
        v = b.table = (uint8_t)(((int)b.table + e % (int)NPIQ_TUNINGS + (int)NPIQ_TUNINGS) % (int)NPIQ_TUNINGS);
    } else if (k == 1) {
        v = b.drift_depth = (uint8_t)clampi(b.drift_depth + e, 0, (int)NPIQ_PMOD_DRIFT_DEPTH_MAX);
        unit = UI_S_CT;
    } else if (k == 2) {
        int st_ = step_of(b.glide_ms, 5, 100, 20, 1000, 100);
        v = b.glide_ms = (uint16_t)clampi(b.glide_ms + st_ * e, 0, (int)NPIQ_PMOD_GLIDE_MAX);
        unit = UI_S_MS;
    } else {
        v = b.spread = (uint8_t)clampi(b.spread + e, 0, (int)NPIQ_PITCH_SPREAD_MAX);
        unit = UI_S_CT;
    }
    want.pblk[s] = b;
    want.pset[s] = 1;
    want.any = 1;
    show_edit(k, v, unit);               /* on PITCH: the column turned is drawn in the TRACK colour */
    ui.dirty |= 0x1Fu;                   /* the values and the bands follow at once (the shown block) */
}

/* SEL + LFO on PITCH: the focus TRACK back to its patch's pitch (own = 0) */
static void pitch_to_patch(int t)
{
    int s = pslot(t);
    if (s < 0)
        return;
    cur_pitch(t, &want.pblk[s]);
    want.pblk[s].own = 0;
    want.pset[s] = 1;
    want.any = 1;
    ui.m.edit = -1;
    ui.dirty |= 0x1Fu;
}

/* SOUND (plan 04-08): a ms value's step (the PITCH glide's: 5 ms under 100, 20 under 1 000, then 100) */
static int ms_turn(int v, int e, int max)
{
    return clampi(v + step_of(v, 5, 100, 20, 1000, 100) * e, 0, max);
}

static void sound_wait_fm(const npiq_fm_sound *b)
{
    want.fsnd = *b;
    want.sset[0] = 1;
    want.any = 1;
}
static void sound_wait_cloud(const npiq_cloud_sound *b)
{
    want.csnd = *b;
    want.sset[1] = 1;
    want.any = 1;
}

/* one knob turned e detents on SOUND for TRACK t (sel: SEL held). FM page 1: algorithm, feedback, the focus operator
 * (the view's: no edit), its level; SEL: coarse, fine, detune, velocity. FM page 2: the focus operator's attack,
 * decay, sustain, release; SEL: play mode, voice level, band cap. CLOUD page 1: cutoff (a note a detent), resonance,
 * filter envelope (semitones), oscillators; SEL: wave, width, tune (cents), key follow. CLOUD page 2: the amplitude
 * envelope; SEL: the filter envelope. ms with the glide's steps, the rest one unit a detent. The first edit copies the
 * factory patch in force (own = 1); the block waits for the handover like the STAGE's deltas */
static void sound_knob(int k, int t, int sel, int e)
{
    int v = 0;
    if (t == (int)NPIQ_TRACK_FM) {
        npiq_fm_sound b;
        npiq_fm_op_set *o;
        if (ui.spage != 2u && !sel && k == 2) {   /* the focus operator: what the screen shows, not the patch */
            ui.sop = (uint8_t)clampi(ui.sop + e, 0, (int)NPIQ_FM_OPS - 1);
            show_edit(2, ui.sop + 1, UI_KNOB_BLANK);
            ui.dirty |= 0x1Fu;
            return;
        }
        if (ui.spage == 2u && sel && k == 3)
            return;
        b = *cur_fm_sound();
        if (!b.own) {
            b.patch = *fm_in_force();
            b.factory = (uint8_t)eng.fm_patch_req;
            b.own = 1;
        }
        o = &b.patch.op[ui.sop & 3u];
        if (ui.spage == 2u && sel) {
            if (k == 0)
                v = b.patch.mode = (uint8_t)(e > 0 ? NPIQ_FM_MONO : NPIQ_FM_POLY);
            else if (k == 1)
                v = b.patch.level = (uint8_t)clampi(b.patch.level + e, 0, (int)NPIQ_FM_LEVEL_MAX);
            else
                v = b.patch.bandlimit = (uint8_t)(e > 0);
        } else if (ui.spage == 2u) {
            if (k == 0)
                v = o->attack = (uint16_t)ms_turn(o->attack, e, (int)NPIQ_FM_TIME_MAX);
            else if (k == 1)
                v = o->decay = (uint16_t)ms_turn(o->decay, e, (int)NPIQ_FM_TIME_MAX);
            else if (k == 2)
                v = o->sustain = (uint8_t)clampi(o->sustain + e, 0, (int)NPIQ_FM_LEVEL_MAX);
            else
                v = o->release = (uint16_t)ms_turn(o->release, e, (int)NPIQ_FM_TIME_MAX);
        } else if (sel) {
            if (k == 0)
                v = o->coarse = (uint8_t)clampi(o->coarse + e, 0, (int)NPIQ_FM_COARSE_MAX);
            else if (k == 1)
                v = o->fine = (uint8_t)clampi(o->fine + e, 0, (int)NPIQ_FM_FINE_MAX);
            else if (k == 2)
                v = o->detune = (int8_t)clampi(o->detune + e, -NPIQ_FM_DETUNE_MAX, NPIQ_FM_DETUNE_MAX);
            else
                v = o->vel_sens = (uint8_t)clampi(o->vel_sens + e, 0, (int)NPIQ_FM_VEL_MAX);
        } else {
            if (k == 0)
                v = (b.patch.alg = (uint8_t)clampi(b.patch.alg + e, 0, (int)NPIQ_FM_ALGS - 1)) + 1;
            else if (k == 1)
                v = b.patch.fb = (uint8_t)clampi(b.patch.fb + e, 0, (int)NPIQ_FM_FB_MAX);
            else
                v = o->level = (uint8_t)clampi(o->level + e, 0, (int)NPIQ_FM_LEVEL_MAX);
        }
        sound_wait_fm(&b);
    } else if (t == (int)NPIQ_TRACK_CLOUD) {
        npiq_cloud_sound b = *cur_cloud_sound();
        if (!b.own) {
            b.patch = *cloud_in_force();
            b.factory = (uint8_t)eng.cloud_patch_req;
            b.own = 1;
        }
        if (ui.spage == 2u) {
            npiq_cloud_env_set *en = sel ? &b.patch.flt : &b.patch.amp;
            if (k == 0)
                v = en->attack = (uint16_t)ms_turn(en->attack, e, (int)NPIQ_CLOUD_TIME_MAX);
            else if (k == 1)
                v = en->decay = (uint16_t)ms_turn(en->decay, e, (int)NPIQ_CLOUD_TIME_MAX);
            else if (k == 2)
                v = en->sustain = (uint8_t)clampi(en->sustain + e, 0, 99);
            else
                v = en->release = (uint16_t)ms_turn(en->release, e, (int)NPIQ_CLOUD_TIME_MAX);
        } else if (sel) {
            if (k == 0)
                v = b.patch.wave = (uint8_t)(e > 0 ? NPIQ_CLOUD_PULSE : NPIQ_CLOUD_SAW);
            else if (k == 1)
                v = b.patch.width = (uint8_t)clampi(b.patch.width + e, (int)NPIQ_CLOUD_WIDTH_MIN,
                                                    (int)NPIQ_CLOUD_WIDTH_MAX);
            else if (k == 2)
                v = b.patch.tune = (int16_t)clampi(b.patch.tune + e, -NPIQ_CLOUD_TUNE_MAX, NPIQ_CLOUD_TUNE_MAX);
            else
                v = b.patch.key = (uint8_t)clampi(b.patch.key + e, 0, (int)NPIQ_CLOUD_KEY_MAX);
        } else {
            if (k == 0)
                v = b.patch.cutoff = (uint8_t)clampi(b.patch.cutoff + e, 0, 127);
            else if (k == 1)
                v = b.patch.reso = (uint8_t)clampi(b.patch.reso + e, 0, (int)NPIQ_CLOUD_RESO_MAX);
            else if (k == 2)
                v = b.patch.fenv = (int8_t)clampi(b.patch.fenv + e, -NPIQ_CLOUD_FENV_MAX, NPIQ_CLOUD_FENV_MAX);
            else
                v = b.patch.osc = (uint8_t)clampi(b.patch.osc + e, 1, (int)NPIQ_CLOUD_OSC_MAX);
        }
        sound_wait_cloud(&b);
    } else if (t == (int)NPIQ_TRACK_TAPE) {   /* plan 06-01: page 1, no SEL LAYER; page 2 KNOB 1 the source (07-04) */
        npiq_tape_cfg b = *cur_tape();
        if (sel)
            return;
        if (ui.spage == 2u) {
            if (k != 0)
                return;
            usb_src_want = e > 0;        /* usb_frame routes it (the route on before the source, off after) */
            show_edit(0, (int)usb_src_want, UI_KNOB_BLANK);   /* as the direction: the column shows the name */
            ui.dirty |= 0x1Fu;
            return;
        }
        if (k == 0) {
            v = clampi(100 + b.speed + e, (int)NPIQ_TAPE_SPEED_MIN, (int)NPIQ_TAPE_SPEED_MAX);
            b.speed = (int8_t)(v - 100);
        } else if (k == 1) {
            v = b.rev = (uint8_t)(e > 0);
        } else if (k == 2) {
            v = b.dub = (uint8_t)clampi(b.dub + e, 0, 100);
        } else {
            v = clampi(100 - (int)b.input_off + e, 0, 100);
            b.input_off = (uint8_t)(100 - v);
        }
        want.tcfg = b;
        want.tset = 1;
        want.any = 1;
    } else {
        return;
    }
    show_edit(k, v, UI_KNOB_BLANK);      /* on SOUND: the column turned is drawn in the TRACK colour */
    ui.dirty |= 0x1Fu;
}

/* SEL + EDIT on SOUND, and SEL + ALGORITHM: TRACK t back to a factory patch (own = 0, the factory index recorded). The
 * block is published at this frame's handover with the request set in the same frame; until the render takes it the
 * pattern's patch plays on (own 1 wins), so no call plays a mix of the two */
static void sound_to_factory(int t)
{
    if (t == (int)NPIQ_TRACK_FM) {
        npiq_fm_sound b = *cur_fm_sound();
        b.own = 0;
        b.factory = (uint8_t)eng.fm_patch_req;
        sound_wait_fm(&b);
    } else if (t == (int)NPIQ_TRACK_CLOUD) {
        npiq_cloud_sound b = *cur_cloud_sound();
        b.own = 0;
        b.factory = (uint8_t)eng.cloud_patch_req;
        sound_wait_cloud(&b);
    } else {
        return;
    }
    ui.m.edit = -1;
    ui.dirty |= 0x1Fu;
}

/* SIGNAL (plan 05-05): the blocks as the knobs show them (waiting for the handover, else the newest pattern's) */
static const npiq_track_signal *cur_sig(int t)
{
    return want.gset >> t & 1u ? &want.gsig[t] : &view()->signal[t];
}
/* the master block as the screens show it: WEAR is the SCENES' at the morph (plan 07-01) */
static const npiq_master_signal *cur_master(void)
{
    static npiq_master_signal m;
    m = want.mset ? want.mst : view()->master;
    m.wear = (uint8_t)scn_mix(scn[0].wear, scn[1].wear);
    return &m;
}
static const npiq_fx_signal *cur_fx(void) { return want.fxset ? &want.fx : &view()->fx; }
static const npiq_pump_signal *cur_pump(void) { return want.pumpset ? &want.pump : &view()->pump; }

static uint8_t pct_turn(uint8_t v, int e, int max)
{
    return (uint8_t)clampi((int)v + e, 0, max);
}

/* ALGORITHM (the SIGNAL DEVIATION, HANDOFF 5.5.5) and SIGNAL's KNOB 1: the master WEAR macro, 1 % a detent. WEAR is on
 * the master since plan 05-02, so it is one value whatever the focus */
static void wear_turn(int e)
{
    npiq_scene *s = scn_near();          /* the nearest SCENE's (plan 07-01) */
    s->wear = pct_turn(s->wear, e, (int)NPIQ_WEAR_MAX);
    scn_changed();
}

/* one knob turned e detents on SIGNAL for TRACK t (sel: SEL held). Page 1: WEAR, the TRACK's PUMP amount, echo send,
 * reverb send; SEL: echo time (the note values, then ms), feedback, tone, return. Page 2: PUMP depth, attack, hold,
 * release (table steps); SEL: the PUMP key (wraps), reverb decay, damp, return. One unit a detent; clamped here and
 * by core/'s setters at the handover */
static void signal_knob(int k, int t, int sel, int e)
{
    if (ui.gpage == 2u && sel && k > 0) {
        npiq_fx_signal f = *cur_fx();
        uint8_t *v = k == 1 ? &f.rev_decay : (k == 2 ? &f.rev_damp : &f.rev_ret);
        *v = pct_turn(*v, e, (int)NPIQ_FX_PCT_MAX);
        want.fx = f;
        want.fxset = 1;
    } else if (ui.gpage == 2u) {
        npiq_pump_signal b = *cur_pump();
        if (sel) {
            int n = (int)NPIQ_PUMP_KEY_CLOUD + 1;
            b.key = (uint8_t)(((int)b.key + e % n + n) % n);
        } else {
            uint8_t *v = k == 0 ? &b.depth : (k == 1 ? &b.attack : (k == 2 ? &b.hold : &b.release));
            *v = pct_turn(*v, e, 100);
        }
        want.pump = b;
        want.pumpset = 1;
    } else if (sel) {
        npiq_fx_signal f = *cur_fx();
        if (k == 0)
            live_echo_set(&f, (uint32_t)clampi((int)live_echo_pos(&f) + e, 0, (int)LIVE_ECHO_POSITIONS - 1));
        else if (k == 1)
            f.echo_fb = pct_turn(f.echo_fb, e, (int)NPIQ_FX_FB_MAX);
        else if (k == 2)
            f.echo_tone = pct_turn(f.echo_tone, e, (int)NPIQ_FX_PCT_MAX);
        else
            f.echo_ret = pct_turn(f.echo_ret, e, (int)NPIQ_FX_PCT_MAX);
        want.fx = f;
        want.fxset = 1;
    } else if (k == 0) {
        wear_turn(e);
    } else {
        npiq_track_signal b = *cur_sig(t);
        uint8_t *v = k == 1 ? &b.pump : (k == 2 ? &b.echo : &b.reverb);
        *v = pct_turn(*v, e, 100);
        want.gsig[t] = b;
        want.gset |= (uint8_t)(1u << t);
    }
    want.any = 1;
    show_edit(k, 0, UI_KNOB_BLANK);      /* on SIGNAL: the column turned shows its value big */
    ui.dirty |= ui.gpage == 2u ? 0x17u : 0x11u;
}

#ifdef PLAT_HOST
/* host fixture (expect rico_fixture): the focus voice made inverted with rise +120 ct at the next handover. No control
 * edits rise (PITCH, phase 4) or dir (phase 7) yet; the checks and the demo need such a ball. Not on the device */
static int fixture_voice = -1;
#endif

/* ------------------------------------------------------------ projects --- */
/* Plan 07-02 (docs/APP.md "Projects", docs/CONTROLS.md SAVE, docs/PROJECT-FORMAT.md): 8 slots, each an fm1-base A/B
 * file holding a project (the pattern, SCENES A/B, the morph, the tempo). SAVE tapped saves into the current slot;
 * held it is a LAYER: white key k loads slot k, REC + white key k copies the project into k; let go with no key at
 * SAVE_UNDO_MS or later it undoes, and from then on the knob band says so before the release; let go between
 * SAVE_TAP_MS and SAVE_UNDO_MS it does nothing (plan 07-08, M0-UI-04: a slow tap undid the tempo on the panel). Nothing is written while the transport plays: a save waits (PENDING, the SAVE light blinks)
 * and STOP writes it, then the settings (the current slot) and the user TUNINGs. A slot whose file is there but
 * refused (a newer major, a broken file) is locked: never loaded, never saved over */
#define SET_MAGIC 0x4E505131u            /* "NPQ1" */
#define SET_VERSION 1u                   /* 0: the 8-byte record before 07-02 (rsv 0: slot 0) */
typedef struct {
    uint32_t magic;
    uint8_t slot;                        /* the current slot, 0..7 */
    uint8_t version;
    uint8_t rsv[2];
} settings_t;
typedef char settings_size_kept[sizeof(settings_t) == 8u ? 1 : -1];
/* SETUP's settings (plan 07-06), bits of rsv[0]: 0 is the behaviour before 07-06 (a record from before reads so);
 * unknown bits and rsv[1] are read as 0 */
#define SET_CLEAN    0x01u               /* CLEAN SCREEN: the wear visual off */
#define SET_CLK_INT  0x02u               /* clock int: incoming F8 / FA / FB / FC / SPP ignored (counted) */
#define SET_MIDI_OFF 0x04u               /* midi out off: nothing new goes out; MIDI in still plays */
#define SET_BITS     (SET_CLEAN | SET_CLK_INT | SET_MIDI_OFF)
#define SU_CHANGED   1u                  /* ui.su_flags: a setting changed since SETUP opened */
#define SU_FAILED    2u                  /* the last settings write failed: the next leave writes again */
static settings_t set;
#define TUN_MAGIC 0x5451504Eu            /* "NPQT": OBJ_TUNING, the user TUNINGs (8 tables) */
#define TUN_VERSION 1u
#define SAVE_TAP_MS 300u                 /* SAVE let go sooner, no key: save (audit M5) */
#define SAVE_UNDO_MS 1000u               /* SAVE held this long, no key: the release undoes (plan 07-08 D1-a) */
#define GESTURE_MS 1000u                 /* edits closer than this are one gesture (one undo) */
#define SETTLE_MS 500u                   /* RT-01: stopped this long, no KEYS note sounding, before an erase */
#define SLOT_HOLD_MS 2000u               /* RT-01: the current slot is written this long after it last changed */
enum { SV_IDLE, SV_PENDING };
static struct {
    uint8_t slot;                        /* the current slot */
    uint8_t state, pend_slot;            /* SV_PENDING: a save into pend_slot waits for STOP */
    uint8_t locked;                      /* a bit per slot: its file refused (audit M7) */
    uint8_t down, used, ign;             /* SAVE held (its LAYER); a key or REC used it; pressed under another LAYER */
    uint8_t armed;                       /* held SAVE_UNDO_MS with no key: the release undoes (said before it) */
    uint8_t load_req;                    /* 1 + the slot to load at the next handover; 0 none */
    uint8_t undo_req;                    /* undo at the next handover */
    uint8_t set_dirty, tun_unsaved;      /* the current slot / the TUNINGs changed since written */
    uint8_t own_gesture, next_new;       /* the next handover's change is a gesture of its own; the one after it too */
    uint8_t tun_due;                     /* a save done: OBJ_TUNING goes at a later frame (one erase a frame, RT-01) */
    uint8_t after_load;                  /* a load or undo published: its tempo and factory patches follow (RT-02) */
    uint32_t t0, keys, edit_at;          /* SAVE went down; the keys as the LAYER last saw them; the last edit */
    uint8_t quiet;                       /* stopped and quiet since quiet_at */
    uint32_t quiet_at, slot_at;          /* when the app was first seen stopped and quiet; the slot last changed */
    int save_rc;                         /* the last save's result: 0 saved, < 0 failed (host checks) */
    uint32_t saves, loads, undos, file_writes, refused;
#ifdef PLAT_HOST
    int cut;                             /* save_cut N: the next save stops after N bytes (-1 none) */
    uint8_t fail;                        /* save_fail 1: every project write fails */
#endif
} sv;
/* the undo (decision 3 (a)): the state before the last gesture; undo swaps it with the state (undo again = redo) */
#define undo_pat boot_pat                /* the undo's pattern: boot_pat, free once the engine has its copy */
static struct {
    npiq_scene sc[2];
    uint8_t morph, slot, have;
    uint32_t bpm100;
} undo;
static npiq_scene scn_pub[2];            /* the SCENES and the morph as last published: a gesture's "before" */
static uint8_t morph_pub;

static const plat_file_t *slot_file(uint32_t k)
{
    static const plat_file_t F[APP_PROJECTS] = {
        {APP_PROJ_A(0), APP_PROJ_A(0) + APP_PROJ_N, APP_PROJ_N}, {APP_PROJ_A(1), APP_PROJ_A(1) + APP_PROJ_N, APP_PROJ_N},
        {APP_PROJ_A(2), APP_PROJ_A(2) + APP_PROJ_N, APP_PROJ_N}, {APP_PROJ_A(3), APP_PROJ_A(3) + APP_PROJ_N, APP_PROJ_N},
        {APP_PROJ_A(4), APP_PROJ_A(4) + APP_PROJ_N, APP_PROJ_N}, {APP_PROJ_A(5), APP_PROJ_A(5) + APP_PROJ_N, APP_PROJ_N},
        {APP_PROJ_A(6), APP_PROJ_A(6) + APP_PROJ_N, APP_PROJ_N}, {APP_PROJ_A(7), APP_PROJ_A(7) + APP_PROJ_N, APP_PROJ_N}};
    return &F[k & (APP_PROJECTS - 1u)];
}

/* slot k's file: 1 there and taken, 0 empty, -1 there and refused (locked) */
static int slot_state(uint32_t k)
{
    int n = plat_file_size(slot_file(k));
    const uint8_t *d = plat_file_data(slot_file(k));
    if (n < 0 || !d)
        return 0;
    return npiq_project_check(d, (uint32_t)n) == NPIQ_PE_OK ? 1 : -1;
}

static void slots_scan(void)
{
    uint32_t k;
    sv.locked = 0;
    for (k = 0; k < APP_PROJECTS; k++)
        if (slot_state(k) < 0)
            sv.locked |= (uint8_t)(1u << k);
}

static void settings_load(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC) {
        set.magic = SET_MAGIC;
        set.slot = 0;
        set.rsv[0] = 0;
    }
    if (set.slot >= APP_PROJECTS)
        set.slot = 0;
    set.version = SET_VERSION;
    set.rsv[0] &= (uint8_t)SET_BITS;     /* plan 07-06 (audit M1): the known bits kept, the rest cleared */
    set.rsv[1] = 0;
}

/* OBJ_TUNING: taken whole if its size and version are this build's, each offset held in range; else 12-TET */
static void tuning_load(void)
{
    uint32_t t, d;
    if (plat_store_load(OBJ_TUNING, &tobj, sizeof tobj) != (int)sizeof tobj || tobj.magic != TUN_MAGIC ||
        tobj.version != TUN_VERSION || tobj.bytes != (uint16_t)sizeof tobj.bank) {
        npiq_tuning_bank_init(&tobj.bank);
        tbank_dirty = 0;                 /* 12-TET, as the engine's: nothing to publish */
    } else {
        for (t = 0; t < NPIQ_TUNING_USER; t++)
            for (d = 0; d < NPIQ_TUNING_DEGREES; d++)
                tobj.bank.user[t].off[d] = (int16_t)clampi(tobj.bank.user[t].off[d], -NPIQ_TUNING_OFF_MAX,
                                                           NPIQ_TUNING_OFF_MAX);
        tbank_dirty = 1;                 /* handed to the render at the first handover */
    }
    tobj.magic = TUN_MAGIC;
    tobj.version = TUN_VERSION;
    tobj.bytes = (uint16_t)sizeof tobj.bank;
}

/* the boot project into p, the SCENES, the morph and the tempo: the demo beat (TRACK 4 with no steps), A = B = it */
static void project_boot(npiq_pattern *p)
{
    bpm100 = npiq_pattern_demo_beat(p);
    npiq_pattern_tape_clear(p);          /* TRACK 4 boots with no steps (the 06-02 checkpoint, M6 (a)) */
    npiq_scene_take(&scn[0], p);         /* plan 07-01: A = B = the pattern, morph 0 */
    npiq_scene_take(&scn[1], p);
    morph = 0;
}

/* slot k into p, the SCENES, the morph and the tempo (its state checked: 1 only). 0 = read */
static int project_read(uint32_t k, npiq_pattern *p)
{
    npiq_project o;
    int n = plat_file_size(slot_file(k));
    const uint8_t *d = plat_file_data(slot_file(k));
    if (n < 0 || !d)
        return -1;
    o.pat = p, o.a = &scn[0], o.b = &scn[1], o.morph = morph, o.bpm100 = bpm100;
    if (npiq_project_decode(d, (uint32_t)n, &o) < 0)
        return -1;
    morph = (uint8_t)o.morph;
    bpm100 = o.bpm100;
    return 0;
}

/* the factory patches the engine plays for own-0 sound blocks: the pattern's (a loaded project's) */
static void factories_of(const npiq_pattern *p)
{
    npiq_fm_patch_select(&eng, p->fm_sound.factory);
    npiq_cloud_patch_select(&eng, p->cloud_sound.factory);
}

/* every edit waiting for the handover dropped, and every held key and step let go: nothing of the old project lands on
 * the new one (audit M4). The live notes held get their key-ups */
static void edits_drop(void)
{
    npiq_note ups[STEPS_PAGE];
    uint32_t i, n;
    uint8_t *b = (uint8_t *)&want;
    for (i = 0; i < (uint32_t)sizeof want; i++)
        b[i] = 0;
    st.count = 0;
    st.head = 0;
    steps_cancel_hold(&st);
    n = keys_release(&ks, ups, STEPS_PAGE);
    for (i = 0; i < n; i++)
        (void)keys_push(&ups[i]);
    keys_sync(&ks, plat_keys());
    scn_dirty = 0;
    shown_ok = 0;
}

static void scn_published(void)
{
    scn_pub[0] = scn[0];
    scn_pub[1] = scn[1];
    morph_pub = morph;
}

/* the undo's snapshot: w (the edit copy, before the gesture's changes) and the SCENES as last published */
static void undo_take(const npiq_pattern *w)
{
    const uint8_t *s = (const uint8_t *)w;
    uint8_t *d = (uint8_t *)&undo_pat;
    uint32_t i;
    for (i = 0; i < (uint32_t)sizeof undo_pat; i++)
        d[i] = s[i];
    undo.sc[0] = scn_pub[0];
    undo.sc[1] = scn_pub[1];
    undo.morph = morph_pub;
    undo.bpm100 = bpm100;
    undo.slot = sv.slot;
    undo.have = 1;
}

/* the snapshot and the state swapped (w the edit copy); the gesture after it starts afresh */
static void undo_swap(npiq_pattern *w)
{
    uint8_t *a = (uint8_t *)w, *b = (uint8_t *)&undo_pat, x;
    uint32_t i, t32;
    npiq_scene s;
    for (i = 0; i < (uint32_t)sizeof undo_pat; i++)
        x = a[i], a[i] = b[i], b[i] = x;
    for (i = 0; i < 2u; i++)
        s = scn[i], scn[i] = undo.sc[i], undo.sc[i] = s;
    x = morph, morph = undo.morph, undo.morph = x;
    t32 = bpm100, bpm100 = undo.bpm100, undo.bpm100 = t32;
    x = sv.slot, sv.slot = undo.slot, undo.slot = x;
}

/* SAVE's results and refusals in KNOB 1's column: the slot's number over the word */
static void slot_say(uint32_t k, int word)
{
    show_edit(0, (int)k + 1, word);
}

static int playing_now(void)
{
    return eng.playing || eng.play_req;
}

/* a save asked for (a tap: the current slot; a copy: slot k). Waits for STOP while playing (decision 4 (a)) */
static void save_ask(uint32_t k)
{
    if (perf_state != PERF_USER) {       /* plan 08-01 (audit S4): a measuring state never reaches a slot */
        sv.refused++;
        slot_say(k, UI_S_BUSY);
        return;
    }
    if (sv.locked >> k & 1u) {
        sv.refused++;
        slot_say(k, UI_S_LOCKED);
        return;
    }
    if (sv.state == SV_PENDING) {        /* one at most, bound to its slot (audit M6) */
        if (sv.pend_slot != k)
            sv.refused++;
        slot_say(sv.pend_slot, sv.pend_slot == k ? UI_S_WAIT : UI_S_BUSY);
        return;
    }
    sv.state = SV_PENDING;
    sv.pend_slot = (uint8_t)k;
    if (playing_now())
        slot_say(k, UI_S_WAIT);
}

static void load_ask(uint32_t k)
{
    if (sv.state == SV_PENDING) {        /* the pending save's edits are never dropped by a load (audit M6) */
        sv.refused++;
        slot_say(sv.pend_slot, UI_S_BUSY);
        return;
    }
    if (sv.locked >> k & 1u) {
        sv.refused++;
        slot_say(k, UI_S_LOCKED);
        return;
    }
    sv.load_req = (uint8_t)(k + 1u);
}

/* SAVE: a tap saves, held it is the LAYER (white keys 1-8 load, REC + white key copies, let go late undoes). Pressed
 * while FX, ARP, REC or SEL holds, it is ignored until released; while it holds, they are (ARP's rule) */
static void save_button(uint32_t btn, uint32_t keys, int sel)
{
    int down = (int)(btn >> B_SAVE & 1u), rec = (int)(btn >> B_REC & 1u);
    uint32_t now = plat_ms(), pressed, i;
    if (!down) {
        sv.ign = 0;
        if (sv.down) {
            sv.down = 0;
            if (!sv.used) {
                if (now - sv.t0 < SAVE_TAP_MS)
                    save_ask(sv.slot);
                else if (now - sv.t0 >= SAVE_UNDO_MS)
                    sv.undo_req = 1;
                else
                    HOST_COUNT(save_idle);   /* between the two: nothing (M0-UI-04) */
            }
            sv.armed = 0;
        }
        return;
    }
    if (!sv.down) {
        if (sv.ign || ui.fx_down || ui.fx_ign || ui.arp_down || ui.arp_ign || ks.rec_down || sel) {
            sv.ign = 1;
            return;
        }
        sv.down = 1;
        sv.used = 0;
        sv.armed = 0;
        sv.t0 = now;
        sv.keys = keys;                  /* keys already down are not the LAYER's */
        return;
    }
    pressed = keys & ~sv.keys;
    if (pressed || rec)
        sv.used = 1;                     /* any key, or REC: neither a save nor an undo at the release */
    if (sv.used) {
        if (sv.armed && ui.m.edit == 0 && ui.m.edit_unit == UI_S_UNDO) {
            ui.m.edit = -1;              /* the cue taken back: a key or REC cancelled the undo */
            ui.dirty |= 1u;
        }
        sv.armed = 0;
    } else if (now - sv.t0 >= SAVE_UNDO_MS) {
        if (!sv.armed) {
            sv.armed = 1;                /* the cue (audit M3): the knob band says undo while the release would */
            slot_say(sv.slot, UI_S_UNDO);
        } else
            ui.edit_at = now;            /* held on: the cue stays (no redraw) */
    }
    for (i = 0; i < APP_PROJECTS; i++)
        if (pressed >> fx_white[i] & 1u) {
            if (rec)
                save_ask(i);             /* a copy into slot i */
            else
                load_ask(i);
            break;
        }
    sv.keys = keys;
}

/* a project put into the slot's file being written (host: save_cut, save_fail) */
static int save_put(void *ctx, uint32_t off, const void *src, uint32_t n)
{
    const plat_file_t *f = (const plat_file_t *)ctx;
#ifdef PLAT_HOST
    if (sv.fail)
        return -1;
    if (sv.cut >= 0 && off + n > (uint32_t)sv.cut) {   /* the power goes here: what came before is written */
        if ((uint32_t)sv.cut > off)
            (void)plat_file_write(f, off, src, (uint32_t)sv.cut - off);
        sv.cut = -1;
        return -1;
    }
#endif
    return plat_file_write(f, off, src, n);
}

/* the save itself (stopped, nothing waiting for the handover): the project into slot k, then the settings and the
 * TUNINGs if they changed. The erase holds the sound 8-17 ms: the transport is stopped */
static void save_write(uint32_t k)
{
    const plat_file_t *f = slot_file(k);
    npiq_project in;
    uint32_t crc = 0;
    int n, rc = 0;
    in.pat = (npiq_pattern *)view(), in.a = &scn[0], in.b = &scn[1], in.morph = morph, in.bpm100 = bpm100;
    sv.file_writes++;
    if (plat_file_begin(f, NPIQ_PROJECT_BYTES) != 0)
        rc = -1;
    else if ((n = npiq_project_encode(&in, save_put, (void *)f, &crc)) < 0)
        rc = -2;
    else if (plat_file_commit(f, (uint32_t)n, crc) != 0)
        rc = -3;
    if (rc == 0) {
        sv.locked &= (uint8_t)~(1u << k);
        if (sv.slot != k) {
            sv.set_dirty = 1;
            sv.slot_at = plat_ms();
        }
        sv.slot = (uint8_t)k;            /* a copy: k becomes current */
        sv.tun_due = sv.tun_unsaved;     /* the TUNINGs at a later frame: one erase a frame (RT-01) */
        sv.saves++;
    }
    sv.save_rc = rc;
    sv.state = SV_IDLE;
    slot_say(k, rc ? UI_S_FAIL : UI_S_SAVED);
}

/* a live FM or CLOUD note still sounds through the queue: one MIDI in holds, an off it owes, or a KEYS key-up waiting.
 * No erase then (RT-01 of plan 07-07's review: a pad held on a MIDI keyboard while SETUP is left) */
static int notes_owed(void)
{
    uint32_t i, any = 0;
    for (i = 0; i < 8u; i++)
        any |= mid.held[i >> 2][i & 3u] | mid.off_wait[i >> 2][i & 3u] | up_wait[i >> 2][i & 3u];
    return any != 0u;
}

/* once a frame, after the handover: a pending save once stopped and settled; the current slot once stopped */
static void slots_frame(void)
{
    uint32_t now = plat_ms();
    if (sv.after_load) {                 /* RT-02: after the load's publish, not before */
        sv.after_load = 0;
        factories_of(view());
        npiq_set_bpm(&eng, bpm100);
    }
    if (playing_now() || ks.sounding || notes_owed()) {
        sv.quiet = 0;                    /* nothing is written while playing (audit M6), nor while a KEYS note sounds */
        return;
    }
    if (!sv.quiet) {
        sv.quiet = 1;
        sv.quiet_at = now;
    }
    if (now - sv.quiet_at < SETTLE_MS)
        return;                          /* RT-01: the tails after STOP first (an erase holds the sound 8-17 ms) */
    /* one erase a frame (RT-01): the project, then the TUNINGs, then the slot */
    if (sv.state == SV_PENDING) {
        if (!want.any && !st.count && !scn_dirty && !sv.load_req && !sv.undo_req)
            save_write(sv.pend_slot);
        return;
    }
    if (sv.tun_due) {
        sv.tun_due = 0;
        if (plat_store_save(OBJ_TUNING, &tobj, sizeof tobj) != 0) {
            sv.save_rc = -4;
            slot_say(sv.slot, UI_S_FAIL);
        } else
            sv.tun_unsaved = 0;
        return;
    }
    if (sv.set_dirty && now - sv.slot_at >= SLOT_HOLD_MS) {   /* browsing the slots writes once, at the end */
        set.slot = sv.slot;
        if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) != 0) {
            sv.save_rc = -5;             /* (not retried every frame: the next save or load writes it) */
            slot_say(sv.slot, UI_S_FAIL);   /* said, as a failed TUNINGs write (plan 07-06 D1, fixed in 07-07) */
            ui.su_flags |= SU_FAILED;    /* and the next leave of SETUP (plan 07-06 audit S5); the bits stay in RAM */
        } else
            ui.su_flags &= (uint8_t)~SU_FAILED;
        sv.set_dirty = 0;
    }
}

/* in the handover, with the edit copy w: a load or an undo asked for. 1 = done (w changed, publish it) */
static int slots_handover(npiq_pattern *w)
{
    if (sv.load_req) {
        uint32_t k = sv.load_req - 1u;
        int s = slot_state(k);
        sv.load_req = 0;
        if (s < 0) {                     /* refused since it was asked for: locked */
            sv.locked |= (uint8_t)(1u << k);
            slot_say(k, UI_S_LOCKED);
            return 0;
        }
        edits_drop();
        undo_take(w);                    /* a load is a gesture of its own */
        perf_state = PERF_USER;          /* plan 08-01: a load ends a measuring state */
        if (s == 0 || project_read(k, w) != 0)
            project_boot(w);             /* an empty slot: the boot pattern */
        sv.after_load = 1;               /* its tempo and factory patches: after the publish (RT-02) */
        midi_all_off(&mo);               /* plan 07-03: what the old project owes, off; its values, no CC */
        mid.resync = 1;
        if (sv.slot != k) {
            sv.set_dirty = 1;
            sv.slot_at = plat_ms();
        }
        sv.slot = (uint8_t)k;
        sv.loads++;
        sv.next_new = 1;
        slot_say(k, UI_S_SLOT);
        return 1;
    }
    if (sv.undo_req) {
        sv.undo_req = 0;
        if (!undo.have) {
            slot_say(sv.slot, UI_S_NONE);
            return 0;
        }
        edits_drop();
        undo_swap(w);                    /* never writes the flash (audit S1) */
        sv.after_load = 1;
        sv.undos++;
        sv.next_new = 1;
        slot_say(sv.slot, UI_S_UNDO);
        return 1;
    }
    return 0;
}

/* a gesture's first change: the state before it, kept for the undo */
static void slots_gesture(const npiq_pattern *w)
{
    uint32_t now = plat_ms();
    if (sv.own_gesture || sv.next_new || now - sv.edit_at >= GESTURE_MS)
        undo_take(w);
    sv.next_new = sv.own_gesture;        /* a SCENE pick: the next edit is a gesture of its own too */
    sv.own_gesture = 0;
    sv.edit_at = now;
}

/* the handover, once a frame: bring a taken pattern up to date, then publish what the controls asked for */
/* ------------------------------------------- measuring states (plan 08-01) --- */
/* W1..W4 (AC-4, docs/BUDGETS.md "Measuring on the FM-1"): the KIT, then + FM, + CLOUD, + the TAPE and the SIGNAL chain
 * at their most; the levels below a level are on at it. 300 BPM, 1/32, every step, RICOCHET at its most on every
 * step, JITTER 100 % live (as tests/test_engine.c's worst case); FM algorithm 7 and feedback 7, CLOUD pulse at its
 * most oscillators, DRIFT and vibrato at their most (docs/BUDGETS.md's worst cases) */
static void perf_track_worst(npiq_pattern *w, uint32_t t)
{
    static const npiq_rico r = { NPIQ_RICO_GRAV_MAX, NPIQ_RICO_BOUNCE_MAX, NPIQ_RICO_COUNT_MAX, 0u, 0, NPIQ_RICO_NORMAL,
                                 0 };
    npiq_track_cfg *c = &w->trk[t];
    uint32_t k;
    c->length = 16;
    c->div = NPIQ_DIV_32;
    c->jitter = 100;
    c->live = 1;
    c->drop = 0;
    for (k = 0; k < 16u; k++) {
        c->step[k].on = 1;
        c->step[k].kit = 0xFF;
        c->step[k].vel = 127;
        c->step[k].prob = 100;
        c->step[k].cond_b = 0;
        c->step[k].flags = NPIQ_STEP_RICOCHET;
        if (t == NPIQ_TRACK_TAPE)
            c->step[k].note = (uint8_t)(k & 7u);   /* the TAPE's slices */
    }
    (void)npiq_pattern_rico_set(w, t, 0, &r);
    if (t == NPIQ_TRACK_KIT)
        for (k = 0; k < NPIQ_KIT_INSTR; k++) {
            (void)npiq_pattern_rico_set(w, t, k, &r);
            w->kit_drop[k] = 0;
        }
    if (t == 1u || t == 2u) {
        npiq_track_pitch b = c->slot.pitch;
        b.own = 1;
        b.drift_depth = 100;
        b.drift_rate = 1000;
        b.vib_depth = 100;
        b.vib_rate = 1200;
        b.spread = 100;
        (void)npiq_pattern_pitch_set(w, t, &b);
    }
}

static void perf_worst(npiq_pattern *w, uint32_t level)
{
    uint32_t t;
    bpm100 = npiq_pattern_demo_beat(w);
    npiq_pattern_tape_clear(w);
    for (t = 0; t < NPIQ_TRACKS; t++)
        if (t < level)
            perf_track_worst(w, t);
        else {
            uint32_t k;
            for (k = 0; k < NPIQ_STEPS_MAX; k++)
                w->trk[t].step[k].on = 0;
        }
    if (level >= 2u) {
        npiq_fm_sound f = w->fm_sound;
        f.own = 1;
        f.patch = npiq_fm_factory[f.factory % NPIQ_FM_FACTORY];
        f.patch.alg = 7;
        f.patch.fb = 7;
        (void)npiq_pattern_fm_sound_set(w, &f);
    }
    if (level >= 3u) {
        npiq_cloud_sound c = w->cloud_sound;
        c.own = 1;
        c.patch = npiq_cloud_factory[c.factory % NPIQ_CLOUD_FACTORY];
        c.patch.wave = NPIQ_CLOUD_PULSE;
        c.patch.osc = NPIQ_CLOUD_OSC_MAX;
        (void)npiq_pattern_cloud_sound_set(w, &c);
    }
    if (level >= 4u) {
        npiq_master_signal m = w->master;
        npiq_fx_signal x = w->fx;
        npiq_pump_signal pu = w->pump;
        m.wear = NPIQ_WEAR_MAX;
        (void)npiq_pattern_master_set(w, &m);
        x.echo_fb = NPIQ_FX_FB_MAX;
        x.echo_ret = NPIQ_FX_PCT_MAX;
        x.rev_decay = NPIQ_FX_PCT_MAX;
        x.rev_ret = NPIQ_FX_PCT_MAX;
        (void)npiq_pattern_fx_set(w, &x);
        pu.key = 0;
        pu.depth = NPIQ_PUMP_PCT_MAX;
        (void)npiq_pattern_pump_set(w, &pu);
        for (t = 0; t < NPIQ_TRACKS; t++) {
            npiq_track_signal g = w->signal[t];
            g.echo = NPIQ_SIGNAL_SEND_MAX;
            g.reverb = NPIQ_SIGNAL_SEND_MAX;
            g.pump = NPIQ_SIGNAL_PUMP_MAX;
            g.mute = 0;
            (void)npiq_pattern_signal_set(w, t, &g);
        }
    }
    bpm100 = NPIQ_BPM100_MAX;
}

/* M (AC-20): the demo beat at 120 BPM, its TAPE empty, a DRAG on each sounding TRACK and JITTER with its seed fixed,
 * so every loop repeats: tools/device/midi_expect.py renders the same in the simulator */
static void perf_midi_pattern(npiq_pattern *w)
{
    static const int16_t drag10[3] = { 50, -30, 80 };   /* +5 ms, -3 ms, +8 ms */
    uint32_t t;
    (void)npiq_pattern_demo_beat(w);
    npiq_pattern_tape_clear(w);
    for (t = 0; t < 3u; t++) {
        w->trk[t].drag10 = drag10[t];
        w->trk[t].jitter = 40;
        w->trk[t].live = 0;
        w->trk[t].seed = 0x08010000u + t;
    }
    bpm100 = 12000;
}

/* in the handover: the state asked for into w (alone in its publish, as a load). 1 = w changed */
static int perf_handover(npiq_pattern *w)
{
    uint32_t r = perf_req;
    perf_req = 0;
    edits_drop();
    undo_take(w);
    if (r == PERF_DEMO) {
        project_boot(w);
        perf_state = PERF_USER;          /* D ends a measuring state: the demo is any project */
    } else {
        if (r == PERF_MIDI)
            perf_midi_pattern(w);
        else
            perf_worst(w, r);
        npiq_scene_take(&scn[0], w);     /* A = B = it, morph 0, as project_boot */
        npiq_scene_take(&scn[1], w);
        morph = 0;
        perf_state = (uint8_t)r;
    }
    sv.after_load = 1;                   /* its tempo and factory patches: after the publish (RT-02) */
    midi_all_off(&mo);
    mid.resync = 1;
    sv.next_new = 1;
    perf_play = (uint8_t)r;
    return 1;
}

static void handover(void)
{
    npiq_pattern *w;
    int t;
    if (npiq_edit_state(&eng) == NPIQ_EDIT_STALE)
        (void)npiq_edit_sync(&eng);
    if (!want.any && !st.count && !sv.load_req && !sv.undo_req && !perf_req)
        return;
    if ((w = npiq_edit_begin(&eng)) == 0) {
        if (st.count)
            ui.deferred++;               /* PENDING: STEPS' edits wait in their queue, none is lost */
        if (want.any)
            ui.want_waits++;             /* PENDING: the knob deltas wait in want, none is lost */
        return;                          /* (a load or an undo waits too: never dropped, audit M4) */
    }
    if (sv.load_req || sv.undo_req || perf_req) {   /* plan 07-02: a load or an undo, alone in its publish (08-01:
                                                     * a measuring state too) */
        if (sv.load_req || sv.undo_req ? slots_handover(w) : perf_handover(w)) {
            if (npiq_edit_publish(&eng) == 0)
                ui.publishes++;
            scn_published();
            steps_fit(&st, (uint32_t)clampi(w->trk[ui.m.focus].length, 1, LENGTH_MAX));   /* its page in the length */
            ui.dirty |= 0x3Fu;           /* every band: another project */
            ui.m.step_ms10 = live_step_ms10(w, ui.m.focus, bpm100);
        }
        return;
    }
    slots_gesture(w);                    /* plan 07-02: the state before a gesture, for the undo */
    /* the SCENES are applied again when they changed, and after anything that writes what they own: a whole PITCH
     * block (cents, audit M4), SIGNAL block (mute) or master block (WEAR), a div or a length (DRAG's reach, M5) */
    if (want.pset[0] || want.pset[1] || want.gset || want.mset)
        scn_dirty = 1;
    for (t = 0; t < UI_TRACKS; t++) {
        npiq_track_cfg *c = &w->trk[t];
        int d = clampi(c->div + want.div[t], 0, NPIQ_DIVS - 1), r = drag_reach10(w, t, d);
        c->div = (uint8_t)d;                         /* first: DRAG's reach depends on it */
        c->drag10 = (int16_t)clampi(c->drag10, -r, r);
        c->length = (uint8_t)clampi(c->length + want.length[t], 1, LENGTH_MAX);
        if (want.div[t] || want.length[t])
            scn_dirty = 1;
        want.length[t] = want.div[t] = 0;
        if (want.tchance[t])
            c->drop = (uint8_t)(100 - clampi(chance_of(c->drop) + want.tchance[t], 0, 100));
        if (want.trico[t])
            c->rico.count = (uint8_t)rico_count(c->rico.count + want.trico[t]);
        want.tchance[t] = want.trico[t] = 0;
        rico_take(&c->rico, &want.tgrav[t], &want.tbounce[t], &want.tdecay[t]);
    }
    for (t = 0; t < (int)NPIQ_KIT_INSTR; t++) {   /* TIME's KIT instruments, after the KIT TRACK's DRAG */
        if (want.ichance[t])
            w->kit_drop[t] = (uint8_t)(100 - clampi(chance_of(w->kit_drop[t]) + want.ichance[t], 0, 100));
        if (want.irico[t])
            w->kit_rico[t].count = (uint8_t)rico_count(w->kit_rico[t].count + want.irico[t]);
        want.ichance[t] = want.irico[t] = 0;
        rico_take(&w->kit_rico[t], &want.igrav[t], &want.ibounce[t], &want.idecay[t]);
    }
    for (t = 0; t < (int)NPIQ_PITCHED; t++)        /* PITCH (plan 04-07): the whole block, clamped by core/ */
        if (want.pset[t]) {
            (void)npiq_pattern_pitch_set(w, t ? NPIQ_TRACK_CLOUD : NPIQ_TRACK_FM, &want.pblk[t]);
            want.pset[t] = 0;
        }
    if (want.sset[0]) {                              /* SOUND (plan 04-08): the whole block, clamped by core/ */
        (void)npiq_pattern_fm_sound_set(w, &want.fsnd);
        want.sset[0] = 0;
    }
    if (want.sset[1]) {
        (void)npiq_pattern_cloud_sound_set(w, &want.csnd);
        want.sset[1] = 0;
    }
    if (want.tset) {                                 /* the TAPE (plan 06-01): the whole block, clamped by core/ */
        (void)npiq_pattern_tape_set(w, (uint32_t)(100 + want.tcfg.speed), want.tcfg.rev, want.tcfg.dub,
                                    100u - want.tcfg.input_off);
        want.tset = 0;
    }
    for (t = 0; t < UI_TRACKS; t++)                  /* SIGNAL (plan 05-05): whole blocks, clamped by core/ */
        if (want.gset >> t & 1u)
            (void)npiq_pattern_signal_set(w, (uint32_t)t, &want.gsig[t]);
    want.gset = 0;
    if (want.mset)
        (void)npiq_pattern_master_set(w, &want.mst);
    if (want.fxset)
        (void)npiq_pattern_fx_set(w, &want.fx);
    if (want.pumpset)
        (void)npiq_pattern_pump_set(w, &want.pump);
    want.mset = want.fxset = want.pumpset = 0;
    if (scn_dirty) {                                 /* the SCENES at the morph (plan 07-01), last: they win */
        npiq_scene_apply(&scn[0], &scn[1], morph, w);
        for (t = 0; t < UI_TRACKS; t++) {            /* M5: each DRAG within half a step at its TRACK's div */
            int r = drag_reach10(w, t, w->trk[t].div);
            w->trk[t].drag10 = (int16_t)clampi(w->trk[t].drag10, -r, r);
        }
        for (t = 0; t < (int)NPIQ_KIT_INSTR; t++) {  /* the KIT instruments' within it, after the KIT TRACK's */
            int lo, hi;
            idrag_range(w, w->trk[NPIQ_TRACK_KIT].drag10, &lo, &hi);
            w->kit_drag10[t] = (int16_t)clampi(w->kit_drag10[t], lo, hi);
        }
        scn_dirty = 0;
        ui.scn_applies++;
    }
#ifdef PLAT_HOST
    if (fixture_voice >= 0) {
        npiq_rico *rr = fixture_voice < (int)NPIQ_KIT_INSTR ? &w->kit_rico[fixture_voice]
                                                           : &w->trk[fixture_voice - (int)NPIQ_KIT_INSTR + 1].rico;
        rr->dir = NPIQ_RICO_INVERTED;
        rr->rise = 120;
        fixture_voice = -1;
    }
#endif
    want.any = 0;
    if (st.count)
        (void)steps_apply(&st, w, bpm100);   /* after the TRACK settings: a toggle sees the new length */
    shown_ok = 0;
    if (npiq_edit_publish(&eng) == 0)
        ui.publishes++;
    scn_published();
    lanes_all();
    ui.m.step_ms10 = live_step_ms10(w, ui.m.focus, bpm100);
}

void app_panic(void)
{
    /* the platform calls this from the main loop while the audio interrupt may still render: the engine is told, not
     * re-initialised (npiq_init_instrument under the render would tear it; RT review 03-03) */
    npiq_panic(&eng);
    midi_all_off(&mo);                   /* plan 07-03: every note owed, off */
}

void app_init(void)
{
    int loaded;
    /* plan 07-02: the settings (the current slot), the user TUNINGs, then the current slot's project; an empty or
     * refused slot boots the demo beat as before */
    settings_load();
    setup_bits_apply();                  /* plan 07-06: CLEAN SCREEN, midi off as saved, before the first frame */
    tuning_load();
    slots_scan();
    sv.slot = set.slot;
    sv.state = SV_IDLE;
    sv.next_new = 1;
#ifdef PLAT_HOST
    sv.cut = -1;
#endif
    project_boot(&boot_pat);
    loaded = slot_state(sv.slot) > 0 && project_read(sv.slot, &boot_pat) == 0;
    steps_init(&st);
    keys_init(&ks);
    npiq_init_instrument(&eng, KIT_SEED, bpm100, &boot_pat);
    if (loaded)
        factories_of(&boot_pat);
    scn_dirty = 0;
    scn_published();
    (void)npiq_engine_fx_attach(&eng, fx_echo_line, NPIQ_ECHO_LEN, fx_rev_line, NPIQ_REV_LEN);
    (void)npiq_engine_tape_attach(&eng, &tape, tape_line, NPIQ_TAPE_LEN);   /* empty and unarmed (plan 06-01) */
    (void)npiq_engine_scope_attach(&eng, &scope);   /* off until SIGNAL page 1 is shown */
    midi_init();                         /* plan 07-03: the tap, the out ring */
}

/* ------------------------------------------------------------------ input --- */
/* one knob turned e detents for TRACK f: the delta is kept until the handover takes it, held within the range */
static void knob(int k, int f, int e)
{
    const npiq_track_cfg *c = &view()->trk[f];
    npiq_scene *s = scn_near();          /* DRAG and JITTER: the nearest SCENE's (plan 07-01) */
    if (k == 0) {
        int r = drag_reach10(view(), f, cur_div(f));
        s->drag10[f] = (int16_t)clampi(cur_drag10(f) + 10 * e, -r, r);   /* 1 ms a detent */
        scn_changed();
        show_edit(0, cur_drag10(f) / 10, UI_S_MS);
    } else if (k == 1) {
        s->jitter[f] = (uint8_t)clampi(cur_jitter(f) + e, 0, JITTER_MAX);
        scn_changed();
        show_edit(1, cur_jitter(f), UI_S_PCT);
    } else if (k == 2) {
        want.length[f] = clampi(c->length + want.length[f] + e, 1, LENGTH_MAX) - c->length;
        show_edit(2, cur_length(f), UI_S_LENGTH);
    } else {
        want.div[f] = clampi(c->div + want.div[f] + e, 0, NPIQ_DIVS - 1) - c->div;
        show_edit(3, div_shown[cur_div(f)], UI_S_DIV);
    }
    want.any = 1;
}

static int ms_of(int32_t tenths)
{
    return tenths >= 0 ? (int)((tenths + 5) / 10) : -(int)((-tenths + 5) / 10);
}

/* one knob turned e detents on TIME (plan 03-06): DRAG, JITTER, chance, RICOCHET count of the KIT's focus instrument
 * i, or of TRACK f off the KIT; the delta waits for the handover like the STAGE's, keyed by its instrument (TRACK) */
/* one knob turned e detents on TIME page 2 (plan 03-07): grav (1 a detent, no unit), bounce (1 %), count (shared with
 * page 1's KNOB 4), decay (1 %) of the focus voice's ball; keyed by its instrument (TRACK) like page 1's */
static void rico_knob(int k, int f, int i, int e)
{
    const npiq_pattern *p = view();
    int kit = f == NPIQ_TRACK_KIT;
    const npiq_rico *r = kit ? &p->kit_rico[i] : &p->trk[f].rico;
    if (k == 0) {
        int *w = kit ? &want.igrav[i] : &want.tgrav[f];
        *w = rico_grav(r->grav + *w + e) - r->grav;
        show_edit(0, kit ? cur_igrav(i) : cur_tgrav(f), UI_KNOB_BLANK);
    } else if (k == 1) {
        int *w = kit ? &want.ibounce[i] : &want.tbounce[f];
        *w = rico_bounce(r->bounce + *w + e) - r->bounce;
        show_edit(1, kit ? cur_ibounce(i) : cur_tbounce(f), UI_S_PCT);
    } else if (k == 2) {
        int *w = kit ? &want.irico[i] : &want.trico[f];
        *w = rico_count(r->count + *w + e) - r->count;
        show_edit(2, kit ? cur_irico(i) : cur_trico(f), UI_KNOB_BLANK);
    } else {
        int *w = kit ? &want.idecay[i] : &want.tdecay[f];
        *w = rico_decay(r->decay + *w + e) - r->decay;
        show_edit(3, kit ? cur_idecay(i) : cur_tdecay(f), UI_S_PCT);
    }
    want.any = 1;
}

static void time_knob(int k, int f, int i, int e)
{
    const npiq_pattern *p = view();
    if (ui.tpage == 2u) {
        rico_knob(k, f, i, e);
        return;
    }
    if (f != NPIQ_TRACK_KIT && k < 2) {      /* FM / CLOUD / TAPE: the TRACK's own DRAG and JITTER, as on the STAGE */
        knob(k, f, e);
        return;
    }
    if (f == NPIQ_TRACK_KIT) {
        if (k == 0) {
            int lo, hi;
            idrag_range(p, cur_drag10(NPIQ_TRACK_KIT), &lo, &hi);
            scn_near()->kit_drag10[i] = (int16_t)clampi(cur_idrag10(i) + 10 * e, lo, hi);   /* 1 ms a detent */
            scn_changed();
            show_edit(0, ms_of(cur_idrag10(i)), UI_S_MS);
        } else if (k == 1) {
            scn_near()->kit_jitter[i] = (uint8_t)clampi(cur_ijitter(i) + e, 0, JITTER_MAX);
            scn_changed();
            show_edit(1, cur_ijitter(i), UI_S_PCT);
        } else if (k == 2) {
            want.ichance[i] = clampi(cur_ichance(i) + e, 0, 100) - chance_of(p->kit_drop[i]);
            show_edit(2, cur_ichance(i), UI_S_PCT);
        } else {
            want.irico[i] = rico_count(cur_irico(i) + e) - p->kit_rico[i].count;
            show_edit(3, cur_irico(i), UI_KNOB_BLANK);
        }
    } else if (k == 2) {
        want.tchance[f] = clampi(cur_tchance(f) + e, 0, 100) - chance_of(p->trk[f].drop);
        show_edit(2, cur_tchance(f), UI_S_PCT);
    } else {
        want.trico[f] = rico_count(cur_trico(f) + e) - p->trk[f].rico.count;
        show_edit(3, cur_trico(f), UI_KNOB_BLANK);
    }
    want.any = 1;
}

/* ENV opens TIME for the focus TRACK on page 1, HOME brings the STAGE back (plan 03-06); ENV in TIME turns the page,
 * 1 <-> 2 (plan 03-07). LFO opens PITCH on page 1, LFO again turns its page (plan 04-07). Every band is redrawn, two
 * a frame */
static void setup_left(void);
static void set_screen(int screen)
{
    if (ui.m.screen == UI_SCREEN_SETUP && screen != UI_SCREEN_SETUP)
        setup_left();                    /* plan 07-06: leaving SETUP, by any button */
    if (ui.m.screen == (uint8_t)screen) {
        if (screen == UI_SCREEN_TIME) {  /* ENV again: the other page */
            ui.tpage = (uint8_t)(ui.tpage == 2u ? 1u : 2u);
            ui.mark = -1;                /* read again at this frame (follow_render) */
            ui.m.edit = -1;
            ui.dirty |= 0x3Fu;
        } else if (screen == UI_SCREEN_PITCH) {
            ui.ppage = (uint8_t)(ui.ppage == 2u ? 1u : 2u);
            ui.m.edit = -1;
            ui.dirty |= 0x3Fu;
        } else if (screen == UI_SCREEN_SOUND) {   /* EDIT again: the other page (plan 04-08) */
            ui.spage = (uint8_t)(ui.spage == 2u ? 1u : 2u);
            ui.m.edit = -1;
            ui.dirty |= 0x3Fu;
        } else if (screen == UI_SCREEN_SIGNAL) {  /* FX again: the other page (plan 05-05) */
            ui.gpage = (uint8_t)(ui.gpage == 2u ? 1u : 2u);
            ui.m.edit = -1;
            ui.dirty |= 0x3Fu;
            npiq_engine_scope_on(&eng, ui.gpage == 1u);
        } else if (screen == UI_SCREEN_STAGE) {   /* HOME on the STAGE: the other page (plan 07-01) */
            ui.stpage = (uint8_t)(ui.stpage == 2u ? 1u : 2u);
            ui.m.page = ui.stpage;
            ui.m.edit = -1;
            ui.dirty |= 1u;
        }
        return;
    }
    ui.tpage = 1;                        /* TIME opens on page 1; the STAGE forgets the page */
    ui.ppage = 1;
    ui.spage = 1;
    ui.gpage = 1;
    ui.stpage = 1;                       /* HOME from another screen: the STAGE's page 1 (audit S5) */
    if (screen == UI_SCREEN_STAGE)
        ui.m.page = 1;                   /* the other screens set their own (live.c) */
    npiq_engine_scope_on(&eng, screen == UI_SCREEN_SIGNAL);   /* the scope runs only while its page is shown */
    ui.mark = -1;
    ui.m.screen = (uint8_t)screen;
    ui.m.step_ms10 = live_step_ms10(view(), ui.m.focus, bpm100);
    ui.m.edit = -1;
    ui.dirty |= 0x3Fu;
}

/* ------------------------------------------------------------------ SETUP --- */
/* plan 07-06 (docs/APP.md "SETUP and the opening"): GLO opens a list of the settings, one row a band (a fifth row
 * scrolls). SELECT moves the cursor (it wraps); KNOB 1 or OCT+ changes the row at once (a toggle flips, the tempo
 * steps 1 BPM, 0.1 with SEL); OCT- or GLO goes back to the screen and page SETUP was opened from. Leaving with a
 * change (or after a failed write) asks the settings write: slots_frame takes it stopped and settled (RT-01) */
enum { SU_CLEAN, SU_TEMPO, SU_CLOCK, SU_MIDI, SU_ABOUT, SU_ROWS };
enum { SU_TOGGLE, SU_NUMBER, SU_READ };
static const struct { uint8_t name, kind, bit, on, off; } su_rows[SU_ROWS] = {
    { UI_S_CLEAN, SU_TOGGLE, SET_CLEAN, UI_S_ON, UI_S_OFF },
    { UI_S_TEMPO, SU_NUMBER, 0, 0, 0 },
    { UI_S_CLOCK, SU_TOGGLE, SET_CLK_INT, UI_S_CLK_INT, UI_S_AUTO },
    { UI_S_MIDI, SU_TOGGLE, SET_MIDI_OFF, UI_S_OFF, UI_S_ON },   /* the bit set: out off */
    { UI_S_ABOUT, SU_READ, 0, UI_S_VERSION, UI_S_VERSION },
};

static int clock_int(void)
{
    return (set.rsv[0] & SET_CLK_INT) != 0u;
}

/* an external clock leads the tempo: the tempo control is refused and its column says ext */
static int clock_leads(void)
{
    return !clock_int() && clockin_source(&cin) != CI_SRC_INT;
}

/* the bits into the app's state (at boot, and at each change) */
static void setup_bits_apply(void)
{
    ui.clean = (uint8_t)((set.rsv[0] & SET_CLEAN) != 0u);
    midi_off_rt = (uint8_t)((set.rsv[0] & SET_MIDI_OFF) != 0u);
}

/* the tempo, hundredths (decision 1). The panel's (STAGE page 2 KNOB 2, SETUP's tempo row): refused while an
 * external clock leads; a turn's first detent opens a gesture of the undo (slots_gesture's rule, before the change:
 * audit S1); the LANES follow the step's new length. The host's "bpm N" (panel 0): as before 07-06. Both write the
 * render's word now (npiq_set_bpm): it takes it at its next block start */
static int tempo_set(int32_t v, int panel)
{
    if (panel && clock_leads()) {
        HOST_COUNT(tempo_refused);
        return 0;
    }
    v = clampi(v, (int)NPIQ_BPM100_MIN, (int)NPIQ_BPM100_MAX);
    if (panel) {
        if ((uint32_t)v == bpm100)
            return 0;
        slots_gesture(view());           /* the undo's snapshot holds the tempo before this turn */
    }
    bpm100 = (uint32_t)v;
    npiq_set_bpm(&eng, bpm100);
    if (panel) {
        ui.m.step_ms10 = live_step_ms10(view(), ui.m.focus, bpm100);
        lanes_all();
    }
    return 1;
}

/* the rows bands 1-4 show, from su_top; the changed bands redrawn */
static void setup_rows(void)
{
    ui_setup n;
    uint32_t i;
    for (i = 0; i < 4u; i++) {
        uint32_t r = ui.su_top + i;
        n.name[i] = n.val[i] = UI_KNOB_BLANK;
        if (r >= SU_ROWS)
            continue;
        n.name[i] = su_rows[r].name;
        n.val[i] = su_rows[r].kind == SU_NUMBER ? (uint8_t)UI_SETUP_NUM
                   : (set.rsv[0] & su_rows[r].bit) ? su_rows[r].on : su_rows[r].off;
    }
    n.num = (uint16_t)((bpm100 + 5u) / 10u);
    n.cursor = (uint8_t)(ui.su_row - ui.su_top);
    for (i = 0; i < 4u; i++)
        if (n.name[i] != ui.m.setup.name[i] || n.val[i] != ui.m.setup.val[i] || (n.val[i] == UI_SETUP_NUM &&
            n.num != ui.m.setup.num) || ((i == n.cursor) != (i == ui.m.setup.cursor)))
            ui.dirty |= (uint8_t)(1u << (i + 1u));
    ui.m.setup = n;
}

static void setup_open(void)
{
    uint32_t s = ui.m.screen;
    uint32_t pg = s == UI_SCREEN_TIME ? ui.tpage : s == UI_SCREEN_PITCH ? ui.ppage : s == UI_SCREEN_SOUND ? ui.spage :
                  s == UI_SCREEN_SIGNAL ? ui.gpage : ui.stpage;
    ui.su_from = (uint8_t)(s | (pg == 2u ? 0x10u : 0u));
    ui.su_flags &= (uint8_t)~SU_CHANGED;
    set_screen(UI_SCREEN_SETUP);
    setup_rows();
}

/* leaving SETUP (set_screen): a change, or a failed write before, asks the settings write */
static void setup_left(void)
{
    if (ui.su_flags) {
        sv.set_dirty = 1;
        sv.slot_at = plat_ms() - SLOT_HOLD_MS;   /* no browsing wait: as soon as stopped and settled */
    }
}

/* OCT- or GLO: back to the screen and the page SETUP was opened from */
static void setup_back(void)
{
    int from = ui.su_from & 0x0F;
    set_screen(from);
    if (ui.su_from & 0x10u)
        set_screen(from);                /* that screen again: its page 2, as its button does */
}

static void setup_cursor(int e)
{
    ui.su_row = (uint8_t)((ui.su_row + e % (int)SU_ROWS + (int)SU_ROWS) % (int)SU_ROWS);
    if (ui.su_row < ui.su_top)
        ui.su_top = ui.su_row;
    else if (ui.su_row >= ui.su_top + 4u)
        ui.su_top = (uint8_t)(ui.su_row - 3u);
    setup_rows();
    ui.dirty |= 1u;                      /* KNOB 1's label: the row */
}

/* KNOB 1 turned e detents, or OCT+ (flip): the cursor's row changes at once. A toggle follows the turn's direction
 * (clockwise: the row's on word; counter-clockwise: its off word), as the other knob toggles do: a turn spread over
 * frames flipped clean on and back off on the panel (M0-UI-03, plan 07-08). OCT+ still flips, once a press */
static void setup_change(int e, int sel, int flip)
{
    uint32_t r = ui.su_row;
    if (su_rows[r].kind == SU_TOGGLE) {
        uint8_t was = set.rsv[0], on_set = su_rows[r].bit == SET_MIDI_OFF ? 0u : 1u;   /* midi: on = the bit clear */
        if (flip)
            set.rsv[0] ^= su_rows[r].bit;
        else if ((e > 0) == (on_set != 0u))
            set.rsv[0] |= su_rows[r].bit;
        else
            set.rsv[0] &= (uint8_t)~su_rows[r].bit;
        if (set.rsv[0] == was) {
            setup_rows();
            return;                      /* already so: no change, nothing to write */
        }
        ui.su_flags |= SU_CHANGED;
        setup_bits_apply();
        if (su_rows[r].bit == SET_MIDI_OFF && midi_off_rt)
            midi_all_off(&mo);           /* audit M2: the owed offs leave first (the render: midi_take) */
        if (su_rows[r].bit == SET_CLK_INT)
            ui.dirty |= 1u << 5;         /* the status band's clock */
    } else if (su_rows[r].kind == SU_NUMBER) {
        if (tempo_set((int32_t)bpm100 + e * (sel ? 10 : 100), 1))
            show_edit(0, (int)((bpm100 + 50u) / 100u), UI_S_BPM);
    } else
        HOST_COUNT(su_ro);               /* about: read only */
    setup_rows();
}

static void set_focus(int f)
{
    ui.m.focus = (uint8_t)f;
    ui.m.step_ms10 = live_step_ms10(view(), ui.m.focus, bpm100);
    steps_cancel_hold(&st);
    steps_fit(&st, (uint32_t)cur_length(f));
    lanes_all();                         /* every LANE: focus, dimming and the LENS text move */
    if (ui.m.screen == UI_SCREEN_PITCH || ui.m.screen == UI_SCREEN_SOUND || ui.m.screen == UI_SCREEN_SIGNAL) {
        ui.m.edit = -1;
        ui.dirty |= 0x1Fu;               /* PITCH, SOUND, SIGNAL: the knob row and the figure are the focus TRACK's */
    }
}

/* a white key is held in STEPS: knob LOCK (SELECT, KNOB 1) or CHANCE (KNOB 2) turned e detents. Returns 1 if the held
 * step took it (it is on); else the knob keeps its STAGE meaning (any turn still cancels the toggle at release) */
static int held_turn(int kn, int e)
{
    const npiq_pattern *p;
    if (!steps_turn(&st, shown(), kn, e))
        return 0;
    shown_ok = 0;
    p = shown();
    if (kn == STEPS_KNOB_LOCK)
        show_edit(0, ms_of(steps_effective_lock10(p, st.held_track, st.inst, st.held_step, bpm100)), UI_S_MS);
    else
        show_edit(1, p->trk[st.held_track].step[st.held_step].prob, UI_S_PCT);
    steps_changed();
    return 1;
}

/* the knob row's labels and the red held state (HANDOFF 5.5.2: red only while a step that can take a lock is held) */
static void labels(void)
{
    int held = steps_held_on(&st, shown());
    uint8_t want_l[4];
    int i;
    int time = ui.m.screen == UI_SCREEN_TIME;
    want_l[0] = (uint8_t)(full_until && plat_ms() < full_until ? UI_S_FULL : UI_S_DRAG);
    want_l[1] = (uint8_t)(held ? UI_S_CHANCE : UI_S_JITTER);
    want_l[2] = (uint8_t)(held ? UI_KNOB_BLANK : time ? UI_S_CHANCE : UI_S_LENGTH);
    want_l[3] = (uint8_t)(held ? UI_KNOB_BLANK : time ? UI_S_RICO : UI_S_DIV);
    if (ui.m.screen == UI_SCREEN_STAGE && ui.stpage == 2u && !held) {   /* page 2: the morph (plan 07-01) */
        want_l[0] = UI_S_MORPH;
        want_l[1] = (uint8_t)(clock_leads() ? UI_S_CLK_EXT : UI_S_TEMPO);   /* the tempo (plan 07-06) */
        want_l[2] = want_l[3] = UI_KNOB_BLANK;
    }
    if (ui.m.screen == UI_SCREEN_SETUP && !held) {   /* SETUP (plan 07-06): KNOB 1 changes the cursor's row */
        want_l[0] = su_rows[ui.su_row].name;
        want_l[1] = want_l[2] = want_l[3] = UI_KNOB_BLANK;
    }
    if (time && ui.tpage == 2u && !held) {   /* page 2: the ball (plan 03-07) */
        want_l[0] = UI_S_GRAV;
        want_l[1] = UI_S_BOUNCE;
        want_l[2] = UI_S_BCOUNT;
        want_l[3] = UI_S_DECAY;
    }
    if (full_until && plat_ms() >= full_until)
        full_until = 0;
    for (i = 0; i < 4 && ui.m.screen != UI_SCREEN_PITCH && ui.m.screen != UI_SCREEN_SOUND &&
                ui.m.screen != UI_SCREEN_SIGNAL; i++)   /* their own */
        if (ui.m.knob_label[i] != want_l[i]) {
            ui.m.knob_label[i] = want_l[i];
            ui.dirty |= 1u;
        }
    if (ui.m.held != held) {
        if (held)
            ui.m.edit = -1;              /* a hold starts on the labels: KNOB 1-2 are now its lock and chance */
        ui.m.held = (uint8_t)held;
        ui.m.step_lock = (uint8_t)held;  /* the status band's padlock */
        ui.dirty |= 1u | 1u << 5;
    }
}

/* REC's light and the rec pictogram: with focus TAPE the TAPE's arm (plan 06-01; a panic clears it), else the notes' */
static int rec_shown(void)
{
    return ui.m.focus == NPIQ_TRACK_TAPE ? tape.rec_req != 0u : ks.armed != 0u;
}

static uint32_t dim_calls;               /* plat_dim_ns calls (host checks: expect dim_calls) */


/* the page's steps inside the focus TRACK's length, as plat keys (the LAYERS' tables: a step's keys past it act not) */
static uint32_t whites_in(void)
{
    int n = cur_length(ui.m.focus) - (int)st.page * (int)STEPS_PAGE;
    return layers_whites(0, (uint32_t)clampi(n, 0, (int)STEPS_PAGE));
}

/* the key lights: STEPS' steps, cursor and beats (steps_leds), KEYS' held keys and playhead (keys_leds); buttons lit
 * while held, SEQ in STEPS, PLAY playing, REC armed */
static void lights(uint32_t btn)
{
    uint32_t b = btn | (eng.playing ? 1u << B_PLAY : 0u) | (st.mode == STEPS_MODE_STEPS ? 1u << B_SEQ : 0u) |
                 (rec_shown() ? 1u << B_REC : 0u) | (ui.m.screen == UI_SCREEN_TIME ? 1u << B_ENV : 0u) |
                 (ui.m.screen == UI_SCREEN_PITCH ? 1u << B_LFO : 0u) |
                 (ui.m.screen == UI_SCREEN_SOUND ? 1u << B_EDIT : 0u) |
                 (ui.m.screen == UI_SCREEN_SIGNAL ? 1u << B_FX : 0u) |
                 (ui.m.screen == UI_SCREEN_SETUP ? 1u << B_GLO : 0u);
    if (st.mode == STEPS_MODE_STEPS)
        steps_leds(&st, shown(), ui.m.focus, eng.playhead[ui.m.focus], &ui.led_bright, &ui.led_mid, &ui.led_dim);
    else
        keys_leds(&ks, ui.keys, ui.m.focus, eng.playing ? eng.playhead[ui.m.focus] : NPIQ_PLAYHEAD_NONE,
                  &ui.led_bright, &ui.led_mid, &ui.led_dim);
    if (ui.fx_down) {                    /* FX's LAYER: only the key that acts is lit (AC-17's LEDs) */
        ui.led_bright = FX_HIT_KEY;
        ui.led_mid = 0;
        ui.led_dim = 0;
    }
    if (sv.down) {                       /* SAVE's LAYER (plan 07-02): the 8 slots dim, the current one strong */
        uint32_t i, white = 0;
        for (i = 0; i < APP_PROJECTS; i++)
            white |= 1u << fx_white[i];
        ui.led_bright = 1u << fx_white[sv.slot];
        ui.led_mid = 0;
        ui.led_dim = white & ~ui.led_bright;
        b |= 1u << B_SAVE;
    }
    if (ui.lay_state >= LAYER_REC_KEYS && (ui.m.ovl == UI_OVL_LEGEND || ui.lay_used)) {
        uint32_t m = layers_keys((enum layer_state)ui.lay_state, whites_in());   /* REC, SEL: exactly the table */
        ui.led_bright &= m;              /* (plan 07-05 decision 2; ARP, SAVE, FX above already are) */
        ui.led_mid &= m;
        ui.led_dim = (ui.led_dim & m) | (m & ~(ui.led_bright | ui.led_mid));
    }
    if (sv.state == SV_PENDING && (plat_ms() / 500u & 1u))
        b |= 1u << B_SAVE;               /* a save waits for STOP: SAVE blinks at 1 Hz (plan 07-05 decision 5) */
    if (ui.arp_down) {                   /* ARP's LAYER: the 8 keys dim, the held ones strong (plan 06-03 AC-4) */
        uint32_t i, white = 0;
        for (i = 0; i < ARP_KEYS; i++)
            white |= 1u << fx_white[i];
        ui.led_bright = ui.arp_on;
        ui.led_mid = 0;
        ui.led_dim = white & ~ui.arp_on;
        b |= 1u << B_ARP;
    }
    ui.lit = b;
    plat_lights(b, ui.led_bright, ~b & ((1u << NB) - 1u), ui.led_dim, 1);
    plat_lights_mid(0, ui.led_mid);
    {                                    /* the dim layer breathes (plan 07-05 decision 4): every dim LED, one pulse */
        uint32_t ns = layers_breath(plat_ms());
        if (ns != ui.dim_ns) {
            ui.dim_ns = ns;
            plat_dim_ns(ns);
            dim_calls++;
        }
    }
}

/* FX (plan 05-05): let go with no key pressed and no knob turned meanwhile, it opens SIGNAL, or turns its page; held, it
 * is FX's LAYER on every screen: white key 1 fires a PUMP hit (AC-12: from the STAGE too), and no key plays, presses a
 * step, picks a focus or a type (keys.c, steps.c fx_down). A key or a turn opens nothing at the release. Plan 07-08
 * (M0-UI-02): a hold past FX_HOLD_MS with nothing used opened nothing either, so a slow press did nothing on the
 * panel; now a release within NAV_TAP_MS with nothing used opens SIGNAL (the legend may have flashed up from
 * FX_HOLD_MS); held longer it is a peek at the legend and the screen stays */
static void fx_button(uint32_t btn, uint32_t keys)
{
    int down = (int)(btn >> B_FX & 1u);
    uint32_t now = plat_ms();
    if (!down)
        ui.fx_ign = 0;
    else if (!ui.fx_down && (ui.arp_down || sv.down || ui.fx_ign)) {
        ui.fx_ign = 1;                   /* ARP or SAVE holds its LAYER: FX does nothing until released */
        down = 0;
    }
    if (down && !ui.fx_down) {
        ui.fx_down = 1;
        ui.fx_used = 0;
        ui.fx_t0 = now;
        ui.fx_keys = keys;
        ui.fx_b0 = btn;
    } else if (down) {
        uint32_t pressed = keys & ~ui.fx_keys;
        if (pressed || (btn & ~ui.fx_b0))
            ui.fx_used = 1;              /* a key, or another button (plan 07-08) */
        if (pressed & FX_HIT_KEY) {
            npiq_engine_pump_hit(&eng);
            ui.hits_asked++;
        }
        ui.fx_keys = keys;
    } else if (!down && ui.fx_down) {
        ui.fx_down = 0;
        if (!ui.fx_used && now - ui.fx_t0 < NAV_TAP_MS)
            set_screen(UI_SCREEN_SIGNAL);
    }
    ks.fx_down = ui.fx_down || ui.arp_down || sv.down;
    st.fx_down = ui.fx_down || ui.arp_down || sv.down;
}

/* the repeat window of note value 1/4 >> d at the app's tempo, half-rate samples, rounded: Fs / 2 x 60 / bpm =
 * NPIQ_FS_NUM x 6000 / (2 x NPIQ_FS_DEN x bpm100) = 2 250 000 000 / (17 x bpm100) exactly, in 32 bits (the target has
 * no 64-bit division) */
#define GLITCH_Q_NUM 2250000000u
typedef char glitch_q_exact[(uint64_t)GLITCH_Q_NUM * 2u * NPIQ_FS_DEN == (uint64_t)NPIQ_FS_NUM * 6000u * 17u ? 1 : -1];
static uint32_t glitch_window(uint32_t d)
{
    uint32_t den = 17u * bpm100, q = GLITCH_Q_NUM / den;
    q += 2u * (GLITCH_Q_NUM % den) >= den;
    return q >> d;
}

/* the glitch word from the keys pressed in ARP's LAYER and still held; pushed only when it changes */
static void arp_word(uint32_t pressed)
{
    uint32_t i, best = 0, bi = ARP_NONE, mode, win = 0, w;
    for (i = 0; i < ARP_MODES; i++)
        if ((ui.arp_on >> fx_white[i] & 1u) && ui.arp_seq[i] > best) {
            best = ui.arp_seq[i];
            bi = i;
        }
    if (bi != ARP_NONE && (bi != ui.arp_win || (pressed >> fx_white[bi] & 1u)))
        ui.gcount = (uint8_t)((ui.gcount + 1u) & 15u);   /* a fresh press, or another key wins: a fresh take */
    ui.arp_win = (uint8_t)bi;
    mode = bi == ARP_NONE ? NPIQ_GLITCH_NONE : bi == 0u ? NPIQ_GLITCH_FREEZE : NPIQ_GLITCH_REPEAT;
    if (mode == NPIQ_GLITCH_REPEAT)
        win = glitch_window(bi - 1u);
    w = NPIQ_GLITCH_WORD(win, APP_GLITCH_PRESSURE, mode, ui.arp_on >> fx_white[ARP_REV] & 1u,
                         ui.arp_on >> fx_white[ARP_HALF] & 1u, ui.gcount);
    if (NPIQ_GLITCH_MODE(w) == NPIQ_GLITCH_NONE && !(w & (NPIQ_GLITCH_REV | NPIQ_GLITCH_HALF)))
        w = NPIQ_GLITCH_WORD(0u, 0u, 0u, 0u, 0u, ui.gcount);   /* none (G6) */
    if (w != ui.gword) {
        ui.gword = w;
        ui.glitch_win = win;
        npiq_glitch_push(&eng, w);
    }
}

/* ARP (plan 06-03): held, with FX's hold rules, it is ARP's LAYER on every screen: white keys 1-8 build the TAPE's
 * glitch word (decision 3), no key plays, presses a step, picks a focus or a type; black keys do nothing. A tap does
 * nothing. The release pushes none, keys held or not. Pressed while FX, REC or SEL holds, it is ignored until released */
static void arp_button(uint32_t btn, uint32_t keys, int sel)
{
    int down = (int)(btn >> B_ARP & 1u);
    uint32_t i, pressed, white = 0;
    for (i = 0; i < ARP_KEYS; i++)
        white |= 1u << fx_white[i];
    if (!down) {
        ui.arp_ign = 0;
        if (ui.arp_down) {
            ui.arp_down = 0;
            ui.arp_on = 0;
            ui.arp_win = ARP_NONE;
            arp_word(0);                 /* none */
        }
        return;
    }
    if (!ui.arp_down) {
        if (ui.arp_ign || ui.fx_down || ui.fx_ign || ks.rec_down || sel || sv.down) {
            ui.arp_ign = 1;              /* another LAYER holds */
            return;
        }
        ui.arp_down = 1;
        ui.arp_keys = keys;              /* keys already down are not the LAYER's */
        ui.arp_on = 0;
        ui.arp_win = ARP_NONE;
        for (i = 0; i < ARP_MODES; i++)
            ui.arp_seq[i] = 0;
        return;
    }
    pressed = keys & ~ui.arp_keys & white;
    for (i = 0; i < ARP_MODES; i++)
        if (pressed >> fx_white[i] & 1u)
            ui.arp_seq[i] = ++ui.arp_clock;
    ui.arp_on = (ui.arp_on | pressed) & keys;
    ui.arp_keys = keys;
    arp_word(pressed);
}

/* HOME (plan 07-05 AC-4): at the release it goes to the STAGE; held HOLD_MS, the help shows meanwhile (layer_frame).
 * Plan 07-08 (M0-UI-02): a release after HOLD_MS went nowhere, so a slow press on the panel did nothing; now a release
 * within NAV_TAP_MS goes to the STAGE (the help may have flashed up), unless a knob or encoder was turned meanwhile.
 * Pressed while a LAYER holds, it is ignored until let go. While it is held, every other button and key pressed is
 * ignored until let go (the knobs and encoders still work). Returns 1 for a tap */
static int home_frame(uint32_t raw, uint32_t rawk, uint32_t now)
{
    int hd, tap = 0;
    ui.mask_b &= raw;                    /* let go: heard again */
    ui.mask_k &= rawk;
    hd = (int)((raw & ~ui.mask_b) >> B_HOME & 1u);   /* (plan 07-06: HOME masked by the opening's skip) */
    if (hd && ui.home == HOME_UP) {
        if (ui.lay_btn != LAY_NONE)
            ui.home = HOME_IGN;
        else {
            ui.home = HOME_HELD;
            ui.home_turned = 0;
            ui.home_t0 = now;
            ui.home_b0 = raw;
            ui.home_k0 = rawk;
        }
    } else if (!hd && ui.home != HOME_UP) {
        tap = ui.home == HOME_HELD && !ui.home_turned && now - ui.home_t0 < NAV_TAP_MS;
        ui.home = HOME_UP;
    }
    if (ui.home == HOME_HELD) {
        ui.mask_b |= raw & ~ui.home_b0 & ~(1u << B_HOME);
        ui.mask_k |= rawk & ~ui.home_k0;
    }
    return tap;
}

static int layer_active(uint32_t b, int sel)   /* b: lay_btn's 1 + the button */
{
    b--;                                 /* (lay_btn's 1 + the button) */
    return b == B_ARP ? ui.arp_down : b == B_SAVE ? sv.down : b == B_FX ? ui.fx_down : b == B_REC ? ks.rec_down :
           sel;
}

/* the LAYER that holds (one at a time: the first one down; an ignored button never holds) and the overlay: its
 * legend from HOLD_MS held, the help from HOME held HOLD_MS; bands 1-4 redrawn on any change (the screen's own back
 * from the current model at the hide: plan 07-05 AC-1) */
static void layer_frame(uint32_t btn, uint32_t keys, int sel, uint32_t now)
{
    static const uint8_t order[5] = { B_ARP, B_SAVE, B_FX, B_REC, B_SEL };
    uint8_t ovl = UI_OVL_NONE;
    const ui_block *blk = 0;
    uint16_t hi = 0;
    uint32_t i;
    if (ui.lay_btn != LAY_NONE && !layer_active(ui.lay_btn, sel))
        ui.lay_btn = LAY_NONE;
    for (i = 0; i < 5u && ui.lay_btn == LAY_NONE; i++)
        if (layer_active(order[i] + 1u, sel)) {
            ui.lay_btn = (uint8_t)(order[i] + 1u);
            ui.lay_t0 = now;
            ui.lay_used = 0;
            ui.lay_turned = 0;
        }
    if (ui.lay_btn != LAY_NONE && (keys & ~ui.keys))
        ui.lay_used = 1;
    i = ui.lay_btn - 1u;
    ui.lay_state = (uint8_t)(ui.lay_btn == LAY_NONE ? LAYER_NONE : i == B_ARP ? LAYER_ARP :
                             i == B_SAVE ? ((btn >> B_REC & 1u) ? LAYER_COPY : LAYER_SAVE) :
                             i == B_FX ? LAYER_FX :
                             i == B_REC ? (st.mode == STEPS_MODE_KEYS ? LAYER_REC_KEYS : LAYER_REC_STEPS) :
                             (st.mode == STEPS_MODE_KEYS ? LAYER_SEL_KEYS : LAYER_SEL_STEPS));
    if (ui.lay_btn != LAY_NONE && now - ui.lay_t0 >= HOLD_MS && !ui.lay_turned) {
        layer_now n;
        n.held = keys;
        n.slot = sv.slot;
        n.focus = ui.m.focus;
        n.mutes = scn_near()->mutes;
        n.type = st.type;
        ovl = UI_OVL_LEGEND;
        blk = layers_get((enum layer_state)ui.lay_state);
        hi = layers_hi((enum layer_state)ui.lay_state, &n);
    } else if (ui.home == HOME_HELD && now - ui.home_t0 >= HOLD_MS) {
        uint32_t s = ui.m.screen;
        ovl = UI_OVL_HELP;
        blk = layers_help(s, s == UI_SCREEN_TIME ? ui.tpage : s == UI_SCREEN_PITCH ? ui.ppage :
                             s == UI_SCREEN_SOUND ? ui.spage : s == UI_SCREEN_SIGNAL ? ui.gpage : ui.stpage);
    }
    if (ovl != ui.m.ovl || blk != ui.m.blk || hi != ui.m.hi) {
        ui.m.ovl = ovl;
        ui.m.blk = blk;
        ui.m.hi = hi;
        ui.dirty |= 0x1Eu;
#ifdef PLAT_HOST
        led_ev = 1;                      /* (ledlog: the legend came or went, a hold's 300 ms: the user's own act) */
#endif
    }
}

static void input(void)
{
    uint32_t raw = plat_buttons(), rawk = plat_keys(), now = plat_ms();
    int home_tap = home_frame(raw, rawk, now);
    uint32_t btn = raw & ~ui.mask_b, down = btn & ~ui.btn;
    int turned = 0;
    int sel = (int)(btn >> B_SEL & 1u), f = ui.m.focus, e, k;
    uint8_t len[UI_TRACKS], nf = (uint8_t)f;
    uint32_t keys = rawk & ~ui.mask_k;
    int holding;

    arp_button(btn, keys, sel);   /* ARP: its LAYER first, so SEL, FX and REC see it */
    if (ui.arp_down)
        sel = 0;                         /* one LAYER at a time: SEL held meanwhile does nothing */
    save_button(btn, keys, sel);  /* SAVE: a tap, or its LAYER (plan 07-02) */
    if (sv.down)
        sel = 0;

    /* PLAY toggles the transport (one word; the render takes it at its next block start) */
    if (down >> B_PLAY & 1u) {           /* decision 4 (07-04): STOP always stops; PLAY ignored while F8 runs */
        if (eng.play_req) {
            clockin_panel_stop(&cin);
            npiq_transport(&eng, 0);
        } else if (clock_int() || clockin_panel_play(&cin, midi_now()))
            npiq_transport(&eng, 1);
    }
    /* GLO: SETUP, or back from it (plan 07-06) */
    if (down >> B_GLO & 1u) {
        if (ui.m.screen == UI_SCREEN_SETUP)
            setup_back();
        else
            setup_open();
    }
    /* ENV: TIME; HOME: the STAGE (plan 03-06) */
    if (down >> B_ENV & 1u)
        set_screen(UI_SCREEN_TIME);
    if (home_tap)                        /* HOME: at a tap's release (plan 07-05: held, the help) */
        set_screen(UI_SCREEN_STAGE);
    /* LFO: PITCH (plan 04-07); SEL + LFO on PITCH: the focus TRACK back to its patch's pitch */
    if (down >> B_LFO & 1u) {
        if (sel && ui.m.screen == UI_SCREEN_PITCH)
            pitch_to_patch(f);
        else
            set_screen(UI_SCREEN_PITCH);
    }
    /* EDIT: SOUND (plan 04-08), EDIT again its page; SEL + EDIT on SOUND: the focus TRACK back to its factory patch,
     * with focus TAPE an erase (plan 06-01: taken at a chunk start once the TAPE has faded out) */
    if (down >> B_EDIT & 1u) {
        if (sel && ui.m.screen == UI_SCREEN_SOUND && f == (int)NPIQ_TRACK_TAPE) {
            npiq_engine_tape_erase(&eng);
            tape_erases++;
        } else if (sel && ui.m.screen == UI_SCREEN_SOUND)
            sound_to_factory(f);
        else
            set_screen(UI_SCREEN_SOUND);
    }
    if (ui.m.screen == UI_SCREEN_SOUND && (uint8_t)sel != ui.ssel) {   /* SEL held: the knob row shows its LAYER */
        ui.ssel = (uint8_t)sel;
        ui.m.edit = -1;
        ui.dirty |= 1u;
    }
    if (ui.m.screen == UI_SCREEN_SIGNAL && (uint8_t)sel != ui.gsel) {  /* likewise on SIGNAL (plan 05-05) */
        ui.gsel = (uint8_t)sel;
        ui.m.edit = -1;
        ui.dirty |= 1u;
    }
    fx_button(btn, keys);         /* FX: SIGNAL, or its LAYER (before the keys are read below) */

    /* SEQ toggles KEYS / STEPS. REC: a tap arms recording (keys.c), a hold is the LAYER (REC + a key in STEPS clears a
     * lock; in KEYS the keys play nothing while REC is down) */
    if (down >> B_SEQ & 1u) {
        steps_toggle_mode(&st);
        steps_changed();
    }
    if (!(btn >> B_REC & 1u))
        ui.rec_ign = 0;
    else if ((ui.arp_down || sv.down) && !ks.rec_down)
        ui.rec_ign = 1;                  /* ARP or SAVE holds the LAYER: REC does nothing until released (under SAVE
                                          * it is the copy's modifier, read by save_button) */
    if (keys_rec(&ks, (int)((btn >> B_REC & 1u) && !ui.rec_ign), plat_ms(), keys) && f == (int)NPIQ_TRACK_TAPE) {
        ks.armed ^= 1u;                  /* focus TAPE (plan 06-01): the tap arms the TAPE, never the notes */
        npiq_engine_tape_arm(&eng, tape.rec_req == 0u);
    }
    if ((int)ui.m.rec != rec_shown()) {  /* the status band's rec pictogram, red while armed (the focus's) */
        ui.m.rec = (uint8_t)rec_shown();
        ui.dirty |= 1u << 5;
    }
    /* KEYS (keys.c): new presses play the focus TRACK; SEL + OP1-OP4 picks the focus. A full queue drops a note-on;
     * a key-up waits and goes first next frame (RT-03, plan 07-07) */
    keys_up_retry();
    if (st.mode == STEPS_MODE_KEYS) {
        npiq_note notes[STEPS_PAGE];
        uint32_t i, n = keys_press(&ks, keys, sel, &nf, notes, STEPS_PAGE);
        for (i = 0; i < n; i++)
            if (keys_push(&notes[i]) != 0)
                continue;
            else if (notes[i].track == NPIQ_TRACK_TAPE && notes[i].vel)   /* MIDI out (plan 07-03): its note on */
                midi_tape_req = ((midi_tape_req >> 16) + 1u) << 16 | (uint32_t)notes[i].vel << 8 |
                                ((notes[i].note - KEYS_TAPE_BASE) & 7u);
        if (ui.m.screen != UI_SCREEN_SETUP && ((down >> B_OCTDN & 1u) || (down >> B_OCTUP & 1u))) {
            (void)keys_octave(&ks, (down >> B_OCTUP & 1u) ? 1 : -1);
            show_edit(2, ks.octave, UI_S_OCT);
        }
    } else {
        npiq_note ups[STEPS_PAGE];       /* leaving KEYS: every held note gets its key-up (plan 04-03) */
        uint32_t i, n = keys_release(&ks, ups, STEPS_PAGE);
        for (i = 0; i < n; i++)
            (void)keys_push(&ups[i]);
        keys_sync(&ks, keys);            /* back in KEYS, a key still held from STEPS plays nothing */
    }
    /* STEPS (steps.c): the keys, OCT-/OCT+ and the black keys */
    for (k = 0; k < UI_TRACKS; k++)
        len[k] = (uint8_t)cur_length(k);
    if (steps_keys(&st, keys, (int)(btn >> B_REC & 1u), &nf, len))
        steps_changed();
    if (st.scene_req) {                  /* OP5 / OP6 in STEPS: SCENE A / B whole (plan 07-01) */
        sv.own_gesture = 1;              /* plan 07-02: a SCENE pick is a gesture of its own (one undo) */
        morph = st.scene_req == 2u ? (uint8_t)NPIQ_SCENE_MORPH_MAX : 0u;
        st.scene_req = 0;
        scn_changed();
    }
    if (st.mute_req | ks.mute_req) {     /* REC + OP1-OP4 (KEYS, STEPS): the nearest SCENE's mutes */
        scn_near()->mutes ^= (uint8_t)(st.mute_req ^ ks.mute_req);
        st.mute_req = ks.mute_req = 0;
        scn_changed();
    }
    if (nf != f)
        set_focus(f = nf);
    if (ui.m.screen == UI_SCREEN_SETUP) {   /* plan 07-06: OCT- back, OCT+ the row changes (HANDOFF 5.5.5) */
        if (down >> B_OCTDN & 1u)
            setup_back();
        else if (down >> B_OCTUP & 1u)
            setup_change(1, sel, 1);
    } else if (st.mode == STEPS_MODE_STEPS && ((down >> B_OCTDN & 1u) || (down >> B_OCTUP & 1u)))
        if (steps_page(&st, (down >> B_OCTUP & 1u) ? 1 : -1, len[f]))
            steps_changed();
    {
        uint8_t page = st.page;
        steps_fit(&st, len[f]);          /* a length cut */
        if (page != st.page)
            steps_changed();
    }
    holding = st.mode == STEPS_MODE_STEPS && st.held >= 0;

    /* the three left encoders: the focus TRACK's three DEVIATIONS; with SEL held, the printed meaning (HANDOFF 5.5.5);
     * a held step takes SELECT as its time lock */
    if ((e = plat_enc(EN_SELECT)) != 0) {
        ui.lay_turned = 1, turned = 1;
        if (ui.m.screen == UI_SCREEN_SETUP)
            setup_cursor(e);             /* plan 07-06: the cursor */
        else if (sel)
            set_focus(f = (f + e % UI_TRACKS + UI_TRACKS) % UI_TRACKS);
        else if (!(holding && held_turn(STEPS_KNOB_LOCK, e)))
            knob(0, f, e);
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        ui.lay_turned = 1, turned = 1;
        if (holding)
            (void)steps_turn(&st, shown(), -1, e);   /* a turn: no toggle at the release */
        if (!sel && (f == (int)NPIQ_TRACK_FM || f == (int)NPIQ_TRACK_CLOUD)) {   /* KIT, TAPE: nothing (07-01) */
            npiq_scene *s = scn_near();  /* the PITCH DEVIATION, 1 cent a detent, the nearest SCENE's */
            s->cents[f] = (int8_t)clampi(s->cents[f] + e, -NPIQ_PITCH_CENTS_MAX, NPIQ_PITCH_CENTS_MAX);
            scn_changed();
        }
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {
        ui.lay_turned = 1, turned = 1;
        if (sel && f == NPIQ_TRACK_FM) { /* SEL + ALGORITHM on FM: the printed "sound", a factory patch (plan 04-03) */
            uint32_t p = (eng.fm_patch_req + (uint32_t)(e % (int)NPIQ_FM_FACTORY + (int)NPIQ_FM_FACTORY)) %
                         NPIQ_FM_FACTORY;
            npiq_fm_patch_select(&eng, p);
            if (cur_fm_sound()->own || cur_fm_sound()->factory != p)
                sound_to_factory(f);     /* plan 04-08: the block drops its patch and records the factory one */
            show_edit(0, (int)p, UI_S_FMP_OFF + (int)p);
        } else if (sel && f == NPIQ_TRACK_CLOUD) { /* SEL + ALGORITHM on CLOUD: its factory patch (plan 04-06) */
            uint32_t p = (eng.cloud_patch_req + (uint32_t)(e % (int)NPIQ_CLOUD_FACTORY + (int)NPIQ_CLOUD_FACTORY)) %
                         NPIQ_CLOUD_FACTORY;
            npiq_cloud_patch_select(&eng, p);
            if (cur_cloud_sound()->own || cur_cloud_sound()->factory != p)
                sound_to_factory(f);
            show_edit(0, (int)p, UI_S_CLP_OFF + (int)p);
        } else if (sel) {                /* SEL + ALGORITHM: the printed "sound", the KIT's focus instrument */
            steps_inst(&st, e);
            show_edit(0, st.inst + 1, UI_S_KICK + st.inst);
            steps_changed();             /* on TIME: the focus band moves to the instrument's group */
        } else {
            if (holding)
                (void)steps_turn(&st, shown(), -1, e);
            wear_turn(e);                /* the SIGNAL DEVIATION: the master WEAR macro (plan 05-05) */
            if (ui.m.screen == UI_SCREEN_SIGNAL)
                ui.dirty |= 0x11u;
        }
    }
    holding = st.mode == STEPS_MODE_STEPS && st.held >= 0;

    /* KNOB 1-4 on the STAGE: DRAG, JITTER, length, div of the focus TRACK; on TIME: DRAG, JITTER, chance, RICOCHET
     * count of the KIT's focus instrument (or of the TRACK); a held step that is on: lock, chance, -, - */
    for (k = 0; k < 4; k++) {
        if ((e = plat_enc(EN_K1 + k)) == 0)
            continue;
        ui.lay_turned = 1, turned = 1;
        if (ui.m.screen == UI_SCREEN_SETUP) {   /* plan 07-06: KNOB 1 the row; KNOB 2-4 nothing */
            if (k == 0)
                setup_change(e, sel, 0);
            continue;
        }
        if (holding) {
            if (held_turn(k == 0 ? STEPS_KNOB_LOCK : k == 1 ? STEPS_KNOB_CHANCE : -1, e))
                continue;
            if (steps_held_on(&st, shown()))
                continue;                /* KNOB 3-4: nothing while a step is held */
        }
        if (ui.m.screen == UI_SCREEN_TIME)
            time_knob(k, ui.m.focus, st.inst, e);
        else if (ui.m.screen == UI_SCREEN_PITCH)
            pitch_knob(k, ui.m.focus, sel, e);
        else if (ui.m.screen == UI_SCREEN_SOUND)
            sound_knob(k, ui.m.focus, sel, e);
        else if (ui.m.screen == UI_SCREEN_SIGNAL)
            signal_knob(k, ui.m.focus, sel, e);
        else if (ui.stpage == 2u) {      /* the STAGE's page 2 (plan 07-01): KNOB 1 the morph, 1 % a detent */
            if (k == 0) {
                morph = (uint8_t)clampi((int)morph + e, 0, (int)NPIQ_SCENE_MORPH_MAX);
                scn_changed();
                show_edit(0, morph, UI_S_PCT);
            } else if (k == 1) {         /* KNOB 2 the tempo (plan 07-06 decision 1): 1 BPM a detent, 0.1 with SEL */
                if (tempo_set((int32_t)bpm100 + e * (sel ? 10 : 100), 1))
                    show_edit(1, (int)((bpm100 + 50u) / 100u), UI_S_BPM);
            }
        } else
            knob(k, ui.m.focus, e);
    }
    if (ui.m.edit >= 0 && plat_ms() - ui.edit_at >= EDIT_HOLD_MS) {
        ui.m.edit = -1;                  /* back to the labels */
        ui.dirty |= 1u;
    }
#ifdef PLAT_HOST
    {                                    /* host checks (ledlog): a button, a key or an encoder moved this frame */
        static uint32_t raw0, rawk0;
        led_ev |= raw != raw0 || rawk != rawk0 || turned;   /* (kept to the frame's line: input() runs each ms) */
        raw0 = raw, rawk0 = rawk;
    }
#else
    (void)turned;
#endif
    if (turned) {                        /* plan 07-08: a turn under HOME or FX keeps the screen at their release */
        if (ui.home == HOME_HELD)
            ui.home_turned = 1;
        if (ui.fx_down)
            ui.fx_used = 1;
    }
    layer_frame(btn, keys, sel, now);
    ui.btn = btn;
    ui.keys = keys;
}

/* after the handover: a refused lock shows "full"; the labels, the red state and the lights follow */
static void after_handover(void)
{
    {                                    /* the SCENES (plan 07-01): the status band's letter and mutes, the bar */
        uint8_t b = (uint8_t)npiq_scene_near_b(morph), mm = (uint8_t)scn_mutes();
        if (mm != ui.m.mute_mask)
            lanes_all();                 /* a muted LANE's points */
        if (b != ui.m.scene_b || mm != ui.m.mute_mask) {
            ui.m.scene_b = b;
            ui.m.mute_mask = mm;
            ui.dirty |= 1u << 5;
        }
        if (morph != ui.m.morph) {
            ui.m.morph = morph;
            if (ui.m.screen == UI_SCREEN_STAGE && ui.stpage == 2u)
                ui.dirty |= 1u;
        }
    }
    if (st.full != full_seen) {
        full_seen = st.full;
        full_until = plat_ms() + EDIT_HOLD_MS;
        if (!full_until)
            full_until = 1;
        ui.m.edit = -1;
        ui.dirty |= 1u;
    }
    labels();
    lights(ui.btn);
}

/* the stamps of the notes the render took: armed and playing, each becomes a recorded step (steps.c), applied at this
 * frame's handover */
static void stamps(void)
{
    npiq_note_stamp s;
    while (npiq_note_taken(&eng, &s))
        if (keys_stamp(&ks, &st, &s)) {
            rec_last = s;
            steps_changed();
        }
}

#ifdef PLAT_HOST
/* host checks (plan 03-06): each instrument's hits and largest |DEVIATION| since a snapshot (expect hitsnap / devsnap) */
static uint32_t hit_snap[NPIQ_KIT_INSTR];
static int32_t dev_max[NPIQ_KIT_INSTR];
static void observe(void)
{
    int i;
    for (i = 0; i < (int)NPIQ_KIT_INSTR; i++) {
        int32_t d = eng.inst_dev[i] < 0 ? -eng.inst_dev[i] : eng.inst_dev[i];
        if (d > dev_max[i])
            dev_max[i] = d;
    }
}
#else
#define observe() ((void)0)
#endif

/* ------------------------------------------------------------------- MIDI --- */
/* plan 07-03, docs/MIDI.md. Out: the render's tap (core/) -> midi_take after each render call (app_render, the audio
 * context) -> the ring -> app_tick_fast (10 kHz) -> plat_midi_rt, at each packet's due time; CC out from the main
 * loop (plat_midi_send), once a frame for each mapped value the panel changed. In: the main loop, MIDI_IN_MAX
 * messages a frame from USB and the TRS jack: notes on channels 1-4 play their TRACK as the KEYS do (recorded when
 * armed), CCs edit the nearest SCENE as the knobs do, PC 0-7 loads slot 1-8. Nothing that came in goes back out */
static uint32_t midi_now(void)
{
#ifdef PLAT_HOST
    return plat_ms() * MIDI_TICKS_PER_MS;   /* the simulator's time (its plat_ticks24 is the machine's clock) */
#else
    return plat_ticks24();
#endif
}

/* the audio context, after each render call of n frames that started at t24 */
static void midi_after_render(uint32_t t24, uint32_t n)
{
    uint32_t q = midi_tape_req;
    if (q >> 16 != midi_tape_seen >> 16) {   /* a panel TAPE key: the render took it at frame 0 (key_req) */
        midi_tape_seen = q;
        if (mtap.n < mtap.cap - mtap.keep) {
            uint32_t i;
            for (i = mtap.n; i > 0u; i--)
                mtap_e[i] = mtap_e[i - 1u];
            mtap_e[0].frame = 0;
            mtap_e[0].kind = (uint8_t)(NPIQ_TRACK_TAPE | NPIQ_MIDI_ON);
            mtap_e[0].note = (uint8_t)(KEYS_TAPE_BASE + (q & 7u));
            mtap_e[0].vel = (uint8_t)(q >> 8);
            mtap_e[0].semis = 0;
            mtap.n++;
        }
    }
    if (midi_off_rt) {                   /* SETUP's midi off (plan 07-06, audit M2): an empty tap and the transport */
        npiq_midi_tap none = mtap;       /* seen as stopped, so what is owed (offs, Stop) leaves and nothing new */
        none.n = 0;
        midi_take(&mo, &none, t24, n, 0);
    } else
        midi_take(&mo, &mtap, t24, n, (int)eng.playing);
}

void app_tick_fast(void)
{
    uint32_t pkt, k, now = midi_now();
    if (perf_in_render)
        perf_nested = perf_nested + 1u;  /* plan 08-01: a tick inside the render's time */
    for (k = 0; k < MIDI_TICK_MAX && midi_peek(&mo, now, &pkt); k++) {
        uint32_t due = mo.ring[mo.r & (MIDI_RING - 1u)].due;
        if (now - due > MIDI_TICKS_PER_MS)
            perf_midi_late++;            /* plan 08-01: out over 1 ms after its time */
#ifdef PLAT_HOST
        if (perf_mlog)
            printf("mo %u %08X\n", (unsigned)due, (unsigned)pkt);
#endif
        if (!midi_listen)
            midi_tick_dropped++;         /* nobody listens: due packets go (AC-9) */
        else if (!plat_midi_rt(pkt)) {
            midi_rt_full++;              /* 8 waiting: this one again at the next tick */
            break;
        }
        midi_pop(&mo);
    }
}

/* the mapped values: DRAG 0-3, JITTER 4-7, cents 8-9 (FM, CLOUD), mute 10-13, the KIT instruments' DRAG 14-21 and
 * JITTER 22-29, WEAR 30, morph 31 */
static midi_cc_target midi_cc_at(uint32_t i)
{
    midi_cc_target t;
    t.track = 0;
    t.inst = 0;
    if (i < 4u)
        t.kind = MIDI_CC_DRAG, t.track = (uint8_t)i;
    else if (i < 8u)
        t.kind = MIDI_CC_JITTER, t.track = (uint8_t)(i - 4u);
    else if (i < 10u)
        t.kind = MIDI_CC_CENTS, t.track = (uint8_t)(i - 7u);
    else if (i < 14u)
        t.kind = MIDI_CC_MUTE, t.track = (uint8_t)(i - 10u);
    else if (i < 22u)
        t.kind = MIDI_CC_IDRAG, t.inst = (uint8_t)(i - 14u);
    else if (i < 30u)
        t.kind = MIDI_CC_IJITTER, t.inst = (uint8_t)(i - 22u);
    else
        t.kind = i == 30u ? MIDI_CC_WEAR : MIDI_CC_MORPH;
    return t;
}

static int midi_cc_index(const midi_cc_target *t)
{
    switch (t->kind) {
    case MIDI_CC_DRAG: return t->track;
    case MIDI_CC_JITTER: return 4 + t->track;
    case MIDI_CC_CENTS: return 7 + t->track;
    case MIDI_CC_MUTE: return 10 + t->track;
    case MIDI_CC_IDRAG: return 14 + t->inst;
    case MIDI_CC_IJITTER: return 22 + t->inst;
    case MIDI_CC_WEAR: return 30;
    case MIDI_CC_MORPH: return 31;
    default: return -1;
    }
}

static int kit_reach10(void)
{
    return drag_reach10(view(), NPIQ_TRACK_KIT, clampi(view()->trk[NPIQ_TRACK_KIT].div, 0, NPIQ_DIVS - 1));
}

/* a mapped value as the controls show it, 0..127 */
static uint32_t midi_cc_value(uint32_t i)
{
    midi_cc_target t = midi_cc_at(i);
    int f = t.track;
    switch (t.kind) {
    case MIDI_CC_DRAG: return midi_centre_out(cur_drag10(f), drag_reach10(view(), f, cur_div(f)));
    case MIDI_CC_JITTER: return midi_span_out((uint32_t)cur_jitter(f), JITTER_MAX);
    case MIDI_CC_CENTS: return midi_centre_out(scn_near()->cents[f], NPIQ_PITCH_CENTS_MAX);
    case MIDI_CC_MUTE: return (scn_mutes() >> f & 1u) ? 127u : 0u;
    case MIDI_CC_IDRAG: return midi_centre_out(cur_idrag10(t.inst), kit_reach10());
    case MIDI_CC_IJITTER: return midi_span_out((uint32_t)cur_ijitter(t.inst), JITTER_MAX);
    case MIDI_CC_WEAR: return midi_span_out(scn_near()->wear, NPIQ_WEAR_MAX);
    default: return midi_span_out(morph, NPIQ_SCENE_MORPH_MAX);
    }
}

/* a CC taken in: the nearest SCENE (or the morph) as the knob would leave it, with the knob's clamps */
static void midi_cc_apply(const midi_cc_target *t, uint32_t v)
{
    npiq_scene *s = scn_near();
    int f = t->track, r, lo, hi, i;
    switch (t->kind) {
    case MIDI_CC_DRAG:
        r = drag_reach10(view(), f, cur_div(f));
        s->drag10[f] = (int16_t)clampi((int)midi_centre_in(v, r), -r, r);
        break;
    case MIDI_CC_JITTER:
        s->jitter[f] = (uint8_t)midi_span_in(v, JITTER_MAX);
        break;
    case MIDI_CC_CENTS:
        s->cents[f] = (int8_t)midi_centre_in(v, NPIQ_PITCH_CENTS_MAX);
        break;
    case MIDI_CC_MUTE:
        s->mutes = (uint8_t)(v >= 64u ? s->mutes | (1u << f) : s->mutes & ~(1u << f));
        break;
    case MIDI_CC_IDRAG:
        idrag_range(view(), cur_drag10(NPIQ_TRACK_KIT), &lo, &hi);
        s->kit_drag10[t->inst] = (int16_t)clampi((int)midi_centre_in(v, kit_reach10()), lo, hi);
        break;
    case MIDI_CC_IJITTER:
        s->kit_jitter[t->inst] = (uint8_t)midi_span_in(v, JITTER_MAX);
        break;
    case MIDI_CC_WEAR:
        s->wear = (uint8_t)midi_span_in(v, NPIQ_WEAR_MAX);
        break;
    case MIDI_CC_MORPH:
        morph = (uint8_t)midi_span_in(v, NPIQ_SCENE_MORPH_MAX);
        break;
    default:
        return;
    }
    scn_changed();
    if ((i = midi_cc_index(t)) >= 0)
        mid.cc_sent[i] = (uint8_t)midi_cc_value((uint32_t)i);   /* taken in: never sent back */
}

/* a note off MIDI in owes the FM or the CLOUD (k 0, 1); 1 if the live queue took it */
static int midi_off_push(uint32_t k, uint32_t note)
{
    npiq_note n;
    n.track = (uint8_t)(k + 1u);
    n.inst = 0;
    n.note = (uint8_t)note;
    n.vel = 0;
    n.id = keys_id(&ks) | NPIQ_MIDI_ID_EXT;
    if (LIVE_PUSH(&n) != 0) {
        mid.off_wait[k][note >> 5] |= 1u << (note & 31u);   /* kept, again next frame (AC-9) */
        return 0;
    }
    mid.off_wait[k][note >> 5] &= ~(1u << (note & 31u));
    mid.held[k][note >> 5] &= ~(1u << (note & 31u));
    return 1;
}

static void midi_note_in(const midi_in_msg *m)
{
    npiq_note n;
    uint32_t t = m->ch, on = m->kind == MIDI_IN_ON;
    if (t >= UI_TRACKS) {
        mid.ignored++;
        return;
    }
    if (t == NPIQ_TRACK_FM || t == NPIQ_TRACK_CLOUD) {
        uint32_t k = t - 1u, bit = 1u << (m->a & 31u);
        if (!on) {
            if (mid.held[k][m->a >> 5] & bit)
                (void)midi_off_push(k, m->a);
            else
                mid.ignored++;           /* not held by MIDI in (a key's, or none) */
            return;
        }
        mid.off_wait[k][m->a >> 5] &= ~bit;   /* a new on: its old off is the retrigger's */
    } else if (!on)
        return;                          /* the KIT and the TAPE: no note off */
    n.track = (uint8_t)t;
    n.inst = 0;
    n.note = m->a;
    n.vel = m->b;
    if (t == NPIQ_TRACK_KIT) {
        int i = midi_kit_inst(m->a);
        if (i < 0) {
            mid.ignored++;
            return;
        }
        n.inst = (uint8_t)i;
        n.note = 60;
    } else if (t == NPIQ_TRACK_TAPE) {
        if (m->a < MIDI_TAPE_NOTE0 || m->a >= MIDI_TAPE_NOTE0 + 8u) {
            mid.ignored++;
            return;
        }
        n.note = (uint8_t)(KEYS_TAPE_BASE + (m->a - MIDI_TAPE_NOTE0));
    }
    n.id = keys_id(&ks) | NPIQ_MIDI_ID_EXT;
    if (LIVE_PUSH(&n) != 0) {
        mid.refused++;
        notes_full++;
        return;
    }
    mid.notes++;
    if (t == NPIQ_TRACK_FM || t == NPIQ_TRACK_CLOUD) {
        mid.held[t - 1u][m->a >> 5] |= 1u << (m->a & 31u);
        up_wait[t - 1u][m->a >> 5] &= ~(1u << (m->a & 31u));   /* a KEYS key-up waiting would end MIDI in's note
                                                                 * (core/ releases by note): MIDI in owns it now
                                                                 * (RT-02 of 07-07's review) */
    }
}

/* CC 123 on a TRACK's channel: the notes MIDI in holds on it, off */
static void midi_release(uint32_t t)
{
    uint32_t k, note;
    if (t != NPIQ_TRACK_FM && t != NPIQ_TRACK_CLOUD)
        return;
    k = t - 1u;
    for (note = 0; note < 128u; note++)
        if (mid.held[k][note >> 5] >> (note & 31u) & 1u)
            (void)midi_off_push(k, note);
}

static void midi_cc_queue(const midi_in_msg *m)
{
    midi_cc_target t = midi_cc_of(m->ch, m->a);
    uint32_t i;
    typedef char cc_mask_fits[MIDI_CC_N <= 32u ? 1 : -1];
    if (t.kind == MIDI_CC_NONE) {
        mid.cc_unmapped++;
        return;
    }
    mid.cc++;
    if (t.kind == MIDI_CC_ALLOFF) {
        midi_release(t.track);
        return;
    }
    i = (uint32_t)midi_cc_index(&t);     /* a flood: the last value of each (S4) */
    mid.pend[i] = m->b;
    mid.pend_mask |= 1u << i;
}

/* an F8's time on the render's line: plat_midi_in_t24 (the device, fm1.toml midi_stamp); the simulator's MIDI clock
 * is its millisecond (midi_now), so its messages are stamped with it */
static uint32_t clock_stamp(void)
{
#ifdef PLAT_HOST
    return midi_now();
#else
    return plat_midi_in_t24();
#endif
}

/* the TAPE's source (plan 07-04, decision 6), once a frame: on, the route first, then the core's source (a render
 * that finds no input yet records silence, counted); off in two steps (audit M6): the core's source to bus (the
 * monitor and the record ramp out over 64 frames), the route off once two blocks have rendered and the ramp is done */
static void usb_frame(void)
{
    uint32_t fr = *(volatile uint32_t *)&cin.frames;
    if (usb_src_want && !usb_route_on) {
        plat_usb_audio_route(1);
        usb_route_on = 1;
        usb_off_pend = 0;
        npiq_engine_tape_source(&eng, 1);
    } else if (usb_src_want && usb_off_pend) {   /* back on before the route went off */
        usb_off_pend = 0;
        npiq_engine_tape_source(&eng, 1);
    } else if (!usb_src_want && usb_route_on && !usb_off_pend) {
        npiq_engine_tape_source(&eng, 0);
        usb_off_pend = 1;
        usb_off_at = fr;
    } else if (usb_off_pend && fr - usb_off_at >= 2u * APP_BLOCK &&
               *(volatile float *)&tape.src_a == 0.0f && *(volatile uint32_t *)&tape.src_left == 0u) {
        usb_route_on = 0;                /* the render reads it no more from its next call */
        usb_off_pend = 0;
        plat_usb_audio_route(0);
    }
}

/* the status band's clock (AC-6): the source, locked, lost or set aside; and the tempo shown */
static void status_clock_frame(void)
{
    uint32_t st = clockin_state(&cin), src = clockin_source(&cin), c, lk, b = (bpm100 + 50u) / 100u;
    c = st == CI_ST_LOST ? UI_CLOCK_LOST : st == CI_ST_IGNORED ? UI_CLOCK_EXT
        : src == CI_SRC_TRS ? UI_CLOCK_TRS : src == CI_SRC_USB ? UI_CLOCK_USB : UI_CLOCK_INT;
    if (clock_int())
        c = UI_CLOCK_INT;                /* SETUP's clock int (plan 07-06) */
    lk = c == UI_CLOCK_INT || st == CI_ST_LOCK;
    if (c != ui.m.clock || lk != ui.m.clock_locked || b != ui.m.bpm) {
        ui.m.clock = (uint8_t)c;
        ui.m.clock_locked = (uint8_t)lk;
        ui.m.bpm = (uint16_t)b;
        ui.dirty |= 1u << 5;
    }
}

/* the main loop, after midi_in_frame: the follower's transport and tempo (plan 07-04, decisions 1-5) */
static void clock_frame(void)
{
    uint32_t todo = clockin_take(&cin), b;
    if ((todo & (1u << CI_DO_STOP)) && !clock_int())   /* FC, or FA while playing (its start follows at its F8) */
        npiq_transport(&eng, 0);         /* (midi_take sends the offs and Stop); clock int: the clock moves nothing */         /* the offs and Stop at the transport's stop, as for the panel's (07-03 S1) */
    usb_frame();
    b = clockin_frame(&cin, midi_now(), playing_now());
    if (b && !clock_int()) {             /* clock int (plan 07-06): no tempo from F8 (they are not fed in either) */
        npiq_set_bpm(&eng, b);
        bpm100 = cin.bpm_meas;           /* what the screen and a save see: the measured tempo (audit S5) */
    }
}

/* the main loop, after input(): who listens, MIDI in */
static void midi_in_frame(void)
{
    uint32_t pkt, k, i, link = plat_midi_out_link(), listen = plat_midi_out_room(TO_USB) != 0u;
    int port;
#ifdef PLAT_HOST
    if (midi_deaf)
        listen = 0;                      /* (the script's "midi_deaf 1": as if nobody listened on USB) */
#endif
    if (link != mid.link || (mid.listen && !listen)) {
        mid.link = link;                 /* a new USB connection, or nobody left: nothing is owed any more (AC-9) */
        midi_all_off(&mo);
    }
    if (!mid.listen && listen)
        midi_forget(&mo);                /* back: what was owed meanwhile had its on dropped, owes nothing */
    mid.listen = (uint8_t)listen;
    midi_listen = listen;
    for (k = 0; k < 2u; k++)             /* the offs the live queue refused, again */
        for (i = 0; i < 128u; i++)
            if (mid.off_wait[k][i >> 5] >> (i & 31u) & 1u)
                if (!midi_off_push(k, i))
                    break;
    mid.pend_mask = 0;
    for (k = 0; k < MIDI_IN_MAX && plat_midi_in(&pkt, &port); k++) {
        midi_in_msg m;
        if (port != PORT_USB && port != PORT_TRS) {
            mid.ble++;
            continue;
        }
        m = midi_parse(pkt);
        switch (m.kind) {
        case MIDI_IN_ON:
        case MIDI_IN_OFF:
            midi_note_in(&m);
            break;
        case MIDI_IN_CC:
            midi_cc_queue(&m);
            break;
        case MIDI_IN_PC:
            if (m.a < APP_PROJECTS) {
                mid.pc++;
                load_ask(m.a);           /* the SAVE LAYER's load: its rules (refused while a save waits) */
            } else
                mid.pc_ignored++;
            break;
        case MIDI_IN_RT:
            mid.rt++;
            if (clock_int()) {           /* SETUP's clock int (plan 07-06): counted, ignored */
                HOST_COUNT(clk_int_drops);
                break;
            }
            clockin_rt(&cin, m.a, clock_stamp(), port == PORT_TRS ? CI_SRC_TRS : CI_SRC_USB);
            break;
        case MIDI_IN_SPP:
            if (clock_int()) {
                HOST_COUNT(clk_int_drops);
                break;
            }
            clockin_spp(&cin, (uint32_t)m.a | (uint32_t)m.b << 7, port == PORT_TRS ? CI_SRC_TRS : CI_SRC_USB);
            break;
        default:
            mid.other++;
            break;
        }
    }
    for (i = 0; i < MIDI_CC_N; i++)
        if (mid.pend_mask >> i & 1u) {
            midi_cc_target t = midi_cc_at(i);
            midi_cc_apply(&t, mid.pend[i]);
        }
    if (mid.pend_mask)
        mid.resync = 1;                  /* what a CC in moved (the morph moves every SCENE value): not sent back */
}

/* the main loop, after the handover: a CC for each mapped value the panel changed (TO_USB) */
static void midi_cc_frame(void)
{
    uint32_t i;
    for (i = 0; i < MIDI_CC_N; i++) {
        uint32_t v = midi_cc_value(i), ch, cc;
        midi_cc_target t;
        if (v == mid.cc_sent[i])
            continue;
        if (mid.resync || !mid.listen || midi_off_rt) {   /* after a load, nobody listening, midi off: in step */
            mid.cc_sent[i] = (uint8_t)v;
            continue;
        }
        if (plat_midi_out_room(TO_USB) <= MIDI_CC_ROOM)
            break;                       /* the rest next frame */
        t = midi_cc_at(i);
        midi_cc_number(&t, &ch, &cc);
        plat_midi_send(MIDI_PKT(0xBu, 0xB0u | ch, cc, v), TO_USB);
        mid.cc_sent[i] = (uint8_t)v;
        mid.cc_out++;
    }
    mid.resync = 0;
}

static void midi_init(void)
{
    midi_out_init(&mo);
    mtap.e = mtap_e;
    mtap.cap = MIDI_TAP_CAP;
    mtap.keep = MIDI_TAP_KEEP;
    npiq_engine_midi_tap(&eng, &mtap);
    mid.link = plat_midi_out_link();
    mid.resync = 1;                      /* the boot's values: in step, nothing sent */
}

/* the app's bank to the render, once a frame, when it changed: whole, or not at all while a publish is pending */
static void tuning_handover(void)
{
    if (!tbank_dirty)
        return;
    if (npiq_tuning_publish(&eng, &tbank) != 0) {
        ui.bank_waits++;
        return;
    }
    tbank_dirty = 0;
    ui.bank_publishes++;
}

/* ------------------------------------------------ measuring, main loop (plan 08-01) --- */
/* after the handover: a measuring state's transport, and W4's TAPE and screen (the SIGNAL scope is the most UI work) */
static void perf_frame(void)
{
    uint32_t r = perf_play;
    if (!r || sv.after_load)
        return;                          /* (its tempo first: slots_frame, after the publish) */
    if (r == PERF_MIDI && playing_now()) {   /* M starts from its first step (AC-20: the host's list does): stop */
        if (eng.play_req) {
            clockin_panel_stop(&cin);
            npiq_transport(&eng, 0);
        }
        return;                          /* (again next frame, until the render has stopped) */
    }
    perf_play = 0;
    if (r == PERF_W4) {
        if (!tape.rec_req)
            npiq_engine_tape_arm(&eng, 1);
        set_screen(UI_SCREEN_SIGNAL);
    } else if (tape.rec_req)
        npiq_engine_tape_arm(&eng, 0);
    if (!eng.play_req && (clock_int() || clockin_panel_play(&cin, midi_now())))
        npiq_transport(&eng, 1);
}

/* the counters asked to start again: the audio side's at its next render, the main loop's now */
static void perf_reset(void)
{
    perf_reset_req = perf_reset_req + 1u;
    perf_reset_seen = perf_reset_req;
    perf_bands_over = 0;
    perf_pass_max = 0;
    perf_midi_late = 0;
    ui.bands_max = 0;
}

/* a consistent copy of the audio side's counters (audit: one writer each; the copy retried while it was written) */
static void perf_snap(perf_t *o)
{
    uint32_t s0, i, tries = 0;
    do {
        s0 = perf.seq;
        NPIQ_BARRIER();                  /* (review RT-01) the copy between the two reads of seq */
        o->blocks = perf.blocks;
        o->sum = perf.sum;
        o->max = perf.max;
        o->odd = perf.odd;
        o->sat = perf.sat;
        for (i = 0; i < PERF_BINS; i++)
            o->bins[i] = perf.bins[i];
        NPIQ_BARRIER();
    } while (((s0 & 1u) || s0 != perf.seq) && ++tries < 8u);
    o->seq = s0;
}

/* sixteenths of a tick a frame -> CPU cycles a frame at the clock in force (360 MHz: x 15 / 16) */
static uint32_t perf_cyc(uint32_t tpf16)
{
    uint32_t mhz = plat_cpu_khz() / 1000u;
    if (!mhz)
        mhz = 360u;                      /* (the host, or a clock the start could not read) */
    return tpf16 * mhz / 384u;           /* 24 MHz x 16 = 384 */
}

/* the readout's text: a word, a number (no libc in the device's formatting) */
static char *perf_s(char *q, const char *t)
{
    while (*t)
        *q++ = *t++;
    return q;
}
static char *perf_u(char *q, uint32_t v)
{
    char d[10];
    int n = 0;
    do {
        d[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v && n < 10);
    while (n)
        *q++ = d[--n];
    return q;
}
static char *perf_i(char *q, int32_t v)
{
    if (v < 0) {
        *q++ = '-';
        return perf_u(q, (uint32_t)-v);
    }
    return perf_u(q, (uint32_t)v);
}
static char *perf_kv(char *q, const char *k, uint32_t v)
{
    q = perf_s(q, k);
    *q++ = ' ';
    return perf_u(q, v);
}

/* the development readout (fm1-base's LG, F0 7D 4C 47 F7; docs/APP.md "Measuring build"): fixed "key value" lines,
 * 40 characters at most, in this order. Development output, not UI: it stays out of ui/strings.h as fm1-base's own
 * LG lines do */
static void perf_lines(void (*line)(const char *t))
{
    static const char *const st[] = { "user", "w1", "w2", "w3", "w4", "demo", "midi" };
    char b[48], *q;
    perf_t p;
    uint32_t i, mean;
    perf_snap(&p);
    mean = p.blocks ? p.sum / p.blocks : 0u;
    q = perf_s(b, "npiq perf 1 build ");
#ifdef FM1B_BUILD
    for (i = 0; i < 8u; i++)             /* hex, as fm1-base's readouts give FM1B_BUILD */
        *q++ = "0123456789abcdef"[(FM1B_BUILD >> (28u - 4u * i)) & 15u];
#else
    *q++ = '0';
#endif
    *q = 0;
    line(b);
    q = perf_s(b, "state ");
    q = perf_s(q, st[perf_state < 7u ? perf_state : 0u]);
    q = perf_kv(q, " khz", plat_cpu_khz());
    *q = 0;
    line(b);
    q = perf_kv(b, "render n", p.blocks);
    q = perf_kv(q, " mean", perf_cyc(mean));
    q = perf_kv(q, " max", perf_cyc(p.max));
    *q = 0;
    line(b);
    for (i = 0; i < PERF_BINS; i += 4u) {    /* per mille of the blocks, 1/7 of the budget a bin, the last over */
        uint32_t j;
        q = perf_s(b, i ? "bins4" : "bins0");
        for (j = i; j < i + 4u; j++)
            q = perf_u(perf_s(q, " "), !p.blocks ? 0u : p.bins[j] <= 4294967u ? p.bins[j] * 1000u / p.blocks
                                                       : p.bins[j] / (p.blocks / 1000u));   /* (no 64-bit division) */
        *q = 0;
        line(b);
    }
    q = perf_kv(b, "nested", perf_nested);
    q = perf_kv(q, " odd", p.odd);
    q = perf_kv(q, " sat", p.sat);
    *q = 0;
    line(b);
    q = perf_kv(b, "audio cpu", plat_cpu_pct());
    q = perf_kv(q, " xruns", plat_xruns());
    *q = 0;
    line(b);
    q = perf_kv(b, "ui bands", ui.bands_max);
    q = perf_kv(q, " over", perf_bands_over);
    q = perf_kv(q, " pass", perf_pass_max / 24u);   /* us */
    *q = 0;
    line(b);
    q = perf_s(b, "stack main ");
    q = perf_i(q, plat_stack_left(0));
    q = perf_s(q, " irq ");
    q = perf_i(q, plat_stack_left(1));
    *q = 0;
    line(b);
    q = perf_kv(b, "midi sent", mo.sent_pkts);
    q = perf_kv(q, " late", perf_midi_late);
    *q = 0;
    line(b);
    q = perf_kv(b, "np taken", perf_np_taken);
    q = perf_kv(q, " refused", perf_np_refused);
    *q = 0;
    line(b);
}

/* npiq's own SysEx (F0 7D 4E 50 cmd [level] F7, "NP"): R reset, W level 1..4, D demo, M the AC-20 pattern. 1 = an NP
 * frame (taken or refused), 0 = not one */
static int perf_np(const uint8_t *p, uint32_t n)
{
    if (n < 3u || p[0] != 0x7Du || p[1] != 0x4Eu || p[2] != 0x50u)
        return 0;
    if (n == 4u && p[3] == 'R')
        perf_reset();
    else if (n == 5u && p[3] == 'W' && p[4] >= 1u && p[4] <= 4u)
        perf_req = (uint8_t)(PERF_W1 + p[4] - 1u);
    else if (n == 4u && p[3] == 'D')
        perf_req = PERF_DEMO;
    else if (n == 4u && p[3] == 'M')
        perf_req = PERF_MIDI;
    else {
        perf_np_refused++;
        return 1;
    }
    perf_np_taken++;
    return 1;
}

#ifdef APP_LOG
void app_log(void (*line)(const char *t))
{
    perf_lines(line);
}
#endif

/* a SysEx frame from USB (main loop; p: the bytes between F0 and F7). MTS frames are the app's, taken or refused;
 * anything else goes on to the platform (the companion's commands, the soft key) */
int app_sysex(const uint8_t *p, uint32_t n)
{
    npiq_mts_result r;
    if (perf_np(p, n))                   /* plan 08-01 */
        return 1;
    if (!npiq_mts_parse(&tbank, p, n, &r))
        return 0;
    if (r.refused != NPIQ_MTS_OK) {
        ui.mts_refused[r.refused < NPIQ_MTS_REFUSALS ? r.refused : 0]++;
        return 1;
    }
    ui.mts_taken++;
    ui.mts_clamped += r.clamped;
    ui.mts_mismatch += r.octave_mismatch;
    if (r.changes) {
        tbank_dirty = 1;
        sv.tun_unsaved = 1;              /* written with the next SAVE (plan 07-02 decision 1) */
        if (ui.m.screen == UI_SCREEN_PITCH && ui.ppage == 1u && pslot(ui.m.focus) >= 0) {
            npiq_track_pitch b;
            cur_pitch(ui.m.focus, &b);
            if (b.table == r.table)
                ui.dirty |= 1u << 1;     /* band 1 shows the table that changed */
        }
    }
    return 1;
}

void app_input_only(void)
{
    opening_input();
    input();
    midi_in_frame();
    clock_frame();
    stamps();
    handover();
    slots_frame();
    tuning_handover();
    after_handover();
    midi_cc_frame();
    observe();
}

/* ----------------------------------------------------------------- screen --- */
void app_say(const char *a, const char *b)    /* the platform's messages, in the knob band for a moment, lowercase */
{
    uint32_t i = 0;
    const char *p;
    for (p = a; p && *p && i < 22u; p++)
        ui.say[i++] = (char)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p);
    if (b && *b && i < 22u)
        ui.say[i++] = ' ';
    for (p = b; p && *p && i < 22u; p++)
        ui.say[i++] = (char)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p);
    ui.say[i] = 0;
    ui.say_until = plat_ms() + SAY_MS;
    ui.dirty |= 1u;
}

#ifdef PLAT_HOST
static uint32_t band_hash[UI_BANDS], band_snap[UI_BANDS];   /* the last drawn bands' hashes; a snapshot of them */
#endif

/* M0-UI-05 (plan 07-08): the device's lcd_blit starts a DMA from the canvas and returns; the next band drawn into the
 * same canvas meanwhile reached the panel inside the band before it (two tempo lines at the bottom). As fm1-base's
 * gfx.c does, wait for the last transfer before writing the canvas again. Main loop only: never on the audio path */
static void canvas_take(void)
{
    lcd_sync();
#ifdef PLAT_HOST
    canvas_ok = 1;
#endif
}

static void band_out(int k, ui_band *bp);
/* band k from the state into the canvas (draw_band; the host's stale check paints the same) */
static void band_paint(int k, ui_band *bp)
{
    if (k >= 1 && k <= UI_TRACKS)
        lane_build(k - 1);               /* from the pattern, at the playhead the render last published */
    bp->px = cv_px;                      /* fm1-base's canvas (APP_CANVAS_PX 240 x 48): no buffer of our own */
    bp->text_hook = 0;
    bp->hook_ctx = 0;
    ui_stage_band(&ui.m, k, bp);
    if (k == 0 && ui.say[0] && plat_ms() < ui.say_until) {
        ui_fill(bp, 0, 0, UI_W, UI_BAND_H, UI_C_BLACK);
        ui_text(bp, 4, 14, UI_TEXT_LABEL, ui.say, UI_C_TEXT, UI_C_BLACK, UI_W - 1);
    }
}

static void draw_band(int k)
{
    ui_band b;
    canvas_take();
    band_paint(k, &b);
    if (b.wover && k >= 1 && k <= UI_TRACKS && !ui.m.clean && ui.m.wear >= UI_WEAR_CLEAN)
        ui.wear_skipped++;
    band_out(k, &b);
}

/* a band drawn into the canvas, to the panel: the meter, the host's hash, then the blit */
static void band_out(int k, ui_band *bp)
{
    uint32_t i;
    strobe_note(&ui.sb, k, ui_lum_band(bp));   /* AC-19: the band's luminance as the panel will show it */
#ifdef PLAT_HOST
    if (!canvas_ok)
        canvas_raced++;                  /* drawn without canvas_take (M0-UI-05) */
    canvas_ok = 0;
    {                                    /* host checks (expect band_snap / bands_moved): each band's pixels, hashed */
        uint32_t h = 2166136261u;
        for (i = 0; i < UI_BAND_PX; i++)
            h = (h ^ cv_px[i]) * 16777619u;
        band_hash[k] = h;
    }
#endif
    for (i = 0; i < UI_BAND_PX; i++)     /* fm1-base's lcd_blit sends the bytes as they are: the panel's order */
        cv_px[i] = swap16(cv_px[i]);
    lcd_blit(0, (uint32_t)(k * UI_BAND_H), UI_W, UI_BAND_H, cv_px);
}

/* ---------------------------------------------------------------- opening --- */
/* plan 07-06 decision 5 (docs/APP.md "SETUP and the opening"): the first frames draw ui/opening.c's frames instead of
 * the screen, two bands a frame. The time is taken once a screen pass (audit M4: a word 48 px tall spans two bands,
 * never torn); t = 0 at the first frame, not at the splash. Any button or key skips it, masked until let go (that
 * press does nothing else). Meanwhile everything else runs as ever: input, the handover, the audio (silent until
 * PLAY). At the end every band is drawn again: the screen any boot shows */
static void opening_input(void)
{
    uint32_t raw, rawk;
    if (ui.open_state == OPEN_TODO) {
#ifdef PLAT_HOST
        if (!open_host) {                /* the simulator: off unless a script says "opening 1" (docs/APP.md) */
            ui.open_state = OPEN_DONE;
            return;
        }
#endif
        ui.open_state = OPEN_RUN;
        ui.open_t0 = plat_ms();
        ui.open_band = 0;
    }
    if (ui.open_state != OPEN_RUN)
        return;
    raw = plat_buttons();
    rawk = plat_keys();
    if (raw | rawk) {                    /* skipped: the press is masked until let go (home_frame lets it go) */
        ui.mask_b |= raw;
        ui.mask_k |= rawk;
        ui.open_state = OPEN_DONE;
        ui.dirty |= 0x3Fu;
        HOST_COUNT(open_skips);
    }
}

/* the opening's two bands this frame: 2 if drawn (the screen's bands wait), 0 once it is over */
static int opening_draw(uint32_t now)
{
    ui_band b;
    int i;
    if (ui.open_state != OPEN_RUN)
        return 0;
    if (ui.open_band == 0u) {            /* a screen pass starts: its time, for its six bands */
        uint32_t t = now - ui.open_t0;
        if (t >= ui_opening_len()) {
            ui.open_state = OPEN_DONE;
            ui.dirty |= 0x3Fu;
            return 0;
        }
        ui.open_t = (uint16_t)t;         /* (the length is under 65 536 ms) */
    }
    b.px = cv_px;
    b.text_hook = 0;
    b.hook_ctx = 0;
    for (i = 0; i < 2; i++) {
        int k = ui.open_band++;
        b.y0 = k * UI_BAND_H;
        canvas_take();
        ui_opening_band(&b, ui.open_t);
        band_out(k, &b);
    }
    if (ui.open_band >= UI_BANDS)
        ui.open_band = 0;
    return 2;
}

/* APP_SPLASH (plan 07-06): the boot's first screen is the opening's frame 0, whole, before app_init (fm1-base's canvas
 * and lcd_blit only); the "NPIQ" name screen is not shown */
void app_splash(void)
{
    ui_band b;
    int k;
    uint32_t i;
    b.px = cv_px;
    b.text_hook = 0;
    b.hook_ctx = 0;
    for (k = 0; k < UI_BANDS; k++) {
        b.y0 = k * UI_BAND_H;
        canvas_take();
        ui_opening_band(&b, 0);
        for (i = 0; i < UI_BAND_PX; i++)
            cv_px[i] = swap16(cv_px[i]);
        lcd_blit(0, (uint32_t)(k * UI_BAND_H), UI_W, UI_BAND_H, cv_px);
    }
}

void app_ui_init(void)
{
    live_stage_init(&ui.m, view(), bpm100);
    {
        int t;
        for (t = 0; t < UI_TRACKS; t++)
            ui.seen_ph[t] = NPIQ_PLAYHEAD_NONE;
    }
    ui.tpage = ui.ppage = ui.spage = ui.gpage = ui.stpage = 1;   /* every screen on page 1 (07-08: was 0 at boot) */
    ui.dirty = 0x3Fu;
    strobe_init(&ui.sb);
}

/* the wear visual (plan 05-06), once a frame: the model takes the master WEAR macro as ALGORITHM shows it (a stage
 * change, or a value change from UI_WEAR_CLEAN up, redraws bands 1-4: an edit); at UI_WEAR_HOT and up, with CLEAN
 * SCREEN off, the animation steps every WEAR_TICK_MS and redraws bands 1-4 (animation: the guard may hold them) */
static int wear_stage(int w)
{
    return w < UI_WEAR_CLEAN ? 0 : (w < UI_WEAR_HOT ? 1 : 2);
}

static uint8_t wear_edit(void)
{
    uint8_t w = cur_master()->wear, d = 0;
    if (w > 100u)
        w = 100u;
    if (wear_stage(w) != wear_stage(ui.m.wear) || (w >= UI_WEAR_CLEAN && w != ui.m.wear) || ui.m.clean != ui.clean)
        d = 0x1Eu;
    ui.m.wear = w;
    ui.m.clean = ui.clean;
    ui.m.wear_tick = ui.wear_tick;
    return d;
}

static uint8_t wear_anim(void)
{
    uint32_t now = plat_ms();
    if (ui.m.wear < UI_WEAR_HOT || ui.clean) {
        ui.wear_at = now;
        return 0;
    }
    if (now - ui.wear_at < WEAR_TICK_MS)
        return 0;
    ui.wear_at = now;
    ui.wear_tick++;
    ui.m.wear_tick = ui.wear_tick;
    return 0x1Eu;
}

/* SIGNAL (plan 05-05), once a frame: the PUMP word joins the curve; the live bands take turns, and only when none of
 * bands 1-3 still waits, so band 0 (an edit) and band 5 (status) are never starved and a frame draws at most two
 * (AC-16): the residual (bands 1-2, page 1, at most every SIG_RES_MS) on one turn, the curve (band 3) on the next. The
 * scope is copied torn-safe: kept only if the render wrote outside the window meanwhile (live_scope_keep). The view
 * is rebuilt from the blocks as the knobs show them when band 0 or 4 waits */
static void signal_frame(void)
{
    ui_signal *sg = &ui.m.signal;
    uint32_t now = plat_ms(), i;
    for (i = 0; i + 1u < UI_SIG_COLS; i++)
        sg->curve[i] = sg->curve[i + 1u];
    sg->curve[UI_SIG_COLS - 1u] = (uint8_t)npiq_engine_pump_word(&eng);
    if (!(ui.dirty & 0x0Eu)) {
        ui.gtick ^= 1u;
        if (ui.gtick && ui.gpage == 1u && now - ui.res_at >= SIG_RES_MS) {
            uint32_t n0 = npiq_engine_scope_index(&eng), n1;
            static int16_t res[UI_SIG_COLS];
            int peak = live_scope_snap(scope.clean, scope.worn, n0, res);
            n1 = npiq_engine_scope_index(&eng);
            ui.res_at = now;
            if (live_scope_keep(n0, n1)) {
                for (i = 0; i < UI_SIG_COLS; i++)
                    sg->res[i] = res[i];
                sg->lens = (uint8_t)live_scope_lens(sg->lens, peak, now, &ui.lens_since);
                ui.scope_kept++;
                ui.res_moves++;
                ui.dirty |= 0x06u;
            } else {
                ui.scope_torn++;         /* the last good residual stays */
            }
        } else if (!ui.gtick) {
            ui.dirty |= 0x08u;
        }
    }
    if (ui.dirty & 0x17u)
        live_signal(cur_sig(ui.m.focus), cur_master(), cur_fx(), cur_pump(), ui.m.focus, ui.gpage, ui.gsel, &ui.m);
}

static void tape_frame(void);

/* what changed in the render since the last frame: playheads (LANE cursors and pages) and the transport */
static void follow_render(void)
{
    int t;
    for (t = 0; t < UI_TRACKS; t++) {
        uint8_t ph = (uint8_t)eng.playhead[t];
        if (ph != ui.seen_ph[t]) {
            ui.seen_ph[t] = ph;
            if (ui.m.screen == UI_SCREEN_SOUND || ui.m.screen == UI_SCREEN_SIGNAL || ui.m.screen == UI_SCREEN_SETUP)
                ;                        /* SOUND, SIGNAL, SETUP: no LANE */
            else if (ui.m.screen != UI_SCREEN_TIME)
                ui.dirty |= (uint8_t)(1u << (t + 1));
            else if (t == ui.m.focus)
                ui.dirty |= ui.tpage == 2u ? 1u << 3 : 0x1Eu;   /* TIME: the focus TRACK's playhead; page 2: band 3 */
        }
    }
    if (ui.m.screen == UI_SCREEN_TIME && ui.tpage == 2u) {
        /* the marker (plan 03-07 AC-6): the focus voice's last bounce, one read a frame; stopped or none: no ball
         * filled. Only the figure's bands are redrawn */
        uint32_t v = ui.m.focus == NPIQ_TRACK_KIT ? st.inst & 7u : NPIQ_KIT_INSTR + ((ui.m.focus - 1u) & 3u);
        uint8_t k = eng.rico_k[v];
        int8_t mark = (int8_t)(eng.playing && k != NPIQ_RICO_K_NONE ? (int)k : -1);
        if (mark != ui.mark) {
            ui.mark = mark;
            ui.dirty |= 0x06u;
            ui.mark_moves++;
        }
    }
    if (ui.m.screen == UI_SCREEN_PITCH) {
        /* PITCH (plan 04-07): the focus TRACK's pitch words, one read a frame; a change redraws the bands that show
         * them (page 1: 2-4; page 2: 1-4) */
        int s = pslot(ui.m.focus), j, moved = 0;
        for (j = 0; s >= 0 && j < (int)NPIQ_PW_VOICES; j++) {
            uint32_t w = eng.pitch_word[s][j];
            int32_t d = eng.pitch_drift[s][j];
            if (w != ui.pw_seen[j] || d != ui.pd_seen[j]) {
                ui.pw_seen[j] = w;
                ui.pd_seen[j] = d;
                moved = 1;
            }
        }
        if (moved)
            ui.dirty |= ui.ppage == 2u ? 0x1Eu : 0x1Cu;
        if (ui.dirty & 0x1Fu) {
            npiq_track_pitch b;
            static const npiq_track_pitch none;
            if (s >= 0)
                cur_pitch(ui.m.focus, &b);
            else
                b = none;
            live_pitch(&b, &tbank, ui.m.focus, ui.pw_seen, ui.pd_seen, ui.ppage, &ui.m);
        }
    }
    if (ui.m.screen == UI_SCREEN_SOUND && (ui.dirty & 0x1Fu))   /* SOUND (plan 04-08): built whole when it changes */
        live_sound(cur_fm_sound(), cur_cloud_sound(), cur_tape(), usb_src_want, eng.fm_patch_req, eng.cloud_patch_req,
                   ui.m.focus, ui.spage, ui.sop, ui.ssel, &ui.m);
    if (ui.m.screen == UI_SCREEN_SIGNAL)
        signal_frame();
    tape_frame();
    status_clock_frame();
    if ((uint8_t)eng.playing != ui.seen_play) {
        ui.seen_play = (uint8_t)eng.playing;
        ui.m.play = ui.seen_play;
        ui.dirty |= 1u << 5;
    }
}

/* the TAPE on the screens (plan 06-04), once a frame: the status reel from the render's write state (grey, red
 * writing, white armed and waiting), the peak scan (32 buckets) and the positions. A change marks the bands that show
 * the TAPE as animation, at most every TAPE_FIG_MS (SOUND) or TAPE_LANE_MS (a LANE); none while the TAPE stays empty
 * (audit S2: the boot screen draws as before) */
static void tape_frame(void)
{
    uint32_t rec = *(volatile uint32_t *)&tape.rec, now = plat_ms(), sc, ch, mask = 0, gap = TAPE_LANE_MS;
    uint8_t reel = (uint8_t)(rec == NPIQ_TAPE_FIRST || rec == NPIQ_TAPE_DUB ? UI_TAPE_WRITING
                             : (rec == NPIQ_TAPE_WAIT ? UI_TAPE_ARMED : UI_TAPE_IDLE));
    if (reel != ui.m.tape_rec) {
        ui.m.tape_rec = reel;
        ui.dirty |= 1u << 5;
    }
    sc = live_tape_scan(&tape, &ui.m.tape, &ui.tscan);
    ch = live_tape_fill(&tape, cur_tape(), live_tape_steps(shown()), &ui.m.tape);
    if (sc || (ch & LIVE_TAPE_MOVED) || ((ch & LIVE_TAPE_SET) && ui.m.tape.len))
        ui.tape_pend = 1;
    if (ui.m.screen == UI_SCREEN_STAGE)
        mask = 1u << (NPIQ_TRACK_TAPE + 1u);
    else if (ui.m.screen == UI_SCREEN_TIME && ui.m.focus == NPIQ_TRACK_TAPE && ui.tpage != 2u)
        mask = 0x1Eu;
    else if (ui.m.screen == UI_SCREEN_SOUND && ui.m.focus == NPIQ_TRACK_TAPE && ui.m.sound.kind == UI_SND_TAPE &&
             ui.spage != 2u) {
        mask = 0x1Eu;
        gap = TAPE_FIG_MS;
    }
    if (ui.tape_pend && mask && now - ui.tape_at >= gap) {
        ui.dirty |= (uint8_t)mask;
        ui.tape_at = now;
        ui.tape_pend = 0;
        ui.tape_moves++;
    }
}

/* AC-19's guard: an animated band may be drawn now, or waits (at most STROBE_HOLD_MS, then drawn and counted) */
static int strobe_go(int k, uint32_t now)
{
    if (strobe_may(&ui.sb, k, now)) {
        ui.held_since[k] = 0;
        return 1;
    }
    if (!ui.held_since[k]) {
        ui.held_since[k] = now ? now : 1u;
        ui.strobe_held++;
        return 0;
    }
    if (now - ui.held_since[k] < STROBE_HOLD_MS)
        return 0;
    ui.held_since[k] = 0;
    ui.strobe_forced++;
    return 1;
}

void app_frame(void)
{
    int k, drawn;
    uint8_t before, edits, anim;
    uint32_t now, pass0 = midi_now();    /* plan 08-01: the pass's time */
    opening_input();                     /* plan 07-06: a press skips the opening, masked */
    before = ui.dirty;
    input();
    midi_in_frame();                     /* plan 07-03: MIDI in, as the controls */
    clock_frame();                       /* plan 07-04: the clock in's transport and tempo */
    stamps();
    handover();
    slots_frame();                       /* plan 07-02: a pending save once stopped (after the handover's publish) */
    perf_frame();                        /* plan 08-01: a measuring state's transport, screen, TAPE */
    tuning_handover();
    after_handover();
    midi_cc_frame();                     /* plan 07-03: CC out for the panel's edits */
    edits = (uint8_t)(ui.dirty & ~before);   /* from the controls and the handover: edits */
    edits |= wear_edit();
    before = ui.dirty | edits;
    follow_render();
    anim = (uint8_t)(ui.dirty & ~before & 0x1Eu);   /* the playheads, SIGNAL's live bands, PITCH's words */
    anim |= wear_anim();
    before = ui.dirty | edits | anim;
    observe();
    if (ui.say_until && plat_ms() >= ui.say_until) {
        ui.say_until = 0;
        ui.say[0] = 0;
        ui.dirty |= 1u;
    }
    edits |= (uint8_t)(ui.dirty & ~before);
    edits |= (uint8_t)(ui.dirty & ~0x1Eu);   /* bands 0 and 5 are never held */
    ui.dirty |= edits | anim;
    ui.anim = (uint8_t)((ui.anim | anim) & ~edits & ui.dirty);
    now = plat_ms();
    drawn = opening_draw(now);           /* plan 07-06: the opening's two bands (2: the screen's wait) */
    /* HANDOFF 5.5.8: at most two bands a UI cycle. Edits and screen changes first (band order), then animated bands
     * (band order) as the strobe guard lets them (plan 05-06 AC-4) */
    for (k = 0; k < UI_BANDS && drawn < 2; k++)
        if ((ui.dirty >> k & 1u) && !(ui.anim >> k & 1u)) {
            draw_band(k);
            ui.dirty &= (uint8_t)~(1u << k);
            ui.held_since[k] = 0;
            drawn++;
        }
    for (k = 0; k < UI_BANDS && drawn < 2; k++)
        if ((ui.dirty & ui.anim) >> k & 1u && strobe_go(k, now)) {
            draw_band(k);
            ui.dirty &= (uint8_t)~(1u << k);
            ui.anim &= (uint8_t)~(1u << k);
            drawn++;
        }
    strobe_frame(&ui.sb, now);
    if (drawn > ui.bands_max)
        ui.bands_max = drawn;
    if (drawn > 2)
        perf_bands_over++;               /* AC-16 (plan 08-01): never, the loop above stops at two */
    ui.frames++;
    pass0 = midi_now() - pass0;
    if (pass0 > perf_pass_max)
        perf_pass_max = pass0;
#ifdef PLAT_HOST
    if (led_log)                         /* ms dim_ns buttons-lit keys-bright keys-mid keys-dim event playhead pending */
        printf("led %u %u %u %u %u %u %d %u %d\n", (unsigned)now, (unsigned)ui.dim_ns, (unsigned)ui.lit,
               (unsigned)ui.led_bright, (unsigned)ui.led_mid, (unsigned)ui.led_dim, led_ev,
               (unsigned)eng.playhead[ui.m.focus], sv.state == SV_PENDING);
    led_ev = 0;
#endif
}

/* -------------------------------------------------------------- companion --- */
/* 1 while a save waits or the transport plays: the computer writes nothing then (the settings) */
int app_file_busy(void) { return sv.state != SV_IDLE || playing_now(); }
void app_file_changed(uint32_t obj)
{
    if (obj == OBJ_SETTINGS) {
        settings_load();                 /* the slot it names is the one the next power-on loads */
        sv.set_dirty = 0;
    }
}

/* the 8 projects as files (decision 6 (a)): read only; a write from the computer is refused (a later plan) */
static const char *const proj_name[APP_PROJECTS] = {"proj1.npq", "proj2.npq", "proj3.npq", "proj4.npq",
                                                    "proj5.npq", "proj6.npq", "proj7.npq", "proj8.npq"};
int app_file(uint32_t i, plat_file_info_t *f)
{
    int n;
    if (i >= APP_PROJECTS)
        return -1;
    n = plat_file_size(slot_file(i));
    f->name = proj_name[i];
    f->kind = PLAT_FK_PROJECT;
    f->flags = PLAT_FF_READ;
    f->size = n > 0 ? (uint32_t)n : 0u;
    f->room = APP_PROJ_N - PLAT_FILE_HEAD;
    return 0;
}
int app_file_read(uint32_t i, uint32_t off, uint8_t *dst, uint32_t n)
{
    int size;
    if (i >= APP_PROJECTS || (size = plat_file_size(slot_file(i))) < 0 || off > (uint32_t)size ||
        n > (uint32_t)size - off)
        return -1;
    return plat_file_read(slot_file(i), off, dst, n);
}
int app_file_begin(uint32_t i, uint32_t size) { (void)i, (void)size; return -1; }
int app_file_write(uint32_t i, uint32_t off, const uint8_t *src, uint32_t n) { (void)i, (void)off, (void)src, (void)n; return -1; }
int app_file_commit(uint32_t i, uint32_t size, uint32_t crc) { (void)i, (void)size, (void)crc; return -1; }
int app_file_delete(uint32_t i) { (void)i; return -1; }

#ifdef PLAT_HOST
/* expect WHAT VALUE (docs/APP.md):
 *   drag (ms), jitter (%), length, div (shown value), pitch, wear: the focus TRACK's, as the controls left them
 *   focus, edit (-1 or the knob column), bands_max, dirty (bands waiting)
 *   play (the render's transport), cursor0..3 (the LANE's cursor column, -1 none), kit_dev (the last KIT hit's
 *   DEVIATION, samples), kit_dev0..7 (each instrument's), kit_hits, events, publishes, dropped
 *   STEPS (plan 03-04): mode (0 KEYS, 1 STEPS), page, inst (KIT focus instrument 0..7), etype (0 MONO, 1 RICOCHET),
 *   held (white key, -1), queued, refused (queue full), full (locks refused), deferred_any (1: STEPS' edits have
 *   waited out a PENDING publish), heldon (red state), keymap (1: steps.h's
 *   key tables = plat.h's); for step N of the focus TRACK as shown: step_onN (the KIT: the focus instrument's),
 *   lockN (stored, tenths of ms; -32768 none), effN (applied, tenths of ms), chanceN, ricoN; nlocks (focus TRACK);
 *   ledbright, ledmid, leddim (white keys' lights, bit i = white key i)
 *   KEYS (plan 03-05): keysmode (1 in KEYS), octave, armed, notes_pushed, notes_full (pushes refused), stamps (read),
 *   recorded (recorded notes applied), rec_refused (refused: the TRACK changed), lost (stamps core/ dropped),
 *   live_hits (core/'s live KIT hits), frames (app_frame calls); the last note recorded: rec_pos, rec_dev (samples),
 *   rec_kit (its step's KIT bits as shown), rec_lock (its step's time lock as shown), rec_want (the lock its stamp asks
 *   for, steps_record_lock10 on the pattern as shown), rec_err (|its instrument's last hit DEVIATION - rec_dev|)
 *   TIME (plan 03-06): screen (0 STAGE, 1 TIME); the KIT's focus instrument as the knobs left it: idrag (ms), ijitter,
 *   ichance (%), irico (bounce count); the focus TRACK's tchance (%), trico; band_focus (-1 on the STAGE), band_dim0..3
 *   (1: a TIME band wholly past the length), kit_hits0..7 (core/'s inst_hits), want_waits (handovers that found knob
 *   deltas waiting on a PENDING publish); "expect hitsnap 0" / "expect devsnap 0" take a snapshot (always 0), then
 *   hitsince0..7 (hits since it) and devmax0..7 (the largest |DEVIATION| seen since it, samples, sampled every ms)
 *   TIME page 2 (plan 03-07): tpage (0 on the STAGE, else TIME's page); the KIT's focus instrument's igrav, ibounce
 *   (%), idecay (%) and the focus TRACK's tgrav, tbounce, tdecay as the knobs left them; rico_mark (the filled ball:
 *   -1 none, 0 the hit, k bounce k); the focus voice's ball as the figure draws it (npiq_rico_gaps on the pattern as
 *   shown): fig_n (bounces), fig_gap1 (the first gap, tenths of ms), fig_gap1s (samples, as the sequencer rounds it);
 *   "expect gaparm 0" arms the measure of the KIT focus instrument's next first bounce gap as played (app_render),
 *   then bounce_gap1 (samples; -1 not yet) and gap_err (|bounce_gap1 - fig_gap1s|; -1 not yet); "expect marksnap 0"
 *   takes a snapshot of the marker's redraws, marksince counts them since; "expect render_hold 0" stops the render
 *   taking anything (silence: a publish stays PENDING), "expect render_go 0" lets it go on; "expect
 *   rico_fixture 0" makes the focus voice inverted with rise +120 ct at the next handover (a host fixture: no
 *   control edits rise or dir before phases 4 / 7)
 *   PITCH (plan 04-07): ppage (0 off PITCH, else its page); the focus TRACK's PITCH as the knobs show it: pitch_own,
 *   pitch_table, pitch_ref, pitch_depth (ct), pitch_glide (ms), pitch_spread (ct), pitch_rate, pitch_vrate (hundredths
 *   of a Hz), pitch_vib (ct), pitch_delay (ms); the pattern's own block: pat_own, pat_table, pat_depth; pitch_pending
 *   (1: a block waits for the handover); the render's words for the focus TRACK: pw_on0..1, pw_note0..1, pw_dev0..1
 *   (tenths of a cent), pw_drift0..1 (tenths); pitch_applies (core/'s count); the view: pv_on0..1, pv_class0..1,
 *   pv_dev0..1 (what PITCH draws), pv_patch (the "patch" mark), pv_label0..3 (knob labels, enum ui_str_id); lit_lfo,
 *   lit_env (1: the button's light on)
 *   SOUND (plan 04-08), the focus TRACK's (FM or CLOUD): snd_page (0 off SOUND), snd_op (the FM's focus operator);
 *   the block as the knobs show it: snd_own, snd_factory, snd_pending (1: waiting for the handover); the pattern's:
 *   snd_pat_own, snd_pat_factory; snd_req (the factory request, fm_patch_req / cloud_patch_req); the patch in force
 *   as the UI shows it: snd_alg, snd_fb, snd_level, snd_coarse, snd_atk (the focus operator's or the CLOUD's
 *   amplitude), snd_fatk (the CLOUD's filter), snd_mode, snd_band, snd_cut, snd_reso, snd_osc, snd_wave; snd_playing
 *   (1: the render plays the pattern's own patch); snd_held_alg (the held FM voice's algorithm, -1 none); the view:
 *   snd_patch (the "patch" mark, -1 off SOUND), snd_label0..3; sound_applies (core/'s count); lit_edit; "expect
 *   band_snap 0" takes a snapshot of the drawn bands' hashes, bands_moved is then a bit per band 1-4 drawn otherwise */
/* the focus voice's ball on the pattern as shown, and its first gap in samples (bounce 1 at the hit + this) */
static uint32_t fig_gaps(uint32_t g[NPIQ_RICO_COUNT_MAX], int32_t *gap1)
{
    const npiq_pattern *p = shown();
    int f = ui.m.focus;
    uint32_t n = npiq_rico_gaps(f == NPIQ_TRACK_KIT ? &p->kit_rico[st.inst & 7u] : &p->trk[f].rico, g);
    *gap1 = n ? (int32_t)((g[0] + 64u) >> 7) : -1;
    return n;
}
/* the published pattern's bytes (full: and both SCENES, the morph, the tempo), FNV-1a 32 (host checks) */
static uint32_t proj_snapv[4];           /* (a script's kept hashes: never cleared by "power") */
static uint32_t proj_hash(int full)
{
    uint32_t h = 2166136261u, i;
    const uint8_t *b = (const uint8_t *)view();
    for (i = 0; i < (uint32_t)sizeof(npiq_pattern); i++)
        h = (h ^ b[i]) * 16777619u;
    if (full) {
        b = (const uint8_t *)scn;
        for (i = 0; i < (uint32_t)sizeof scn; i++)
            h = (h ^ b[i]) * 16777619u;
        h = (h ^ morph) * 16777619u;
        for (i = 0; i < 4u; i++)
            h = (h ^ (bpm100 >> (8u * i) & 0xFFu)) * 16777619u;
    }
    return h;
}

static int host_put(void *ctx, uint32_t off, const void *src, uint32_t n)
{
    memcpy((uint8_t *)ctx + off, src, n);
    return 0;
}

/* the app's own simulator commands (plan 05-06): "clean 0|1" sets CLEAN SCREEN (the SETUP item is phase 7's) */
/* the LAYERS' self-check (plan 07-05 AC-2, audit M4): "lsnap" (a host command) keeps what a key could change; then,
 * the key held, "expect lheldK 1" asks: outside the state's table (or a step's key past the length) nothing changed,
 * inside it the block's named action happened (layers.h enum layer_act); "expect lrelK 1" after its release: outside
 * the table still nothing changed */
typedef struct lsig {
    uint32_t proj, gword, hits, pushed, saves, loads, refused, erases;
    uint8_t focus, type, page, mode, slot, state, armed, qtail, screen, morph, mutes;
    int8_t held;
} lsig;
static lsig lsnap_v;

static void lsig_take(lsig *g)
{
    memset(g, 0, sizeof *g);             /* (padding too: compared whole) */
    g->proj = proj_hash(1);
    g->gword = ui.gword & ~(15u << 28);  /* (the press count apart: it counts fresh takes) */
    g->hits = ui.hits_asked;
    g->pushed = ks.pushed;
    g->saves = sv.saves;
    g->loads = sv.loads;
    g->refused = sv.refused;
    g->erases = tape_erases;
    g->focus = ui.m.focus;
    g->type = st.type;
    g->page = st.page;
    g->mode = st.mode;
    g->slot = sv.slot;
    g->state = sv.state;
    g->armed = (uint8_t)ks.armed;
    g->qtail = (uint8_t)((st.head + st.count) % STEPS_QUEUE);
    g->screen = ui.m.screen;
    g->morph = morph;
    g->mutes = scn_near()->mutes;
    g->held = st.held;
}

static int lcheck(uint32_t k, int held)
{
    enum layer_state s = (enum layer_state)ui.lay_state;
    uint32_t arg = 0, m = layers_keys(s, whites_in());
    int i = layers_find(s, k, &arg);
    lsig now;
    lsig_take(&now);
    if (i < 0 || !(m >> k & 1u))
        return !memcmp(&now, &lsnap_v, sizeof now);
    if (!held)
        return 1;
    switch (layers_get(s)[i].act) {
    case LACT_FREEZE: return NPIQ_GLITCH_MODE(ui.gword) == NPIQ_GLITCH_FREEZE;
    case LACT_REPEAT: return NPIQ_GLITCH_MODE(ui.gword) == NPIQ_GLITCH_REPEAT && ui.glitch_win == glitch_window(arg);
    case LACT_REV: return (ui.gword & NPIQ_GLITCH_REV) != 0u;
    case LACT_HALF: return (ui.gword & NPIQ_GLITCH_HALF) != 0u;
    case LACT_LOAD: return sv.slot == arg || sv.load_req == arg + 1u;
    case LACT_COPY: return now.saves > lsnap_v.saves || (sv.state == SV_PENDING && sv.pend_slot == arg);
    case LACT_HIT: return now.hits == lsnap_v.hits + 1u;
    case LACT_MUTE: return ((now.mutes ^ lsnap_v.mutes) >> arg & 1u) != 0u;
    case LACT_FOCUS: return ui.m.focus == arg;
    case LACT_CLEAR: {
        const steps_op *o = &st.q[(st.head + st.count + STEPS_QUEUE - 1u) % STEPS_QUEUE];
        return now.qtail != lsnap_v.qtail && o->kind == STEPS_OP_LOCK_CLEAR && o->track == ui.m.focus &&
               o->step == st.page * STEPS_PAGE + arg;
    }
    case LACT_STEP: return st.held == (int)arg;
    case LACT_SCENE: return morph == (arg ? NPIQ_SCENE_MORPH_MAX : 0u);
    case LACT_TYPE: return st.type == arg;
    default: return 0;
    }
}

static void perf_print(const char *t)
{
    printf("LG %s\n", t);
}

int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    (void)c;
    (void)d;
    if (!strcmp(cmd, "perf")) {          /* plan 08-01: the measuring build's commands, as the NP SysEx and LG would */
        if (!strcmp(a, "reset"))
            perf_reset();
        else if (!strcmp(a, "worst") && b[0] >= '1' && b[0] <= '4' && !b[1])
            perf_req = (uint8_t)(PERF_W1 + (b[0] - '1'));
        else if (!strcmp(a, "demo"))
            perf_req = PERF_DEMO;
        else if (!strcmp(a, "midi"))
            perf_req = PERF_MIDI;
        else if (!strcmp(a, "log"))
            perf_lines(perf_print);
        else if (!strcmp(a, "mlog") && (b[0] == '0' || b[0] == '1') && !b[1])
            perf_mlog = b[0] - '0';
        else if (!strcmp(a, "feed") && b[0]) {   /* one block of B ticks, as the render's timing would give it */
            uint32_t v = 0;
            const char *q = b;
            while (*q >= '0' && *q <= '9')
                v = v * 10u + (uint32_t)(*q++ - '0');
            perf_block(v, c[0] == 'o' ? APP_BLOCK + 1u : APP_BLOCK);   /* (c "odd": a call not of APP_BLOCK) */
        } else
            return 0;
        return 1;
    }
    if (!strcmp(cmd, "ledlog") && (a[0] == '0' || a[0] == '1') && !a[1]) {   /* plan 07-05: the LED log, a line a frame */
        led_log = a[0] - '0';
        return 1;
    }
    if (!strcmp(cmd, "redraw")) {        /* plan 07-05: every band drawn again from the model (AC-1: a fresh render) */
        ui.dirty |= 0x3Fu;
        return 1;
    }
    if (!strcmp(cmd, "lsnap")) {         /* plan 07-05: the self-check's snapshot (lheldK, lrelK) */
        lsig_take(&lsnap_v);
        return 1;
    }
    if (!strcmp(cmd, "clean") && (a[0] == '0' || a[0] == '1') && !a[1]) {
        ui.clean = (uint8_t)(a[0] - '0');   /* plan 07-06: SETUP's bit too (not written: SETUP's leave writes) */
        set.rsv[0] = (uint8_t)((set.rsv[0] & ~SET_CLEAN) | (ui.clean ? SET_CLEAN : 0u));
        return 1;
    }
    if (!strcmp(cmd, "set_raw") && a[0]) {   /* plan 07-06: a settings record with rsv[0] = N, rsv[1] = 0xA5 (a later
                                              * firmware's bits); the RAM copy untouched until the next boot */
        settings_t r = set;
        r.rsv[0] = (uint8_t)atoi(a);
        r.rsv[1] = 0xA5u;
        if (plat_store_save(OBJ_SETTINGS, &r, sizeof r) != 0)
            printf("FAIL set_raw\n");
        return 1;
    }
    if (!strcmp(cmd, "opening") && (a[0] == '0' || a[0] == '1') && !a[1]) {   /* plan 07-06: the opening at boot */
        open_host = (uint8_t)(a[0] - '0');   /* (kept by reboot; it acts at the next boot, or now if no frame ran) */
        return 1;
    }
    /* plan 07-02: "save_cut N": the next save's power goes after N bytes of its project (no commit; "power" after);
     * "save_fail 0|1": every project write fails (fm1-base's flash_fail fails the store objects only); "slot_newer K":
     * slot K (1-8) holds a project of major 2, as a newer firmware would leave it (a locked slot) */
    if (!strcmp(cmd, "save_cut") && a[0]) {
        sv.cut = atoi(a);
        return 1;
    }
    if (!strcmp(cmd, "bpm") && a[0]) {   /* "bpm N": the tempo, hundredths; the panel's setter, as before 07-06 */
        (void)tempo_set(atoi(a), 0);
        return 1;
    }
    if (!strcmp(cmd, "tun_bad")) {       /* "tun_bad": OBJ_TUNING of another version, as a later firmware's */
        tobj.version = TUN_VERSION + 1u;
        if (plat_store_save(OBJ_TUNING, &tobj, sizeof tobj) != 0)
            printf("FAIL tun_bad\n");
        tobj.version = TUN_VERSION;
        return 1;
    }
    if (!strcmp(cmd, "midi_deaf") && (a[0] == '0' || a[0] == '1') && !a[1]) {   /* plan 07-03 AC-9: nobody listens */
        midi_deaf = (uint8_t)(a[0] - '0');
        return 1;
    }
    if (!strcmp(cmd, "midi_qblock") && (a[0] == '0' || a[0] == '1') && !a[1]) {   /* AC-9: the live queue full */
        midi_qblock = (uint8_t)(a[0] - '0');
        return 1;
    }
    if (!strcmp(cmd, "save_fail") && (a[0] == '0' || a[0] == '1') && !a[1]) {
        sv.fail = (uint8_t)(a[0] - '0');
        return 1;
    }
    if (!strcmp(cmd, "slot_newer") && a[0] >= '1' && a[0] <= '8' && !a[1]) {
        static uint8_t f[NPIQ_PROJECT_BYTES];
        const plat_file_t *pf = slot_file((uint32_t)(a[0] - '1'));
        npiq_project in;
        int n;
        in.pat = (npiq_pattern *)view(), in.a = &scn[0], in.b = &scn[1], in.morph = morph, in.bpm100 = bpm100;
        n = npiq_project_encode(&in, host_put, f, 0);
        f[4] = 2;                        /* major 2 */
        if (n < 0 || plat_file_begin(pf, (uint32_t)n) || plat_file_write(pf, 0, f, (uint32_t)n) ||
            plat_file_commit(pf, (uint32_t)n, npiq_project_crc(0, f, (uint32_t)n)))
            printf("FAIL slot_newer %s\n", a);
        slots_scan();
        return 1;
    }
    return 0;
}

/* "reboot" / "power": the app's RAM as a power-on finds it (the device's .bss is zero), then app_init runs again */
void app_host_reboot(void)
{
    uint8_t *z[] = {(uint8_t *)&ui, (uint8_t *)&want, (uint8_t *)&sv, (uint8_t *)&undo, (uint8_t *)&eng,
                    (uint8_t *)&tape, (uint8_t *)&scope, (uint8_t *)&tobj, (uint8_t *)&set, (uint8_t *)scn,
                    (uint8_t *)scn_pub, (uint8_t *)&mo, (uint8_t *)&mid, (uint8_t *)&mtap};
    size_t n[] = {sizeof ui, sizeof want, sizeof sv, sizeof undo, sizeof eng, sizeof tape, sizeof scope, sizeof tobj,
                  sizeof set, sizeof scn, sizeof scn_pub, sizeof mo, sizeof mid, sizeof mtap};
    size_t i;
    for (i = 0; i < sizeof n / sizeof n[0]; i++)
        memset(z[i], 0, n[i]);
    memset(fx_echo_line, 0, sizeof fx_echo_line);
    memset(fx_rev_line, 0, sizeof fx_rev_line);
    memset(tape_line, 0, sizeof tape_line);
    morph = morph_pub = 0;
    scn_dirty = 0;
    tbank_dirty = 0;
    shown_ok = 0;
    full_seen = full_until = 0;
    notes_full = 0;
    memset(up_wait, 0, sizeof up_wait);
    tape_erases = 0;
    render_hold = 0;
    fixture_voice = -1;
    midi_listen = 0;
    midi_tape_req = midi_tape_seen = 0;
    midi_tick_dropped = midi_rt_full = 0;
    midi_deaf = midi_qblock = 0;
    midi_off_rt = 0;
    su_ro = tempo_refused = clk_int_drops = open_skips = 0;
    save_idle = canvas_raced = 0;
}

static uint32_t mark_snap;
static uint8_t wear_snap;                /* the wear tick at the last "expect wear_snap 0" */
static int res_snap;                     /* SIGNAL's residual redraws at the last "expect sig_res_snap 0" */

static int num_after(const char *what, const char *prefix, int *n)
{
    size_t k = strlen(prefix);
    if (strncmp(what, prefix, k) || what[k] < '0' || what[k] > '9')
        return 0;
    *n = atoi(what + k);
    return *n >= 0 && *n < (int)NPIQ_STEPS_MAX;
}

int app_expect(const char *what, int *got)
{
    int f = ui.m.focus, n;
    const npiq_pattern *p = shown();
    if (!strcmp(what, "mode"))
        *got = st.mode;
    else if (!strcmp(what, "keysmode"))
        *got = st.mode == STEPS_MODE_KEYS;
    else if (!strcmp(what, "octave"))
        *got = ks.octave;
    else if (!strcmp(what, "armed"))
        *got = ks.armed;
    else if (!strncmp(what, "tape_", 5)) {   /* the TAPE (plan 06-01) */
        const char *w = what + 5;
        const npiq_tape_cfg *c = cur_tape();
        if (!strcmp(w, "armed")) *got = tape.rec_req != 0u;
        else if (!strcmp(w, "rec")) *got = tape.rec;      /* enum npiq_tape_rec: 0 idle, 1 wait, 2 first, 3 dub */
        else if (!strcmp(w, "len")) *got = (int)tape.len;
        else if (!strcmp(w, "firsts")) *got = (int)tape.firsts;
        else if (!strcmp(w, "passes")) *got = (int)tape.passes;
        else if (!strcmp(w, "clamps")) *got = (int)tape.clamps;
        else if (!strcmp(w, "erases")) *got = (int)tape_erases;
        else if (!strcmp(w, "erase_ack")) *got = (int)tape.erase_ack;
        else if (!strcmp(w, "speed")) *got = 100 + c->speed;
        else if (!strcmp(w, "rev")) *got = c->rev;
        else if (!strcmp(w, "dub")) *got = c->dub;
        else if (!strcmp(w, "input")) *got = 100 - c->input_off;
        else if (!strcmp(w, "pending")) *got = want.tset;
        else if (!strcmp(w, "pat_speed")) *got = 100 + view()->trk[NPIQ_TRACK_TAPE].slot.tape.speed;
        else if (!strcmp(w, "pat_rev")) *got = view()->trk[NPIQ_TRACK_TAPE].slot.tape.rev;
        else if (!strcmp(w, "s100")) *got = (int)(tape.s * 100.0f + (tape.s < 0.0f ? -0.5f : 0.5f));
        else if (!strncmp(w, "label", 5) && w[5] >= '0' && w[5] <= '3' && !w[6]) *got = ui.m.knob_label[w[5] - '0'];
        else if (!strcmp(w, "lit_rec")) *got = (int)(ui.lit >> B_REC & 1u);
        else if (!strcmp(w, "pict")) *got = ui.m.rec;
        else if (!strcmp(w, "reel")) *got = ui.m.tape_rec;              /* plan 06-04: 0 idle, 1 writing, 2 armed */
        else if (!strcmp(w, "peak_n")) {
            int b;
            for (*got = 0, b = 0; b < UI_TAPE_BUCKETS; b++)
                *got += ui.m.tape.peak[b] != 0u;
        }
        else if (!strcmp(w, "scan_pos")) *got = (int)ui.tscan.next;
        else if (!strcmp(w, "moves")) *got = (int)ui.tape_moves;
        else if (!strcmp(w, "snd_speed_x")) *got = ui_tape_speed_x(ui.m.tape.speed);
        else if (!strcmp(w, "snd_dub_x")) *got = ui_tape_bar_x(ui.m.tape.dub);
        else if (!strcmp(w, "snd_input_x")) *got = ui_tape_bar_x(ui.m.tape.input);
        else if (!strcmp(w, "snd_arrow")) *got = ui.m.tape.rev;
        else if (!strcmp(w, "snd_kind")) *got = ui.m.screen == UI_SCREEN_SOUND && ui.m.sound.kind == UI_SND_TAPE;
        else if (!strcmp(w, "src_switches")) *got = (int)tape.src_switches;   /* plan 07-04 */
        else if (!strcmp(w, "ext_missing")) *got = (int)tape.ext_missing;
        else if (!strcmp(w, "line_abs")) {   /* the recorded line's mean |x|, thousandths of full scale (plan 07-04) */
            uint32_t i;
            uint64_t a = 0;
            for (i = 0; i < tape.len; i++)
                a += (uint64_t)(tape_line[i] < 0 ? -tape_line[i] : tape_line[i]);
            *got = tape.len ? (int)(a * 1000u / tape.len / 32768u) : 0;
        }
        else if (!strcmp(w, "slices")) *got = (int)tape.slices;            /* plan 06-02 */
        else if (!strcmp(w, "slice_last")) *got = (int)tape.slice_last;
        else if (!strcmp(w, "skips")) *got = (int)tape.slice_skips;
        else if (!strcmp(w, "late")) *got = (int)tape.slice_late;
        else if (!strcmp(w, "near")) *got = (int)tape.slice_near;
        else if (!strcmp(w, "glitches")) *got = (int)tape.glitches;         /* plan 06-03 */
        else if (!strcmp(w, "glitch_skips")) *got = (int)tape.glitch_skips;
        else if (!strcmp(w, "glitch_mode")) *got = (int)tape.glitch_mode;
        else if (!strcmp(w, "glitch_win")) *got = (int)ui.glitch_win;
        else if (!strcmp(w, "gword_mode")) *got = (int)NPIQ_GLITCH_MODE(ui.gword) | (ui.gword & NPIQ_GLITCH_REV ? 4 : 0) |
                                                  (ui.gword & NPIQ_GLITCH_HALF ? 8 : 0);
        else if (!strcmp(w, "arp")) *got = ui.arp_down;
        else if (!strcmp(w, "lit_arp")) *got = (int)(ui.lit >> B_ARP & 1u);
        else if (!strcmp(w, "rec_note"))   /* the last recorded note's step on TRACK 4, as shown (-1: not TRACK 4) */
            *got = rec_last.track == NPIQ_TRACK_TAPE
                       ? view()->trk[NPIQ_TRACK_TAPE].step[rec_last.pos & (NPIQ_STEPS_MAX - 1u)].note : -1;
        else if (!strncmp(w, "step_on", 7) && w[7] >= '0' && w[7] <= '9' && !w[8])
            *got = view()->trk[NPIQ_TRACK_TAPE].step[w[7] - '0'].on;
        else if (!strncmp(w, "note", 4) && w[4] >= '0' && w[4] <= '9' && !w[5])
            *got = view()->trk[NPIQ_TRACK_TAPE].step[w[4] - '0'].note;
        else return 0;
    }
    else if (!strcmp(what, "notes_pushed"))
        *got = (int)ks.pushed;
    else if (!strcmp(what, "notes_full"))
        *got = (int)notes_full;
    /* MIDI (plan 07-03) */
    else if (!strcmp(what, "midi_in_notes")) *got = (int)mid.notes;
    else if (!strcmp(what, "midi_in_ignored")) *got = (int)mid.ignored;
    else if (!strcmp(what, "midi_in_ble")) *got = (int)mid.ble;
    else if (!strcmp(what, "midi_in_cc")) *got = (int)mid.cc;
    else if (!strcmp(what, "midi_cc_unmapped")) *got = (int)mid.cc_unmapped;
    else if (!strcmp(what, "midi_pc")) *got = (int)mid.pc;
    else if (!strcmp(what, "midi_pc_ignored")) *got = (int)mid.pc_ignored;
    else if (!strcmp(what, "midi_rt_in")) *got = (int)mid.rt;
    else if (!strcmp(what, "midi_in_other")) *got = (int)mid.other;
    else if (!strcmp(what, "midi_in_refused")) *got = (int)mid.refused;
    else if (!strcmp(what, "midi_cc_out")) *got = (int)mid.cc_out;
    else if (!strcmp(what, "midi_listen")) *got = (int)midi_listen;
    else if (!strcmp(what, "midi_held")) {
        uint32_t k, n = 0;
        for (k = 0; k < 8u; k++)
            n += (uint32_t)__builtin_popcount(mid.held[k >> 2][k & 3u]);
        *got = (int)n;
    }
    else if (!strcmp(what, "midi_off_wait")) {
        uint32_t k, n = 0;
        for (k = 0; k < 8u; k++)
            n += (uint32_t)__builtin_popcount(mid.off_wait[k >> 2][k & 3u]);
        *got = (int)n;
    }
    else if (!strcmp(what, "midi_owed")) *got = (int)midi_owed(&mo);
    else if (!strcmp(what, "midi_relocks")) *got = (int)mo.relocks;
    else if (!strcmp(what, "midi_lost_on")) *got = (int)mo.lost_on;
    else if (!strcmp(what, "midi_lost_off")) *got = (int)mo.lost_off;
    else if (!strcmp(what, "midi_orphans")) *got = (int)mo.orphans;
    else if (!strcmp(what, "midi_retrigs")) *got = (int)mo.retrigs;
    else if (!strcmp(what, "midi_sent")) *got = (int)mo.sent_pkts;
    else if (!strcmp(what, "midi_waiting")) *got = (int)(mo.w - mo.r);
    else if (!strcmp(what, "midi_head")) {   /* the next packet: its status byte, or -1 none */
        *got = mo.w == mo.r ? -1 : (int)(mo.ring[mo.r & (MIDI_RING - 1u)].pkt >> 8 & 0xFFu);
    }
    else if (!strcmp(what, "midi_head_ms"))  /* how far its due time is, ms */
        *got = mo.w == mo.r ? 0 : (int32_t)(mo.ring[mo.r & (MIDI_RING - 1u)].due - midi_now()) / (int32_t)MIDI_TICKS_PER_MS;
    else if (!strcmp(what, "midi_tick_dropped")) *got = (int)midi_tick_dropped;
    else if (!strcmp(what, "midi_rt_full")) *got = (int)midi_rt_full;
    else if (!strcmp(what, "midi_tap_lost")) *got = (int)(mtap.lost_on + mtap.lost_off);
    /* the clock in (plan 07-04): clk_state (CI_ST_*: 0 idle, 1 acquiring, 2 locked, 3 lost, 4 ignored), clk_src
     * (CI_SRC_*: 0 int, 1 usb, 2 trs), the status band's (status_clock: enum ui_clock, status_locked), the tempo
     * measured and written (bpm100), and every counter */
    else if (!strcmp(what, "clk_state")) *got = (int)clockin_state(&cin);
    else if (!strcmp(what, "clk_src")) *got = (int)clockin_source(&cin);
    else if (!strcmp(what, "status_clock")) *got = (int)ui.m.clock;
    else if (!strcmp(what, "status_locked")) *got = (int)ui.m.clock_locked;
    else if (!strcmp(what, "clk_bpm")) *got = (int)cin.bpm_meas;
    else if (!strcmp(what, "clk_written")) *got = (int)cin.bpm_written;
    else if (!strcmp(what, "bpm100")) *got = (int)bpm100;
    else if (!strcmp(what, "clk_f8")) *got = (int)cin.f8;
    else if (!strcmp(what, "clk_starts")) *got = (int)cin.starts;
    else if (!strcmp(what, "clk_start_tick")) *got = (int)cin.start_tick_req;
    else if (!strcmp(what, "clk_writes")) *got = (int)cin.writes;
    else if (!strcmp(what, "clk_losts")) *got = (int)cin.losts;
    else if (!strcmp(what, "clk_relocks")) *got = (int)cin.relocks;
    else if (!strcmp(what, "clk_gone")) *got = (int)cin.gone;
    else if (!strcmp(what, "clk_other_port")) *got = (int)cin.other_port;
    else if (!strcmp(what, "clk_fb_ignored")) *got = (int)cin.fb_ignored;
    else if (!strcmp(what, "clk_fc_ignored")) *got = (int)cin.fc_ignored;
    else if (!strcmp(what, "clk_spp_ignored")) *got = (int)cin.spp_ignored;
    else if (!strcmp(what, "clk_play_ignored")) *got = (int)cin.play_ignored;
    else if (!strcmp(what, "clk_clamped")) *got = (int)cin.clamped;
    else if (!strcmp(what, "clk_late")) *got = (int)(cin.late + cin.start_late);
    else if (!strcmp(what, "clk_no_ref")) *got = (int)cin.no_ref;
    else if (!strcmp(what, "clk_gaps")) *got = (int)cin.gaps_dropped;
    else if (!strcmp(what, "clk_line_relocks")) *got = (int)cin.line_relocks;
    /* the TAPE's source (plan 07-04): what the knob asks (usb_src), the route (usb_route), renders with no input
     * (usb_in_null); the core's switches and its blocks missing: tape_src_switches, tape_ext_missing (below) */
    else if (!strcmp(what, "usb_src")) *got = (int)usb_src_want;
    else if (!strcmp(what, "usb_route")) *got = (int)usb_route_on;
    else if (!strcmp(what, "usb_in_null")) *got = (int)usb_in_null;
    else if (!strcmp(what, "stamps"))
        *got = (int)ks.stamps;
    else if (!strcmp(what, "recorded"))
        *got = (int)st.recorded;
    else if (!strcmp(what, "rec_refused"))
        *got = (int)st.rec_refused;
    else if (!strcmp(what, "lost"))
        *got = (int)npiq_note_lost(&eng);
    else if (!strcmp(what, "live_hits"))
        *got = (int)eng.live_hits;
    else if (!strcmp(what, "fm_patch"))  /* plan 04-03: the FM patch the render took, its notes, the keys' key-ups */
        *got = (int)eng.fm_patch;
    else if (!strcmp(what, "fm_notes"))
        *got = (int)eng.fm_r.notes;
    else if (!strcmp(what, "cloud_patch"))  /* plan 04-06: the CLOUD patch the render took, its notes */
        *got = (int)eng.cloud_patch;
    else if (!strcmp(what, "cloud_notes"))
        *got = (int)eng.cloud_r.notes;
    else if (!strcmp(what, "cloud_held")) {  /* the CLOUD voices holding a note (gate on): host tests only */
        uint32_t v;
        for (*got = 0, v = 0; v < eng.cloud.nv; v++)
            *got += eng.cloud.v[v].on && eng.cloud.v[v].gate;
    }
    else if (!strcmp(what, "keyups"))
        *got = (int)ks.released;
    else if (!strcmp(what, "fm_held")) {  /* the FM voices holding a note (gate on): host tests only */
        uint32_t v;
        for (*got = 0, v = 0; v < eng.fm.nv; v++)
            *got += eng.fm.v[v].on && eng.fm.v[v].gate;
    }
    else if (!strcmp(what, "frames"))
        *got = ui.frames;
    else if (!strcmp(what, "rec_pos"))
        *got = rec_last.pos;
    else if (!strcmp(what, "rec_dev"))
        *got = (int)rec_last.dev;
    else if (!strcmp(what, "rec_kit"))
        *got = p->trk[rec_last.track & 3u].step[rec_last.pos % NPIQ_STEPS_MAX].kit;
    else if (!strcmp(what, "rec_lock"))
        *got = (int)steps_lock10(p, rec_last.track & 3u, rec_last.pos % NPIQ_STEPS_MAX);
    else if (!strcmp(what, "rec_want")) {
        int32_t l = steps_record_lock10(p, rec_last.track & 3u, rec_last.inst, rec_last.dev, rec_last.half);
        *got = l ? (int)l : (int)STEPS_LOCK_NONE;
    } else if (!strcmp(what, "rec_err")) {
        int32_t d = eng.inst_dev[rec_last.inst & 7u] - rec_last.dev;
        *got = (int)(d < 0 ? -d : d);
    }
    else if (!strcmp(what, "screen"))
        *got = ui.m.screen;
    else if (!strcmp(what, "want_waits"))
        *got = (int)ui.want_waits;
    else if (!strcmp(what, "hitsnap")) {
        int i;
        for (i = 0; i < (int)NPIQ_KIT_INSTR; i++)
            hit_snap[i] = eng.inst_hits[i];
        *got = 0;
    } else if (!strcmp(what, "devsnap")) {
        int i;
        for (i = 0; i < (int)NPIQ_KIT_INSTR; i++)
            dev_max[i] = 0;
        *got = 0;
    } else if (!strncmp(what, "hitsince", 8) && what[8] >= '0' && what[8] <= '7' && !what[9])
        *got = (int)(eng.inst_hits[what[8] - '0'] - hit_snap[what[8] - '0']);
    else if (!strncmp(what, "devmax", 6) && what[6] >= '0' && what[6] <= '7' && !what[7])
        *got = (int)dev_max[what[6] - '0'];
    else if (!strcmp(what, "idrag"))
        *got = ms_of(cur_idrag10(st.inst));
    else if (!strcmp(what, "ijitter"))
        *got = cur_ijitter(st.inst);
    else if (!strcmp(what, "ichance"))
        *got = cur_ichance(st.inst);
    else if (!strcmp(what, "irico"))
        *got = cur_irico(st.inst);
    else if (!strcmp(what, "lit_lfo") || !strcmp(what, "lit_env"))
        *got = (int)(ui.lit >> (what[5] == 'f' ? B_LFO : B_ENV) & 1u);
    else if (!strcmp(what, "lit_fx"))
        *got = (int)(ui.lit >> B_FX & 1u);
    else if (!strncmp(what, "sig_", 4)) {   /* SIGNAL (plan 05-05) */
        const char *w = what + 4;
        const npiq_fx_signal *fx = cur_fx();
        const npiq_pump_signal *pu = cur_pump();
        if (!strcmp(w, "page")) *got = ui.m.screen == UI_SCREEN_SIGNAL ? ui.gpage : 0;
        else if (!strcmp(w, "lens")) *got = ui.m.signal.lens;
        else if (!strcmp(w, "pump")) *got = cur_sig(f)->pump;
        else if (!strcmp(w, "echo")) *got = cur_sig(f)->echo;
        else if (!strcmp(w, "reverb")) *got = cur_sig(f)->reverb;
        else if (!strcmp(w, "etime")) *got = fx->echo_time;
        else if (!strcmp(w, "esync")) *got = fx->echo_sync;
        else if (!strcmp(w, "efb")) *got = fx->echo_fb;
        else if (!strcmp(w, "etone")) *got = fx->echo_tone;
        else if (!strcmp(w, "eret")) *got = fx->echo_ret;
        else if (!strcmp(w, "rdecay")) *got = fx->rev_decay;
        else if (!strcmp(w, "rdamp")) *got = fx->rev_damp;
        else if (!strcmp(w, "rret")) *got = fx->rev_ret;
        else if (!strcmp(w, "key")) *got = pu->key;
        else if (!strcmp(w, "depth")) *got = pu->depth;
        else if (!strcmp(w, "attack")) *got = pu->attack;
        else if (!strcmp(w, "hold")) *got = pu->hold;
        else if (!strcmp(w, "release")) *got = pu->release;
        else if (!strcmp(w, "pat_wear")) *got = view()->master.wear;
        else if (!strcmp(w, "pat_depth")) *got = view()->pump.depth;
        else if (!strcmp(w, "pat_eret")) *got = view()->fx.echo_ret;
        else if (!strcmp(w, "pat_pump")) *got = view()->signal[f].pump;
        else if (!strcmp(w, "hits")) *got = (int)eng.pump_hits;
        else if (!strcmp(w, "asked")) *got = (int)ui.hits_asked;
        else if (!strcmp(w, "scope_on")) *got = (int)scope.on;
        else if (!strcmp(w, "scope_n")) *got = (int)npiq_engine_scope_index(&eng);
        else if (!strcmp(w, "torn")) *got = (int)ui.scope_torn;
        else if (!strcmp(w, "kept")) *got = (int)ui.scope_kept;
        else if (!strcmp(w, "res_moves")) *got = ui.res_moves;
        else if (!strcmp(w, "res_snap")) { res_snap = ui.res_moves; *got = 0; }   /* a snapshot (always 0) */
        else if (!strcmp(w, "res_since")) *got = ui.res_moves - res_snap;
        else if (!strcmp(w, "res_peak")) {
            int i, pk = 0;
            for (i = 0; i < UI_SIG_COLS; i++)
                pk = ui.m.signal.res[i] > pk ? ui.m.signal.res[i] : (-ui.m.signal.res[i] > pk ? -ui.m.signal.res[i] : pk);
            *got = pk;
        } else if (!strcmp(w, "ring_peak") || !strcmp(w, "ring_res")) {   /* the rings as they are (host checks) */
            int i, pk = 0;
            for (i = 0; i < (int)NPIQ_SCOPE_LEN; i++) {
                int v = w[5] == 'p' ? scope.clean[i] : scope.worn[i] - scope.clean[i];
                v = v < 0 ? -v : v;
                pk = v > pk ? v : pk;
            }
            *got = pk;
        } else if (!strcmp(w, "curve_max")) {
            int i;
            for (*got = 0, i = 0; i < UI_SIG_COLS; i++)
                *got = ui.m.signal.curve[i] > *got ? ui.m.signal.curve[i] : *got;
        } else if (!strcmp(w, "fxdown")) *got = ui.fx_down;
        else if (!strncmp(w, "label", 5) && w[5] >= '0' && w[5] <= '3' && !w[6]) *got = ui.m.knob_label[w[5] - '0'];
        else return 0;
    }
    else if (!strcmp(what, "ppage"))
        *got = ui.m.screen == UI_SCREEN_PITCH ? ui.ppage : 0;
    else if (!strncmp(what, "pitch_", 6) && pslot(f) >= 0 && strcmp(what, "pitch_applies")) {
        npiq_track_pitch b;
        const char *w = what + 6;
        cur_pitch(f, &b);
        if (!strcmp(w, "own")) *got = b.own;
        else if (!strcmp(w, "table")) *got = b.table;
        else if (!strcmp(w, "ref")) *got = b.ref;
        else if (!strcmp(w, "depth")) *got = b.drift_depth;
        else if (!strcmp(w, "glide")) *got = b.glide_ms;
        else if (!strcmp(w, "spread")) *got = b.spread;
        else if (!strcmp(w, "rate")) *got = b.drift_rate;
        else if (!strcmp(w, "vrate")) *got = b.vib_rate;
        else if (!strcmp(w, "vib")) *got = b.vib_depth;
        else if (!strcmp(w, "delay")) *got = b.vib_delay_ms;
        else if (!strcmp(w, "pending")) *got = want.pset[pslot(f)];
        else return 0;
    } else if (!strcmp(what, "pitch_applies"))
        *got = (int)eng.pitch_applies;
    else if (!strcmp(what, "mts_taken"))   /* plan 04-09: MTS SysEx and the bank's handover */
        *got = (int)ui.mts_taken;
    else if (!strcmp(what, "mts_length") || !strcmp(what, "mts_byte") || !strcmp(what, "mts_checksum") ||
             !strcmp(what, "mts_program"))
        *got = (int)ui.mts_refused[what[4] == 'l' ? NPIQ_MTS_LENGTH : what[4] == 'b' ? NPIQ_MTS_BYTE
                                   : what[4] == 'c' ? NPIQ_MTS_CHECKSUM : NPIQ_MTS_PROGRAM];
    else if (!strcmp(what, "mts_clamped"))
        *got = (int)ui.mts_clamped;
    else if (!strcmp(what, "mts_mismatch"))
        *got = (int)ui.mts_mismatch;
    else if (!strcmp(what, "bank_publishes"))
        *got = (int)ui.bank_publishes;
    else if (!strcmp(what, "bank_waits"))
        *got = (int)ui.bank_waits;
    else if (!strcmp(what, "bank_takes"))
        *got = (int)eng.bank_takes;
    else if (!strcmp(what, "bank_pending"))
        *got = (int)npiq_tuning_pending(&eng) + tbank_dirty;
    else if (!strcmp(what, "bank_same"))   /* 1: the render's bank equals the app's, every byte */
        *got = !memcmp(&eng.bank, &tbank, sizeof tbank);
    else if (!strncmp(what, "tun", 3) && what[3] >= '0' && what[3] <= '9' && strchr(what, '_')) {
        /* tun8_4: user table 8's offset for class 4 (E), hundredths of a cent, in the app's bank (tables 8-15) */
        int tb = atoi(what + 3), c = atoi(strchr(what, '_') + 1);
        if (tb < (int)NPIQ_TUNING_FACTORY || tb >= (int)NPIQ_TUNINGS || c < 0 || c > 11)
            return 0;
        *got = tbank.user[tb - (int)NPIQ_TUNING_FACTORY].off[c];
    } else if (!strncmp(what, "pv_tun", 6) && what[6] >= '0' && what[6] <= '9')
        *got = ui.m.pitch.tun10[atoi(what + 6) % UI_PITCH_CLASSES];   /* the PITCH view's band 1, tenths of a cent */
    else if (!strcmp(what, "pat_own") || !strcmp(what, "pat_table") || !strcmp(what, "pat_depth")) {
        const npiq_track_pitch *b = &view()->trk[f].slot.pitch;
        *got = what[4] == 'o' ? b->own : what[4] == 't' ? b->table : b->drift_depth;
    } else if (!strncmp(what, "pw_", 3) && pslot(f) >= 0 && (what[strlen(what) - 1] == '0' || what[strlen(what) - 1] == '1')) {
        int j = what[strlen(what) - 1] - '0';
        uint32_t w = eng.pitch_word[pslot(f)][j];
        if (!strncmp(what, "pw_on", 5)) *got = (w & NPIQ_PW_ON) != 0u;
        else if (!strncmp(what, "pw_note", 7)) *got = (int)(w & 127u);
        else if (!strncmp(what, "pw_dev", 6)) *got = (int)npiq_pw_dev10(w);
        else if (!strncmp(what, "pw_drift", 8)) *got = (int)eng.pitch_drift[pslot(f)][j];
        else return 0;
    } else if (!strncmp(what, "pv_", 3) && ui.m.screen == UI_SCREEN_PITCH) {
        int j = what[strlen(what) - 1] - '0';
        if (!strcmp(what, "pv_patch")) *got = ui.m.pitch.patch;
        else if (j < 0 || j > 3) return 0;
        else if (!strncmp(what, "pv_label", 8)) *got = ui.m.knob_label[j];
        else if (j > 1) return 0;
        else if (!strncmp(what, "pv_on", 5)) *got = ui.m.pitch.v_on[j];
        else if (!strncmp(what, "pv_class", 8)) *got = ui.m.pitch.v_class[j];
        else if (!strncmp(what, "pv_dev", 6)) *got = ui.m.pitch.v_dev10[j];
        else return 0;
    }
    else if (!strncmp(what, "snd_", 4) && pslot(f) >= 0) {   /* SOUND (plan 04-08), the focus TRACK's */
        const char *w = what + 4;
        const npiq_fm_patch *fp = fm_in_force();
        const npiq_cloud_patch *cp = cloud_in_force();
        const npiq_fm_op_set *o = &fp->op[ui.sop & 3u];
        int fm = f == (int)NPIQ_TRACK_FM;
        if (!strcmp(w, "page")) *got = ui.m.screen == UI_SCREEN_SOUND ? ui.spage : 0;
        else if (!strcmp(w, "op")) *got = ui.sop;
        else if (!strcmp(w, "own")) *got = fm ? cur_fm_sound()->own : cur_cloud_sound()->own;
        else if (!strcmp(w, "factory")) *got = fm ? cur_fm_sound()->factory : cur_cloud_sound()->factory;
        else if (!strcmp(w, "req")) *got = (int)(fm ? eng.fm_patch_req : eng.cloud_patch_req);
        else if (!strcmp(w, "pat_own")) *got = fm ? view()->fm_sound.own : view()->cloud_sound.own;
        else if (!strcmp(w, "pat_factory")) *got = fm ? view()->fm_sound.factory : view()->cloud_sound.factory;
        else if (!strcmp(w, "pending")) *got = want.sset[pslot(f)];
        else if (!strcmp(w, "alg")) *got = fp->alg;
        else if (!strcmp(w, "fb")) *got = fp->fb;
        else if (!strcmp(w, "level")) *got = o->level;
        else if (!strcmp(w, "coarse")) *got = o->coarse;
        else if (!strcmp(w, "atk")) *got = fm ? o->attack : cp->amp.attack;
        else if (!strcmp(w, "fatk")) *got = cp->flt.attack;
        else if (!strcmp(w, "mode")) *got = fp->mode;
        else if (!strcmp(w, "band")) *got = fp->bandlimit;
        else if (!strcmp(w, "cut")) *got = cp->cutoff;
        else if (!strcmp(w, "reso")) *got = cp->reso;
        else if (!strcmp(w, "osc")) *got = cp->osc;
        else if (!strcmp(w, "wave")) *got = cp->wave;
        else if (!strcmp(w, "playing")) /* the render's patch in force is the pattern's own (1) or a factory one (0) */
            *got = fm ? eng.fm_cur == &eng.fm_sound_in.patch : eng.cloud_cur == &eng.cloud_sound_in.patch;
        else if (!strcmp(w, "held_alg")) {   /* the algorithm of the FM voice holding a note (-1 none) */
            uint32_t v;
            *got = -1;
            for (v = 0; v < eng.fm.nv; v++)
                if (eng.fm.v[v].on && eng.fm.v[v].gate)
                    *got = (int)eng.fm.v[v].alg;
        } else if (!strcmp(w, "patch")) *got = ui.m.screen == UI_SCREEN_SOUND ? ui.m.sound.patch : -1;
        else if (!strncmp(w, "label", 5) && w[5] >= '0' && w[5] <= '3' && !w[6]) *got = ui.m.knob_label[w[5] - '0'];
        else return 0;
    } else if (!strcmp(what, "sound_applies"))
        *got = (int)eng.sound_applies;
    else if (!strcmp(what, "band_snap")) {   /* snapshot of bands 0-5 as last drawn (always 0) */
        int k;
        for (k = 0; k < UI_BANDS; k++)
            band_snap[k] = band_hash[k];
        *got = 0;
    } else if (!strcmp(what, "stale")) {   /* plan 07-08: bands on the panel that differ from a fresh paint of the
                                            * state (bit per band); -1 while a redraw is owed (dirty) or the opening runs */
        int k;
        *got = 0;
        if (ui.dirty || ui.open_state == OPEN_RUN)
            *got = -1;
        else
            for (k = 0; k < UI_BANDS; k++) {
                ui_band b;
                uint32_t h = 2166136261u, i;
                lcd_sync();
                band_paint(k, &b);
                for (i = 0; i < UI_BAND_PX; i++)
                    h = (h ^ cv_px[i]) * 16777619u;
                if (h != band_hash[k])
                    *got |= 1 << k;
            }
    } else if (!strcmp(what, "bands_moved")) {   /* bands 1-4 changed since the snapshot (bit per band) */
        int k;
        *got = 0;
        for (k = 1; k <= 4; k++)
            if (band_hash[k] != band_snap[k])
                *got |= 1 << k;
    }
    else if (!strcmp(what, "lit_edit"))
        *got = (int)(ui.lit >> B_EDIT & 1u);
    else if (!strcmp(what, "tpage"))
        *got = ui.m.screen == UI_SCREEN_TIME ? ui.tpage : 0;
    else if (!strcmp(what, "igrav"))
        *got = cur_igrav(st.inst);
    else if (!strcmp(what, "ibounce"))
        *got = cur_ibounce(st.inst);
    else if (!strcmp(what, "idecay"))
        *got = cur_idecay(st.inst);
    else if (!strcmp(what, "tgrav"))
        *got = cur_tgrav(f);
    else if (!strcmp(what, "tbounce"))
        *got = cur_tbounce(f);
    else if (!strcmp(what, "tdecay"))
        *got = cur_tdecay(f);
    else if (!strcmp(what, "rico_mark"))
        *got = ui.m.screen == UI_SCREEN_TIME && ui.tpage == 2u ? ui.mark : -1;
    else if (!strcmp(what, "fig_n") || !strcmp(what, "fig_gap1") || !strcmp(what, "fig_gap1s")) {
        uint32_t g[NPIQ_RICO_COUNT_MAX];
        int32_t g1;
        uint32_t nn = fig_gaps(g, &g1);
        *got = what[4] == 'n' ? (int)nn : !strcmp(what, "fig_gap1") ? (g1 < 0 ? -1 : (int)live_ms10(g1)) : (int)g1;
    } else if (!strcmp(what, "gaparm")) {
        gm.inst = st.inst & 7;
        gm.have0 = 0;
        gm.gap = -1;
        gm.armed = 1;
        *got = 0;
    } else if (!strcmp(what, "render_hold") || !strcmp(what, "render_go")) {
        render_hold = what[7] == 'h';
        *got = 0;
    } else if (!strcmp(what, "marksnap")) {
        mark_snap = ui.mark_moves;
        *got = 0;
    } else if (!strcmp(what, "marksince"))
        *got = (int)(ui.mark_moves - mark_snap);
    else if (!strcmp(what, "bounce_gap1"))
        *got = (int)gm.gap;
    else if (!strcmp(what, "gap_err")) {
        uint32_t g[NPIQ_RICO_COUNT_MAX];
        int32_t g1;
        (void)fig_gaps(g, &g1);
        *got = gm.gap < 0 || g1 < 0 ? -1 : (int)(gm.gap > g1 ? gm.gap - g1 : g1 - gm.gap);
    } else if (!strcmp(what, "rico_fixture")) {
        fixture_voice = f == NPIQ_TRACK_KIT ? (int)(st.inst & 7u) : (int)NPIQ_KIT_INSTR + f - 1;
        want.any = 1;
        *got = 0;
    } else if (!strcmp(what, "tchance"))
        *got = cur_tchance(f);
    else if (!strcmp(what, "trico"))
        *got = cur_trico(f);
    else if (!strcmp(what, "band_focus"))
        *got = ui.m.screen == UI_SCREEN_TIME ? ui.m.band_focus : -1;
    else if (!strncmp(what, "band_dim", 8) && what[8] >= '0' && what[8] <= '3' && !what[9])
        *got = ui.m.screen == UI_SCREEN_TIME && ui.m.band_steps[what[8] - '0'] == 0u;
    else if (!strncmp(what, "kit_hits", 8) && what[8] >= '0' && what[8] <= '7' && !what[9])
        *got = (int)eng.inst_hits[what[8] - '0'];
    else if (!strcmp(what, "page"))
        *got = st.page;
    else if (!strcmp(what, "inst"))
        *got = st.inst;
    else if (!strcmp(what, "etype"))
        *got = st.type;
    else if (!strcmp(what, "held"))
        *got = st.held;
    else if (!strcmp(what, "heldon"))
        *got = ui.m.held;
    else if (!strcmp(what, "queued"))
        *got = st.count;
    else if (!strcmp(what, "refused"))
        *got = (int)st.refused;
    else if (!strcmp(what, "full"))
        *got = (int)st.full;
    else if (!strcmp(what, "deferred_any"))
        *got = ui.deferred > 0u;
    else if (!strcmp(what, "nlocks"))
        *got = p->trk[f].nlocks;
    else if (!strcmp(what, "keymap")) {
        static const uint8_t pw[16] = PLAT_WHITE_KEYS, pb[11] = PLAT_BLACK_KEYS, sw[16] = STEPS_WHITE_KEYS,
                             sb[11] = STEPS_BLACK_KEYS;
        *got = !memcmp(pw, sw, sizeof pw) && !memcmp(pb, sb, sizeof pb);
    } else if (!strcmp(what, "ledbright"))
        *got = (int)steps_white_mask(ui.led_bright);
    /* plan 07-05: legend (enum ui_ovl), legend_state (enum layer_state of the LAYER that holds), legend_n (blocks
     * drawn), legend_keys (the keys the legend lists, plat keys), legend_lit (1: the lit keys are exactly those),
     * legend_hi (the strong blocks), lheldK / lrelK (the self-check above), home_ign (HOME pressed under a LAYER) */
    else if (!strcmp(what, "legend"))
        *got = ui.m.ovl;
    else if (!strcmp(what, "legend_state"))
        *got = ui.lay_state;
    else if (!strcmp(what, "legend_n")) {
        int i;
        for (*got = 0, i = 0; ui.m.blk && i < UI_BLOCKS; i++)
            *got += ui.m.blk[i].top != UI_KNOB_BLANK;
    } else if (!strcmp(what, "legend_keys"))
        *got = ui.m.ovl == UI_OVL_LEGEND ? (int)layers_keys((enum layer_state)ui.lay_state, whites_in()) : 0;
    else if (!strcmp(what, "legend_lit"))
        *got = (ui.led_bright | ui.led_mid | ui.led_dim) == layers_keys((enum layer_state)ui.lay_state, whites_in());
    else if (!strcmp(what, "legend_hi"))
        *got = ui.m.hi;
    else if (!strcmp(what, "dim_calls"))
        *got = (int)dim_calls;
    else if (!strcmp(what, "home_ign"))
        *got = ui.home == HOME_IGN;
    else if (num_after(what, "lheld", &n))
        *got = lcheck((uint32_t)n, 1);
    else if (num_after(what, "lrel", &n))
        *got = lcheck((uint32_t)n, 0);
    else if (!strcmp(what, "ledmid"))
        *got = (int)steps_white_mask(ui.led_mid);
    else if (!strcmp(what, "leddim"))
        *got = (int)steps_white_mask(ui.led_dim);
    else if (num_after(what, "step_on", &n))
        *got = steps_step_on(p, (uint32_t)f, (uint32_t)n, st.inst);
    else if (num_after(what, "lock", &n))
        *got = (int)steps_lock10(p, (uint32_t)f, (uint32_t)n);
    else if (num_after(what, "eff", &n))
        *got = (int)steps_effective_lock10(p, (uint32_t)f, st.inst, (uint32_t)n, bpm100);
    else if (num_after(what, "chance", &n))
        *got = p->trk[f].step[n].prob;
    else if (num_after(what, "rico", &n))
        *got = (p->trk[f].step[n].flags & NPIQ_STEP_RICOCHET) != 0u;
    else if (!strcmp(what, "drag"))
        *got = cur_drag10(f) / 10;
    else if (!strcmp(what, "jitter"))
        *got = cur_jitter(f);
    else if (!strcmp(what, "length"))
        *got = cur_length(f);
    else if (!strcmp(what, "div"))
        *got = div_shown[cur_div(f)];
    else if (!strcmp(what, "pitch"))            /* the PITCH DEVIATION as PRESETS shows it (the nearest SCENE's) */
        *got = scn_near()->cents[f];
    /* the SCENES (plan 07-01): the morph, the page, each SCENE's own values for the focus TRACK (DRAG in tenths of
     * ms; ikdrag / ikjit: the KIT's focus instrument), and the pattern's as published (pat_*) */
    else if (!strcmp(what, "morph"))
        *got = morph;
    /* projects (plan 07-02): slot (the current, 1-8), saves, loads, undos, save_rc (the last save: 0 saved, < 0 not),
     * save_state (0 idle, 1 a save waits for STOP), pending_slot (1-8, 0 none), locked (a bit per slot), file_writes
     * (project writes begun), slot_refused (asks refused: locked, busy), undo_have, bpm (hundredths), pat_hash (FNV-1a of
     * the published pattern's bytes, 31 bits), proj_hash (of the pattern, both SCENES, the morph and the tempo),
     * tun_unsaved, slot_down (SAVE's LAYER held), set_slot (the settings' slot as written) */
    else if (!strcmp(what, "slot"))
        *got = sv.slot + 1;
    else if (!strcmp(what, "saves"))
        *got = (int)sv.saves;
    else if (!strcmp(what, "loads"))
        *got = (int)sv.loads;
    else if (!strcmp(what, "undos"))
        *got = (int)sv.undos;
    else if (!strcmp(what, "save_rc"))
        *got = sv.save_rc;
    else if (!strcmp(what, "save_state"))
        *got = sv.state;
    else if (!strcmp(what, "pending_slot"))
        *got = sv.state == SV_PENDING ? sv.pend_slot + 1 : 0;
    else if (!strcmp(what, "locked"))
        *got = sv.locked;
    else if (!strcmp(what, "file_writes"))
        *got = (int)sv.file_writes;
    else if (!strcmp(what, "slot_refused"))
        *got = (int)sv.refused;
    else if (!strncmp(what, "perf_", 5)) {  /* plan 08-01: the measuring build */
        const char *w = what + 5;
        const npiq_pattern *v = view();
        perf_t q;
        perf_snap(&q);
        if (!strcmp(w, "state")) *got = perf_state;
        else if (!strcmp(w, "req")) *got = perf_req;
        else if (!strcmp(w, "play")) *got = perf_play;
        else if (!strcmp(w, "blocks")) *got = (int)q.blocks;
        else if (!strcmp(w, "sum")) *got = (int)q.sum;
        else if (!strcmp(w, "max")) *got = (int)q.max;
        else if (!strcmp(w, "sat")) *got = (int)q.sat;
        else if (!strcmp(w, "odd")) *got = (int)q.odd;
        else if (!strncmp(w, "bin", 3) && w[3] >= '0' && w[3] <= '7' && !w[4]) *got = (int)q.bins[w[3] - '0'];
        else if (!strcmp(w, "np_taken")) *got = (int)perf_np_taken;
        else if (!strcmp(w, "np_refused")) *got = (int)perf_np_refused;
        else if (!strcmp(w, "bands_over")) *got = (int)perf_bands_over;
        else if (!strcmp(w, "bands_max")) *got = ui.bands_max;
        else if (!strcmp(w, "midi_late")) *got = (int)perf_midi_late;
        else if (!strcmp(w, "wear")) *got = v->master.wear;
        else if (!strcmp(w, "echo_fb")) *got = v->fx.echo_fb;
        else if (!strcmp(w, "pump")) *got = v->pump.depth;
        else if (!strcmp(w, "fm_alg")) *got = v->fm_sound.own ? v->fm_sound.patch.alg : -1;
        else if (!strcmp(w, "cloud_osc")) *got = v->cloud_sound.own ? v->cloud_sound.patch.osc : -1;
        else if (!strcmp(w, "tape_armed")) *got = tape.rec_req != 0u;
        else if (!strcmp(w, "drag0")) *got = v->trk[0].drag10;
        else if (!strcmp(w, "live0")) *got = v->trk[0].live;
        else if (!strncmp(w, "steps", 5) && w[5] >= '0' && w[5] <= '3' && !w[6]) {   /* steps on in TRACK N's length */
            int k, c = 0, t = w[5] - '0';
            for (k = 0; k < v->trk[t].length; k++)
                c += v->trk[t].step[k].on != 0;
            *got = c;
        } else if (!strncmp(w, "div", 3) && w[3] >= '0' && w[3] <= '3' && !w[4]) *got = v->trk[w[3] - '0'].div;
        else
            return 0;
    }
    else if (!strcmp(what, "undo_have"))
        *got = undo.have;
    else if (!strcmp(what, "bpm"))
        *got = (int)bpm100;
    else if (!strcmp(what, "tun_unsaved"))
        *got = sv.tun_unsaved;
    else if (!strcmp(what, "slot_down"))
        *got = sv.down;
    else if (!strcmp(what, "quiet_ms"))   /* stopped and quiet this long (0: not) */
        *got = sv.quiet ? (int)(plat_ms() - sv.quiet_at) : 0;
    else if (!strcmp(what, "set_slot")) {
        settings_t r;
        *got = plat_store_load(OBJ_SETTINGS, &r, sizeof r) == (int)sizeof r ? r.slot + 1 : 0;
    } else if (!strcmp(what, "pat_hash"))
        *got = (int)(proj_hash(0) & 0x7FFFFFFFu);
    else if (!strcmp(what, "proj_hash"))
        *got = (int)(proj_hash(1) & 0x7FFFFFFFu);
    else if (!strncmp(what, "proj_snap", 9) && what[9] >= '0' && what[9] <= '3' && !what[10]) {
        proj_snapv[what[9] - '0'] = proj_hash(1);   /* "expect proj_snapK 0": keep the project's hash (kept by power) */
        *got = 0;
    } else if (!strncmp(what, "proj_same", 9) && what[9] >= '0' && what[9] <= '3' && !what[10])
        *got = proj_hash(1) == proj_snapv[what[9] - '0'];   /* 1: the project now is the one kept as K */
    else if (!strcmp(what, "stpage"))
        *got = ui.stpage == 2u ? 2 : 1;
    else if (!strcmp(what, "scene_b"))
        *got = ui.m.scene_b;
    else if (!strcmp(what, "mute_mask"))
        *got = ui.m.mute_mask;
    else if (!strcmp(what, "scn_applies"))
        *got = (int)ui.scn_applies;
    else if (!strncmp(what, "sc", 2) && (what[2] == 'a' || what[2] == 'b') && what[3] == '_') {
        const npiq_scene *s = &scn[what[2] == 'b'];
        const char *w = what + 4;
        if (!strcmp(w, "drag")) *got = s->drag10[f];
        else if (!strcmp(w, "jitter")) *got = s->jitter[f];
        else if (!strcmp(w, "cents")) *got = s->cents[f];
        else if (!strcmp(w, "wear")) *got = s->wear;
        else if (!strcmp(w, "mutes")) *got = s->mutes;
        else if (!strcmp(w, "ikdrag")) *got = s->kit_drag10[st.inst & 7u];
        else if (!strcmp(w, "ikjit")) *got = s->kit_jitter[st.inst & 7u];
        else return 0;
    } else if (!strcmp(what, "pat_drag"))
        *got = p->trk[f].drag10;
    else if (!strcmp(what, "pat_jitter"))
        *got = p->trk[f].jitter;
    else if (!strcmp(what, "pat_cents"))
        *got = p->trk[f].slot.pitch.cents;
    else if (!strcmp(what, "pat_wear"))
        *got = p->master.wear;
    else if (!strcmp(what, "pat_ikdrag"))
        *got = p->kit_drag10[st.inst & 7u];
    else if (!strcmp(what, "pat_mutes")) {
        int t;
        *got = 0;
        for (t = 0; t < UI_TRACKS; t++)
            *got |= (p->signal[t].mute != 0u) << t;
    }
    else if (!strcmp(what, "wear"))
        *got = cur_master()->wear;
    else if (!strcmp(what, "focus"))
        *got = f;
    else if (!strcmp(what, "edit"))
        *got = ui.m.edit;
    else if (!strcmp(what, "edit_unit"))   /* the knob band's word (its ui/strings.h index): plan 07-07 */
        *got = ui.m.edit_unit;
    else if (!strcmp(what, "keys_up_wait")) {   /* the KEYS key-ups waiting for the live queue (RT-03, plan 07-07) */
        uint32_t k, c = 0;
        for (k = 0; k < 8u; k++)
            c += (uint32_t)__builtin_popcount(up_wait[k >> 2][k & 3u]);
        *got = (int)c;
    }
    else if (!strcmp(what, "bands_max"))
        *got = ui.bands_max;
    /* plan 07-08: save_idle (SAVE let go between SAVE_TAP_MS and SAVE_UNDO_MS), save_armed (the undo cue up),
     * canvas_raced (a band blitted without canvas_take: M0-UI-05) */
    else if (!strcmp(what, "save_idle"))
        *got = (int)save_idle;
    else if (!strcmp(what, "save_armed"))
        *got = sv.armed;
    else if (!strcmp(what, "canvas_raced"))
        *got = (int)canvas_raced;
    /* SETUP and the opening (plan 07-06): screen (above; SETUP is 5), setup_row (the cursor, 0..4), setup_top, setup_val
     * (the cursor row's value: a toggle 0/1, the tempo in hundredths, about 0), settings_bits (rsv[0] in RAM),
     * set_bits (rsv[0] as written in the store; -1 none), su_flags, su_ro, tempo_refused, clk_int_drops, midi_off,
     * opening (1 while drawn), opening_ms (its time; 0 when not running), open_t (the pass's), open_skips */
    else if (!strcmp(what, "setup_row"))
        *got = ui.su_row;
    else if (!strcmp(what, "setup_top"))
        *got = ui.su_top;
    else if (!strcmp(what, "setup_val"))
        *got = su_rows[ui.su_row].kind == SU_TOGGLE ? (set.rsv[0] & su_rows[ui.su_row].bit) != 0u
               : su_rows[ui.su_row].kind == SU_NUMBER ? (int)bpm100 : 0;
    else if (!strcmp(what, "settings_bits"))
        *got = set.rsv[0];
    else if (!strcmp(what, "set_bits")) {
        settings_t r;
        *got = plat_store_load(OBJ_SETTINGS, &r, sizeof r) == (int)sizeof r ? r.rsv[0] : -1;
    } else if (!strcmp(what, "su_flags"))
        *got = ui.su_flags;
    else if (!strcmp(what, "su_ro"))
        *got = (int)su_ro;
    else if (!strcmp(what, "tempo_refused"))
        *got = (int)tempo_refused;
    else if (!strcmp(what, "clk_int_drops"))
        *got = (int)clk_int_drops;
    else if (!strcmp(what, "midi_off"))
        *got = midi_off_rt;
    else if (!strcmp(what, "opening"))
        *got = ui.open_state == OPEN_RUN;
    else if (!strcmp(what, "opening_ms"))
        *got = ui.open_state == OPEN_RUN ? (int)(plat_ms() - ui.open_t0) : 0;
    else if (!strcmp(what, "open_t"))
        *got = (int)ui.open_t;
    else if (!strcmp(what, "open_band"))        /* the next band of the opening's screen pass (0: a pass is whole) */
        *got = ui.open_band;
    else if (!strcmp(what, "open_skips"))
        *got = (int)open_skips;
    else if (!strcmp(what, "msent_snap")) {     /* keep the MIDI packets sent so far (always 0) */
        msent_snap = mo.sent_pkts;
        ccout_snap = mid.cc_out;
        *got = 0;
    } else if (!strcmp(what, "msent_since"))    /* packets sent since the snapshot */
        *got = (int)(mo.sent_pkts - msent_snap);
    else if (!strcmp(what, "cc_since"))         /* CC sent since the snapshot */
        *got = (int)(mid.cc_out - ccout_snap);
    else if (!strcmp(what, "lit_glo"))
        *got = (int)(ui.lit >> B_GLO & 1u);
    else if (!strcmp(what, "k2_label"))         /* KNOB 2's label: 1 tempo, 2 ext, 0 anything else */
        *got = ui.m.knob_label[1] == UI_S_TEMPO ? 1 : ui.m.knob_label[1] == UI_S_CLK_EXT ? 2 : 0;
    else if (!strcmp(what, "page_now")) {       /* the page of the screen shown (SETUP: 1) */
        uint32_t sc = ui.m.screen;
        *got = (int)(sc == UI_SCREEN_TIME ? ui.tpage : sc == UI_SCREEN_PITCH ? ui.ppage : sc == UI_SCREEN_SOUND ?
                     ui.spage : sc == UI_SCREEN_SIGNAL ? ui.gpage : sc == UI_SCREEN_STAGE ? ui.stpage : 1u);
    }
    else if (!strcmp(what, "clean"))            /* the wear visual (plan 05-06): CLEAN SCREEN */
        *got = ui.clean;
    else if (!strcmp(what, "wear_ui"))          /* the model's WEAR as the screen draws it */
        *got = ui.m.wear;
    else if (!strcmp(what, "wear_tick"))
        *got = ui.wear_tick;
    else if (!strcmp(what, "wear_snap")) {      /* a snapshot of the tick (always 0); wear_since counts from it */
        wear_snap = ui.wear_tick;
        *got = 0;
    }
    else if (!strcmp(what, "wear_since"))
        *got = (uint8_t)(ui.wear_tick - wear_snap);
    else if (num_after(what, "lum", &n) && n < UI_BANDS)   /* band n's luminance as last drawn, 0..10 000 */
        *got = ui.sb.lum[n];
    else if (!strcmp(what, "dirty0"))           /* band 0 (the knobs) still waiting */
        *got = ui.dirty & 1u;
    else if (!strcmp(what, "flash_max"))        /* AC-19's meter: the most changes of a region in a second */
        *got = ui.sb.flash_max;
    else if (!strcmp(what, "flash_reset")) {    /* a fresh meter from here (always 0); the screen keeps */
        int b;
        uint16_t l[UI_BANDS];
        for (b = 0; b < UI_BANDS; b++)
            l[b] = ui.sb.lum[b];
        strobe_init(&ui.sb);
        for (b = 0; b < UI_BANDS; b++)
            strobe_note(&ui.sb, b, l[b]);
        strobe_frame(&ui.sb, plat_ms());
        *got = 0;
    }
    else if (!strcmp(what, "strobe_held"))
        *got = (int)ui.strobe_held;
    else if (!strcmp(what, "strobe_forced"))
        *got = (int)ui.strobe_forced;
    else if (!strcmp(what, "wear_skipped"))
        *got = (int)ui.wear_skipped;
    else if (!strcmp(what, "dirty"))
        *got = ui.dirty;
    else if (!strcmp(what, "play"))
        *got = (int)eng.playing;
    else if (!strncmp(what, "cursor", 6) && what[6] >= '0' && what[6] <= '3' && !what[7])
        *got = ui.m.lane[what[6] - '0'].cursor ? ui.m.lane[what[6] - '0'].cursor - 1 : -1;
    else if (!strcmp(what, "kit_dev"))
        *got = (int)eng.kit_dev;
    else if (!strncmp(what, "kit_dev", 7) && what[7] >= '0' && what[7] <= '7' && !what[8])
        *got = (int)eng.inst_dev[what[7] - '0'];
    else if (!strcmp(what, "kit_hits"))
        *got = (int)eng.kit_hits;
    else if (!strcmp(what, "events"))
        *got = (int)eng.events;
    else if (!strcmp(what, "publishes"))
        *got = (int)ui.publishes;
    else if (!strcmp(what, "dropped"))
        *got = (int)eng.seq.dropped;
    else
        return 0;
    return 1;
}
#endif
