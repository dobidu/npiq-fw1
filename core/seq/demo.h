/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the demo pattern ("beat"): what the app boots with and what host/seq_render plays as "beat" (its KIT
 * sound is the golden tests/golden/kit_beat.sha256). Data only. */
#ifndef NPIQ_DEMO_H
#define NPIQ_DEMO_H

#include <stdint.h>
#include "pattern.h"
#include "scene.h"

#define NPIQ_DEMO_BEAT_BPM100 12400u

/* p = the demo beat (from npiq_pattern_init's defaults); returns its tempo, BPM x 100. Not for the audio path. */
uint32_t npiq_pattern_demo_beat(npiq_pattern *p);

/* p = the PITCH demo (plan 04-07; the golden tests/golden/pitch_beat.sha256): the demo beat with the FM playing C E G
 * Bb C in 5-limit just intonation with DRIFT and a RICOCHET step whose bounces rise 100 cents each, and the CLOUD in
 * 12-TET with a 30-cent unison spread and DRIFT. Returns its tempo. Not for the audio path. */
uint32_t npiq_pattern_pitch_demo(npiq_pattern *p);

/* p = the SOUND demo (plan 04-08; the golden tests/golden/sound_beat.sha256): the demo beat with the FM and CLOUD
 * sound blocks own 1, each an edit of a factory patch (FM from KEYS: another algorithm, feedback, ratio and envelope;
 * CLOUD from WARM: a lower, resonant filter with a deeper envelope). Returns its tempo. Not for the audio path. */
uint32_t npiq_pattern_sound_demo(npiq_pattern *p);

/* The SOUND demo's second edit, handed over mid-beat by host/render --sound-demo at NPIQ_SOUND_DEMO_SWITCH frames
 * (FM algorithm 7 with feedback 6; CLOUD one 30 % pulse, the filter higher). Edits act at each voice's next note, so
 * the output does not depend on how the render is split as long as no FM or CLOUD note starts within a block of the
 * switch (checked at seven block patterns). Not for the audio path. */
void npiq_pattern_sound_edit(npiq_pattern *p);
#define NPIQ_SOUND_DEMO_SWITCH 220000u

/* p = the MIX demo (plan 05-01; the golden tests/golden/mix_beat.sha256): the demo beat with SIGNAL blocks: KIT +3 dB
 * with a 10 % echo send, FM -6 dB panned +40 with echo 30 % and reverb 20 %, CLOUD -9 dB panned -40 with reverb 50 %.
 * Returns its tempo. Not for the audio path. */
uint32_t npiq_pattern_mix_demo(npiq_pattern *p);

/* The MIX demo's second edit, handed over by host/render --mix-demo at exactly NPIQ_MIX_DEMO_SWITCH frames (the
 * render ends a call there, so the gains ramp from the same sample at every call size): KIT -3 dB, CLOUD panned +20,
 * FM's echo 60 %. Not for the audio path. */
void npiq_pattern_mix_edit(npiq_pattern *p);
#define NPIQ_MIX_DEMO_SWITCH 220000u

/* p = the WEAR demo (plan 05-02; the golden tests/golden/wear_beat.sha256): the MIX demo with WEAR's macro at 60 %.
 * Returns its tempo. Not for the audio path. */
uint32_t npiq_pattern_wear_demo(npiq_pattern *p);

/* The WEAR demo's edits, handed over by host/render --wear-demo at exactly these frames (a call ends there; neither a
 * multiple of the 32-frame tick, so the next tick is where they act): at NPIQ_WEAR_DEMO_SWITCH the macro at 100 %
 * with the rate stage held at 30 %; at NPIQ_WEAR_DEMO_OFF WEAR off (macro 0, every stage following it): the ramp out
 * and the skip. Not for the audio path. */
void npiq_pattern_wear_edit(npiq_pattern *p);
void npiq_pattern_wear_off(npiq_pattern *p);
#define NPIQ_WEAR_DEMO_SWITCH 150005u
#define NPIQ_WEAR_DEMO_OFF 300003u

/* p = the FX demo (plan 05-03; the golden tests/golden/fx_beat.sha256): the MIX demo with sends on the KIT, the FM and
 * the CLOUD, the echo at 1/8D with feedback 70 %, the reverb at 2.5 s. Returns its tempo. Not for the audio path. */
uint32_t npiq_pattern_fx_demo(npiq_pattern *p);

/* The FX demo's edits, handed over by host/render --fx-demo at exactly these frames (a call ends there; neither a
 * multiple of the 32-frame tick): at NPIQ_FX_DEMO_SWITCH the echo at 1/4 with feedback 115 % (a glide, then a bounded
 * self-oscillation); at NPIQ_FX_DEMO_OFF both returns at 0 (the ramp out; the loop runs on unheard). Not for the
 * audio path. */
void npiq_pattern_fx_edit(npiq_pattern *p);
void npiq_pattern_fx_off(npiq_pattern *p);
#define NPIQ_FX_DEMO_SWITCH 160007u
#define NPIQ_FX_DEMO_OFF 330011u

/* p = the PUMP demo (plan 05-04; the golden tests/golden/pump_beat.sha256): the MIX demo with the kick as the key,
 * depth 80 %, attack 2 ms, hold 30 ms, release 250 ms (an eighth at 120 BPM); amounts KIT 100 (ignored: the key's own
 * TRACK), FM 100, CLOUD 70. Returns its tempo. Not for the audio path. */
uint32_t npiq_pattern_pump_demo(npiq_pattern *p);

/* The PUMP demo's edits, handed over by host/render --pump-demo at exactly these frames (a call ends there; neither a
 * multiple of 32): at NPIQ_PUMP_DEMO_SWITCH the snare as the key with a 126 ms release; at NPIQ_PUMP_DEMO_OFF depth 0
 * (the ramp out, then the skip). Not for the audio path. */
void npiq_pattern_pump_edit(npiq_pattern *p);
void npiq_pattern_pump_off(npiq_pattern *p);
#define NPIQ_PUMP_DEMO_SWITCH 150007u
#define NPIQ_PUMP_DEMO_OFF 300011u

/* p = the TAPE demo (plan 06-01; the golden tests/golden/tape_beat.sha256): the demo beat with WEAR at 30 % and TRACK 4
 * one bar long (16 x 1/16), the TAPE at 100 %, forward, dub 50 %, input 50 %. host/render --tape-demo arms the TAPE
 * before the first call: the first bar is the first pass (dub forced 0), the second an overdub at 50 %. Returns its
 * tempo. Not for the audio path. */
/* TRACK 4's steps off (on and flags 0), its length and rate kept (the TAPE's loop clock). The app boots with it
 * (Carlos, the 06-02 checkpoint, M6 (a)): the demo beat's TRACK 4 steps would chop the first loop recorded. */
void npiq_pattern_tape_clear(npiq_pattern *p);

uint32_t npiq_pattern_tape_demo(npiq_pattern *p);

/* The TAPE demo's edits, handed over by host/render --tape-demo at exactly these frames (a call ends there): at
 * NPIQ_TAPE_DEMO_SLOW the TAPE disarmed and at 50 % speed; at NPIQ_TAPE_DEMO_REV 100 % reversed. Not for the audio
 * path. */
void npiq_pattern_tape_slow(npiq_pattern *p);
void npiq_pattern_tape_rev(npiq_pattern *p);
#define NPIQ_TAPE_DEMO_SLOW 180007u
#define NPIQ_TAPE_DEMO_REV 300011u

/* The slices (plan 06-02; the golden tests/golden/tape_slices.sha256). host/render --tape-slices starts as
 * --tape-demo (the first pass, then one overdub); at NPIQ_TAPE_SLICES_ON it disarms the TAPE and hands over this edit:
 * TRACK 4's 16 steps play slices (note 48 + slice) in a re-ordered bar, velocities 60-127, DRAG +4 ms, JITTER 30,
 * chance 70 % on steps 5 and 13, a RICOCHET on step 8; at NPIQ_TAPE_SLICES_REV the TAPE reversed (npiq_pattern_tape_rev).
 * Not for the audio path. */
void npiq_pattern_tape_slices(npiq_pattern *p);
#define NPIQ_TAPE_SLICES_ON 180007u
#define NPIQ_TAPE_SLICES_REV 360007u

/* The SCENE demo (plan 07-01; the golden tests/golden/scene_beat.sha256): p = the MIX demo; a = its SCENE (tight: DRAG,
 * JITTER, cents and WEAR 0, nothing muted); b = loose: DRAG FM +20 ms, CLOUD -15 ms, snare +25 ms, hats -12 ms; JITTER
 * FM 30 %, CLOUD 20 %, hats 40 %; cents FM +30, CLOUD -40; WEAR 45 %; the FM muted. host/render --scene-beat morphs
 * a -> b and back, one step a bar (npiq_scene_demo_m), each edit at the bar's first frame (npiq_scene_demo_bar; a call
 * ends there). Returns the tempo. Not for the audio path. */
#define NPIQ_SCENE_DEMO_STEPS 8u
uint32_t npiq_pattern_scene_demo(npiq_pattern *p, npiq_scene *a, npiq_scene *b);
uint32_t npiq_scene_demo_m(uint32_t k);            /* the morph of bar k (0..NPIQ_SCENE_DEMO_STEPS - 1), held after */
uint32_t npiq_scene_demo_bar(uint32_t bpm100);     /* frames a bar at 44 118 Hz, floored */

#endif
