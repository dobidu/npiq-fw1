/* SPDX-License-Identifier: GPL-3.0-only */
/* npiq FW-1 - the LAYERS' legends and the help (plan 07-05, docs/APP.md "Legends and help").
 *
 * One table per LAYER state: UI_BLOCKS blocks (ui/stage.h ui_block) that the screen draws over bands 1-4, each naming
 * a control that acts in that state and what it does, with the keys it covers (bit k: plat key k, as plat_keys). The
 * table is the single source of the legend and of the key lights under the LAYER (AC-17): the app lights exactly the
 * keys the table lists. It describes what app.c, steps.c and keys.c do; it drives nothing. A host self-check presses
 * every key in every state and checks the named action (layers_act) against what happened.
 *
 * Const tables in flash (XIP): no writable state here. */
#ifndef NPIQ_APP_LAYERS_H
#define NPIQ_APP_LAYERS_H

#include <stdint.h>
#include "../../ui/stage.h"
#include "../../ui/strings.h"
#include "steps.h"

enum layer_state {
    LAYER_NONE,
    LAYER_ARP,        /* ARP held: the TAPE's glitch gestures */
    LAYER_SAVE,       /* SAVE held: load a slot */
    LAYER_COPY,       /* SAVE + REC held: save into a slot */
    LAYER_FX,         /* FX held: the PUMP hit */
    LAYER_REC_KEYS,   /* REC held in KEYS: mutes */
    LAYER_REC_STEPS,  /* REC held in STEPS: lock clears, mutes, the entry type */
    LAYER_SEL_KEYS,   /* SEL held in KEYS: the focus; the encoders' printed meaning */
    LAYER_SEL_STEPS,  /* SEL held in STEPS: STEPS' keys as they are; the encoders' printed meaning */
    LAYER_STATES
};

/* what a block's keys do (ui_block.act); arg: the first key's argument, the next keys of a range count up from it */
enum layer_act {
    LACT_NONE,
    LACT_FREEZE,      /* the TAPE's glitch word: freeze */
    LACT_REPEAT,      /* repeat of note value 1/4 >> arg */
    LACT_REV,         /* the reverse bit */
    LACT_HALF,        /* the half-speed bit */
    LACT_LOAD,        /* load slot arg */
    LACT_COPY,        /* save into slot arg */
    LACT_HIT,         /* a manual PUMP hit */
    LACT_MUTE,        /* TRACK arg's mute in the nearest SCENE */
    LACT_FOCUS,       /* the focus TRACK becomes arg */
    LACT_CLEAR,       /* step arg of the page: its time lock cleared */
    LACT_STEP,        /* step arg of the page: held (toggled at the release) */
    LACT_SCENE,       /* SCENE A (arg 0) or B (1) whole */
    LACT_TYPE,        /* the entry type (enum steps_type arg) */
    LACT_ENC,         /* an encoder's meaning (no key) */
    LACT_ACTS
};

/* the state's UI_BLOCKS blocks (LAYER_NONE: 0) */
const ui_block *layers_get(enum layer_state s);

/* the keys that act in state s: every block's keys; a step's keys (LACT_CLEAR, LACT_STEP) only those in whites_in (the
 * page's steps inside the TRACK's length, as a plat key mask) */
uint32_t layers_keys(enum layer_state s, uint32_t whites_in);

/* the block of state s that covers plat key k (-1: none) and the key's argument (*arg) */
int layers_find(enum layer_state s, uint32_t k, uint32_t *arg);

/* the plat key mask of the white keys of steps first .. first + n - 1 of the page (0-based) */
uint32_t layers_whites(uint32_t first, uint32_t n);

/* what the legend draws strong (ui_stage.hi, a bit per block): the keys held now (ARP's modes, FX's hit), the current
 * slot (SAVE), the focus TRACK (SEL), the muted TRACKS (REC), the entry type (STEPS) */
typedef struct layer_now {
    uint32_t held;     /* plat keys down */
    uint8_t slot;      /* the current slot 0..7 */
    uint8_t focus;     /* enum ui_track */
    uint8_t mutes;     /* the nearest SCENE's mutes, a bit per TRACK */
    uint8_t type;      /* enum steps_type */
} layer_now;
uint16_t layers_hi(enum layer_state s, const layer_now *n);

/* the dim layer's breath (plan 07-05 decision 4): plat_dim_ns's pulse at ms, a raised cosine over LAYERS_BREATH_MS
 * from LAYERS_BREATH_LO (at 0) to LAYERS_BREATH_HI (at half the period), LAYERS_BREATH_N steps (a const table: no
 * libm, no 64-bit division) */
#define LAYERS_BREATH_MS 4000u
#define LAYERS_BREATH_N  64u
#define LAYERS_BREATH_LO 800u
#define LAYERS_BREATH_HI 3200u
uint32_t layers_breath(uint32_t ms);
extern const uint16_t layers_breath_tab[LAYERS_BREATH_N];

/* HOME held (plan 07-05 AC-4): the help's UI_BLOCKS blocks for screen (enum ui_screen) and page (1, 2; 0 = 1) */
#define LAYERS_HELP_SCREENS 6u   /* STAGE, TIME, PITCH, SOUND, SIGNAL, SETUP (plan 07-06) */
const ui_block *layers_help(uint32_t screen, uint32_t page);

#endif
